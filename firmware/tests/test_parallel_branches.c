#include "scheduler.h"
#include "block.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * The two-valve example (spec §4, second version / docs/08-synchronisation.md
 * §8.3): START fans out into two independent branches with different
 * delays; a WAIT node with in_edge_count == 2 is the explicit join --
 * execution must not continue past it until BOTH branches have arrived,
 * regardless of which one is faster.
 *
 *   START --> VALVE1 ON -> DELAY 20ms -> VALVE1 OFF --\
 *         \-> VALVE2 ON -> DELAY 35ms -> VALVE2 OFF ---> WAIT PHOTOGATE
 *                                                          -> DELAY 8.25ms -> FLASH 100us
 */

#define CH_VALVE1    1
#define CH_VALVE2    2
#define CH_PHOTOGATE 10
#define CH_FLASH     5

static NodeIR nodes[10];

static void build_graph(Graph *g) {
    memset(g, 0, sizeof(*g)); /* Graph now carries channel safe-state arrays too */
    nodes[0] = (NodeIR){ .descriptor = block_registry_find("START"),
                          .out_edges = {1, 2}, .out_edge_count = 2 };
    nodes[1] = (NodeIR){ .descriptor = block_registry_find("VALVE"),
                          .channel = CH_VALVE1, .out_state = 1,
                          .out_edges = {3}, .out_edge_count = 1 };
    nodes[2] = (NodeIR){ .descriptor = block_registry_find("VALVE"),
                          .channel = CH_VALVE2, .out_state = 1,
                          .out_edges = {4}, .out_edge_count = 1 };
    nodes[3] = (NodeIR){ .descriptor = block_registry_find("DELAY"),
                          .duration_ticks = 20000,
                          .out_edges = {5}, .out_edge_count = 1 };
    nodes[4] = (NodeIR){ .descriptor = block_registry_find("DELAY"),
                          .duration_ticks = 35000,
                          .out_edges = {6}, .out_edge_count = 1 };
    nodes[5] = (NodeIR){ .descriptor = block_registry_find("VALVE"),
                          .channel = CH_VALVE1, .out_state = 0,
                          .out_edges = {7}, .out_edge_count = 1 };
    nodes[6] = (NodeIR){ .descriptor = block_registry_find("VALVE"),
                          .channel = CH_VALVE2, .out_state = 0,
                          .out_edges = {7}, .out_edge_count = 1 };
    nodes[7] = (NodeIR){ .descriptor = block_registry_find("PHOTOGATE"),
                          .channel = CH_PHOTOGATE, .in_edge_count = 2,
                          .out_edges = {8}, .out_edge_count = 1 };
    nodes[8] = (NodeIR){ .descriptor = block_registry_find("DELAY"),
                          .duration_ticks = 8250,
                          .out_edges = {9}, .out_edge_count = 1 };
    nodes[9] = (NodeIR){ .descriptor = block_registry_find("FLASH_TRIGGER"),
                          .channel = CH_FLASH, .duration_ticks = 100, .out_pulse = true,
                          /* out_pulse (2026-09-21): see test_linear_sequence.c's identical
                           * comment -- FLASH_TRIGGER is no longer unconditionally a pulse. */
                          .out_edge_count = 0 };
    g->nodes = nodes;
    g->node_count = 10;
}

void test_parallel_branches(TestResult *r) {
    printf("test_parallel_branches\n");
    mock_hal_reset();
    Graph g;
    build_graph(&g);
    Scheduler s;
    scheduler_init(&s, &g);

    scheduler_start(&s, 0);
    TF_CHECK(r, mock_hal_get_output(CH_VALVE1) == true);
    TF_CHECK(r, mock_hal_get_output(CH_VALVE2) == true);
    TF_CHECK(r, scheduler_active_context_count(&s) == 2); /* both branches parked on their DELAY */

    /* Faster branch (20ms) completes first: VALVE1 turns off and the
     * branch arrives at the join alone -- it must be silently consumed,
     * NOT allowed to fall through to WAIT/DELAY/FLASH. */
    mock_hal_advance_time(20000);
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(CH_VALVE1) == false);
    TF_CHECK(r, mock_hal_get_output(CH_VALVE2) == true); /* untouched */
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* the slower branch only */
    TF_CHECK(r, mock_hal_pulse_count() == 0);

    /* Slower branch (35ms) arrives second: this is the one that must
     * proceed past the join. */
    mock_hal_advance_time(15000); /* total elapsed = 35000 */
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(CH_VALVE2) == false);
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* now parked waiting for the photogate */

    scheduler_on_input_event(&s, CH_PHOTOGATE);
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* parked on the 8.25ms DELAY */

    mock_hal_advance_time(8250);
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_pulse_count() == 1);
    TF_CHECK(r, mock_hal_pulse(0)->channel == CH_FLASH);
    TF_CHECK(r, mock_hal_pulse(0)->issued_at_tick == 35000 + 8250);
    TF_CHECK(r, scheduler_active_context_count(&s) == 0);
}
