#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * E5 (2026-12-04) : jonctions repliées. Une jonction dont toutes les branches
 * entrantes sont des attentes de minuteur a sa sortie armée pour l'interruption
 * à la date de la dernière branche (barrière) ou de la première (MERGE).
 * Ici l'interruption est jouée par mock_hal_fire_timer_shots(). La suite hôte
 * ne prouve rien sur les vraies ISR : seulement la logique moteur.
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

#define FLASH \
    "{\"id\":4,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"

/* START -> DELAY a et DELAY b -> (jonction) -> flash */
static const char *barrier_json(int a, int b, const char *join_type) {
    static char buf[1024];
    const char *join = (strcmp(join_type, "MERGE") == 0) ? "{\"id\":5,\"type\":\"MERGE\",\"params\":{}}," : "";
    const char *target = (strcmp(join_type, "MERGE") == 0) ? "5" : "4";
    const char *tail = (strcmp(join_type, "MERGE") == 0) ? "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}," : "";
    snprintf(buf, sizeof(buf),
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":%d,\"unit\":\"us\"}},"
        "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":%d,\"unit\":\"us\"}},"
        "%s" FLASH
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":%s,\"port\":\"in\"}},"
        "%s"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":%s,\"port\":\"in\"}}"
        "]}", a, b, join, target, tail, target);
    return buf;
}

void test_join_fold(TestResult *r) {
    printf("test_join_fold\n");

    /* 0. Éteint par défaut : rien n'est armé, le moteur fait le flash. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        scheduler_set_fold_joins(false);
        TF_CHECK(r, load(barrier_json(100, 300, "BARRIER"), nodes, &g, &s));
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        mock_hal_advance_time(300);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(ch(&g, "Flash 1")) == 1);
    }

    scheduler_set_fold_joins(true);

    /* 1. Barrière : armé à la date de la dernière branche, pas avant. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(barrier_json(100, 300, "BARRIER"), nodes, &g, &s));
        int fl = ch(&g, "Flash 1");
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        mock_hal_advance_time(100);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 0);  /* la branche courte arrive : rien ne part */
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 0);
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);  /* toujours armé pour 300 */
        mock_hal_advance_time(200);                     /* tick 300 */
        TF_CHECK(r, mock_hal_fire_timer_shots() == 1);  /* tiré par l'« alarme » */
        TF_CHECK(r, pulses_on(fl) == 1);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);                /* le moteur constate, sans doubler */
        TF_CHECK(r, mock_hal_claimed_fired_count() == 1);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* 2. Deux branches à la même date : une seule impulsion. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(barrier_json(200, 200, "BARRIER"), nodes, &g, &s));
        int fl = ch(&g, "Flash 1");
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        mock_hal_advance_time(200);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 1);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* 3. MERGE : armé à la date de la première branche ; la seconde est annulée. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(barrier_json(300, 100, "MERGE"), nodes, &g, &s));
        int fl = ch(&g, "Flash 1");
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        mock_hal_advance_time(100);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 1);
        TF_CHECK(r, pulses_on(fl) == 1);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);
        TF_CHECK(r, mock_hal_claimed_fired_count() == 1);
        mock_hal_advance_time(300);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);                /* la perdante n'ajoute rien */
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* 4. Une branche attend une entrée : non repliée, le moteur fait le flash. */
    {
        static const char *MIXED =
            "{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":100,\"unit\":\"us\"}},"
            "{\"id\":3,\"type\":\"INPUT_EDGE\",\"params\":{\"channel\":\"IN 1\"}},"
            FLASH
            "],\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
            "]}";
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(MIXED, nodes, &g, &s));
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        mock_hal_advance_time(100);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        scheduler_on_input_event(&s, (uint16_t)ch(&g, "IN 1"));
        TF_CHECK(r, pulses_on(ch(&g, "Flash 1")) == 1);
    }

    /* 5. PAUSE puis RESUME : retiré, puis réarmé à la date décalée. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(barrier_json(100, 300, "BARRIER"), nodes, &g, &s));
        int fl = ch(&g, "Flash 1");
        mock_hal_advance_time(100);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        scheduler_pause(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        mock_hal_advance_time(500);                      /* tick 600 */
        scheduler_resume(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        mock_hal_advance_time(199);                      /* tick 799 : 800 attendu */
        TF_CHECK(r, mock_hal_fire_timer_shots() == 0);
        mock_hal_advance_time(1);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 1);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, pulses_on(fl) == 1);
    }

    /* 6. STOP : rien ne part après, plus de numéro de jonction. */
    {
        NodeIR nodes[16]; Graph g; Scheduler s;
        TF_CHECK(r, load(barrier_json(100, 300, "BARRIER"), nodes, &g, &s));
        TF_CHECK(r, mock_hal_armed_shot_count() == 1);
        scheduler_stop_all(&s);
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
        mock_hal_advance_time(500);
        TF_CHECK(r, mock_hal_fire_timer_shots() == 0);
        TF_CHECK(r, mock_hal_pulse_count() == 0);
        TF_CHECK(r, s.join_seq[3] == 0 && s.join_seq[2] == 0);
    }

    scheduler_set_fold_joins(false);
}
