#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * STOP/RESET safe state (decided 2026-09-16, docs/04-protocole-communication.md
 * §4.4): a level-holding output block's optional "safeState" param says
 * what scheduler_stop_all() should force that channel to. Absent =
 * "off" (de-energized, the electrical-safety default from docs/03 §3.4).
 */
void test_safe_state(TestResult *r) {
    printf("test_safe_state\n");

    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\",\"safeState\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}"
        "]}";
    /* Channels: OUT 1 -> 0 (no safeState -> defaults to off),
     *           OUT 2 -> 1 (safeState:"on" -- e.g. a normally-open valve
     *           that should stay open when de-energized). */

    NodeIR nodes[16];
    Graph g;
    Scheduler s;
    uint16_t start;
    mock_hal_reset();

    tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 16, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);

    scheduler_init(&s, &g);
    scheduler_start(&s, start);
    TF_CHECK(r, mock_hal_get_output(0) == true);
    TF_CHECK(r, mock_hal_get_output(1) == true);

    scheduler_stop_all(&s);
    TF_CHECK(r, mock_hal_get_output(0) == false); /* forced to its default safe state */
    TF_CHECK(r, mock_hal_get_output(1) == true);  /* forced to its configured safe state */
    TF_CHECK(r, scheduler_active_context_count(&s) == 0);

    /* A channel that's never an output (e.g. one only read by LOGIC/COMPARE)
     * has no declared safe state and must be left alone. (LOGIC here was
     * IF until its removal 2026-09-21 -- see docs/11-reference-blocs.md
     * §11.2.) */
    static const char *JSON_INPUT_ONLY =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_digital\",\"channel\":\"IN 1\"}},"
        "{\"id\":3,\"type\":\"LOGIC\",\"params\":{\"formula\":\"a\"}},"
        "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
        "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
        "],\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"a\"}},"
        "{\"from\":{\"node\":3,\"port\":\"true\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"false\"},\"to\":{\"node\":5,\"port\":\"in\"}}"
        "]}";
    {
        NodeIR nodes2[16]; Graph g2; Scheduler s2; uint16_t start2;
        mock_hal_reset();
        hal_digital_write(0, true); /* IN 1 -> channel 0 */
        tf_compile_result_t res2 = tf_compile_program(JSON_INPUT_ONLY, strlen(JSON_INPUT_ONLY), nodes2, 16, &g2, &start2);
        TF_CHECK(r, res2.status == TF_COMPILE_OK);
        scheduler_init(&s2, &g2);
        TF_CHECK(r, g2.channel_has_safe_state[0] == false); /* IN 1 is only ever read */
        scheduler_stop_all(&s2);
        TF_CHECK(r, mock_hal_get_output(0) == true); /* untouched by stop */
    }
}
