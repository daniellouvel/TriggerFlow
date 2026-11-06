#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * Régression (2026-11-06) : un bloc en attente (DELAY, ou un bloc d'entrée)
 * avec plusieurs sorties ne lançait que la première branche au réveil. Le
 * fan-out n'existait que dans le chemin EXEC_CONTINUE, pas au réveil de
 * EXEC_WAIT_TIMER / EXEC_WAIT_INPUT. Trouvé sur un vrai programme : seule la
 * Vanne 2 partait, la Vanne 1 disparaissait sans erreur.
 */

static int find_channel(const Graph *g, const char *name) {
    for (int i = 0; i < g->channel_count; i++) {
        if (strcmp(g->channel_names[i], name) == 0) return i;
    }
    return -1;
}

static int count_pulses_on(const char *name, const Graph *g, uint32_t at_tick) {
    int ch = find_channel(g, name);
    int n = 0;
    for (int i = 0; i < mock_hal_pulse_count(); i++) {
        const MockPulseEvent *p = mock_hal_pulse(i);
        if (p->channel == ch && p->issued_at_tick == at_tick) n++;
    }
    return n;
}

void test_wait_fanout(TestResult *r) {
    printf("test_wait_fanout\n");

    /* Cas 1 : DELAY (attente de temps) avec deux sorties. */
    static const char *DELAY_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":1,\"unit\":\"s\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT A\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"ms\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT B\",\"state\":\"pulse\",\"duration\":50,\"unit\":\"ms\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16];
        Graph g;
        Scheduler s;
        uint16_t start;
        mock_hal_reset();
        tf_compile_result_t res = tf_compile_program(DELAY_JSON, strlen(DELAY_JSON), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        scheduler_init(&s, &g);
        scheduler_start(&s, start);

        mock_hal_advance_time(1000000);
        scheduler_on_timer_tick(&s, hal_now_ticks());

        /* Les deux vannes doivent partir, au même tick. */
        TF_CHECK(r, count_pulses_on("OUT A", &g, 1000000) == 1);
        TF_CHECK(r, count_pulses_on("OUT B", &g, 1000000) == 1);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* Cas 2 : bloc d'entrée (PHOTOGATE) avec deux sorties, déclenché par un
     * événement d'entrée. */
    static const char *INPUT_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"PHOTOGATE\",\"params\":{\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT A\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"ms\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT B\",\"state\":\"pulse\",\"duration\":50,\"unit\":\"ms\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16];
        Graph g;
        Scheduler s;
        uint16_t start;
        mock_hal_reset();
        tf_compile_result_t res = tf_compile_program(INPUT_JSON, strlen(INPUT_JSON), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        scheduler_init(&s, &g);
        scheduler_start(&s, start);

        /* Avant l'événement, le graphe attend l'entrée : le statut le dit. */
        TF_CHECK(r, scheduler_waiting_input_count(&s) == 1);
        mock_hal_advance_time(500);
        scheduler_on_input_event(&s, (uint16_t)find_channel(&g, "IN 1"));
        TF_CHECK(r, scheduler_waiting_input_count(&s) == 0);

        TF_CHECK(r, count_pulses_on("OUT A", &g, 500) == 1);
        TF_CHECK(r, count_pulses_on("OUT B", &g, 500) == 1);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }
}
