#include "scheduler.h"
#include "block.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * VARIABLE (2026-09-17): the only value-producing block that originates
 * a value rather than deriving it from other value inputs. Exercised
 * directly against hand-built NodeIR/Graph (not the JSON compiler --
 * that path is covered in test_conditionals.c/test_program_compiler.c)
 * to pin exec_variable's three modes and Scheduler.node_values'
 * lifecycle (default 0, reset on stop/init) precisely.
 */

#define CH_DIGITAL 0
#define CH_ANALOG  1

static NodeIR nodes[3];

static void build_graph(Graph *g, uint8_t variable_mode, int32_t variable_literal) {
    memset(g, 0, sizeof(*g));
    nodes[0] = (NodeIR){ .descriptor = block_registry_find("START"),
                          .out_edges = {1}, .out_edge_count = 1 };
    nodes[1] = (NodeIR){ .descriptor = block_registry_find("VARIABLE"),
                          .channel = (variable_mode == 1) ? CH_ANALOG : CH_DIGITAL,
                          .variable_mode = variable_mode,
                          .variable_literal = variable_literal,
                          .out_edges = {2}, .out_edge_count = 1 };
    nodes[2] = (NodeIR){ .descriptor = block_registry_find("END"),
                          .out_edge_count = 0 };
    g->nodes = nodes;
    g->node_count = 3;
}

void test_variable(TestResult *r) {
    printf("test_variable\n");

    /* capture_digital (mode 0): reads hal_digital_read() once, at the
     * instant VARIABLE (node index 1) executes. */
    {
        Graph g; Scheduler s;
        mock_hal_reset();
        build_graph(&g, 0, 0);
        hal_digital_write(CH_DIGITAL, true);
        scheduler_init(&s, &g);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 0); /* default, before any run */
        scheduler_start(&s, 0);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 1);
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }
    {
        Graph g; Scheduler s;
        mock_hal_reset();
        build_graph(&g, 0, 0);
        hal_digital_write(CH_DIGITAL, false);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 0);
    }

    /* capture_analog (mode 1): hal_analog_read(), not hal_digital_read(). */
    {
        Graph g; Scheduler s;
        mock_hal_reset();
        build_graph(&g, 1, 0);
        mock_hal_set_analog(CH_ANALOG, 777);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 777);
    }

    /* constant (mode 2, or anything other than 0/1): ignores hardware
     * entirely, just stores the literal typed into the properties panel. */
    {
        Graph g; Scheduler s;
        mock_hal_reset();
        build_graph(&g, 2, 42);
        hal_digital_write(CH_DIGITAL, true); /* must be ignored */
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 42);
    }

    /* scheduler_stop_all() zeroes node_values, same treatment as
     * loop_counters -- a stopped-then-restarted program starts clean
     * rather than leaking the previous run's captured values. */
    {
        Graph g; Scheduler s;
        mock_hal_reset();
        build_graph(&g, 2, 99);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 99);
        scheduler_stop_all(&s);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 0);
    }

    /* Reading a node's value before it has ever executed on this
     * execution path (e.g. a consumer racing a producer on a separate,
     * never-triggered branch) is the documented default: 0/falsy, not
     * garbage -- scheduler_init()'s blanket memset covers this even
     * without ever calling scheduler_start(). */
    {
        Graph g; Scheduler s;
        mock_hal_reset();
        build_graph(&g, 2, 55);
        scheduler_init(&s, &g);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 0); /* never ran */
        TF_CHECK(r, scheduler_get_node_value(&s, 2) == 0); /* END, never produces anyway */
    }
}
