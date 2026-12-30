#include "tf_commands.h"
#include "tf_program_compiler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * 2026-12-30: the board stops by itself a sequence it cannot run, and a smart
 * plug request never holds the engine.
 *  - LOOP "count" outside 0..65534 is refused (65535 never ended, 100000 ran
 *    34464 times);
 *  - a LOOP that never really waits is stopped (TF_BURST_MAX_STEPS), outputs
 *    at their safe state, STOP and START usable afterwards;
 *  - PING_PLUG / PLUG_CONFIG: HTTP sent with the engine lock released, refused
 *    during a sequence.
 */

#define C(from, port, to) \
    "{\"from\":{\"node\":" #from ",\"port\":\"" port "\"},\"to\":{\"node\":" #to ",\"port\":\"in\"}}"

static tf_device_t dev;
static char g_resp[4096];
static char g_cmd[4096];

static const char *send(const char *cmd) {
    g_resp[0] = '\0';
    tf_dispatch_command(&dev, cmd, strlen(cmd), g_resp, sizeof(g_resp));
    return g_resp;
}

static bool has(const char *resp, const char *text) {
    return strstr(resp, text) != NULL;
}

/* START -> VALVE on -> LOOP(count) -continue-> DELAY(us) -> back, -done-> END */
static const char *upload_loop(const char *count, unsigned delay_us) {
    snprintf(g_cmd, sizeof(g_cmd),
             "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{\"version\":1,\"nodes\":["
             "{\"id\":1,\"type\":\"START\",\"params\":{}},"
             "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"on\"}},"
             "{\"id\":3,\"type\":\"LOOP\",\"params\":{\"count\":%s}},"
             "{\"id\":4,\"type\":\"DELAY\",\"params\":{\"duration\":%u,\"unit\":\"us\"}},"
             "{\"id\":5,\"type\":\"END\",\"params\":{}}],\"connections\":["
             C(1, "out", 2) "," C(2, "out", 3) "," C(3, "continue", 4) "," C(4, "out", 3) "," C(3, "done", 5) "]}}",
             count, delay_us);
    return send(g_cmd);
}

/* LOOP -> LOOP with no wait at all: 65534 x 65534 passes. */
static const char *NESTED =
    "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":{\"version\":1,\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"on\"}},"
    "{\"id\":3,\"type\":\"LOOP\",\"params\":{\"count\":65534}},"
    "{\"id\":4,\"type\":\"LOOP\",\"params\":{\"count\":65534}},"
    "{\"id\":5,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}},"
    "{\"id\":6,\"type\":\"END\",\"params\":{}}],\"connections\":["
    C(1, "out", 2) "," C(2, "out", 3) "," C(3, "continue", 4) "," C(4, "continue", 5) "," C(5, "out", 4) ","
    C(4, "done", 3) "," C(3, "done", 6) "]}}";

/* What main.c does after every event: catch up while the deadline is past. */
static void catch_up(void) {
    uint32_t next;
    while (scheduler_next_wakeup(&dev.scheduler, &next) && (int32_t)(next - hal_now_ticks()) <= 0) {
        scheduler_catch_up(&dev.scheduler, hal_now_ticks());
    }
}

static int s_lock_depth;
static int s_lock_at_http;
static void lock(void *ctx) { (void)ctx; s_lock_depth++; }
static void unlock(void *ctx) { (void)ctx; s_lock_depth--; }
static void on_http(void) { s_lock_at_http = s_lock_depth; }

void test_self_stop(TestResult *r) {
    printf("test_self_stop\n");
    mock_hal_reset();
    tf_device_init(&dev);

    /* ---- count ---- */
    TF_CHECK(r, has(upload_loop("65535", 1000), "LOOP \\\"count\\\" must be"));
    TF_CHECK(r, has(g_resp, "\"node_index\":2"));
    TF_CHECK(r, has(upload_loop("100000", 1000), "\"ok\":false"));
    TF_CHECK(r, has(upload_loop("-1", 1000), "\"ok\":false"));
    TF_CHECK(r, has(upload_loop("2.5", 1000), "\"ok\":false"));
    TF_CHECK(r, has(upload_loop("65534", 1000), "\"ok\":true"));
    TF_CHECK(r, dev.nodes[2].repeat_count == 65534);

    /* ---- no wait at all: START itself must come back ---- */
    TF_CHECK(r, has(send(NESTED), "\"ok\":true"));
    TF_CHECK(r, has(send("{\"cmd\":\"START\"}"), "\"ok\":true"));
    TF_CHECK(r, scheduler_active_context_count(&dev.scheduler) == 0);
    TF_CHECK(r, !hal_digital_read(0)); /* the valve is closed, nobody asked */
    TF_CHECK(r, has(send("{\"cmd\":\"PAUSE\"}"), "not running"));
    TF_CHECK(r, has(send("{\"cmd\":\"GET_STATUS\"}"), "\"state\":\"ERROR\"") && has(g_resp, "\"fault\":\"loop\""));
    TF_CHECK(r, has(send("{\"cmd\":\"STOP\"}"), "\"ok\":true"));

    /* ---- a delay of 0: every deadline is already past ---- */
    TF_CHECK(r, has(upload_loop("65534", 0), "\"ok\":true"));
    send("{\"cmd\":\"START\"}");
    catch_up();
    TF_CHECK(r, has(send("{\"cmd\":\"GET_STATUS\"}"), "\"fault\":\"loop\""));
    TF_CHECK(r, !hal_digital_read(0));

    /* ---- a long loop with a real delay is left alone ---- */
    TF_CHECK(r, has(upload_loop("20000", 100), "\"ok\":true"));
    send("{\"cmd\":\"START\"}");
    int passes = 0;
    uint32_t next;
    while (passes < 30000 && scheduler_next_wakeup(&dev.scheduler, &next)) {
        mock_hal_advance_time(next - hal_now_ticks());
        scheduler_on_timer_tick(&dev.scheduler, hal_now_ticks());
        catch_up();
        passes++;
    }
    TF_CHECK(r, passes == 20000);
    TF_CHECK(r, has(send("{\"cmd\":\"GET_STATUS\"}"), "\"state\":\"IDLE\"") && !has(g_resp, "fault"));

    /* ---- plug requests ---- */
    dev.engine_lock = lock;
    dev.engine_unlock = unlock;
    mock_hal_set_plug_http_hook(on_http);
    static const char *PING = "{\"cmd\":\"PING_PLUG\",\"address\":\"192.168.4.50\"}";
    static const char *CONFIG =
        "{\"cmd\":\"PLUG_CONFIG\",\"address\":\"192.168.4.50\",\"driver\":\"shelly_gen1\",\"settings\":{\"default_state\":\"off\"}}";
    s_lock_at_http = -1;
    TF_CHECK(r, has(send(PING), "\"answered\":true"));
    TF_CHECK(r, s_lock_at_http == 0);
    s_lock_at_http = -1;
    TF_CHECK(r, has(send(CONFIG), "\"ok\":true"));
    TF_CHECK(r, s_lock_at_http == 0);
    TF_CHECK(r, has(upload_loop("3", 1000), "\"ok\":true"));
    send("{\"cmd\":\"START\"}");
    int before = mock_hal_plug_http_count();
    TF_CHECK(r, has(send(PING), "sequence active"));
    TF_CHECK(r, has(send(CONFIG), "sequence active"));
    send("{\"cmd\":\"PAUSE\"}");
    TF_CHECK(r, has(send(PING), "sequence active"));
    TF_CHECK(r, mock_hal_plug_http_count() == before);
    send("{\"cmd\":\"STOP\"}");
    TF_CHECK(r, has(send(PING), "\"answered\":true"));
    TF_CHECK(r, s_lock_depth == 0);
    mock_hal_set_plug_http_hook(NULL);
    mock_hal_reset();
}
