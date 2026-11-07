#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * VALVE (and DIGITAL_OUTPUT, same executor) impulsion mode
 * (decided 2026-09-18): state=="pulse" reuses the exact one-shot
 * hal_pulse_output() mechanism PULSE_OUTPUT/FLASH_TRIGGER already use,
 * instead of holding a level via hal_digital_write(). No new HAL
 * primitive -- exec_digital_output just branches on NodeIR.out_pulse.
 */
void test_valve_pulse(TestResult *r) {
    printf("test_valve_pulse\n");

    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}"
        "]}";

    NodeIR nodes[16];
    Graph g;
    Scheduler s;
    uint16_t start;
    mock_hal_reset();

    tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 16, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    /* Impulsion mode must NOT participate in STOP/RESET safe state --
     * there is no stable level to restore. It gets channel_is_pulse
     * instead, so STOP aborts the transmission (2026-09-18). */
    TF_CHECK(r, g.channel_has_safe_state[0] == false);
    TF_CHECK(r, g.channel_is_pulse[0] == true);

    scheduler_init(&s, &g);
    scheduler_start(&s, start);
    TF_CHECK(r, mock_hal_pulse_count() == 1);
    /* Must go through the pulse path, never the plain level path. */
    TF_CHECK(r, mock_hal_get_output(0) == false);
    TF_CHECK(r, scheduler_active_context_count(&s) == 0);

    /* STOP must cut a pulse short rather than leave it running: a long
     * impulsion holds a real load open for its whole width, so this is
     * the only thing standing between STOP and a valve staying open. */
    TF_CHECK(r, mock_hal_pulse_abort_count(0) == 0);
    scheduler_stop_all(&s);
    TF_CHECK(r, mock_hal_pulse_abort_count(0) == 1);

    /* Non-regression: a VALVE with the existing on/off states still
     * participates in safe state exactly as before -- this new field
     * defaulting to false (memset) mustn't silently change that path. */
    static const char *JSON_LEVEL =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes2[16];
        Graph g2;
        Scheduler s2;
        uint16_t start2;
        mock_hal_reset();
        tf_compile_result_t res2 = tf_compile_program(JSON_LEVEL, strlen(JSON_LEVEL), nodes2, 16, &g2, &start2);
        TF_CHECK(r, res2.status == TF_COMPILE_OK);
        TF_CHECK(r, g2.channel_has_safe_state[0] == true);
        TF_CHECK(r, g2.channel_is_pulse[0] == false);
        scheduler_init(&s2, &g2);
        scheduler_start(&s2, start2);
        TF_CHECK(r, mock_hal_get_output(0) == true);
        TF_CHECK(r, mock_hal_pulse_count() == 0);

        /* A level-holding channel still gets its safe level written, and
         * must never be sent down the abort path. */
        scheduler_stop_all(&s2);
        TF_CHECK(r, mock_hal_get_output(0) == false);
        TF_CHECK(r, mock_hal_pulse_abort_count(0) == 0);
    }

    /* FLASH_TRIGGER/CAMERA_TRIGGER gained the same on/off/pulse settings
     * as VALVE (2026-09-21, user request: "déclencheur flash et caméra
     * doivent avoir les mêmes réglages possibles que vanne"). Two things
     * to prove, since this changed their default meaning:
     * (a) an old-style program with no "state" param at all (impossible
     *     to have written before today, since these types had no state
     *     field) must still pulse -- tf_program_compiler.c defaults
     *     out_pulse=true specifically for these two types when "state"
     *     is absent, precisely to avoid a silent behavior change. */
    static const char *FLASH_NO_STATE_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"duration\":100,\"unit\":\"us\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes3[16]; Graph g3; Scheduler s3; uint16_t start3;
        mock_hal_reset();
        tf_compile_result_t res3 = tf_compile_program(FLASH_NO_STATE_JSON, strlen(FLASH_NO_STATE_JSON), nodes3, 16, &g3, &start3);
        TF_CHECK(r, res3.status == TF_COMPILE_OK);
        TF_CHECK(r, g3.channel_has_safe_state[0] == false); /* still not a level output */
        TF_CHECK(r, g3.channel_is_pulse[0] == true);
        scheduler_init(&s3, &g3);
        scheduler_start(&s3, start3);
        TF_CHECK(r, mock_hal_pulse_count() == 1); /* fired as a pulse, not held off */
        TF_CHECK(r, mock_hal_get_output(0) == false);
    }

    /* (b) the new capability itself: explicit "state":"on" now holds a
     * level and participates in STOP/RESET safe state, same as VALVE. */
    static const char *FLASH_ON_JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"on\",\"safeState\":\"off\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes4[16]; Graph g4; Scheduler s4; uint16_t start4;
        mock_hal_reset();
        tf_compile_result_t res4 = tf_compile_program(FLASH_ON_JSON, strlen(FLASH_ON_JSON), nodes4, 16, &g4, &start4);
        TF_CHECK(r, res4.status == TF_COMPILE_OK);
        TF_CHECK(r, g4.channel_has_safe_state[0] == true); /* now a level output */
        TF_CHECK(r, g4.channel_is_pulse[0] == false);
        scheduler_init(&s4, &g4);
        scheduler_start(&s4, start4);
        TF_CHECK(r, mock_hal_get_output(0) == true);
        TF_CHECK(r, mock_hal_pulse_count() == 0);
        scheduler_stop_all(&s4);
        TF_CHECK(r, mock_hal_get_output(0) == false); /* forced to its safe state, not left on */
        TF_CHECK(r, mock_hal_pulse_abort_count(0) == 0);
    }

    /* SET_TRIM sur une sortie en impulsion (2026-11-07) : la correction allonge la durée de l'impulsion. */
    {
        NodeIR n2[16];
        Graph g2;
        Scheduler s2;
        uint16_t start2;
        mock_hal_reset();
        tf_compile_result_t r2 = tf_compile_program(JSON, strlen(JSON), n2, 16, &g2, &start2);
        TF_CHECK(r, r2.status == TF_COMPILE_OK);
        scheduler_init(&s2, &g2);
        n2[1].trim_us = 40;
        scheduler_start(&s2, start2);
        uint32_t trimmed = mock_hal_pulse(mock_hal_pulse_count() - 1)->width_ticks;
        mock_hal_reset();
        tf_compile_result_t r3 = tf_compile_program(JSON, strlen(JSON), n2, 16, &g2, &start2);
        TF_CHECK(r, r3.status == TF_COMPILE_OK);
        scheduler_init(&s2, &g2);
        n2[1].trim_us = 0;
        scheduler_start(&s2, start2);
        uint32_t plain = mock_hal_pulse(mock_hal_pulse_count() - 1)->width_ticks;
        TF_CHECK(r, trimmed > plain);
    }
}
