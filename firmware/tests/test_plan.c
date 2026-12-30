#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * Execution plan (2026-12-04, E2): the compiler classifies every reachable
 * node STATIC / EVENT / DYNAMIC and dates the STATIC ones from their
 * reference (START or an input wait). Analysis only: nothing here checks
 * run-time behaviour, which must be unchanged (the rest of the suite does).
 */
void test_plan(TestResult *r) {
    printf("test_plan\n");

    /* The two-drop scenario: input, valve on, delay, valve off, delay,
     * second input, delay, last output. Indices follow the JSON order. */
    {
        static const char *JSON =
            "{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"INPUT\",\"params\":{\"channel\":\"PHOTOGATE 1\"}},"
            "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}},"
            "{\"id\":4,\"type\":\"DELAY\",\"params\":{\"duration\":1000,\"unit\":\"us\"}},"
            "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"off\"}},"
            "{\"id\":6,\"type\":\"DELAY\",\"params\":{\"duration\":500,\"unit\":\"us\"}},"
            "{\"id\":7,\"type\":\"INPUT\",\"params\":{\"channel\":\"PHOTOGATE 2\"}},"
            "{\"id\":8,\"type\":\"DELAY\",\"params\":{\"duration\":15000,\"unit\":\"us\"}},"
            "{\"id\":9,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 2\",\"state\":\"on\"}}"
            "],\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
            "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
            "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"in\"}},"
            "{\"from\":{\"node\":6,\"port\":\"out\"},\"to\":{\"node\":7,\"port\":\"in\"}},"
            "{\"from\":{\"node\":7,\"port\":\"out\"},\"to\":{\"node\":8,\"port\":\"in\"}},"
            "{\"from\":{\"node\":8,\"port\":\"out\"},\"to\":{\"node\":9,\"port\":\"in\"}}"
            "]}";
        NodeIR nodes[16];
        Graph g;
        uint16_t start;
        mock_hal_reset();
        tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        TF_CHECK(r, g.plan[0].klass == TF_PLAN_STATIC && g.plan[0].offset_ticks == 0);
        TF_CHECK(r, g.plan[1].klass == TF_PLAN_EVENT && g.plan[1].ref_node == 1);
        TF_CHECK(r, g.plan[2].klass == TF_PLAN_STATIC && g.plan[2].ref_node == 1 &&
                    g.plan[2].offset_ticks == 0 && g.plan[2].armable == 1);
        TF_CHECK(r, g.plan[3].klass == TF_PLAN_STATIC && g.plan[3].offset_ticks == 1000);
        TF_CHECK(r, g.plan[4].klass == TF_PLAN_STATIC && g.plan[4].offset_ticks == 1000 &&
                    g.plan[4].ref_node == 1);
        TF_CHECK(r, g.plan[5].klass == TF_PLAN_STATIC && g.plan[5].offset_ticks == 1500);
        /* The second input starts a new reference. */
        TF_CHECK(r, g.plan[6].klass == TF_PLAN_EVENT && g.plan[6].ref_node == 6);
        TF_CHECK(r, g.plan[7].klass == TF_PLAN_STATIC && g.plan[7].ref_node == 6 &&
                    g.plan[7].offset_ticks == 15000);
        TF_CHECK(r, g.plan[8].klass == TF_PLAN_STATIC && g.plan[8].ref_node == 6 &&
                    g.plan[8].offset_ticks == 15000 && g.plan[8].armable == 1);
    }

    /* A join is DYNAMIC, and so is what follows it. */
    {
        static const char *JSON =
            "{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":100,\"unit\":\"us\"}},"
            "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":200,\"unit\":\"us\"}},"
            "{\"id\":4,\"type\":\"MERGE\",\"params\":{}},"
            "{\"id\":5,\"type\":\"VALVE\",\"params\":{\"channel\":\"OUT 1\",\"state\":\"on\"}}"
            "],\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
            "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
            "{\"from\":{\"node\":4,\"port\":\"out\"},\"to\":{\"node\":5,\"port\":\"in\"}}"
            "]}";
        NodeIR nodes[16];
        Graph g;
        uint16_t start;
        mock_hal_reset();
        tf_compile_result_t res = tf_compile_program(JSON, strlen(JSON), nodes, 16, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        TF_CHECK(r, g.plan[1].klass == TF_PLAN_STATIC && g.plan[1].offset_ticks == 100);
        TF_CHECK(r, g.plan[2].klass == TF_PLAN_STATIC && g.plan[2].offset_ticks == 200);
        TF_CHECK(r, g.plan[3].klass == TF_PLAN_DYNAMIC);
        TF_CHECK(r, g.plan[4].klass == TF_PLAN_DYNAMIC);
    }
}
