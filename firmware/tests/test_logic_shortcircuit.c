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
     * VALVE right here, without waiting for the 5ms branch at all. The
     * long branch's still-parked context is now a cancelled sibling
     * (2026-09-22, scheduler_cancel_siblings_at() called from
     * exec_logic()) instead of left waiting for a tick that would just be
     * silently absorbed -- active_context_count is already 0 here. */
    mock_hal_advance_time(5);
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) == true); /* OUT 1 -> channel 0 */
    TF_CHECK(r, scheduler_active_context_count(&s) == 0); /* long branch cancelled, not just parked */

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

    /* Long branch (5ms, value=0) would have finally elapsed here, but its
     * context no longer exists (cancelled above) -- advancing time past
     * its would-be deadline must be a true no-op: no second VALVE write,
     * no second EXEC_BRANCH/END, no crash scanning for a gone context. */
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

/*
 * Sibling cancellation (2026-09-22): the exact real-world bug this fixes,
 * found live by the user on real hardware. A LOGIC "a+b+c" fed by a real
 * INPUT (port a, waiting on a GPIO event with NO timeout at all) and two
 * DELAYs (ports b/c) used to fire correctly via short-circuit but then
 * report RUNNING forever afterward, because the INPUT's context just sat
 * parked in CTX_WAITING_INPUT -- nothing ever cancels a wait that has
 * become moot. scheduler_cancel_siblings_at() (called from exec_logic())
 * fixes it: once the DELAY branch determines the result, the still-parked
 * INPUT sibling is freed immediately, without ever needing the input event
 * that -- on a bench test with nothing physically wired to that channel --
 * would otherwise never come.
 */
void test_logic_shortcircuit_cancels_unfired_input(TestResult *r) {
    printf("test_logic_shortcircuit_cancels_unfired_input\n");

    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"INPUT\",\"params\":{\"type\":\"contact\",\"channel\":\"Entree 1\"}},"
        "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"us\"}},"
        "{\"id\":4,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a+b\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":6,\"type\":\"END\",\"params\":{}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"a\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"b\"}},"
        "{\"from\":{\"node\":4,\"port\":\"true\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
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
    /* One branch parked in CTX_WAITING_INPUT (port a, nothing ever fires
     * it in this test -- exactly the unwired-sensor bench-test case), the
     * other in CTX_WAITING_TIMER (port b, 5us). */
    TF_CHECK(r, scheduler_active_context_count(&s) == 2);

    /* The DELAY branch elapses -- OR(UNKNOWN, TRUE) = TRUE, determined --
     * LOGIC fires the VALVE. Without sibling cancellation, the INPUT
     * branch would stay parked forever right here: nothing in this test
     * ever calls scheduler_on_input_event() for its channel, matching a
     * real bench session with no sensor physically wired up. */
    mock_hal_advance_time(5);
    scheduler_on_timer_tick(&s, hal_now_ticks());
    /* "Entree 1" (INPUT's channel) interns first -> channel 0; "OUT 1"
     * (VALVE's channel) interns second -> channel 1. */
    TF_CHECK(r, mock_hal_get_output(1) == true); /* OUT 1 -> channel 1 */
    TF_CHECK(r, scheduler_active_context_count(&s) == 0); /* INPUT sibling cancelled, not left waiting forever */
}
