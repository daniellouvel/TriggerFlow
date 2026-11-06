#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * pulseWait (2026-11-06): une sortie en mode impulsion attend la fin de son
 * impulsion avant de continuer, si "pulseWait":"on". Absent ou "off" : le
 * comportement d'avant (la branche continue aussitôt).
 */

static int count_pulses_at(const Graph *g, const char *name, uint32_t at_tick) {
    int n = 0;
    for (int i = 0; i < g->channel_count; i++) {
        if (strcmp(g->channel_names[i], name) != 0) continue;
        for (int p = 0; p < mock_hal_pulse_count(); p++) {
            const MockPulseEvent *ev = mock_hal_pulse(p);
            if (ev->channel == i && ev->issued_at_tick == at_tick) n++;
        }
    }
    return n;
}

void test_pulse_wait(TestResult *r) {
    printf("test_pulse_wait\n");

    /* Cas 1 : "on" -> le flash attend la fin de l'impulsion de 10 s. */
    static const char *WAIT_ON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"pulse\",\"duration\":10,\"unit\":\"s\",\"pulseWait\":\"on\"}},"
        "{\"id\":3,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16];
        Graph g;
        Scheduler s;
        uint16_t start;
        mock_hal_reset();
        tf_compile_result_t res = tf_compile_program(WAIT_ON, strlen(WAIT_ON), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        scheduler_init(&s, &g);
        scheduler_start(&s, start);

        /* La vanne part à 0 µs ; le flash ne doit pas encore être parti. */
        TF_CHECK(r, count_pulses_at(&g, "Vanne 1", 0) == 1);
        TF_CHECK(r, count_pulses_at(&g, "Flash 1", 0) == 0);
        TF_CHECK(r, scheduler_active_context_count(&s) == 1);

        /* À la fin de l'impulsion (10 s), le flash part. */
        mock_hal_advance_time(10000000);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, count_pulses_at(&g, "Flash 1", 10000000) == 1);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    /* Cas 2 : "off" (ou absent) -> le flash part aussitôt, comme avant. */
    static const char *WAIT_OFF =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"pulse\",\"duration\":10,\"unit\":\"s\",\"pulseWait\":\"off\"}},"
        "{\"id\":3,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes[16];
        Graph g;
        Scheduler s;
        uint16_t start;
        mock_hal_reset();
        tf_compile_result_t res = tf_compile_program(WAIT_OFF, strlen(WAIT_OFF), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        scheduler_init(&s, &g);
        scheduler_start(&s, start);

        TF_CHECK(r, count_pulses_at(&g, "Vanne 1", 0) == 1);
        TF_CHECK(r, count_pulses_at(&g, "Flash 1", 0) == 1);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }
}
