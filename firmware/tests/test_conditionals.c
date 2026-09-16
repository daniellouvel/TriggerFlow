#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * IF/COMPARE/AND/OR/NOT (direct hardware read) and LOOP/COUNTER
 * (counting gate + back-edge) -- the three decisions from 2026-09-16.
 * Channels intern in first-seen order during compilation (node param
 * order, not connection order); each block below documents its own.
 */

static void run(const char *json, NodeIR *nodes, Graph *g, Scheduler *s, uint16_t *start) {
    tf_compile_result_t res = tf_compile_program(json, strlen(json), nodes, 16, g, start);
    if (res.status != TF_COMPILE_OK) {
        printf("  (compile failed: status=%d node=%d msg=%s)\n", res.status, res.node_index, res.message);
    }
    scheduler_init(s, g);
}

void test_conditionals(TestResult *r) {
    printf("test_conditionals\n");

    static const char *IF_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"IF\",\"params\":{\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"true\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"false\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    /* Channels: IN 1 -> 0, OUT 1 -> 1, OUT 2 -> 2. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        hal_digital_write(0, true); /* simulate IN 1 already HIGH */
        run(IF_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(1) == true);  /* true branch: OUT 1 */
        TF_CHECK(r, mock_hal_get_output(2) == false);
    }
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        hal_digital_write(0, false); /* IN 1 LOW */
        run(IF_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(1) == false);
        TF_CHECK(r, mock_hal_get_output(2) == true); /* false branch: OUT 2 */
    }

    static const char *COMPARE_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"COMPARE\",\"params\":{\"channel\":\"AIN 1\",\"operator\":\"gt\",\"threshold\":500}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"true\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"false\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    /* Channels: AIN 1 -> 0, OUT 1 -> 1, OUT 2 -> 2. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        mock_hal_set_analog(0, 600); /* 600 > 500 */
        run(COMPARE_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(1) == true);
        TF_CHECK(r, mock_hal_get_output(2) == false);
    }
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        mock_hal_set_analog(0, 400); /* 400 <= 500 */
        run(COMPARE_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(1) == false);
        TF_CHECK(r, mock_hal_get_output(2) == true);
    }

    static const char *AND_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"AND\",\"params\":{\"channel\":\"IN 1\",\"channelB\":\"IN 2\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"true\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"false\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    /* Channels: IN 1 -> 0, IN 2 -> 1, OUT 1 -> 2, OUT 2 -> 3. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        hal_digital_write(0, true);
        hal_digital_write(1, true);
        run(AND_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(2) == true); /* both true -> true branch */
    }
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        hal_digital_write(0, true);
        hal_digital_write(1, false);
        run(AND_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(3) == true); /* one false -> false branch */
    }

    static const char *OR_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"OR\",\"params\":{\"channel\":\"IN 1\",\"channelB\":\"IN 2\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"true\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"false\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        hal_digital_write(0, false);
        hal_digital_write(1, true);
        run(OR_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(2) == true); /* one true -> true branch */
    }
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        hal_digital_write(0, false);
        hal_digital_write(1, false);
        run(OR_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(3) == true); /* both false -> false branch */
    }

    static const char *NOT_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"NOT\",\"params\":{\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"true\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"false\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        hal_digital_write(0, false); /* NOT false -> true */
        run(NOT_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(1) == true);
    }

    /* LOOP: repeats its body 3 times (a real back-edge in the compiled
     * graph) then falls through to "done". Body fires a FLASH pulse each
     * time -- 3 pulses expected, then the done-branch VALVE. */
    static const char *LOOP_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"LOOP\",\"params\":{\"count\":3}},"
        "{\"id\":3,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"OUT 5\",\"duration\":10,\"unit\":\"us\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"continue\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"done\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        run(LOOP_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_pulse_count() == 3);
        TF_CHECK(r, mock_hal_get_output(1) == true); /* OUT 1, the done branch */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* COUNTER is the exact same mechanism (aliased to exec_loop) -- one
     * pass proves the alias, not a full re-test of the behavior above. */
    {
        static const char *COUNTER_JSON =
            "{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"COUNTER\",\"params\":{\"count\":2}},"
            "{\"id\":3,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"OUT 5\",\"duration\":10,\"unit\":\"us\"}},"
            "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}}"
            "],\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"continue\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"done\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
            "]}";
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        run(COUNTER_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_pulse_count() == 2);
        TF_CHECK(r, mock_hal_get_output(1) == true);
    }
}
