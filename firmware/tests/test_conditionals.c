#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * IF/COMPARE/LOGIC/NOT (real value operands, decided 2026-09-17, unified
 * onto ordinary control-flow wiring 2026-09-18 -- see
 * tf_program_compiler.c's top comment) and LOOP (counting gate +
 * back-edge, decided 2026-09-16; its COUNTER alias was removed
 * 2026-09-18). A VARIABLE node captures the real
 * channel and feeds the condition simply by being wired into its "in" --
 * no separate value port exists anymore, the same wire is both the
 * sequence edge and the operand. LOGIC additionally needs its VARIABLE
 * sources to converge through a control-flow join first (in_edge_count >
 * 1, barrier), which is what guarantees both have already run -- and so
 * already called scheduler_set_node_value() -- before LOGIC itself
 * executes. Channels intern in first-seen order during compilation (node
 * param order, not connection order); each block below documents its own.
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

    /* IF removed 2026-09-21 -- pure duplicate of LOGIC with a
     * single-variable formula "a" (see exec_if vs exec_logic,
     * block_registry.c, byte-for-byte identical outcome). Kept as a
     * LOGIC-formula test rather than dropped, since branching on exactly
     * one wired value is still a real, common case -- just no longer a
     * separate block type. */
    static const char *IF_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_digital\",\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"a\"}},"
        "{\"from\":{\"node\":3,\"port\":\"true\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"false\"},\"to\":{\"node\":5,\"port\":\"in\"}}"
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
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_analog\",\"channel\":\"AIN 1\"}},"
        "{\"id\":3,\"type\":\"COMPARE\",\"params\":{\"operator\":\"gt\",\"threshold\":500}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"true\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"false\"},\"to\":{\"node\":5,\"port\":\"in\"}}"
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

    /* LOGIC (2026-09-18, merged from the formerly-separate AND/OR block
     * types): two VARIABLE nodes fan out from START in parallel, each
     * captures its own channel, and both converge on LOGIC's single
     * control-flow "in" -- a barrier join (in_edge_count == 2) that only
     * lets the *second* arrival actually run LOGIC's exec(), guaranteeing
     * both VARIABLEs already called scheduler_set_node_value() by then. */
    static const char *AND_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_digital\",\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_digital\",\"channel\":\"IN 2\"}},"
        "{\"id\":4,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a.b\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":6,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"a\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"b\"}},"
        "{\"from\":{\"node\":4,\"port\":\"true\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
        "{\"from\":{\"node\":4,\"port\":\"false\"},\"to\":{\"node\":6,\"port\":\"in\"}}"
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
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_digital\",\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_digital\",\"channel\":\"IN 2\"}},"
        "{\"id\":4,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a+b\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":6,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"a\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"b\"}},"
        "{\"from\":{\"node\":4,\"port\":\"true\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
        "{\"from\":{\"node\":4,\"port\":\"false\"},\"to\":{\"node\":6,\"port\":\"in\"}}"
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

    /* Output blocks as value sources (2026-09-18): "Vanne 1 OU Vanne 2 ->
     * déclenche Vanne 3" -- VALVE also sets produces_value now, so a gate
     * can read what a *specific* VALVE node just commanded, not only a
     * VARIABLE's capture. Same barrier-join-before-consuming pattern as
     * the OR test above, but the two value sources are VALVE nodes
     * instead of VARIABLE. */
    static const char *OR_OF_VALVES_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"on\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 2\",\"state\":\"off\"}},"
        "{\"id\":4,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a+b\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 3\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"a\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"b\"}},"
        "{\"from\":{\"node\":4,\"port\":\"true\"},\"to\":{\"node\":5,\"port\":\"in\"}}"
        "]}";
    /* Channels: Vanne 1 -> 0, Vanne 2 -> 1, Vanne 3 -> 2. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        run(OR_OF_VALVES_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(0) == true);  /* Vanne 1 ON, commanded */
        TF_CHECK(r, mock_hal_get_output(1) == false); /* Vanne 2 OFF, commanded */
        TF_CHECK(r, mock_hal_get_output(2) == true);  /* Vanne 1(1) OU Vanne 2(0) -> true -> Vanne 3 ON */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* 3- and 4-input AND: proves value_sources[] really is N-ary at the
     * engine level, not just a cosmetic growing port in the editor. */
    static const char *AND4_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
        "{\"id\":3,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
        "{\"id\":4,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
        "{\"id\":5,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":0}},"
        "{\"id\":6,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a.b.c.d\"}},"
        "{\"id\":7,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":8,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"a\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"b\"}},"
        "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"c\"}},"
        "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"d\"}},"
        "{\"from\":{\"node\":6,\"port\":\"true\"},\"to\":{\"node\":7,\"port\":\"in\"}},"
        "{\"from\":{\"node\":6,\"port\":\"false\"},\"to\":{\"node\":8,\"port\":\"in\"}}"
        "]}";
    {
        /* 1 AND 1 AND 1 AND 0 -> false branch, even with 4 real wired inputs. */
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        run(AND4_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(1) == true);  /* OUT 2 (channel 1), false branch */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* Mixed formula, precedence (2026-09-21): "a+b+c.d" -- AND must bind
     * tighter than OR (a+b+(c.d)), not evaluate left-to-right as if every
     * operator were equal precedence ((a+b+c).d). a=0,b=1,c=1,d=0
     * discriminates the two: correct is 0 OR 1 OR (1 AND 0) = true;
     * naive left-to-right would be (0 OR 1 OR 1) AND 0 = false. */
    static const char *MIXED_FORMULA_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":0}},"
        "{\"id\":3,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
        "{\"id\":4,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
        "{\"id\":5,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":0}},"
        "{\"id\":6,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a+b+c.d\"}},"
        "{\"id\":7,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":8,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"a\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"b\"}},"
        "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"c\"}},"
        "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"d\"}},"
        "{\"from\":{\"node\":6,\"port\":\"true\"},\"to\":{\"node\":7,\"port\":\"in\"}},"
        "{\"from\":{\"node\":6,\"port\":\"false\"},\"to\":{\"node\":8,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        run(MIXED_FORMULA_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(0) == true);  /* OUT 1 (channel 0): a+b+c.d true -> true branch */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }
    {
        /* Unwired port defaults to 0 (documented convention, same as any
         * unexecuted node): only wiring a and b for "a+b+c.d" still
         * compiles and evaluates c/d as false. */
        static const char *PARTIAL_JSON =
            "{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":0}},"
            "{\"id\":3,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":0}},"
            "{\"id\":4,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a+b+c.d\"}},"
            "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
            "{\"id\":6,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
            "],\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"a\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"b\"}},"
            "{\"from\":{\"node\":4,\"port\":\"true\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
            "{\"from\":{\"node\":4,\"port\":\"false\"},\"to\":{\"node\":6,\"port\":\"in\"}}"
            "]}";
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        run(PARTIAL_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(1) == true); /* OUT 2 (channel 1): a=b=0, c/d default 0 -> false branch */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* DELAY's own "elapsed" value (2026-09-21): wiring DELAY's "out"
     * straight into LOGIC's port "a" is both the control-flow
     * continuation and the value read, same unified-wire pattern as
     * OR_OF_VALVES_JSON above -- by the time LOGIC's exec() runs, the
     * timer has necessarily already fired (that's how it got there),
     * proving scheduler_on_timer_tick() really does set the value before
     * resuming, not exec_delay() itself (which only ever runs before the
     * wait starts). */
    static const char *DELAY_VALUE_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":20,\"unit\":\"ms\"}},"
        "{\"id\":3,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"a\"}},"
        "{\"from\":{\"node\":3,\"port\":\"true\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"false\"},\"to\":{\"node\":5,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        run(DELAY_VALUE_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* parked on the 20ms DELAY, LOGIC hasn't run yet */
        mock_hal_advance_time(20000);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_get_output(0) == true);  /* OUT 1: DELAY elapsed -> LOGIC read 1 -> true branch */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* Same proof as DELAY_VALUE_JSON above, for the WAIT_INPUT family's
     * "event happened" value -- scheduler_on_input_event() is the one
     * that must set it, not exec_wait_input() (which only ever runs
     * before the wait starts). Channels intern in node-param order:
     * PHOTOGATE 1 -> 0 (node 2, declared first), OUT 1 -> 1, OUT 2 -> 2. */
    static const char *PHOTOGATE_VALUE_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"PHOTOGATE\",\"params\":{\"channel\":\"PHOTOGATE 1\"}},"
        "{\"id\":3,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"a\"}},"
        "{\"from\":{\"node\":3,\"port\":\"true\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"false\"},\"to\":{\"node\":5,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        run(PHOTOGATE_VALUE_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* parked waiting for PHOTOGATE 1, LOGIC hasn't run yet */
        scheduler_on_input_event(&s, 0);
        TF_CHECK(r, mock_hal_get_output(1) == true);  /* OUT 1 (channel 1): event happened -> LOGIC read 1 -> true branch */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    static const char *NOT_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_digital\",\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"NOT\",\"params\":{}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"true\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        hal_digital_write(0, false); /* NOT false -> true */
        run(NOT_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(1) == true);
    }

    /* Cascading gates (2026-09-17): VARIABLE(constant=1) -> NOT -> LOGIC,
     * proving produces_value chains end-to-end -- NOT reads a VARIABLE's
     * value and LOGIC reads NOT's own result, not a channel. (Was ->IF
     * until IF's removal 2026-09-21 -- LOGIC(formula:"a") is the exact
     * same check, just via a named port instead of the old anonymous
     * "in".) */
    static const char *CASCADE_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
        "{\"id\":3,\"type\":\"NOT\",\"params\":{}},"
        "{\"id\":4,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":6,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"false\"},\"to\":{\"node\":4,\"port\":\"a\"}},"
        "{\"from\":{\"node\":4,\"port\":\"true\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
        "{\"from\":{\"node\":4,\"port\":\"false\"},\"to\":{\"node\":6,\"port\":\"in\"}}"
        "]}";
    {
        /* VARIABLE=1 -> NOT(1)=false (chosen_port 1, "false") -> LOGIC
         * reads NOT's *value* (0), not a fresh read of the channel -- the
         * single "false" wire into LOGIC's port "a" is both the
         * control-flow path taken AND the source of its operand (unified
         * wire model, 2026-09-18). LOGIC then takes its own false branch
         * (OUT 2). NOT's unused "true" port stays unwired -- a legitimate
         * dead end, same as any other EXEC_BRANCH port nothing connects
         * to. */
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        run(CASCADE_JSON, nodes, &g, &s, &start);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_get_output(0) == false); /* OUT 1 (channel 0) untouched */
        TF_CHECK(r, mock_hal_get_output(1) == true);  /* OUT 2 (channel 1): false branch */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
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

    /* COUNTER used to be tested here as an alias of LOOP (same
     * exec_loop, same descriptor field for field). It was removed from
     * the catalog on 2026-09-18 as a pure duplicate, so what's worth
     * asserting now is that it really is gone -- a program still naming
     * it must be rejected outright rather than silently compiling into
     * something else. Same treatment as TIMER/WAIT/AND/OR before it. */
    {
        static const char *COUNTER_JSON =
            "{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"COUNTER\",\"params\":{\"count\":2}}"
            "],\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}"
            "]}";
        NodeIR nodes[16]; Graph g; uint16_t start;
        tf_compile_result_t res = tf_compile_program(COUNTER_JSON, strlen(COUNTER_JSON), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_UNKNOWN_BLOCK_TYPE);
    }

    /* IF removed 2026-09-21: pure duplicate of LOGIC with a
     * single-variable formula "a" (see block_registry.c). Same treatment
     * as COUNTER above -- a program still naming it must be rejected. */
    {
        static const char *IF_REJECTED_JSON =
            "{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"IF\",\"params\":{}}"
            "],\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}"
            "]}";
        NodeIR nodes[16]; Graph g; uint16_t start;
        tf_compile_result_t res = tf_compile_program(IF_REJECTED_JSON, strlen(IF_REJECTED_JSON), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_UNKNOWN_BLOCK_TYPE);
    }
}
