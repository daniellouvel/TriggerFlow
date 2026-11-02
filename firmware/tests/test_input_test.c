#include "tf_commands.h"
#include "tf_input_test.h"
#include "tf_json.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * Input level measurement and trigger test (2026-11-02, tf_input_test.h):
 * the binary search against a simulated comparator, and the PROBE_INPUT /
 * WATCH_INPUT commands around it.
 */

/* Simulated input: a signal swinging between sig_min and sig_max mV, seen
 * through a comparator at the current threshold. */
static uint16_t sig_min, sig_max, threshold;
static bool board_ok;
static int begun_index, begin_calls, end_calls;
static uint8_t begun_gain;
static bool begun_pullup, counting_falling;
static uint32_t edge_count;

static bool fake_begin(int index, uint8_t gain, bool pullup) {
    begin_calls++;
    begun_index = index;
    begun_gain = gain;
    begun_pullup = pullup;
    threshold = TF_PROBE_FULL_SCALE_MV;
    return board_ok;
}
static void fake_set_threshold(uint16_t mv) { threshold = mv; }
static void fake_observe(uint32_t window_ms, bool *above, bool *below) {
    (void)window_ms;
    *above = sig_max > threshold;
    *below = sig_min < threshold;
}
static bool fake_count_start(bool falling) {
    counting_falling = falling;
    edge_count = 0;
    return true;
}
static uint32_t fake_count_read(void) { return edge_count; }
static void fake_end(void) { end_calls++; }
static char flashed_output[24];
static uint16_t flashed_channel;
static int flash_rc;
static int fake_flash_latency(const char *name, uint16_t spare_channel, uint32_t pulse_us, uint32_t timeout_ms,
                              bool falling, uint32_t *latency_us) {
    (void)pulse_us; (void)timeout_ms; (void)falling;
    snprintf(flashed_output, sizeof(flashed_output), "%s", name);
    flashed_channel = spare_channel;
    *latency_us = 420;
    return flash_rc;
}

static const tf_input_test_ops_t FAKE_OPS = {
    .begin = fake_begin,
    .set_threshold = fake_set_threshold,
    .observe = fake_observe,
    .count_start = fake_count_start,
    .count_read = fake_count_read,
    .end = fake_end,
    .flash_latency = fake_flash_latency,
};

static bool response_ok(const char *json) {
    return strstr(json, "\"ok\":true") != NULL;
}

static int response_int(const char *json, const char *key) {
    tf_json_token_t toks[24];
    if (tf_json_parse(json, strlen(json), toks, 24) < 0) return -1;
    int idx = tf_json_object_get(json, toks, 0, key);
    return idx < 0 ? -1 : (int)tf_json_number(json, &toks[idx]);
}

static size_t send(tf_device_t *dev, const char *cmd, char *resp, size_t cap) {
    return tf_dispatch_command(dev, cmd, strlen(cmd), resp, cap);
}

static int diff(int a, int b) { return a > b ? a - b : b - a; }

void test_input_test(TestResult *r) {
    printf("test_input_test\n");

    /* The search alone: within one step (3300 / 2^8 = 13 mV) of each end. */
    {
        sig_min = 800;
        sig_max = 2100;
        tf_level_range_t lv = tf_probe_levels(&FAKE_OPS, TF_PROBE_WINDOW_MS);
        TF_CHECK(r, diff(lv.max_mv, 2100) <= 13);
        TF_CHECK(r, diff(lv.min_mv, 800) <= 13);
    }
    {
        /* A steady level (light, a beam): min and max land together. */
        sig_min = sig_max = 1234;
        tf_level_range_t lv = tf_probe_levels(&FAKE_OPS, TF_PROBE_WINDOW_MS);
        TF_CHECK(r, diff(lv.max_mv, 1234) <= 13 && diff(lv.min_mv, 1234) <= 13 && lv.min_mv <= lv.max_mv);
    }
    {
        /* Ends of the range: a dead input at 0 V, a saturated one. */
        sig_min = sig_max = 0;
        tf_level_range_t lv = tf_probe_levels(&FAKE_OPS, TF_PROBE_WINDOW_MS);
        TF_CHECK(r, lv.max_mv <= 13 && lv.min_mv <= 13);
        sig_min = sig_max = 3300;
        lv = tf_probe_levels(&FAKE_OPS, TF_PROBE_WINDOW_MS);
        TF_CHECK(r, lv.max_mv >= 3287 && lv.min_mv >= 3287);
    }

    static tf_device_t dev;
    tf_device_init(&dev);
    char resp[256];

    {
        /* No hook (DevKit): refused, not a crash. */
        send(&dev, "{\"cmd\":\"PROBE_INPUT\",\"input\":1}", resp, sizeof(resp));
        TF_CHECK(r, !response_ok(resp));
        send(&dev, "{\"cmd\":\"WATCH_INPUT\",\"input\":1}", resp, sizeof(resp));
        TF_CHECK(r, !response_ok(resp));
    }

    dev.input_test = &FAKE_OPS;
    board_ok = true;

    {
        /* PROBE_INPUT: settings handed to the board, levels returned, input
         * given back. */
        sig_min = 500;
        sig_max = 2600;
        begin_calls = end_calls = 0;
        send(&dev, "{\"cmd\":\"PROBE_INPUT\",\"input\":3,\"gain\":8,\"pullup\":true}", resp, sizeof(resp));
        TF_CHECK(r, response_ok(resp));
        TF_CHECK(r, begun_index == 2 && begun_gain == 8 && begun_pullup);
        TF_CHECK(r, response_int(resp, "input") == 3);
        TF_CHECK(r, diff(response_int(resp, "max_mv"), 2600) <= 13);
        TF_CHECK(r, diff(response_int(resp, "min_mv"), 500) <= 13);
        TF_CHECK(r, begin_calls == 1 && end_calls == 1);
    }

    {
        /* Bad arguments and an unpowered board. */
        send(&dev, "{\"cmd\":\"PROBE_INPUT\",\"input\":7}", resp, sizeof(resp));
        TF_CHECK(r, !response_ok(resp));
        send(&dev, "{\"cmd\":\"PROBE_INPUT\",\"input\":1,\"gain\":64}", resp, sizeof(resp));
        TF_CHECK(r, !response_ok(resp));
        board_ok = false;
        end_calls = 0;
        send(&dev, "{\"cmd\":\"PROBE_INPUT\",\"input\":1}", resp, sizeof(resp));
        TF_CHECK(r, !response_ok(resp) && strstr(resp, "+5V") != NULL);
        TF_CHECK(r, end_calls == 0);
        board_ok = true;
    }

    {
        /* Refused while a sequence runs or is paused. */
        dev.state = TF_ENGINE_RUNNING;
        begin_calls = 0;
        send(&dev, "{\"cmd\":\"PROBE_INPUT\",\"input\":1}", resp, sizeof(resp));
        TF_CHECK(r, !response_ok(resp));
        dev.state = TF_ENGINE_PAUSED;
        send(&dev, "{\"cmd\":\"WATCH_INPUT\",\"input\":1}", resp, sizeof(resp));
        TF_CHECK(r, !response_ok(resp));
        TF_CHECK(r, begin_calls == 0);
        dev.state = TF_ENGINE_IDLE;
    }

    {
        /* WATCH_INPUT: armed at the given threshold and edge, counted, and
         * stopped by WATCH_STOP. */
        end_calls = 0;
        send(&dev, "{\"cmd\":\"WATCH_INPUT\",\"input\":2,\"gain\":4,\"threshold_mv\":1900,\"edge\":\"falling\"}",
             resp, sizeof(resp));
        TF_CHECK(r, response_ok(resp));
        TF_CHECK(r, begun_index == 1 && begun_gain == 4 && threshold == 1900 && counting_falling);
        edge_count = 3;
        send(&dev, "{\"cmd\":\"WATCH_STATUS\"}", resp, sizeof(resp));
        TF_CHECK(r, response_int(resp, "input") == 2 && response_int(resp, "edges") == 3);
        send(&dev, "{\"cmd\":\"WATCH_STOP\"}", resp, sizeof(resp));
        TF_CHECK(r, response_ok(resp) && end_calls == 1);
        send(&dev, "{\"cmd\":\"WATCH_STATUS\"}", resp, sizeof(resp));
        TF_CHECK(r, response_int(resp, "input") == 0 && response_int(resp, "edges") == 0);
        send(&dev, "{\"cmd\":\"WATCH_STOP\"}", resp, sizeof(resp));
        TF_CHECK(r, end_calls == 1); /* nothing left to end */
    }

    {
        /* Out-of-range threshold clamped; rising edge by default. */
        send(&dev, "{\"cmd\":\"WATCH_INPUT\",\"input\":1,\"threshold_mv\":9000}", resp, sizeof(resp));
        TF_CHECK(r, response_ok(resp) && threshold == 3300 && !counting_falling);
    }

    {
        /* A probe while watching ends the watch first. */
        end_calls = 0;
        send(&dev, "{\"cmd\":\"PROBE_INPUT\",\"input\":1}", resp, sizeof(resp));
        TF_CHECK(r, response_ok(resp) && end_calls == 2 && dev.watch_input == 0);
    }

    {
        /* FLASH_TEST: one flash, latency back, input given back; spare
         * channel is the last index. */
        end_calls = 0;
        flash_rc = TF_FLASH_TEST_OK;
        send(&dev, "{\"cmd\":\"FLASH_TEST\",\"output\":\"Flash 2\",\"input\":4,\"threshold_mv\":2000}",
             resp, sizeof(resp));
        TF_CHECK(r, response_ok(resp) && response_int(resp, "latency_us") == 420);
        TF_CHECK(r, strcmp(flashed_output, "Flash 2") == 0 && flashed_channel == TF_MAX_CHANNELS - 1);
        TF_CHECK(r, begun_index == 3 && threshold == 2000 && end_calls == 1);
        flash_rc = TF_FLASH_TEST_NO_FLASH;
        send(&dev, "{\"cmd\":\"FLASH_TEST\",\"output\":\"Flash 2\",\"input\":4}", resp, sizeof(resp));
        TF_CHECK(r, !response_ok(resp) && strstr(resp, "no flash") != NULL && end_calls == 2);
        send(&dev, "{\"cmd\":\"FLASH_TEST\",\"input\":4}", resp, sizeof(resp));
        TF_CHECK(r, !response_ok(resp)); /* no output named */
    }

    {
        /* START gives the input back to the program. */
        send(&dev, "{\"cmd\":\"WATCH_INPUT\",\"input\":1,\"threshold_mv\":1000}", resp, sizeof(resp));
        TF_CHECK(r, dev.watch_input == 1);
        const char *prog =
            "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},{\"id\":2,\"type\":\"END\",\"params\":{}}],"
            "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}}";
        send(&dev, prog, resp, sizeof(resp));
        TF_CHECK(r, response_ok(resp));
        end_calls = 0;
        send(&dev, "{\"cmd\":\"START\"}", resp, sizeof(resp));
        TF_CHECK(r, response_ok(resp) && end_calls == 1 && dev.watch_input == 0);
        send(&dev, "{\"cmd\":\"STOP\"}", resp, sizeof(resp));
    }
}
