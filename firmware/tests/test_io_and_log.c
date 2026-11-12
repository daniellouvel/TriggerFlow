#include "tf_event_log.h"
#include "tf_commands.h"
#include "tf_json.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * GET_INPUTS / SET_OUTPUT / DOWNLOAD_PROGRAM / GET_LOG (added
 * 2026-09-17, docs/04-protocole-communication.md §4.4).
 */

static bool response_ok(const char *json) {
    /* Big enough for DOWNLOAD_PROGRAM's response, which embeds the whole
     * uploaded program -- not just a small {"ok":true}-shaped reply. */
    tf_json_token_t toks[512];
    int n = tf_json_parse(json, strlen(json), toks, 512);
    if (n < 0) return false;
    int ok_idx = tf_json_object_get(json, toks, 0, "ok");
    return ok_idx >= 0 && strncmp(json + toks[ok_idx].start, "true", 4) == 0;
}

static const char *PROGRAM_JSON =
    "{\"version\":1,\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
    "{\"id\":3,\"type\":\"INPUT\",\"params\":{\"channel\":\"PHOTOGATE 1\"}},"
    "{\"id\":4,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_analog\",\"channel\":\"AIN 1\"}},"
    "{\"id\":5,\"type\":\"COMPARE\",\"params\":{\"operator\":\"gt\",\"threshold\":100}},"
    "{\"id\":6,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"off\"}},"
    "{\"id\":7,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
    "],\"connections\":["
    "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
    "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
    "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
    "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
    "{\"from\":{\"node\":5,\"port\":\"true\"},\"to\":{\"node\":6,\"port\":\"in\"}},"
    "{\"from\":{\"node\":5,\"port\":\"false\"},\"to\":{\"node\":7,\"port\":\"in\"}}"
    "]}";
/* Channels intern in node/param order: OUT 1 -> 0, PHOTOGATE 1 -> 1,
 * AIN 1 -> 2 (now VARIABLE's capture channel), OUT 2 -> 3 -- same
 * indices as before VARIABLE was inserted, since it's the node that
 * introduces "AIN 1" either way. */

void test_io_and_log(TestResult *r) {
    printf("test_io_and_log\n");

    tf_device_t dev;
    tf_device_init(&dev);
    char resp[1024];
    char upload_cmd[1024];
    snprintf(upload_cmd, sizeof(upload_cmd), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", PROGRAM_JSON);

    mock_hal_reset();
    size_t n = tf_dispatch_command(&dev, upload_cmd, strlen(upload_cmd), resp, sizeof(resp));
    TF_CHECK(r, n > 0 && response_ok(resp));

    /* --- GET_INPUTS --- */
    hal_digital_write(1, true);       /* PHOTOGATE 1 simulated HIGH */
    mock_hal_set_analog(2, 250);      /* AIN 1 */
    {
        const char *cmd = "{\"cmd\":\"GET_INPUTS\"}";
        n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));

        tf_json_token_t toks[32];
        int nt = tf_json_parse(resp, n, toks, 32);
        TF_CHECK(r, nt > 0);
        int inputs_idx = tf_json_object_get(resp, toks, 0, "inputs");
        TF_CHECK(r, inputs_idx >= 0);
        int pg_idx = tf_json_object_get(resp, toks, inputs_idx, "PHOTOGATE 1");
        TF_CHECK(r, pg_idx >= 0 && strncmp(resp + toks[pg_idx].start, "true", 4) == 0);
        int ain_idx = tf_json_object_get(resp, toks, inputs_idx, "AIN 1");
        TF_CHECK(r, ain_idx >= 0 && tf_json_number(resp, &toks[ain_idx]) == 250.0);
        /* OUT 1/OUT 2 are outputs, not inputs -- must not appear. */
        TF_CHECK(r, tf_json_object_get(resp, toks, inputs_idx, "OUT 1") < 0);
    }

    /* --- SET_OUTPUT: allowed while IDLE --- */
    {
        const char *cmd = "{\"cmd\":\"SET_OUTPUT\",\"channel\":\"OUT 2\",\"state\":\"on\"}";
        n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));
        TF_CHECK(r, mock_hal_get_output(3) == true); /* OUT 2 -> channel 3 */
    }
    {
        const char *cmd = "{\"cmd\":\"SET_OUTPUT\",\"channel\":\"NOPE\",\"state\":\"on\"}";
        n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && !response_ok(resp)); /* unknown channel name */
    }

    /* --- SET_OUTPUT: refused once a sequence is running --- */
    {
        const char *cmd = "{\"cmd\":\"START\"}";
        n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));
    }
    {
        const char *cmd = "{\"cmd\":\"SET_OUTPUT\",\"channel\":\"OUT 2\",\"state\":\"off\"}";
        n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && !response_ok(resp));
    }
    {
        const char *cmd = "{\"cmd\":\"STOP\"}";
        tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
    }

    /* --- DOWNLOAD_PROGRAM returns exactly what was uploaded --- */
    {
        const char *cmd = "{\"cmd\":\"DOWNLOAD_PROGRAM\"}";
        n = tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));

        tf_json_token_t toks[512];
        int nt = tf_json_parse(resp, n, toks, 512);
        TF_CHECK(r, nt > 0);
        int program_idx = tf_json_object_get(resp, toks, 0, "program");
        TF_CHECK(r, program_idx >= 0);
        int prog_len = toks[program_idx].end - toks[program_idx].start;
        TF_CHECK(r, (size_t)prog_len == strlen(PROGRAM_JSON));
        TF_CHECK(r, memcmp(resp + toks[program_idx].start, PROGRAM_JSON, (size_t)prog_len) == 0);
    }

    /* --- GET_LOG: run the sequence for real and check the trail --- */
    {
        mock_hal_reset();
        const char *start_cmd = "{\"cmd\":\"START\"}";
        n = tf_dispatch_command(&dev, start_cmd, strlen(start_cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));
        /* COMPARE reads AIN 1 (channel 2), still 250 from mock_hal_set_analog
         * above -- mock_hal_reset() only clears outputs/pulses, not analog,
         * so it's still > 100 -> "true" branch -> OUT 1 OFF (already off)
         * then nothing else fires synchronously (no DELAY in this graph). */

        const char *log_cmd = "{\"cmd\":\"GET_LOG\"}";
        n = tf_dispatch_command(&dev, log_cmd, strlen(log_cmd), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && response_ok(resp));

        tf_json_token_t toks[64];
        int nt = tf_json_parse(resp, n, toks, 64);
        TF_CHECK(r, nt > 0);
        int events_idx = tf_json_object_get(resp, toks, 0, "events");
        TF_CHECK(r, events_idx >= 0 && toks[events_idx].type == TF_JSON_ARRAY);
        TF_CHECK(r, toks[events_idx].size >= 3); /* node_exec(START) + start + at least one OUTPUT_WRITE */

        /* First event is always node_exec for the START node itself --
         * scheduler.c pushes it right before calling exec(), so it lands
         * ahead of whatever that exec() call pushes on its own (here,
         * TF_LOG_START). */
        int first = tf_json_array_get(toks, events_idx, 0);
        int kind_idx = tf_json_object_get(resp, toks, first, "kind");
        TF_CHECK(r, kind_idx >= 0 && strncmp(resp + toks[kind_idx].start, "node_exec", 9) == 0);

        int second = tf_json_array_get(toks, events_idx, 1);
        int kind_idx2 = tf_json_object_get(resp, toks, second, "kind");
        TF_CHECK(r, kind_idx2 >= 0 && strncmp(resp + toks[kind_idx2].start, "start", 5) == 0);

        /* A second GET_LOG right after must come back empty -- it's a
         * drain, not a peek. */
        n = tf_dispatch_command(&dev, log_cmd, strlen(log_cmd), resp, sizeof(resp));
        int nt2 = tf_json_parse(resp, n, toks, 64);
        int events_idx2 = tf_json_object_get(resp, toks, 0, "events");
        TF_CHECK(r, nt2 > 0 && events_idx2 >= 0 && toks[events_idx2].size == 0);
    }
}

/* tf_log_drain(max) used to clear the whole buffer even when it returned
 * only `max` entries, silently losing the rest (found 2026-11-04). */
void test_log_partial_drain(TestResult *r) {
    printf("test_log_partial_drain\n");
    static tf_log_event_t ev[TF_LOG_CAPACITY];

    tf_log_reset();
    for (uint32_t i = 0; i < 50; i++) tf_log_push(TF_LOG_PULSE, i, 0, 0);

    size_t n = tf_log_drain(ev, 32);
    TF_CHECK(r, n == 32);
    TF_CHECK(r, ev[0].tick == 0 && ev[31].tick == 31);

    n = tf_log_drain(ev, 32);
    TF_CHECK(r, n == 18);
    TF_CHECK(r, ev[0].tick == 32 && ev[17].tick == 49);

    TF_CHECK(r, tf_log_drain(ev, 32) == 0);

    /* Wrap-around: full buffer overwritten, partial drain, then push. */
    tf_log_reset();
    for (uint32_t i = 0; i < TF_LOG_CAPACITY + 6; i++) tf_log_push(TF_LOG_PULSE, i, 0, 0);
    n = tf_log_drain(ev, 10);
    TF_CHECK(r, n == 10 && ev[0].tick == 6 && ev[9].tick == 15);
    tf_log_push(TF_LOG_PULSE, 100000, 0, 0);
    n = tf_log_drain(ev, TF_LOG_CAPACITY);
    TF_CHECK(r, n == TF_LOG_CAPACITY - 9 && ev[0].tick == 16 && ev[n - 1].tick == 100000);
    /* The 6 overwritten entries are counted, once (2026-11-12). */
    TF_CHECK(r, tf_log_take_dropped() == 6);
    TF_CHECK(r, tf_log_take_dropped() == 0);
    tf_log_reset();
}

/* Read-only commands must leave tf_device_t.needs_sync alone, the others
 * must set it (2026-11-04: the board layer skips its lock when clear). */
void test_needs_sync(TestResult *r) {
    printf("test_needs_sync\n");
    tf_device_t dev;
    tf_device_init(&dev);
    char resp[2048];
    TF_CHECK(r, dev.needs_sync);

    static const char *const READ_ONLY[] = {
        "{\"cmd\":\"CONNECT\"}", "{\"cmd\":\"GET_INFO\"}", "{\"cmd\":\"GET_STATUS\"}",
        "{\"cmd\":\"GET_INPUTS\"}", "{\"cmd\":\"GET_LOG\"}", "{\"cmd\":\"GET_SENSORS\"}",
        "{\"cmd\":\"DOWNLOAD_PROGRAM\"}", "{\"cmd\":\"WATCH_STATUS\"}",
    };
    for (size_t i = 0; i < sizeof(READ_ONLY) / sizeof(READ_ONLY[0]); i++) {
        dev.needs_sync = false;
        tf_dispatch_command(&dev, READ_ONLY[i], strlen(READ_ONLY[i]), resp, sizeof(resp));
        TF_CHECK(r, !dev.needs_sync);
    }
    static const char *const MUTATING[] = {
        "{\"cmd\":\"START\"}", "{\"cmd\":\"STOP\"}", "{\"cmd\":\"PAUSE\"}", "{\"cmd\":\"RESUME\"}",
        "{\"cmd\":\"SET_OUTPUT\",\"channel\":\"OUT 1\",\"state\":\"on\"}",
        "{\"cmd\":\"PROBE_INPUT\",\"input\":1}", "{\"cmd\":\"WATCH_STOP\"}",
    };
    for (size_t i = 0; i < sizeof(MUTATING) / sizeof(MUTATING[0]); i++) {
        dev.needs_sync = false;
        tf_dispatch_command(&dev, MUTATING[i], strlen(MUTATING[i]), resp, sizeof(resp));
        TF_CHECK(r, dev.needs_sync);
    }
    char upload_cmd[1024];
    snprintf(upload_cmd, sizeof(upload_cmd), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", PROGRAM_JSON);
    dev.needs_sync = false;
    tf_dispatch_command(&dev, upload_cmd, strlen(upload_cmd), resp, sizeof(resp));
    TF_CHECK(r, dev.needs_sync);
}
