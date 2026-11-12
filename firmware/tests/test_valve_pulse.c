#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "tf_commands.h"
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

/*
 * Pulse channels are prepared at UPLOAD_PROGRAM, and a pulse is journalled
 * at the instant it starts, not after the HAL call returns (2026-11-12).
 * Measured on the board: the first pulse on a pin blocked for 11-21 ms in
 * channel setup, so the journal showed each pulse late and the second valve
 * of a parallel pair started after the first one's setup.
 */
void test_pulse_prepare_and_stamp(TestResult *r) {
    printf("test_pulse_prepare_and_stamp\n");

    static const char *UPLOAD =
        "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"ms\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 2\",\"state\":\"on\"}},"
        "{\"id\":4,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}]}}";
    static const char *START = "{\"cmd\":\"START\"}";
    static const char *GET_LOG = "{\"cmd\":\"GET_LOG\"}";

    mock_hal_reset();
    /* Each real pulse call blocks for 11 ms (the first-pulse setup cost). */
    mock_hal_set_pulse_cost(11000);
    mock_hal_advance_time(5000);

    static tf_device_t dev;
    tf_device_init(&dev);
    char resp[1024];
    tf_dispatch_command(&dev, UPLOAD, strlen(UPLOAD), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);

    int pulse_ch = -1, level_ch = -1;
    for (uint16_t c = 0; c < dev.graph.channel_count; c++) {
        if (strcmp(dev.graph.channel_names[c], "Vanne 1") == 0) pulse_ch = c;
        if (strcmp(dev.graph.channel_names[c], "Vanne 2") == 0) level_ch = c;
    }
    TF_CHECK(r, pulse_ch >= 0 && level_ch >= 0);
    /* Only the pulse channel gets prepared; a level output does not. */
    TF_CHECK(r, mock_hal_pulse_prepare_count((uint16_t)pulse_ch) == 1);
    TF_CHECK(r, mock_hal_pulse_prepare_count((uint16_t)level_ch) == 0);

    tf_dispatch_command(&dev, START, strlen(START), resp, sizeof(resp));
    tf_dispatch_command(&dev, GET_LOG, strlen(GET_LOG), resp, sizeof(resp));
    /* The pulse started at tick 5000; the 11 ms the call took come after it. */
    TF_CHECK(r, strstr(resp, "\"tick\":5000,\"kind\":\"pulse\",\"channel\":\"Vanne 1\"") != NULL);
    TF_CHECK(r, strstr(resp, "\"tick\":16000,\"kind\":\"pulse\"") == NULL);
}

/*
 * Response-time compensation (2026-11-12): START -> DELAY 1 s -> VALVE with a
 * 100 ms response time -> END. The valve command must leave at 0.9 s, so the
 * valve is open at 1.0 s as programmed, and END must still be reached at 1.0 s.
 */
static void step_to(Scheduler *s, uint32_t t) {
    mock_hal_advance_time(t - hal_now_ticks());
    scheduler_on_timer_tick(s, hal_now_ticks());
}

void test_response_time_compensation(TestResult *r) {
    printf("test_response_time_compensation\n");
    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":1000,\"unit\":\"ms\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"on\",\"latency_us\":100000}},"
        "{\"id\":4,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}]}";

    NodeIR nodes[8];
    Graph g;
    Scheduler s;
    uint16_t start;
    mock_hal_reset();
    tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    /* The DELAY feeding the valve is shortened by the valve's response time. */
    TF_CHECK(r, nodes[1].duration_ticks == 900000u);

    scheduler_init(&s, &g);
    scheduler_start(&s, start);
    step_to(&s, 899999u);
    TF_CHECK(r, mock_hal_get_output(0) == false);
    step_to(&s, 900000u);
    TF_CHECK(r, mock_hal_get_output(0) == true);   /* commanded at 0.9 s */
    step_to(&s, 999999u);
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* still holding */
    step_to(&s, 1000000u);
    TF_CHECK(r, scheduler_active_context_count(&s) == 0); /* END at 1.0 s */
}

/*
 * Two valves on one DELAY with different response times (2026-11-12):
 * Vanne 1 needs 100 ms, Vanne 2 needs 50 ms. Both must OPEN at 1.0 s, so Vanne 1
 * is commanded at 0.9 s and Vanne 2 at 0.95 s, and END is reached at 1.0 s.
 */
void test_response_time_fanout(TestResult *r) {
    printf("test_response_time_fanout\n");
    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":1000,\"unit\":\"ms\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"on\",\"latency_us\":100000}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 2\",\"state\":\"on\",\"latency_us\":50000}},"
        "{\"id\":5,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
        "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}}]}";

    NodeIR nodes[8];
    Graph g;
    Scheduler s;
    uint16_t start;
    mock_hal_reset();
    tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    /* DELAY shortened by the larger latency; the faster valve waits the difference. */
    TF_CHECK(r, nodes[1].duration_ticks == 900000u);
    TF_CHECK(r, nodes[2].pre_wait_ticks == 0u);
    TF_CHECK(r, nodes[3].pre_wait_ticks == 50000u);

    int v1 = -1, v2 = -1;
    for (uint16_t c = 0; c < g.channel_count; c++) {
        if (strcmp(g.channel_names[c], "Vanne 1") == 0) v1 = c;
        if (strcmp(g.channel_names[c], "Vanne 2") == 0) v2 = c;
    }
    TF_CHECK(r, v1 >= 0 && v2 >= 0);

    scheduler_init(&s, &g);
    scheduler_start(&s, start);
    step_to(&s, 899999u);
    TF_CHECK(r, mock_hal_get_output((uint16_t)v1) == false);
    step_to(&s, 900000u);
    TF_CHECK(r, mock_hal_get_output((uint16_t)v1) == true);   /* Vanne 1 commanded at 0.9 s */
    TF_CHECK(r, mock_hal_get_output((uint16_t)v2) == false);
    step_to(&s, 949999u);
    TF_CHECK(r, mock_hal_get_output((uint16_t)v2) == false);
    step_to(&s, 950000u);
    TF_CHECK(r, mock_hal_get_output((uint16_t)v2) == true);   /* Vanne 2 commanded at 0.95 s */
    step_to(&s, 999999u);
    TF_CHECK(r, scheduler_active_context_count(&s) >= 1);
    step_to(&s, 1000000u);
    TF_CHECK(r, scheduler_active_context_count(&s) == 0);      /* both open, END at 1.0 s */
}

/*
 * A DELAY feeding a valve with a response time AND a valve without one
 * (2026-11-12): the valve without one keeps its programmed time (1.0 s), the
 * other opens then too, and END is reached at 1.0 s.
 */
void test_response_time_mixed_fanout(TestResult *r) {
    printf("test_response_time_mixed_fanout\n");
    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":1000,\"unit\":\"ms\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"on\",\"latency_us\":100000}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 2\",\"state\":\"on\"}},"
        "{\"id\":5,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
        "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}}]}";

    NodeIR nodes[8];
    Graph g;
    Scheduler s;
    uint16_t start;
    mock_hal_reset();
    tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    TF_CHECK(r, nodes[1].duration_ticks == 900000u);
    TF_CHECK(r, nodes[2].pre_wait_ticks == 0u);
    TF_CHECK(r, nodes[3].pre_wait_ticks == 100000u); /* Vanne 2 keeps 1.0 s */

    int v1 = -1, v2 = -1;
    for (uint16_t c = 0; c < g.channel_count; c++) {
        if (strcmp(g.channel_names[c], "Vanne 1") == 0) v1 = c;
        if (strcmp(g.channel_names[c], "Vanne 2") == 0) v2 = c;
    }
    scheduler_init(&s, &g);
    scheduler_start(&s, start);
    step_to(&s, 899999u);
    TF_CHECK(r, mock_hal_get_output((uint16_t)v1) == false);
    step_to(&s, 900000u);
    TF_CHECK(r, mock_hal_get_output((uint16_t)v1) == true);
    TF_CHECK(r, mock_hal_get_output((uint16_t)v2) == false);
    step_to(&s, 999999u);
    TF_CHECK(r, mock_hal_get_output((uint16_t)v2) == false);
    step_to(&s, 1000000u);
    TF_CHECK(r, mock_hal_get_output((uint16_t)v2) == true);  /* Vanne 2 at its programmed 1.0 s */
}

/*
 * A pulse valve with a 100 ms response time and a 100 ms impulsion
 * (2026-11-12): the command lasts 200 ms, starts at 0.9 s and ends at 1.1 s,
 * when the valve has opened (1.0 s) and closed again (1.1 s). pulseWait "on"
 * makes END wait for that end.
 */
void test_pulse_response_time_command(TestResult *r) {
    printf("test_pulse_response_time_command\n");
    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":1000,\"unit\":\"ms\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"ms\",\"pulseWait\":\"on\",\"latency_us\":100000}},"
        "{\"id\":4,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}}]}";

    NodeIR nodes[8];
    Graph g;
    Scheduler s;
    uint16_t start;
    mock_hal_reset();
    tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    TF_CHECK(r, nodes[1].duration_ticks == 900000u);

    scheduler_init(&s, &g);
    scheduler_start(&s, start);
    TF_CHECK(r, mock_hal_pulse_count() == 0);
    step_to(&s, 900000u);
    TF_CHECK(r, mock_hal_pulse_count() == 1);
    TF_CHECK(r, mock_hal_pulse(0)->issued_at_tick == 900000u);
    TF_CHECK(r, mock_hal_pulse(0)->width_ticks == 200000u);   /* response time + impulsion */
    step_to(&s, 1099999u);
    TF_CHECK(r, scheduler_active_context_count(&s) == 1);
    step_to(&s, 1100000u);
    TF_CHECK(r, scheduler_active_context_count(&s) == 0);      /* END at 1.1 s */
}
