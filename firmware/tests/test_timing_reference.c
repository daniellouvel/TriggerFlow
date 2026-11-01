#include "scheduler.h"
#include "block.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * Time reference of a context (2026-11-01, ExecContext.ref_tick) and the
 * 32-bit tick wrap (tf_tick_reached()). Three things the engine got wrong
 * before that date:
 *   - a DELAY counted from whenever the engine woke up, so a late wake-up
 *     (task latency on real hardware) stretched every following DELAY;
 *   - a DELAY after an input counted from the engine's wake-up, not from
 *     the edge timestamp taken in the ISR;
 *   - a DELAY straddling the ~71.6 min wrap of the microsecond counter
 *     ended at once.
 */

#define CH_VALVE 1
#define CH_GATE  2
#define CH_FLASH 3

static NodeIR nodes[5];

/* START -> DELAY 1000 -> VALVE on -> DELAY 1000 -> VALVE off */
static void build_chain(Graph *g) {
    memset(g, 0, sizeof(*g));
    memset(nodes, 0, sizeof(nodes));
    nodes[0] = (NodeIR){ .descriptor = block_registry_find("START"), .out_edges = {1}, .out_edge_count = 1 };
    nodes[1] = (NodeIR){ .descriptor = block_registry_find("DELAY"), .duration_ticks = 1000, .out_edges = {2}, .out_edge_count = 1 };
    nodes[2] = (NodeIR){ .descriptor = block_registry_find("VALVE"), .channel = CH_VALVE, .out_state = 1, .out_edges = {3}, .out_edge_count = 1 };
    nodes[3] = (NodeIR){ .descriptor = block_registry_find("DELAY"), .duration_ticks = 1000, .out_edges = {4}, .out_edge_count = 1 };
    nodes[4] = (NodeIR){ .descriptor = block_registry_find("VALVE"), .channel = CH_VALVE, .out_state = 0, .out_edge_count = 0 };
    g->nodes = nodes;
    g->node_count = 5;
}

/* START -> PHOTOGATE -> DELAY 500 -> FLASH pulse */
static void build_gate(Graph *g) {
    memset(g, 0, sizeof(*g));
    memset(nodes, 0, sizeof(nodes));
    nodes[0] = (NodeIR){ .descriptor = block_registry_find("START"), .out_edges = {1}, .out_edge_count = 1 };
    nodes[1] = (NodeIR){ .descriptor = block_registry_find("PHOTOGATE"), .channel = CH_GATE, .out_edges = {2}, .out_edge_count = 1 };
    nodes[2] = (NodeIR){ .descriptor = block_registry_find("DELAY"), .duration_ticks = 500, .out_edges = {3}, .out_edge_count = 1 };
    nodes[3] = (NodeIR){ .descriptor = block_registry_find("FLASH_TRIGGER"), .channel = CH_FLASH, .duration_ticks = 100,
                         .out_pulse = true, .out_edge_count = 0 };
    g->nodes = nodes;
    g->node_count = 4;
}

void test_timing_reference(TestResult *r) {
    printf("test_timing_reference\n");
    Graph g;
    Scheduler s;

    {
        /* Late wake-up does not stretch the next DELAY. */
        mock_hal_reset();
        build_chain(&g);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        mock_hal_advance_time(1300); /* engine 300 us late for the first deadline (1000) */
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_get_output(CH_VALVE) == true);
        uint32_t next = 0;
        TF_CHECK(r, scheduler_next_wakeup(&s, &next) && next == 2000); /* 1000 + 1000, not 1300 + 1000 */
        mock_hal_advance_time(699); /* t = 1999 */
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_get_output(CH_VALVE) == true);
        mock_hal_advance_time(1); /* t = 2000 */
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_get_output(CH_VALVE) == false);
    }

    {
        /* A DELAY after an input counts from the edge timestamp. */
        mock_hal_reset();
        build_gate(&g);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        mock_hal_advance_time(400);                     /* engine handles the edge at t = 400 ... */
        scheduler_on_input_event_at(&s, CH_GATE, 100);  /* ... that the ISR stamped at t = 100 */
        uint32_t next = 0;
        TF_CHECK(r, scheduler_next_wakeup(&s, &next) && next == 600);
        mock_hal_advance_time(199); /* t = 599 */
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_pulse_count() == 0);
        mock_hal_advance_time(1);   /* t = 600 */
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_pulse_count() == 1);
    }

    {
        /* A DELAY across the 32-bit wrap neither ends early nor hangs. */
        mock_hal_reset();
        mock_hal_advance_time(0xFFFFFF00u); /* 256 us before the wrap */
        build_chain(&g);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);              /* first deadline = 0xFFFFFF00 + 1000 = 0x000002E8 */
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_get_output(CH_VALVE) == false); /* used to fire here at once */
        uint32_t next = 0;
        TF_CHECK(r, scheduler_next_wakeup(&s, &next) && next == 0x000002E8u);
        mock_hal_advance_time(999);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_get_output(CH_VALVE) == false);
        mock_hal_advance_time(1);           /* now past the wrap, exactly at the deadline */
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_get_output(CH_VALVE) == true);
    }
}
