#include "scheduler.h"
#include "block.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * The basic water-drop example (spec §4, first version):
 *
 *   START -> VALVE1 ON -> DELAY 15ms -> VALVE1 OFF -> WAIT PHOTOGATE1
 *         -> DELAY 8.250ms -> FLASH PULSE 100us
 *
 * 1 tick = 1 microsecond throughout (docs/07-timing-esp32s3.md §7.7 note on
 * the 1 MHz reference resolution used in Espressif's own GPTimer/RMT
 * examples).
 */

#define CH_VALVE1   1
#define CH_PHOTOGATE 10
#define CH_FLASH    5

static NodeIR nodes[7];

static void build_graph(Graph *g) {
    memset(g, 0, sizeof(*g)); /* Graph now carries channel safe-state arrays too */
    nodes[0] = (NodeIR){ .descriptor = block_registry_find("START"),
                          .out_edges = {1}, .out_edge_count = 1 };
    nodes[1] = (NodeIR){ .descriptor = block_registry_find("VALVE"),
                          .channel = CH_VALVE1, .out_state = 1,
                          .out_edges = {2}, .out_edge_count = 1 };
    nodes[2] = (NodeIR){ .descriptor = block_registry_find("DELAY"),
                          .duration_ticks = 15000,
                          .out_edges = {3}, .out_edge_count = 1 };
    nodes[3] = (NodeIR){ .descriptor = block_registry_find("VALVE"),
                          .channel = CH_VALVE1, .out_state = 0,
                          .out_edges = {4}, .out_edge_count = 1 };
    nodes[4] = (NodeIR){ .descriptor = block_registry_find("PHOTOGATE"),
                          .channel = CH_PHOTOGATE,
                          .out_edges = {5}, .out_edge_count = 1 };
    nodes[5] = (NodeIR){ .descriptor = block_registry_find("DELAY"),
                          .duration_ticks = 8250,
                          .out_edges = {6}, .out_edge_count = 1 };
    nodes[6] = (NodeIR){ .descriptor = block_registry_find("FLASH_TRIGGER"),
                          .channel = CH_FLASH, .duration_ticks = 100, .out_pulse = true,
                          /* out_pulse (2026-09-21): FLASH_TRIGGER gained on/off/pulse
                           * settings today (same as VALVE) -- a hand-built NodeIR (never
                           * through tf_program_compiler.c's default-to-pulse fallback for
                           * this type) must set this explicitly now, or exec_digital_output
                           * holds a level instead of firing a pulse. */
                          .out_edge_count = 0 };
    g->nodes = nodes;
    g->node_count = 7;
}

void test_linear_sequence(TestResult *r) {
    printf("test_linear_sequence\n");
    mock_hal_reset();
    Graph g;
    build_graph(&g);
    Scheduler s;
    scheduler_init(&s, &g);

    scheduler_start(&s, 0);
    TF_CHECK(r, mock_hal_get_output(CH_VALVE1) == true);
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* parked on the 15ms DELAY */

    /* Time passes but not enough yet -- nothing should fire early. */
    mock_hal_advance_time(14999);
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(CH_VALVE1) == true);

    mock_hal_advance_time(1); /* now at exactly 15000 ticks */
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(CH_VALVE1) == false); /* VALVE1 OFF fired */
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* now parked waiting for the photogate */

    /* A photogate event on the wrong channel must not wake this context. */
    scheduler_on_input_event(&s, CH_PHOTOGATE + 1);
    TF_CHECK(r, mock_hal_pulse_count() == 0);

    scheduler_on_input_event(&s, CH_PHOTOGATE);
    TF_CHECK(r, scheduler_active_context_count(&s) == 1); /* parked on the 8.25ms DELAY */
    TF_CHECK(r, mock_hal_pulse_count() == 0); /* flash not fired yet */

    mock_hal_advance_time(8250);
    scheduler_on_timer_tick(&s, hal_now_ticks());
    TF_CHECK(r, mock_hal_pulse_count() == 1);
    TF_CHECK(r, mock_hal_pulse(0)->channel == CH_FLASH);
    TF_CHECK(r, mock_hal_pulse(0)->width_ticks == 100);
    TF_CHECK(r, scheduler_active_context_count(&s) == 0); /* branch terminated, no outgoing edge */
}
