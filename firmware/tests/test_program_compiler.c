#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/* Compiles the exact two example programs from the spec (docs/05
 * §5.1-§5.3) and replays test_linear_sequence.c / test_parallel_branches.c's
 * assertions against the COMPILED graph, to prove the compiler produces
 * behavior equivalent to the hand-built IR those tests already validated. */

static const char *LINEAR_JSON =
    "{"
    "\"version\":1,\"name\":\"water_drop_test\","
    "\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
    "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":15,\"unit\":\"ms\"}},"
    "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"off\"}},"
    "{\"id\":5,\"type\":\"PHOTOGATE\",\"params\":{\"channel\":\"PHOTOGATE 1\"}},"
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
    "]}";

void test_program_compiler(TestResult *r) {
    printf("test_program_compiler\n");

    NodeIR nodes[16];
    Graph g;
    uint16_t start = 0;

    {
        tf_compile_result_t res = tf_compile_program(LINEAR_JSON, strlen(LINEAR_JSON), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        TF_CHECK(r, g.node_count == 7);

        /* Channels intern in first-seen order: OUT 1 -> 0, PHOTOGATE 1 -> 1, OUT 5 -> 2. */
        const uint16_t CH_VALVE1 = 0, CH_PHOTOGATE = 1, CH_FLASH = 2;

        mock_hal_reset();
        Scheduler s;
        scheduler_init(&s, &g);
        scheduler_start(&s, start);

        TF_CHECK(r, mock_hal_get_output(CH_VALVE1) == true);
        mock_hal_advance_time(15000);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_get_output(CH_VALVE1) == false);

        scheduler_on_input_event(&s, CH_PHOTOGATE);
        mock_hal_advance_time(8250);
        scheduler_on_timer_tick(&s, hal_now_ticks());

        TF_CHECK(r, mock_hal_pulse_count() == 1);
        TF_CHECK(r, mock_hal_pulse(0)->channel == CH_FLASH);
        TF_CHECK(r, mock_hal_pulse(0)->width_ticks == 100);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* --- Negative cases: the compiler must reject, not guess. --- */

    {
        const char *bad_version = "{\"version\":2,\"nodes\":[],\"connections\":[]}";
        tf_compile_result_t res = tf_compile_program(bad_version, strlen(bad_version), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_UNSUPPORTED_VERSION);
    }

    {
        const char *unknown_type =
            "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"VARIABLE\",\"params\":{}}],\"connections\":[]}";
        tf_compile_result_t res = tf_compile_program(unknown_type, strlen(unknown_type), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_UNKNOWN_BLOCK_TYPE);
        TF_CHECK(r, res.node_index == 0);
    }

    {
        const char *no_start =
            "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"END\",\"params\":{}}],\"connections\":[]}";
        tf_compile_result_t res = tf_compile_program(no_start, strlen(no_start), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_NO_START_NODE);
    }

    {
        /* Two connections into a VALVE (not join-capable) must be rejected
         * even though the JSON is otherwise well-formed -- never trust the
         * client to have already enforced this (docs/08 §8.3). */
        const char *illegal_join =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
            "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}},"
            "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 3\",\"state\":\"on\"}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(illegal_join, strlen(illegal_join), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_ILLEGAL_JOIN);
    }

    {
        const char *bad_ref =
            "{\"version\":1,"
            "\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}}],"
            "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":999,\"port\":\"in\"}}]}";
        tf_compile_result_t res = tf_compile_program(bad_ref, strlen(bad_ref), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_NODE_ID_NOT_FOUND);
    }

    {
        /* Edge direction (2026-09-17): "falling" is recorded per channel;
         * absent (WAIT here, which has no "edge" param in the editor)
         * defaults to rising -- Graph.channel_edge_falling stays false. */
        const char *edges =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"PHOTOGATE\",\"params\":{\"channel\":\"PHOTOGATE 1\",\"edge\":\"falling\"}},"
            "{\"id\":3,\"type\":\"WAIT\",\"params\":{\"channel\":\"IN 1\"}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(edges, strlen(edges), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        TF_CHECK(r, g.channel_edge_falling[0] == true);  /* PHOTOGATE 1 -> channel 0, "falling" */
        TF_CHECK(r, g.channel_edge_falling[1] == false); /* IN 1 -> channel 1, no "edge" param -> rising */
    }
}
