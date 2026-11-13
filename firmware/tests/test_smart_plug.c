#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * SMART_PLUG (2026-11-13): START -> plug OFF -> DELAY 1 s -> plug ON -> END.
 * The plug commands are issued at once and never hold the graph: END must be
 * reached at 1.0 s whatever the plug does.
 */
static void step_to_plug(Scheduler *s, uint32_t t) {
    mock_hal_advance_time(t - hal_now_ticks());
    scheduler_on_timer_tick(s, hal_now_ticks());
}

void test_smart_plug(TestResult *r) {
    printf("test_smart_plug\n");
    static const char *JSON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"SMART_PLUG\",\"params\":{\"address\":\"192.168.1.50\",\"action\":\"off\"}},"
        "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":1000,\"unit\":\"ms\"}},"
        "{\"id\":4,\"type\":\"SMART_PLUG\",\"params\":{\"address\":\"192.168.1.50\",\"action\":\"on\"}},"
        "{\"id\":5,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":["
        "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
        "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
        "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}}]}";

    NodeIR nodes[8];
    Graph g;
    Scheduler s;
    uint16_t start;
    mock_hal_reset();
    tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    TF_CHECK(r, strcmp(nodes[1].plug_address, "192.168.1.50") == 0);
    TF_CHECK(r, nodes[1].plug_on == false);
    TF_CHECK(r, nodes[3].plug_on == true);
    /* The plug block adds no time to the program. */
    TF_CHECK(r, nodes[2].duration_ticks == 1000000u);

    scheduler_init(&s, &g);
    TF_CHECK(r, mock_hal_plug_count() == 0);
    scheduler_start(&s, start);
    TF_CHECK(r, mock_hal_plug_count() == 1);
    TF_CHECK(r, mock_hal_plug(0)->on == false);
    TF_CHECK(r, mock_hal_plug(0)->issued_at_tick == 0u);
    step_to_plug(&s, 999999u);
    TF_CHECK(r, scheduler_active_context_count(&s) == 1);
    step_to_plug(&s, 1000000u);
    TF_CHECK(r, mock_hal_plug_count() == 2);
    TF_CHECK(r, mock_hal_plug(1)->on == true);
    TF_CHECK(r, mock_hal_plug(1)->issued_at_tick == 1000000u);
    TF_CHECK(r, scheduler_active_context_count(&s) == 0);      /* END at 1.0 s */
}

void test_smart_plug_rejects_bad_params(TestResult *r) {
    printf("test_smart_plug_rejects_bad_params\n");
    static const char *NO_ADDRESS =
        "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"SMART_PLUG\",\"params\":{\"action\":\"on\"}},{\"id\":3,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}]}";
    static const char *BAD_ACTION =
        "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"SMART_PLUG\",\"params\":{\"address\":\"plug\",\"action\":\"toggle\"}},{\"id\":3,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}]}";
    NodeIR nodes[8];
    Graph g;
    uint16_t start;
    tf_compile_result_t res = tf_compile_program(NO_ADDRESS, strlen(NO_ADDRESS), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_BAD_PLUG);
    res = tf_compile_program(BAD_ACTION, strlen(BAD_ACTION), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_BAD_PLUG);
}
