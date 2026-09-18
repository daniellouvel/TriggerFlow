#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "tf_event_log.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * MERGE / "Convergence" (decided 2026-09-18): a join_race node runs exec()
 * on the FIRST arriving branch and silently absorbs every later arrival of
 * that same pass, instead of waiting for all of them like every other join
 * (docs/08-synchronisation.md §8.3, block.h's join_race). This is the
 * opposite of a barrier -- "continue as soon as any one branch finishes."
 *
 * Two parallel DELAY branches of different durations converge on a MERGE,
 * then a VALVE, then END. The short branch must drive the VALVE and reach
 * END well before the long branch ever arrives; the long branch's later
 * arrival at MERGE must be a no-op (not a second VALVE write, not a second
 * TF_LOG_NODE_EXEC for MERGE, and critically not a double-free on the
 * already-halted context reaching END a second time).
 */
void test_merge_join(TestResult *r) {
    printf("test_merge_join\n");

    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"us\"}},"
        "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":20,\"unit\":\"us\"}},"
        "{\"id\":4,\"type\":\"MERGE\",\"params\":{}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":6,\"type\":\"END\",\"params\":{}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
        "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"in\"}}"
        "]}";

    NodeIR nodes[16];
    Graph g;
    Scheduler s;
    uint16_t start;
    mock_hal_reset();
    tf_log_reset();

    tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 16, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);

    scheduler_init(&s, &g);
    scheduler_start(&s, start);
    TF_CHECK(r, scheduler_active_context_count(&s) == 2); /* both DELAY branches parked */

    /* Short branch (5us) elapses first -- MERGE must fire immediately,
     * driving the VALVE and reaching END, all within this one tick. */
    mock_hal_advance_time(5);
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) == true); /* OUT 1 -> channel 0 */
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* only the long branch remains */

    {
        tf_log_event_t events[TF_LOG_CAPACITY];
        size_t n = tf_log_drain(events, TF_LOG_CAPACITY);
        int merge_exec_count = 0;
        for (size_t i = 0; i < n; i++) {
            if (events[i].kind == TF_LOG_NODE_EXEC && events[i].channel == 3 /* MERGE's node index */) {
                merge_exec_count++;
            }
        }
        TF_CHECK(r, merge_exec_count == 1);
    }

    /* Long branch (20us) arrives at MERGE 15 ticks later -- must be
     * silently absorbed: no second VALVE write, no second node_exec for
     * MERGE, no crash from a second EXEC_HALT on the already-freed
     * context, and the scheduler must end this run with zero active
     * contexts. */
    mock_hal_advance_time(15); /* now at tick 20 */
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) == true); /* unchanged, not re-toggled */
    TF_CHECK(r, scheduler_active_context_count(&s) == 0); /* everything halted cleanly */

    {
        tf_log_event_t events[TF_LOG_CAPACITY];
        size_t n = tf_log_drain(events, TF_LOG_CAPACITY);
        int merge_exec_count = 0;
        for (size_t i = 0; i < n; i++) {
            if (events[i].kind == TF_LOG_NODE_EXEC && events[i].channel == 3) {
                merge_exec_count++;
            }
        }
        TF_CHECK(r, merge_exec_count == 0); /* the loser's arrival never reached exec() */
    }
}
