#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * PAUSE/RESUME (decided 2026-09-16: "suspendre et reprendre pile où ça
 * s'était arrêté"). A context waiting on a 1000-tick DELAY, paused after
 * 400 ticks, must fire exactly 1000 ticks of *wait* after resuming --
 * not 1000 ticks of wall-clock time from the original start, and not
 * immediately just because wall-clock time already passed the original
 * deadline while paused.
 */
void test_pause_resume(TestResult *r) {
    printf("test_pause_resume\n");

    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":1000,\"unit\":\"us\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
        "]}";

    NodeIR nodes[16];
    Graph g;
    Scheduler s;
    uint16_t start;
    mock_hal_reset();

    tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 16, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    scheduler_init(&s, &g);
    scheduler_start(&s, start);
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* parked on the 1000-tick DELAY at tick 0 */

    {
        uint32_t wakeup = 0;
        TF_CHECK(r, scheduler_next_wakeup(&s, &wakeup) == true);
        TF_CHECK(r, wakeup == 1000); /* start at tick 0 + 1000us DELAY */
    }

    /* Pause at tick 400 -- 600 ticks of the delay remain. */
    mock_hal_advance_time(400);
    scheduler_pause(&s, hal_now_ticks());

    /* Wall-clock time passes the ORIGINAL deadline (tick 1000) while
     * paused -- must NOT fire, since scheduler_on_timer_tick() is a
     * no-op while paused. */
    mock_hal_advance_time(600); /* now at tick 1000 */
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) == false);
    TF_CHECK(r, scheduler_active_context_count(&s) == 1);

    /* More time passes while still paused. */
    mock_hal_advance_time(500); /* now at tick 1500 */
    scheduler_resume(&s, hal_now_ticks());

    {
        /* scheduler_next_wakeup() reflects the shifted deadline too --
         * a real HAL re-arming its one-shot alarm after resume must see
         * the corrected tick, not the stale pre-pause one. */
        uint32_t wakeup = 0;
        TF_CHECK(r, scheduler_next_wakeup(&s, &wakeup) == true);
        TF_CHECK(r, wakeup == 2100);
    }

    /* Resuming alone must not fire it -- the 600 remaining ticks (from
     * pause time) haven't elapsed yet post-resume. */
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) == false);

    /* Advance exactly the remaining 600 ticks from the resume point
     * (tick 1500 + 600 = 2100) -- now it must fire. */
    mock_hal_advance_time(600); /* now at tick 2100 */
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) == true);
    TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    {
        uint32_t wakeup = 0;
        TF_CHECK(r, scheduler_next_wakeup(&s, &wakeup) == false); /* nothing left waiting */
    }

    /* A little short of that (2099) must not have fired -- pins down
     * that the remaining time is exactly preserved, not rounded/padded. */
    {
        NodeIR nodes2[16]; Graph g2; Scheduler s2; uint16_t start2;
        mock_hal_reset();
        tf_compile_program(JSON, strlen(JSON), nodes2, 16, &g2, &start2);
        scheduler_init(&s2, &g2);
        scheduler_start(&s2, start2);
        mock_hal_advance_time(400);
        scheduler_pause(&s2, hal_now_ticks());
        mock_hal_advance_time(1100); /* tick 1500, still paused */
        scheduler_resume(&s2, hal_now_ticks());
        mock_hal_advance_time(599); /* tick 2099 -- one short of the 2100 deadline */
        scheduler_on_timer_tick(&s2, hal_now_ticks());
        TF_CHECK(r, mock_hal_get_output(0) == false);
    }

    /* Input events are also missed (not queued) while paused. */
    {
        static const char *WAIT_JSON =
            "{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"INPUT\",\"params\":{\"channel\":\"PHOTOGATE 1\"}},"
            "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}}"
            "],\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
            "]}";
        NodeIR nodes3[16]; Graph g3; Scheduler s3; uint16_t start3;
        mock_hal_reset();
        tf_compile_program(WAIT_JSON, strlen(WAIT_JSON), nodes3, 16, &g3, &start3);
        scheduler_init(&s3, &g3);
        scheduler_start(&s3, start3);
        /* Channels intern in node order: PHOTOGATE 1 -> 0 (what
         * scheduler_on_input_event is told fired), OUT 1 -> 1 (what the
         * VALVE downstream of it writes -- that's what we check). */
        scheduler_pause(&s3, hal_now_ticks());
        scheduler_on_input_event(&s3, 0);
        TF_CHECK(r, mock_hal_get_output(1) == false); /* missed while paused */
        TF_CHECK(r, s3.lost_while_paused == 1);       /* ... and now counted */
        TF_CHECK(r, s3.lost_no_waiter == 0);
        scheduler_resume(&s3, hal_now_ticks());
        scheduler_on_input_event(&s3, 0);
        TF_CHECK(r, mock_hal_get_output(1) == true); /* delivered after resume */
        TF_CHECK(r, s3.lost_while_paused == 1);
        TF_CHECK(r, s3.lost_no_waiter == 0);
        /* The program is over: a further edge finds nobody waiting. */
        scheduler_on_input_event(&s3, 0);
        TF_CHECK(r, s3.lost_no_waiter == 1);
        /* scheduler_init() starts the counts again (counted per run). */
        scheduler_init(&s3, &g3);
        TF_CHECK(r, s3.lost_while_paused == 0 && s3.lost_no_waiter == 0);

        /* An edge stamped before this run's START (left in the ISR queue by
         * the previous run) must not satisfy the first wait. */
        mock_hal_reset();
        scheduler_init(&s3, &g3);
        mock_hal_advance_time(5000);
        scheduler_start(&s3, start3);
        scheduler_on_input_event_at(&s3, 0, 4000); /* older than START */
        TF_CHECK(r, mock_hal_get_output(1) == false);
        TF_CHECK(r, s3.lost_stale == 1);
        scheduler_on_input_event_at(&s3, 0, 5001); /* after START */
        TF_CHECK(r, mock_hal_get_output(1) == true);
        TF_CHECK(r, s3.lost_stale == 1);
    }
}
