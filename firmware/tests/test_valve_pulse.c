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
}
