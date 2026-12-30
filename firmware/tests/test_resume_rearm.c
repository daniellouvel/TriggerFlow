#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * E3 (2026-12-04) : après PAUSE puis RESUME, les sorties qui étaient armées
 * pour l'interruption le sont de nouveau. Sans cela, le moteur les faisait
 * lui-même après la reprise (25 à 38 us au lieu de ~6 us sur la carte).
 * Ne prouve que la logique moteur : la suite hôte ne dit rien des vraies ISR.
 */

static int pulses_on(int channel) {
    int n = 0;
    for (int p = 0; p < mock_hal_pulse_count(); p++) {
        if (mock_hal_pulse(p)->channel == channel) n++;
    }
    return n;
}

static int ch(const Graph *g, const char *name) {
    for (int i = 0; i < g->channel_count; i++) {
        if (strcmp(g->channel_names[i], name) == 0) return i;
    }
    return -1;
}

void test_resume_rearm(TestResult *r) {
    printf("test_resume_rearm\n");

    /* 1. DELAY -> Flash : armé sur l'alarme, retiré par PAUSE, réarmé à la
     * date décalée par RESUME, tiré par l'« alarme » et non par le moteur. */
    static const char *DELAY_FLASH =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":1000,\"unit\":\"us\"}},"
        "{\"id\":3,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        mock_hal_set_shots_enabled(true);
        tf_compile_result_t res = tf_compile_program(DELAY_FLASH, strlen(DELAY_FLASH), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        scheduler_init(&s, &g);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);

        mock_hal_advance_time(400);
        scheduler_pause(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_armed_shot_count() == 0); /* withdrawn by PAUSE */

        mock_hal_advance_time(1100); /* tick 1500 */
        scheduler_resume(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_armed_shot_count() == 1); /* armed again */

        mock_hal_advance_time(599); /* tick 2099, one short of 2100 */
        TF_CHECK(r, mock_hal_fire_timer_shots() == 0);
        mock_hal_advance_time(1); /* tick 2100 */
        TF_CHECK(r, mock_hal_fire_timer_shots() == 1); /* fired by the alarm */
        int fl = ch(&g, "Flash 1");
        TF_CHECK(r, fl >= 0 && pulses_on(fl) == 1);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);               /* the engine only takes note */
        TF_CHECK(r, mock_hal_claimed_fired_count() == 1);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* 2. Entrée -> Flash : armé pour l'entrée, retiré par PAUSE, réarmé. */
    static const char *INPUT_FLASH =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"INPUT_EDGE\",\"params\":{\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset();
        mock_hal_set_shots_enabled(true);
        tf_compile_program(INPUT_FLASH, strlen(INPUT_FLASH), nodes, 16, &g, &start);
        scheduler_init(&s, &g);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);

        scheduler_pause(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        scheduler_resume(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);

        int in = ch(&g, "IN 1"), fl = ch(&g, "Flash 1");
        TF_CHECK(r, in >= 0 && fl >= 0);
        TF_CHECK(r, mock_hal_fire_input_shots((uint16_t)in) == 1); /* fired by the interrupt */
        TF_CHECK(r, pulses_on(fl) == 1);
        scheduler_on_input_event(&s, (uint16_t)in);
        TF_CHECK(r, pulses_on(fl) == 1);               /* no second pulse */
        TF_CHECK(r, mock_hal_claimed_fired_count() == 1);
    }

    /* 3. Une attente qui n'avait rien armé (vanne ON, non armable ici : la
     * HAL du mock refuse les tirs) n'arme rien au RESUME, et rien ne casse. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s; uint16_t start;
        mock_hal_reset(); /* shots disabled again */
        tf_compile_program(DELAY_FLASH, strlen(DELAY_FLASH), nodes, 16, &g, &start);
        scheduler_init(&s, &g);
        scheduler_start(&s, start);
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        scheduler_pause(&s, hal_now_ticks());
        scheduler_resume(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        mock_hal_advance_time(1000);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(ch(&g, "Flash 1")) == 1); /* the engine fires it, as before */
    }
}
