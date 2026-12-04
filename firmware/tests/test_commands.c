#include "tf_commands.h"
#include "tf_framing.h"
#include "tf_json.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

static bool response_ok(const char *json) {
    tf_json_token_t toks[48]; /* GET_STATUS answers with a nested "lost" object (2026-12-04) */
    int n = tf_json_parse(json, strlen(json), toks, 48);
    if (n < 0) return false;
    int ok_idx = tf_json_object_get(json, toks, 0, "ok");
    return ok_idx >= 0 && toks[ok_idx].type == TF_JSON_PRIMITIVE && strncmp(json + toks[ok_idx].start, "true", 4) == 0;
}

static const char *UPLOAD_LINEAR =
    "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{"
    "\"version\":1,\"name\":\"water_drop_test\","
    "\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
    "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":15,\"unit\":\"ms\"}},"
    "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"off\"}},"
    "{\"id\":5,\"type\":\"INPUT\",\"params\":{\"channel\":\"PHOTOGATE 1\"}},"
    "{\"id\":6,\"type\":\"DELAY\",\"params\":{\"duration\":8.25,\"unit\":\"ms\"}},"
    "{\"id\":7,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"OUT 5\",\"duration\":100,\"unit\":\"us\"}}"
    "],"
    "\"connections\":["
    "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
    "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
    "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
    "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
    "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"in\"}},"
    "{\"from\":{\"node\":6,\"port\":\"out\"},\"to\":{\"node\":7,\"port\":\"in\"}}"
    "]}}";

static bool fake_chip_temp_none(float *out) { (void)out; return false; }
static bool fake_chip_temp_42(float *out) { *out = 42.5f; return true; }

static size_t fake_sensors_json(char *out, size_t cap) {
    int n = snprintf(out, cap, "{\"ok\":true,\"powered\":true,\"sensors\":[{\"input\":1,\"sensor\":\"laser\"}]}");
    return (n > 0 && (size_t)n < cap) ? (size_t)n : 0;
}

void test_commands(TestResult *r) {
    printf("test_commands\n");

    tf_device_t dev;
    tf_device_init(&dev);
    char resp[512];

    {
        const char *cmd = "{\"cmd\":\"GET_INFO\"}";
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));
    }

    {
        /* No board hook (DevKit, host): a clean refusal, not a crash. */
        const char *cmd = "{\"cmd\":\"GET_SENSORS\"}";
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && !response_ok(resp));
    }

    {
        /* With a hook, its response is passed through untouched. */
        dev.sensors_json = fake_sensors_json;
        const char *cmd = "{\"cmd\":\"GET_SENSORS\"}";
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp) && strstr(resp, "\"sensor\":\"laser\"") != NULL);
        dev.sensors_json = NULL;
    }

    {
        const char *cmd = "{\"cmd\":\"START\"}"; /* no program uploaded yet */
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && !response_ok(resp));
    }

    {
        size_t n = tf_dispatch_command(&dev, UPLOAD_LINEAR, strlen(UPLOAD_LINEAR), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));
        TF_CHECK(r, dev.program_loaded == true);
    }

    {
        /* GET_PLAN (2026-12-04): START is the first STATIC reference. Checked
         * by text: the answer has more tokens than response_ok() parses. */
        const char *cmd = "{\"cmd\":\"GET_PLAN\"}";
        char big[1024];
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), big, sizeof(big));
        TF_CHECK(r, n > 0 && strstr(big, "\"ok\":true") != NULL);
        TF_CHECK(r, strstr(big, "{\"node\":0,\"class\":\"static\",\"ref\":0,\"offset_us\":0") != NULL);
    }

    {
        const char *cmd = "{\"cmd\":\"GET_STATUS\"}";
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));
        TF_CHECK(r, strstr(resp, "IDLE") != NULL);
        /* No probe hook: the field is absent. */
        TF_CHECK(r, strstr(resp, "chip_temp_c") == NULL);

        /* Probe with no reading yet: still absent. */
        dev.chip_temp_c = fake_chip_temp_none;
        n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp) && strstr(resp, "chip_temp_c") == NULL);

        /* With a reading, it is reported with one decimal. */
        dev.chip_temp_c = fake_chip_temp_42;
        n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp) && strstr(resp, "\"chip_temp_c\":42.5") != NULL);
        dev.chip_temp_c = NULL;
    }

    mock_hal_reset();
    {
        const char *cmd = "{\"cmd\":\"START\"}";
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));
        TF_CHECK(r, dev.state == TF_ENGINE_RUNNING);
    }

    /* Channels intern in first-seen order for this program: OUT 1 -> 0,
     * PHOTOGATE 1 -> 1, OUT 5 -> 2 (same as test_program_compiler.c). */
    TF_CHECK(r, mock_hal_get_output(0) == true); /* VALVE ON fired via START->UPLOAD->START */
    mock_hal_advance_time(15000);
    scheduler_on_timer_tick(&dev.scheduler, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) == false);
    scheduler_on_input_event(&dev.scheduler, 1);
    mock_hal_advance_time(8250);
    scheduler_on_timer_tick(&dev.scheduler, hal_now_ticks());
    TF_CHECK(r, mock_hal_pulse_count() == 1);
    TF_CHECK(r, mock_hal_pulse(0)->channel == 2);

    /* The graph just ran off its own end (FLASH_TRIGGER has no outgoing
     * connection) -- nothing called STOP/RESET, but GET_STATUS should
     * still lazily notice zero active contexts and report IDLE, not a
     * stale RUNNING. */
    {
        const char *cmd = "{\"cmd\":\"GET_STATUS\"}";
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));
        TF_CHECK(r, strstr(resp, "\"state\":\"IDLE\"") != NULL);
        TF_CHECK(r, dev.state == TF_ENGINE_IDLE);
    }

    {
        const char *cmd = "{\"cmd\":\"STOP\"}";
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));
        TF_CHECK(r, dev.state == TF_ENGINE_IDLE);
        TF_CHECK(r, scheduler_active_context_count(&dev.scheduler) == 0);
    }

    {
        const char *cmd = "{\"cmd\":\"WIBBLE\"}";
        size_t n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && !response_ok(resp));
    }

    {
        /* A program with an unknown block type is rejected, and the
         * device does not silently keep a half-applied program. */
        const char *bad = "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{"
                           "\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"NOPE\",\"params\":{}}],\"connections\":[]}}";
        size_t n = tf_dispatch_command(&dev, bad, strlen(bad), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && !response_ok(resp));
        TF_CHECK(r, dev.program_loaded == false);
    }

    /* --- Full round trip through the wire framing too --- */
    {
        tf_device_t dev2;
        tf_device_init(&dev2);
        const char *cmd_json = "{\"cmd\":\"GET_INFO\"}";
        uint8_t wire[256];
        size_t wire_len = tf_frame_encode(wire, sizeof(wire), TF_FRAME_JSON,
                                           (const uint8_t *)cmd_json, strlen(cmd_json));
        TF_CHECK(r, wire_len > 0);

        tf_frame_t decoded;
        size_t consumed = 0;
        TF_CHECK(r, tf_frame_decode(wire, wire_len, &decoded, &consumed) == TF_DECODE_OK);

        char cmd_resp[256];
        size_t resp_len = tf_dispatch_command(&dev2, (const char *)decoded.payload, decoded.payload_len,
                                                cmd_resp, sizeof(cmd_resp));
        TF_CHECK(r, resp_len > 0 && response_ok(cmd_resp));

        uint8_t wire_resp[256];
        size_t wire_resp_len = tf_frame_encode(wire_resp, sizeof(wire_resp), TF_FRAME_ACK,
                                                 (const uint8_t *)cmd_resp, resp_len);
        TF_CHECK(r, wire_resp_len > 0);

        tf_frame_t decoded_resp;
        TF_CHECK(r, tf_frame_decode(wire_resp, wire_resp_len, &decoded_resp, &consumed) == TF_DECODE_OK);
        TF_CHECK(r, decoded_resp.payload_len == resp_len);
        TF_CHECK(r, memcmp(decoded_resp.payload, cmd_resp, resp_len) == 0);
    }
}
