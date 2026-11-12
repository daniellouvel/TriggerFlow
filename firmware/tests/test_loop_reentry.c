#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "tf_event_log.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * Blocks that keep per-node state must work again on the next pass of a
 * LOOP, and a wait block with nothing wired after it must end cleanly
 * (2026-11-12). Each case below failed before the fix:
 *  - a DELAY with no successor crashed (nodes[TF_NO_EDGE] was read);
 *  - a LOOP nested in another ran its body on the outer loop's first pass
 *    only (its counter was never reset);
 *  - a MERGE in a LOOP let the SLOW branch through from the second pass on
 *    (a cancelled sibling was never counted as an arrival);
 *  - a LOGIC in a LOOP fired on the first pass and silently ended the
 *    sequence on the second (its "fired" latch was only cleared at START),
 *    and read its operands as ready from the previous pass.
 */

#define C(from, port, to, toport) \
    "{\"from\":{\"node\":" #from ",\"port\":\"" port "\"},\"to\":{\"node\":" #to ",\"port\":\"" toport "\"}}"

static NodeIR g_nodes[TF_MAX_NODES];
static Graph g_graph;
static Scheduler g_sched;

/* Compiles and runs `json` to the end, the way the GPTimer alarm drives the
 * real board: jump to each next deadline, tick. Returns false if it did
 * not compile. */
static bool run_program(const char *json) {
    uint16_t start = 0;
    mock_hal_reset();
    tf_log_reset();
    tf_compile_result_t res = tf_compile_program(json, strlen(json), g_nodes, TF_MAX_NODES, &g_graph, &start);
    if (res.status != TF_COMPILE_OK) return false;
    scheduler_init(&g_sched, &g_graph);
    scheduler_start(&g_sched, start);
    uint32_t wake = 0;
    for (int steps = 0; steps < 1000 && scheduler_next_wakeup(&g_sched, &wake); steps++) {
        uint32_t now = hal_now_ticks();
        if (wake > now) mock_hal_advance_time(wake - now);
        scheduler_on_timer_tick(&g_sched, hal_now_ticks());
    }
    return true;
}

void test_loop_reentry(TestResult *r) {
    printf("test_loop_reentry\n");

    /* A DELAY nobody follows: the wait ends, the branch ends, no crash. */
    static const char *DANGLING =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"ms\"}}"
        "],\"connections\":[" C(1, "out", 2, "in") "]}";
    TF_CHECK(r, run_program(DANGLING));
    TF_CHECK(r, scheduler_active_context_count(&g_sched) == 0);
    TF_CHECK(r, hal_now_ticks() == 5000);

    /* Outer LOOP x2 around an inner LOOP x3 around a pulse: 6 pulses. */
    static const char *NESTED =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"LOOP\",\"params\":{\"count\":2}},"
        "{\"id\":3,\"type\":\"LOOP\",\"params\":{\"count\":3}},"
        "{\"id\":4,\"type\":\"PULSE_OUTPUT\",\"params\":{\"channel\":\"F1\",\"duration\":1,\"unit\":\"ms\"}},"
        "{\"id\":5,\"type\":\"DELAY\",\"params\":{\"duration\":10,\"unit\":\"ms\"}},"
        "{\"id\":6,\"type\":\"END\",\"params\":{}}"
        "],\"connections\":["
        C(1, "out", 2, "in") "," C(2, "continue", 3, "in") "," C(3, "continue", 4, "in") ","
        C(4, "out", 5, "in") "," C(5, "out", 3, "in") "," C(3, "done", 2, "in") "," C(2, "done", 6, "in")
        "]}";
    TF_CHECK(r, run_program(NESTED));
    TF_CHECK(r, mock_hal_pulse_count() == 6);
    TF_CHECK(r, scheduler_active_context_count(&g_sched) == 0);

    /* LOOP x3: DELAY 100 ms, then a 10 ms branch and a 50 ms branch race
     * into a MERGE, then a pulse. The fast branch wins every pass. */
    static const char *MERGE_LOOP =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"LOOP\",\"params\":{\"count\":3}},"
        "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":100,\"unit\":\"ms\"}},"
        "{\"id\":4,\"type\":\"DELAY\",\"params\":{\"duration\":10,\"unit\":\"ms\"}},"
        "{\"id\":5,\"type\":\"DELAY\",\"params\":{\"duration\":50,\"unit\":\"ms\"}},"
        "{\"id\":6,\"type\":\"MERGE\",\"params\":{}},"
        "{\"id\":7,\"type\":\"PULSE_OUTPUT\",\"params\":{\"channel\":\"F1\",\"duration\":1,\"unit\":\"ms\"}},"
        "{\"id\":8,\"type\":\"END\",\"params\":{}}"
        "],\"connections\":["
        C(1, "out", 2, "in") "," C(2, "continue", 3, "in") "," C(3, "out", 4, "in") "," C(3, "out", 5, "in") ","
        C(4, "out", 6, "in") "," C(5, "out", 6, "in") "," C(6, "out", 7, "in") "," C(7, "out", 2, "in") ","
        C(2, "done", 8, "in")
        "]}";
    TF_CHECK(r, run_program(MERGE_LOOP));
    TF_CHECK(r, mock_hal_pulse_count() == 3);
    if (mock_hal_pulse_count() == 3) {
        TF_CHECK(r, mock_hal_pulse(0)->issued_at_tick == 110000);
        TF_CHECK(r, mock_hal_pulse(1)->issued_at_tick == 220000);
        TF_CHECK(r, mock_hal_pulse(2)->issued_at_tick == 330000);
    }
    TF_CHECK(r, scheduler_active_context_count(&g_sched) == 0);

    /* LOOP x3 around a single-operand LOGIC: fires on every pass. */
    static const char *LOGIC_LOOP =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"LOOP\",\"params\":{\"count\":3}},"
        "{\"id\":3,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
        "{\"id\":4,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a\"}},"
        "{\"id\":5,\"type\":\"PULSE_OUTPUT\",\"params\":{\"channel\":\"F1\",\"duration\":1,\"unit\":\"ms\"}},"
        "{\"id\":6,\"type\":\"DELAY\",\"params\":{\"duration\":10,\"unit\":\"ms\"}},"
        "{\"id\":7,\"type\":\"END\",\"params\":{}}"
        "],\"connections\":["
        C(1, "out", 2, "in") "," C(2, "continue", 3, "in") "," C(3, "out", 4, "a") "," C(4, "true", 5, "in") ","
        C(5, "out", 6, "in") "," C(6, "out", 2, "in") "," C(2, "done", 7, "in")
        "]}";
    TF_CHECK(r, run_program(LOGIC_LOOP));
    TF_CHECK(r, mock_hal_pulse_count() == 3);
    TF_CHECK(r, scheduler_active_context_count(&g_sched) == 0);

    /* LOOP x2 around "a.b": a arrives at once, b 10 ms later (a DELAY's
     * "elapsed"). On the second pass b must be unknown again until its own
     * DELAY ends -- not still "ready" from the first pass, which would
     * fire the AND 10 ms early. */
    static const char *AND_LOOP =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"LOOP\",\"params\":{\"count\":2}},"
        "{\"id\":3,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
        "{\"id\":4,\"type\":\"DELAY\",\"params\":{\"duration\":10,\"unit\":\"ms\"}},"
        "{\"id\":5,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a.b\"}},"
        "{\"id\":6,\"type\":\"PULSE_OUTPUT\",\"params\":{\"channel\":\"F1\",\"duration\":1,\"unit\":\"ms\"}},"
        "{\"id\":7,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"ms\"}},"
        "{\"id\":8,\"type\":\"END\",\"params\":{}}"
        "],\"connections\":["
        C(1, "out", 2, "in") "," C(2, "continue", 3, "in") "," C(3, "out", 5, "a") "," C(3, "out", 4, "in") ","
        C(4, "out", 5, "b") "," C(5, "true", 6, "in") "," C(6, "out", 7, "in") "," C(7, "out", 2, "in") ","
        C(2, "done", 8, "in")
        "]}";
    TF_CHECK(r, run_program(AND_LOOP));
    TF_CHECK(r, mock_hal_pulse_count() == 2);
    if (mock_hal_pulse_count() == 2) {
        TF_CHECK(r, mock_hal_pulse(0)->issued_at_tick == 10000);
        TF_CHECK(r, mock_hal_pulse(1)->issued_at_tick == 25000);
    }
    TF_CHECK(r, scheduler_active_context_count(&g_sched) == 0);
}
