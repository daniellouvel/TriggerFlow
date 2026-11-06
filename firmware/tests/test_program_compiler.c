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
        /* VARIABLE is a real block type since 2026-09-17 -- use a name
         * that will never be one instead. */
        const char *unknown_type =
            "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"BOGUS_BLOCK_TYPE\",\"params\":{}}],\"connections\":[]}";
        tf_compile_result_t res = tf_compile_program(unknown_type, strlen(unknown_type), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_UNKNOWN_BLOCK_TYPE);
        TF_CHECK(r, res.node_index == 0);
    }

    {
        /* PHOTOGATE was removed on 2026-11-06: INPUT (same executor, same
         * channel pool in the editor) replaces it. An old program still
         * naming it is rejected, like the other retired types. */
        const char *retired =
            "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"PHOTOGATE\",\"params\":{\"channel\":\"IN 1\"}}],\"connections\":[]}";
        tf_compile_result_t res = tf_compile_program(retired, strlen(retired), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_UNKNOWN_BLOCK_TYPE);
    }

    {
        const char *no_start =
            "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"END\",\"params\":{}}],\"connections\":[]}";
        tf_compile_result_t res = tf_compile_program(no_start, strlen(no_start), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_NO_START_NODE);
    }

    {
        /* Two connections into START (join_capable == false, ins == 0 --
         * the only block type left with no legitimate reason to have an
         * incoming edge at all, now that every ins==1 block is
         * join-capable, 2026-09-17) must still be rejected -- never trust
         * the client to have already enforced this (docs/08 §8.3). This
         * is the one remaining way to exercise TF_COMPILE_ILLEGAL_JOIN;
         * it used to be triggered via VALVE before VALVE (and everything
         * else) became join-capable. */
        const char *illegal_join =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
            "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":1,\"port\":\"in\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":1,\"port\":\"in\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(illegal_join, strlen(illegal_join), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_ILLEGAL_JOIN);
    }

    {
        /* END is join_capable (2026-09-17): two branches converging on one
         * END must compile and run to completion, unlike the VALVE case
         * above -- users were previously forced to add one END per branch
         * just to terminate a fan-out. */
        const char *legal_join_end =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
            "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}},"
            "{\"id\":4,\"type\":\"END\",\"params\":{}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(legal_join_end, strlen(legal_join_end), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);

        Scheduler s;
        scheduler_init(&s, &g);
        scheduler_start(&s, start);
        /* Both branches are single-node fan-outs (no delay), so both reach
         * the END join synchronously within scheduler_start() -- only the
         * second arrival actually runs exec_end() and frees the context;
         * the first is silently parked/consumed at the join, same as any
         * other join point. */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    {
        /* MERGE / "Convergence" (2026-09-18): join_race, not a barrier --
         * two branches converging on one MERGE must compile like any
         * other join_capable multi-input node (TF_COMPILE_ILLEGAL_JOIN
         * validation doesn't know or care about join_race, only
         * join_capable). Runtime race semantics (first arrival wins,
         * second absorbed, no double-free reaching END) are covered by
         * test_merge_join.c; this just confirms the compiler accepts it. */
        const char *legal_join_merge =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
            "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}},"
            "{\"id\":4,\"type\":\"MERGE\",\"params\":{}},"
            "{\"id\":5,\"type\":\"END\",\"params\":{}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
            "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(legal_join_merge, strlen(legal_join_merge), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);

        Scheduler s;
        scheduler_init(&s, &g);
        scheduler_start(&s, start);
        /* Both branches are single-node fan-outs (no delay), so both reach
         * MERGE synchronously within scheduler_start() -- the first to
         * arrive runs exec() and reaches END, the second is silently
         * absorbed at MERGE itself (never touches END a second time). */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
        TF_CHECK(r, mock_hal_get_output(0) == true);
        TF_CHECK(r, mock_hal_get_output(1) == true);
    }

    {
        /* Value wiring (2026-09-17, unified onto ordinary "in" wiring
         * 2026-09-18): LOGIC requires at least one wired operand -- (was
         * IF, requiring exactly one, until IF's removal 2026-09-21; same
         * TF_COMPILE_VALUE_INPUT_COUNT_MISMATCH either way) leaving every
         * named port unwired is a hard compile error, unlike an unwired
         * EXEC_BRANCH port (a legitimate dead end). No edge into LOGIC at
         * all (not even from START) is the only way left to get
         * value_source_count == 0 -- any wired source is now also
         * checked against produces_value, so a bad-but-present source
         * would hit TF_COMPILE_UNKNOWN_VALUE_SOURCE instead (covered by
         * bad_value_source below). */
        const char *unwired_value_input =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a\"}},"
            "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":2,\"port\":\"true\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(unwired_value_input, strlen(unwired_value_input), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_VALUE_INPUT_COUNT_MISMATCH);
        TF_CHECK(r, res.node_index == 1);
    }

    {
        /* LOGIC's value inputs are named ports (a/b/c/d, 2026-09-21), not
         * a growing positional list -- so "too many" now means wiring
         * the SAME named port twice (which one would it read?), not a
         * 5th append past TF_MAX_VALUE_INPUTS. Node 3 targets port "a"
         * a second time, after node 2 already claimed it. */
        const char *too_many_value_inputs =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
            "{\"id\":3,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
            "{\"id\":4,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a.b\"}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"a\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"a\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(too_many_value_inputs, strlen(too_many_value_inputs), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_TOO_MANY_VALUE_INPUTS);
    }

    {
        /* A value-consuming block (IF) wired from a block that doesn't
         * produce a value (MERGE -- DELAY stopped being an example of
         * this 2026-09-21, its own "elapsed" value is real now) must be
         * rejected, not misread as node index 0/garbage -- under the
         * unified wire model (2026-09-18) this is just an ordinary "in"
         * connection now, no separate value port needed to trigger it. */
        const char *bad_value_source =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"MERGE\",\"params\":{}},"
            "{\"id\":3,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a\"}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"a\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(bad_value_source, strlen(bad_value_source), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_UNKNOWN_VALUE_SOURCE);
        TF_CHECK(r, res.node_index == 1);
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
         * absent (DIGITAL_INPUT here, which has no "edge" param in the
         * editor) defaults to rising -- Graph.channel_edge_falling stays
         * false. */
        const char *edges =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"INPUT_EDGE\",\"params\":{\"channel\":\"PHOTOGATE 1\",\"edge\":\"falling\"}},"
            "{\"id\":3,\"type\":\"DIGITAL_INPUT\",\"params\":{\"channel\":\"IN 1\"}}"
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

    {
        /* INPUT (unified editor block, wired into the compiler 2026-09-21,
         * ins reverted 0->1 the same day -- see block_registry.c): an
         * ordinary step wired from START like its five siblings, not a
         * rootless node (a rootless one would compile fine here too --
         * the compiler never checks ins -- but would simply never
         * execute on real hardware, since scheduler_start() only ever
         * spawns a context at the single compiled START node). Its
         * "type" param (contact/photogate/trigger/piezo -- an editor-only
         * dropdown preset) is never read here, only "channel" and
         * "front". Also proves the "front"-vs-"edge" param name fix: the
         * editor exports "front", not the legacy "edge" that PHOTOGATE/
         * INPUT_EDGE still use -- this would have silently stayed on the
         * rising default before today's fix. */
        const char *input_block =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"INPUT\",\"params\":{\"type\":\"photogate\",\"channel\":\"Photogate 1\",\"front\":\"falling\"}},"
            "{\"id\":3,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a\"}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"a\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(input_block, strlen(input_block), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        TF_CHECK(r, g.channel_is_input[0] == true);
        TF_CHECK(r, g.channel_edge_falling[0] == true); /* "front":"falling" recorded, not left on the rising default */
        TF_CHECK(r, g.channel_input_manual[0] == false); /* no "tuning" param: automatic */
    }

    {
        /* Manual input settings (2026-11-01, V3 board): gain arrives as
         * the editor's select string, threshold as a number, and are
         * carried per channel; a second INPUT left on "auto" stays
         * automatic, and an out-of-range threshold is clamped. */
        const char *manual_input =
            "{\"version\":1,"
            "\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"INPUT\",\"params\":{\"type\":\"photogate\",\"channel\":\"Entrée 1\",\"front\":\"rising\","
            "\"tuning\":\"manual\",\"gain\":\"8\",\"threshold\":1200,\"pullup\":\"on\"}},"
            "{\"id\":3,\"type\":\"INPUT\",\"params\":{\"type\":\"piezo\",\"channel\":\"Entrée 2\",\"tuning\":\"auto\",\"gain\":\"32\"}},"
            "{\"id\":4,\"type\":\"INPUT\",\"params\":{\"type\":\"contact\",\"channel\":\"Entrée 3\",\"tuning\":\"manual\",\"threshold\":9000}}"
            "],"
            "\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
            "]}";
        tf_compile_result_t res = tf_compile_program(manual_input, strlen(manual_input), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        TF_CHECK(r, g.channel_input_manual[0] == true);
        TF_CHECK(r, g.channel_input_gain[0] == 8);
        TF_CHECK(r, g.channel_input_threshold_mv[0] == 1200);
        TF_CHECK(r, g.channel_input_pullup[0] == true);
        TF_CHECK(r, g.channel_input_manual[1] == false);
        TF_CHECK(r, g.channel_input_manual[2] == true);
        TF_CHECK(r, g.channel_input_gain[2] == 1);              /* absent: x1 */
        TF_CHECK(r, g.channel_input_threshold_mv[2] == 3300);   /* 9000 clamped to the DAC range */
        TF_CHECK(r, g.channel_input_pullup[2] == false);
    }

    {
        /* 33 blocks (2026-11-01): refused at compile time. The compiler
         * used to accept up to 64 while the scheduler's per-node tables
         * hold TF_MAX_NODES (32), so block 33+ wrote past them at run
         * time. The caller's own node buffer is made large on purpose:
         * the limit must come from the engine, not from it. */
        static char big[4096];
        static NodeIR big_nodes[64];
        size_t len = (size_t)snprintf(big, sizeof(big), "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}}");
        for (int id = 2; id <= TF_MAX_NODES + 1; id++) {
            len += (size_t)snprintf(big + len, sizeof(big) - len,
                                    ",{\"id\":%d,\"type\":\"DELAY\",\"params\":{\"duration\":1,\"unit\":\"ms\"}}", id);
        }
        len += (size_t)snprintf(big + len, sizeof(big) - len, "],\"connections\":[");
        for (int id = 1; id <= TF_MAX_NODES; id++) {
            len += (size_t)snprintf(big + len, sizeof(big) - len,
                                    "%s{\"from\":{\"node\":%d,\"port\":\"out\"},\"to\":{\"node\":%d,\"port\":\"in\"}}",
                                    id > 1 ? "," : "", id, id + 1);
        }
        len += (size_t)snprintf(big + len, sizeof(big) - len, "]}");
        tf_compile_result_t res = tf_compile_program(big, len, big_nodes, 64, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_TOO_MANY_NODES);
    }
}
