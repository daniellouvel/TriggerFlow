#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * Sorties lancées depuis l'interruption (2026-12-03, hal_output_schedule()).
 * Le moteur arme à l'avance les sorties qui suivent une attente (DELAY ou
 * front d'entrée) ; l'interruption qui termine l'attente les fait ; le moteur,
 * en arrivant sur le bloc, constate que c'est fait et ne recommence pas.
 * Ici, l'interruption est jouée par mock_hal_fire_*_shots(). La suite hôte ne
 * prouve rien sur les vraies ISR de l'ESP32-S3 : seulement la logique moteur.
 */

static int ch(const Graph *g, const char *name) {
    for (int i = 0; i < g->channel_count; i++) {
        if (strcmp(g->channel_names[i], name) == 0) return i;
    }
    return -1;
}

static int pulses_on(int channel) {
    int n = 0;
    for (int p = 0; p < mock_hal_pulse_count(); p++) {
        if (mock_hal_pulse(p)->channel == channel) n++;
    }
    return n;
}

static bool load(const char *json, NodeIR *nodes, Graph *g, Scheduler *s) {
    uint16_t start;
    mock_hal_reset();
    mock_hal_set_shots_enabled(true);
    tf_compile_result_t res = tf_compile_program(json, strlen(json), nodes, 16, g, &start);
    if (res.status != TF_COMPILE_OK) return false;
    scheduler_init(s, g);
    scheduler_start(s, start);
    return true;
}

void test_isr_shots(TestResult *r) {
    printf("test_isr_shots\n");

    /* 1. Entrée -> Flash : le flash part au front, dans l'interruption. */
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
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(INPUT_FLASH, nodes, &g, &s));
        int in = ch(&g, "IN 1"), fl = ch(&g, "Flash 1");
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        mock_hal_advance_time(500);
        TF_CHECK(r, mock_hal_fire_input_shots((uint16_t)in) == 1);
        TF_CHECK(r, pulses_on(fl) == 1);
        TF_CHECK(r, mock_hal_pulse(0)->issued_at_tick == 500);
        TF_CHECK(r, mock_hal_pulse(0)->width_ticks == 100);
        /* Le moteur arrive 20 µs plus tard : il ne retire pas. */
        mock_hal_advance_time(20);
        scheduler_on_input_event_at(&s, (uint16_t)in, 500);
        TF_CHECK(r, pulses_on(fl) == 1);
        TF_CHECK(r, mock_hal_claimed_fired_count() == 1);
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* 2. Entrée -> Délai 1 ms -> Flash : tir à l'échéance, une seule fois. */
    static const char *DELAY_FLASH =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"INPUT_EDGE\",\"params\":{\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":1,\"unit\":\"ms\"}},"
        "{\"id\":4,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(DELAY_FLASH, nodes, &g, &s));
        int in = ch(&g, "IN 1"), fl = ch(&g, "Flash 1");
        TF_CHECK(r, mock_hal_armed_shot_count() == 0); /* après l'entrée vient un délai, pas une sortie */
        mock_hal_advance_time(200);
        scheduler_on_input_event_at(&s, (uint16_t)in, 200);
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        mock_hal_advance_time(999);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 0); /* pas encore l'échéance */
        mock_hal_advance_time(1);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 1);
        TF_CHECK(r, pulses_on(fl) == 1);
        TF_CHECK(r, mock_hal_pulse(0)->issued_at_tick == 1200);
        mock_hal_advance_time(24);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* 3. Interruption qui n'a pas tiré (échéance traitée par le moteur seul) :
     *    le moteur tire lui-même, une seule fois, et le tir armé est retiré. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(DELAY_FLASH, nodes, &g, &s));
        int in = ch(&g, "IN 1"), fl = ch(&g, "Flash 1");
        scheduler_on_input_event_at(&s, (uint16_t)in, 0);
        mock_hal_advance_time(1000);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);
        TF_CHECK(r, mock_hal_claimed_fired_count() == 0);
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 0); /* plus rien à tirer : jamais de double tir */
        TF_CHECK(r, pulses_on(fl) == 1);
    }

    /* 4. Délai -> Flash 1 -> Flash 2, et Délai -> Vanne 1 (marche) en parallèle :
     *    les trois sorties partent dans la même interruption. */
    static const char *FANOUT_CHAIN =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":500,\"unit\":\"us\"}},"
        "{\"id\":3,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}},"
        "{\"id\":4,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 2\",\"state\":\"pulse\",\"duration\":50,\"unit\":\"us\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(FANOUT_CHAIN, nodes, &g, &s));
        int f1 = ch(&g, "Flash 1"), f2 = ch(&g, "Flash 2"), v1 = ch(&g, "Vanne 1");
        TF_CHECK(r, mock_hal_armed_shot_count() == 3);
        mock_hal_advance_time(500);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 3);
        TF_CHECK(r, pulses_on(f1) == 1);
        TF_CHECK(r, pulses_on(f2) == 1);
        TF_CHECK(r, mock_hal_get_output((uint16_t)v1));
        mock_hal_advance_time(20);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(f1) == 1);
        TF_CHECK(r, pulses_on(f2) == 1);
        TF_CHECK(r, mock_hal_claimed_fired_count() == 3);
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* 5. STOP retire les tirs armés : rien ne part après. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(FANOUT_CHAIN, nodes, &g, &s));
        TF_CHECK(r, mock_hal_armed_shot_count() == 3);
        scheduler_stop_all(&s);
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        mock_hal_advance_time(500);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 0);
        TF_CHECK(r, mock_hal_pulse_count() == 0);
    }

    /* 6. PAUSE retire aussi les tirs ; après RESUME, le moteur tire lui-même. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(DELAY_FLASH, nodes, &g, &s));
        int in = ch(&g, "IN 1"), fl = ch(&g, "Flash 1");
        scheduler_on_input_event_at(&s, (uint16_t)in, 0);
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        scheduler_pause(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        mock_hal_advance_time(300);
        scheduler_resume(&s, hal_now_ticks());
        mock_hal_advance_time(1000);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 0);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);
    }

    /* 7. Jonction (deux délais vers un flash) : pas armé, le flash part au
     *    dernier arrivé, par le moteur, comme avant. */
    static const char *JOIN =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":100,\"unit\":\"us\"}},"
        "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":300,\"unit\":\"us\"}},"
        "{\"id\":4,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(JOIN, nodes, &g, &s));
        int fl = ch(&g, "Flash 1");
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        mock_hal_advance_time(300);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);
    }

    /* 8. Vanne en impulsion avec pulseWait : armée, mais ce qui la suit
     *    (après son attente) ne l'est pas. */
    static const char *VALVE_WAIT =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":100,\"unit\":\"us\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"pulse\",\"duration\":5,\"unit\":\"ms\",\"pulseWait\":\"on\"}},"
        "{\"id\":4,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(VALVE_WAIT, nodes, &g, &s));
        int v1 = ch(&g, "Vanne 1"), fl = ch(&g, "Flash 1");
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        mock_hal_advance_time(100);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 1);
        TF_CHECK(r, pulses_on(v1) == 1);
        TF_CHECK(r, mock_hal_pulse(0)->width_ticks == 5000);
        mock_hal_advance_time(20);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(v1) == 1);
        /* Le flash suit la fin de l'impulsion : armé à ce moment-là seulement. */
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        mock_hal_advance_time(4980);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 1);
        TF_CHECK(r, pulses_on(fl) == 1);
        TF_CHECK(r, mock_hal_pulse(1)->issued_at_tick == 5100);
    }
}
