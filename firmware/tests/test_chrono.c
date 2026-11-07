#include "scheduler.h"
#include "block.h"
#include "hal.h"
#include "hal_mock.h"
#include "tf_commands.h"
#include "tf_event_log.h"
#include "test_util.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/*
 * CHRONO, DELAY_CALC and the live trim (2026-11-02): time between two
 * inputs, delay until a measured object reaches a target, and the fine
 * adjustment made while shooting.
 */

#define CH_A     1
#define CH_B     2
#define CH_FLASH 3

static NodeIR nodes[5];

/* START -> CHRONO(A, B, 5 ms max, gates 50 mm) -measured-> DELAY_CALC(200 mm)
 * -> FLASH pulse; CHRONO -timeout-> END */
static void build(Graph *g, uint16_t channel_b, bool fall, int32_t correction) {
    memset(g, 0, sizeof(*g));
    memset(nodes, 0, sizeof(nodes));
    nodes[0] = (NodeIR){ .descriptor = block_registry_find("START"), .out_edges = {1}, .out_edge_count = 1 };
    nodes[1] = (NodeIR){ .descriptor = block_registry_find("CHRONO"), .channel = CH_A, .channel2 = channel_b,
                         .duration_ticks = 5000, .distance_mm = 50, .out_edges = {2, 4}, .out_edge_count = 2 };
    nodes[2] = (NodeIR){ .descriptor = block_registry_find("DELAY_CALC"), .distance_mm = 200, .motion_fall = fall,
                         .correction_us = correction, .value_sources = {1, TF_NO_EDGE, TF_NO_EDGE, TF_NO_EDGE},
                         .value_source_count = 1, .out_edges = {3}, .out_edge_count = 1 };
    nodes[3] = (NodeIR){ .descriptor = block_registry_find("FLASH_TRIGGER"), .channel = CH_FLASH, .duration_ticks = 100,
                         .out_pulse = true, .out_edge_count = 0 };
    nodes[4] = (NodeIR){ .descriptor = block_registry_find("END") };
    g->nodes = nodes;
    g->node_count = 5;
}

static bool log_has(tf_log_kind_t kind, uint16_t node, uint32_t value) {
    tf_log_event_t ev[TF_LOG_CAPACITY];
    size_t n = tf_log_drain(ev, TF_LOG_CAPACITY);
    for (size_t i = 0; i < n; i++) {
        if (ev[i].kind == kind && ev[i].channel == node && ev[i].value == value) return true;
    }
    return false;
}

/* Fires the flash at `t`: one tick before must be too early. */
static bool flash_at(Scheduler *s, uint32_t t) {
    uint32_t next = 0;
    if (!scheduler_next_wakeup(s, &next) || next != t) return false;
    mock_hal_advance_time(t - 1 - hal_now_ticks());
    scheduler_on_timer_tick(s, hal_now_ticks());
    if (mock_hal_pulse_count() != 0) return false;
    mock_hal_advance_time(1);
    scheduler_on_timer_tick(s, hal_now_ticks());
    return mock_hal_pulse_count() == 1;
}

static const char *PROGRAM =
    "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{\"version\":1,\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"CHRONO\",\"params\":{\"channel\":\"Entrée 1\",\"front\":\"rising\","
    "\"channel2\":\"Entrée 2\",\"front2\":\"falling\",\"duration\":20,\"unit\":\"ms\",\"distance\":\"50\"}},"
    "{\"id\":3,\"type\":\"DELAY_CALC\",\"params\":{\"distance\":200,\"motion\":\"fall\",\"correction\":5,\"flash_latency\":40}},"
    "{\"id\":4,\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}},"
    "{\"id\":5,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"ms\"}},"
    "{\"id\":6,\"type\":\"END\",\"params\":{}}],"
    "\"connections\":["
    "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
    "{\"from\":{\"node\":2,\"port\":\"measured\"},\"to\":{\"node\":3,\"port\":\"in\"}},"
    "{\"from\":{\"node\":3,\"port\":\"out\"},\"to\":{\"node\":4,\"port\":\"in\"}},"
    "{\"from\":{\"node\":2,\"port\":\"timeout\"},\"to\":{\"node\":5,\"port\":\"in\"}},"
    "{\"from\":{\"node\":5,\"port\":\"out\"},\"to\":{\"node\":6,\"port\":\"in\"}}]}}";

void test_chrono(TestResult *r) {
    printf("test_chrono\n");
    Graph g;
    Scheduler s;

    {
        /* Constant speed: 50 mm in 250 us is 200 m/s, 200 mm further takes 1000 us. */
        TF_CHECK(r, tf_time_to_target_us(250, 50, 200, false) == 1000);
        TF_CHECK(r, tf_time_to_target_us(0, 50, 200, false) == 0);
        TF_CHECK(r, tf_time_to_target_us(250, 0, 200, false) == 0);
        TF_CHECK(r, tf_time_to_target_us(4000000, 1, 100000, false) == TF_DELAY_CALC_MAX_US);
        /* Falling: 10 mm in 10 ms (1 m/s on average), 200 mm further. The
         * result must satisfy d = v t + g t^2 / 2 with v the speed at the
         * arrival sensor, and be well under the 200 ms a constant speed
         * would give. */
        uint32_t t = tf_time_to_target_us(10000, 10, 200, true);
        double ts = t * 1e-6, v = 1.0 + 9.80665 * 0.01 / 2.0;
        double d = v * ts + 9.80665 * ts * ts / 2.0;
        TF_CHECK(r, fabs(d - 0.2) < 1e-4);
        TF_CHECK(r, t > 115000 && t < 125000);
    }

    {
        /* Pellet: edges stamped at 100 and 350 us, delay from the second edge. */
        mock_hal_reset();
        tf_log_reset();
        build(&g, CH_B, false, 30);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        uint32_t next = 0;
        TF_CHECK(r, !scheduler_next_wakeup(&s, &next)); /* no time limit on the start edge */
        scheduler_on_input_event_at(&s, CH_B, 50);      /* arrival before start: ignored */
        mock_hal_advance_time(120);
        scheduler_on_input_event_at(&s, CH_A, 100);
        TF_CHECK(r, scheduler_next_wakeup(&s, &next) && next == 5100); /* arrival limit */
        mock_hal_advance_time(260);
        scheduler_on_input_event_at(&s, CH_B, 350);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 250);
        TF_CHECK(r, flash_at(&s, 350 + 1000 - 30));
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
    }

    {
        /* The log carries the measure and the computed delay. */
        mock_hal_reset();
        tf_log_reset();
        build(&g, CH_B, false, 0);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        scheduler_on_input_event_at(&s, CH_A, 0);
        scheduler_on_input_event_at(&s, CH_B, 500);
        tf_log_event_t ev[TF_LOG_CAPACITY];
        size_t n = tf_log_drain(ev, TF_LOG_CAPACITY);
        bool measure = false, delay = false;
        for (size_t i = 0; i < n; i++) {
            if (ev[i].kind == TF_LOG_MEASURE && ev[i].channel == 1 && ev[i].value == 500) measure = true;
            if (ev[i].kind == TF_LOG_DELAY_CALC && ev[i].channel == 2 && ev[i].value == 2000) delay = true;
        }
        TF_CHECK(r, measure && delay);
    }

    {
        /* Arrival never comes: "timeout" port at start + 5000, value 0, no flash. */
        mock_hal_reset();
        tf_log_reset();
        build(&g, CH_B, false, 0);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        mock_hal_advance_time(100);
        scheduler_on_input_event_at(&s, CH_A, 100);
        mock_hal_advance_time(4999); /* t = 5099 */
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, scheduler_active_context_count(&s) == 1);
        mock_hal_advance_time(1);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, scheduler_active_context_count(&s) == 0);
        TF_CHECK(r, mock_hal_pulse_count() == 0);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 0);
        TF_CHECK(r, log_has(TF_LOG_MEASURE, 1, 0));
        /* A late arrival after the timeout does nothing. */
        scheduler_on_input_event_at(&s, CH_B, 5200);
        TF_CHECK(r, mock_hal_pulse_count() == 0);
    }

    {
        /* Same input twice: a period. */
        mock_hal_reset();
        build(&g, CH_A, false, 0);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        scheduler_on_input_event_at(&s, CH_A, 100);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 0); /* the first edge only starts it */
        scheduler_on_input_event_at(&s, CH_A, 400);
        TF_CHECK(r, scheduler_get_node_value(&s, 1) == 300);
    }

    {
        /* Correction larger than the travel time: fires at once. */
        mock_hal_reset();
        build(&g, CH_B, false, 5000);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        scheduler_on_input_event_at(&s, CH_A, 0);
        mock_hal_advance_time(250);
        scheduler_on_input_event_at(&s, CH_B, 250);
        scheduler_on_timer_tick(&s, hal_now_ticks());
        TF_CHECK(r, mock_hal_pulse_count() == 1);
    }

    {
        /* Live trim, both ways, on DELAY_CALC and on a plain DELAY. */
        mock_hal_reset();
        build(&g, CH_B, false, 0);
        nodes[2].trim_us = 40;
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        scheduler_on_input_event_at(&s, CH_A, 0);
        scheduler_on_input_event_at(&s, CH_B, 250);
        TF_CHECK(r, flash_at(&s, 250 + 1000 + 40));

        NodeIR chain[3];
        Graph g2;
        memset(&g2, 0, sizeof(g2));
        memset(chain, 0, sizeof(chain));
        chain[0] = (NodeIR){ .descriptor = block_registry_find("START"), .out_edges = {1}, .out_edge_count = 1 };
        chain[1] = (NodeIR){ .descriptor = block_registry_find("DELAY"), .duration_ticks = 1000, .trim_us = -300,
                             .out_edges = {2}, .out_edge_count = 1 };
        chain[2] = (NodeIR){ .descriptor = block_registry_find("FLASH_TRIGGER"), .channel = CH_FLASH,
                             .duration_ticks = 10, .out_pulse = true };
        g2.nodes = chain;
        g2.node_count = 3;
        mock_hal_reset();
        scheduler_init(&s, &g2);
        scheduler_start(&s, 0);
        TF_CHECK(r, flash_at(&s, 700));
        chain[1].trim_us = -5000; /* never below zero */
        mock_hal_reset();
        scheduler_init(&s, &g2);
        scheduler_start(&s, 0);
        uint32_t next = 1;
        TF_CHECK(r, scheduler_next_wakeup(&s, &next) && next == 0);
    }

    {
        /* PAUSE during the arrival wait moves its limit too. */
        mock_hal_reset();
        build(&g, CH_B, false, 0);
        scheduler_init(&s, &g);
        scheduler_start(&s, 0);
        scheduler_on_input_event_at(&s, CH_A, 0);
        mock_hal_advance_time(1000);
        scheduler_pause(&s, hal_now_ticks());
        mock_hal_advance_time(10000);
        scheduler_resume(&s, hal_now_ticks());
        uint32_t next = 0;
        TF_CHECK(r, scheduler_next_wakeup(&s, &next) && next == 15000);
    }

    {
        /* Compiled from the editor's JSON, then trimmed and logged over the protocol. */
        static tf_device_t dev;
        tf_device_init(&dev);
        char resp[512];
        size_t n = tf_dispatch_command(&dev, PROGRAM, strlen(PROGRAM), resp, sizeof(resp));
        TF_CHECK(r, n > 0 && strstr(resp, "\"ok\":true") != NULL);
        const NodeIR *c = &dev.nodes[1], *d = &dev.nodes[2];
        TF_CHECK(r, c->duration_ticks == 20000 && c->distance_mm == 50 && c->channel != c->channel2);
        TF_CHECK(r, dev.graph.channel_is_input[c->channel] && dev.graph.channel_is_input[c->channel2]);
        TF_CHECK(r, !dev.graph.channel_edge_falling[c->channel] && dev.graph.channel_edge_falling[c->channel2]);
        TF_CHECK(r, d->distance_mm == 200 && d->motion_fall && d->correction_us == 45 && d->value_sources[0] == 1);

        const char *trim = "{\"cmd\":\"SET_TRIM\",\"node\":2,\"trim_us\":-25}";
        tf_dispatch_command(&dev, trim, strlen(trim), resp, sizeof(resp));
        TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL && dev.nodes[2].trim_us == -25);
        const char *trim_delay = "{\"cmd\":\"SET_TRIM\",\"node\":4,\"trim_us\":10}";
        tf_dispatch_command(&dev, trim_delay, strlen(trim_delay), resp, sizeof(resp));
        TF_CHECK(r, dev.nodes[4].trim_us == 10);
        const char *trim_bad = "{\"cmd\":\"SET_TRIM\",\"node\":3,\"trim_us\":10}";
        tf_dispatch_command(&dev, trim_bad, strlen(trim_bad), resp, sizeof(resp));
        /* Node 3 est un FLASH_TRIGGER en impulsion : sa correction est la durée de l'impulsion (2026-11-07). */
        TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL && dev.nodes[3].trim_us == 10);
        const char *trim_far = "{\"cmd\":\"SET_TRIM\",\"node\":9,\"trim_us\":10}";
        tf_dispatch_command(&dev, trim_far, strlen(trim_far), resp, sizeof(resp));
        TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);
        /* A new upload forgets every trim. */
        tf_dispatch_command(&dev, PROGRAM, strlen(PROGRAM), resp, sizeof(resp));
        TF_CHECK(r, dev.nodes[2].trim_us == 0 && dev.nodes[4].trim_us == 0);

        tf_log_reset();
        tf_log_push(TF_LOG_MEASURE, 10, 1, 250);
        const char *get_log = "{\"cmd\":\"GET_LOG\"}";
        tf_dispatch_command(&dev, get_log, strlen(get_log), resp, sizeof(resp));
        TF_CHECK(r, strstr(resp, "\"kind\":\"measure\",\"node_index\":1,\"value\":250") != NULL);
    }

    {
        /* DELAY_CALC needs a CHRONO in front of it. */
        static tf_device_t dev;
        tf_device_init(&dev);
        char resp[512];
        const char *bad =
            "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{\"version\":1,\"nodes\":["
            "{\"id\":1,\"type\":\"START\",\"params\":{}},"
            "{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":250}},"
            "{\"id\":3,\"type\":\"DELAY_CALC\",\"params\":{\"distance\":200}}],"
            "\"connections\":["
            "{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
            "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}]}}";
        tf_dispatch_command(&dev, bad, strlen(bad), resp, sizeof(resp));
        TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL && strstr(resp, "CHRONO") != NULL);
    }
}
