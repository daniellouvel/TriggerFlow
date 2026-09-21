#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "tf_event_log.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * LOGIC short-circuit evaluation (2026-09-21, second pass -- see
 * block_registry.c's exec_logic doc comment). Before this, LOGIC was an
 * ordinary barrier join: even an OR always waited for every wired operand
 * to arrive before evaluating anything, so a fast branch that alone already
 * determined the result still sat blocked behind a slower one -- "on n'a
 * pas un vrai OU", found by direct testing on real hardware. This test
 * proves the fix: two parallel DELAY branches of very different durations
 * feed LOGIC's "a"/"b" ports with an OR formula. The short branch alone
 * (true) must fire LOGIC and drive the VALVE well before the long branch's
 * DELAY ever elapses, and the long branch's later arrival must be silently
 * absorbed -- not a second VALVE write, not a second branch taken.
 */
void test_logic_shortcircuit(TestResult *r) {
    printf("test_logic_shortcircuit\n");

    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
        "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"us\"}},"
        "{\"id\":4,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":0}},"
        "{\"id\":5,\"type\":\"DELAY\",\"params\":{\"duration\":5000,\"unit\":\"us\"}},"
        "{\"id\":6,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a+b\"}},"
        "{\"id\":7,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":8,\"type\":\"END\",\"params\":{}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"a\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
        "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"b\"}},"
        "{\"from\":{\"node\":6,\"port\":\"true\"},\"to\":{\"node\":7,\"port\":\"in\"}},"
        "{\"from\":{\"node\":7,\"port\":\"out\"},\"to\":{\"node\":8,\"port\":\"in\"}}"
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
    /* Both VARIABLE nodes ran immediately (EXEC_CONTINUE, no wait); each
     * branch is now parked on its own DELAY. */
    TF_CHECK(r, scheduler_active_context_count(&s) == 2);

    /* Short branch (5us, value=1) elapses first -- LOGIC's "a" becomes
     * TRUE while "b" is still UNKNOWN (the long DELAY hasn't fired). Kleene
     * OR(TRUE, UNKNOWN) = TRUE, already determined -- LOGIC must fire the
     * VALVE right here, without waiting for the 5ms branch at all. */
    mock_hal_advance_time(5);
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) == true); /* OUT 1 -> channel 0 */
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* only the long branch remains parked */

    {
        tf_log_event_t events[TF_LOG_CAPACITY];
        size_t n = tf_log_drain(events, TF_LOG_CAPACITY);
        int end_count = 0;
        for (size_t i = 0; i < n; i++) {
            if (events[i].kind == TF_LOG_NODE_EXEC && events[i].channel == 7 /* END's node index */) {
                end_count++;
            }
        }
        TF_CHECK(r, end_count == 1); /* exactly one branch reached END so far */
    }

    /* Long branch (5ms, value=0) finally elapses -- LOGIC re-evaluates with
     * both operands now known (OR(TRUE, FALSE) = TRUE, same answer) but
     * must NOT fire a second time: no second VALVE write, no second EXEC_
     * BRANCH/END, no double-free. */
    mock_hal_advance_time(4995); /* now at tick 5000 */
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) == true); /* unchanged, not re-toggled */
    TF_CHECK(r, scheduler_active_context_count(&s) == 0); /* everything halted cleanly */

    {
        tf_log_event_t events[TF_LOG_CAPACITY];
        size_t n = tf_log_drain(events, TF_LOG_CAPACITY);
        int end_count = 0;
        for (size_t i = 0; i < n; i++) {
            if (events[i].kind == TF_LOG_NODE_EXEC && events[i].channel == 7) {
                end_count++;
            }
        }
        TF_CHECK(r, end_count == 0); /* the second (redundant) arrival never reached END */
    }
}
