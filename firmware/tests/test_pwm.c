#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * PWM (decided 2026-09-17): a continuous carrier, not a one-shot pulse --
 * behaves like a level-holding output (DIGITAL_OUTPUT/VALVE), with its
 * own hal_pwm_write() rather than hal_digital_write()/hal_pulse_output(),
 * and participates in STOP/RESET safe state the same way.
 */
void test_pwm(TestResult *r) {
    printf("test_pwm\n");

    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"PWM\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\",\"duty\":75,\"freq\":2000}}"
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
    TF_CHECK(r, g.channel_is_pwm[0] == true);
    TF_CHECK(r, g.channel_has_safe_state[0] == true); /* PWM defaults to safe-state-tracked, like other level outputs */
    TF_CHECK(r, g.channel_safe_state[0] == false);    /* default off */

    scheduler_init(&s, &g);
    scheduler_start(&s, start);
    TF_CHECK(r, mock_hal_pwm_on(0) == true);
    TF_CHECK(r, mock_hal_pwm_duty(0) == 75);
    TF_CHECK(r, mock_hal_pwm_freq(0) == 2000);
    /* Turning PWM on must not go through the plain digital-output path. */
    TF_CHECK(r, mock_hal_get_output(0) == false);

    /* STOP must turn the carrier off via hal_pwm_write(), not force a
     * plain GPIO level that would leave the MCPWM operator still
     * oscillating underneath it. */
    scheduler_stop_all(&s);
    TF_CHECK(r, mock_hal_pwm_on(0) == false);

    /* PWM state=off: turns the carrier off directly, without needing STOP. */
    static const char *JSON_OFF =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"PWM\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\",\"duty\":50,\"freq\":1000}},"
        "{\"id\":3,\"type\":\"PWM\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"off\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes2[16];
        Graph g2;
        Scheduler s2;
        uint16_t start2;
        mock_hal_reset();
        tf_compile_result_t res2 = tf_compile_program(JSON_OFF, strlen(JSON_OFF), nodes2, 16, &g2, &start2);
        TF_CHECK(r, res2.status == TF_COMPILE_OK);
        scheduler_init(&s2, &g2);
        scheduler_start(&s2, start2);
        TF_CHECK(r, mock_hal_pwm_on(0) == false);
    }
}
