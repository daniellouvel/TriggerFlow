#include "tf_commands.h"
#include "tf_program_compiler.h"
#include "tf_event_log.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * Defences added 2026-11-12, each against something the firmware used to
 * accept in silence:
 *  - UPLOAD_PROGRAM during a sequence (the compile wrote over the tables
 *    the running sequence and STOP rely on);
 *  - START during a sequence (outputs stayed where the interrupted run
 *    had left them);
 *  - a duration that is negative or too long for the 32-bit tick compare;
 *  - a block with no "channel" (it fell back to channel 0);
 *  - a number sent as a string (read as 0);
 *  - more parallel branches than the scheduler has contexts (the branch
 *    was dropped);
 *  - journal entries overwritten before GET_LOG read them.
 */

#define C(from, port, to) \
    "{\"from\":{\"node\":" #from ",\"port\":\"" port "\"},\"to\":{\"node\":" #to ",\"port\":\"in\"}}"

static char g_resp[4096];
static char g_cmd[8192];

static const char *send(tf_device_t *dev, const char *cmd) {
    g_resp[0] = '\0';
    tf_dispatch_command(dev, cmd, strlen(cmd), g_resp, sizeof(g_resp));
    return g_resp;
}

static const char *upload(tf_device_t *dev, const char *program) {
    snprintf(g_cmd, sizeof(g_cmd), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", program);
    return send(dev, g_cmd);
}

static bool ok(const char *resp) {
    return strstr(resp, "\"ok\":true") != NULL;
}

static tf_compile_status_t compile(const char *program, NodeIR *nodes) {
    Graph g;
    uint16_t start = 0;
    return tf_compile_program(program, strlen(program), nodes, TF_MAX_NODES, &g, &start).status;
}

/* START -> VALVE A on -> DELAY 1 s -> VALVE B on -> DELAY 10 s. */
static const char *TWO_VALVES =
    "{\"version\":1,\"nodes\":["
    "{\"id\":1,\"type\":\"START\",\"params\":{}},"
    "{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"A\",\"state\":\"on\"}},"
    "{\"id\":3,\"type\":\"DELAY\",\"params\":{\"duration\":1,\"unit\":\"s\"}},"
    "{\"id\":4,\"type\":\"VALVE\",\"params\":{\"channel\":\"B\",\"state\":\"on\"}},"
    "{\"id\":5,\"type\":\"DELAY\",\"params\":{\"duration\":10,\"unit\":\"s\"}},"
    "{\"id\":6,\"type\":\"END\",\"params\":{}}"
    "],\"connections\":["
    C(1, "out", 2) "," C(2, "out", 3) "," C(3, "out", 4) "," C(4, "out", 5) "," C(5, "out", 6)
    "]}";

static const char *program_with_node(const char *node_json) {
    static char buf[1024];
    snprintf(buf, sizeof(buf),
             "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}},%s],"
             "\"connections\":[" C(1, "out", 2) "]}",
             node_json);
    return buf;
}

void test_hardening(TestResult *r) {
    printf("test_hardening\n");
    static tf_device_t dev;
    static NodeIR nodes[TF_MAX_NODES];

    /* ---- UPLOAD_PROGRAM and START during a sequence ---- */
    mock_hal_reset();
    tf_device_init(&dev);
    TF_CHECK(r, ok(upload(&dev, TWO_VALVES)));
    TF_CHECK(r, ok(send(&dev, "{\"cmd\":\"START\"}")));
    mock_hal_advance_time(1000000);
    scheduler_on_timer_tick(&dev.scheduler, hal_now_ticks());
    TF_CHECK(r, mock_hal_get_output(0) && mock_hal_get_output(1)); /* A and B open */

    const char *resp = upload(&dev, TWO_VALVES);
    TF_CHECK(r, !ok(resp) && strstr(resp, "sequence active") != NULL);
    TF_CHECK(r, dev.program_loaded && dev.state == TF_ENGINE_RUNNING); /* untouched */

    /* Restart: B, opened later in the run, is back to its safe state. */
    TF_CHECK(r, ok(send(&dev, "{\"cmd\":\"START\"}")));
    TF_CHECK(r, mock_hal_get_output(0) && !mock_hal_get_output(1));
    TF_CHECK(r, scheduler_active_context_count(&dev.scheduler) == 1);

    send(&dev, "{\"cmd\":\"PAUSE\"}");
    TF_CHECK(r, !ok(upload(&dev, TWO_VALVES))); /* paused is still a sequence */
    TF_CHECK(r, ok(send(&dev, "{\"cmd\":\"STOP\"}")));
    TF_CHECK(r, !mock_hal_get_output(0) && !mock_hal_get_output(1));
    TF_CHECK(r, ok(upload(&dev, TWO_VALVES))); /* accepted once stopped */

    /* ---- durations ---- */
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":-5,\"unit\":\"ms\"}}"), nodes)
                    == TF_COMPILE_BAD_DURATION);
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":2400,\"unit\":\"s\"}}"), nodes)
                    == TF_COMPILE_BAD_DURATION);
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":1800,\"unit\":\"s\"}}"), nodes)
                    == TF_COMPILE_OK);
    TF_CHECK(r, nodes[1].duration_ticks == TF_MAX_WAIT_US);
    /* Rounded to the nearest microsecond, not cut: 2.6 us is 3, not 2. */
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":2.6,\"unit\":\"us\"}}"), nodes)
                    == TF_COMPILE_OK);
    TF_CHECK(r, nodes[1].duration_ticks == 3);

    /* ---- missing channel ---- */
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"VALVE\",\"params\":{\"state\":\"on\"}}"), nodes)
                    == TF_COMPILE_MISSING_CHANNEL);
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"INPUT\",\"params\":{}}"), nodes)
                    == TF_COMPILE_MISSING_CHANNEL);
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"CHRONO\",\"params\":{\"channel\":\"E1\"}}"), nodes)
                    == TF_COMPILE_MISSING_CHANNEL);
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"capture_digital\"}}"), nodes)
                    == TF_COMPILE_MISSING_CHANNEL);
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":4}}"), nodes)
                    == TF_COMPILE_OK);

    /* ---- numbers sent as strings ---- */
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"LOOP\",\"params\":{\"count\":\"3\"}}"), nodes)
                    == TF_COMPILE_OK);
    TF_CHECK(r, nodes[1].repeat_count == 3);
    TF_CHECK(r, compile(program_with_node("{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":\"20\",\"unit\":\"ms\"}}"), nodes)
                    == TF_COMPILE_OK);
    TF_CHECK(r, nodes[1].duration_ticks == 20000);

    /* ---- more branches than contexts ----
     * START fans out to four VARIABLEs; each fans out to four more blocks,
     * all of them 1 s DELAYs except one VARIABLE that fans out to two
     * DELAYs: 17 waits at once for 16 contexts. */
    {
        static char prog[8192];
        size_t n = 0;
        int id = 6;
        n += (size_t)snprintf(prog + n, sizeof(prog) - n, "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}}");
        for (int v = 2; v <= 5; v++) {
            n += (size_t)snprintf(prog + n, sizeof(prog) - n,
                                  ",{\"id\":%d,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}}", v);
        }
        /* ids 6..21: sixteen children; id 6 is the extra VARIABLE, the rest DELAYs. ids 22, 23: its two DELAYs. */
        n += (size_t)snprintf(prog + n, sizeof(prog) - n,
                              ",{\"id\":6,\"type\":\"VARIABLE\",\"params\":{\"mode\":\"constant\",\"value\":1}}");
        for (id = 7; id <= 23; id++) {
            n += (size_t)snprintf(prog + n, sizeof(prog) - n,
                                  ",{\"id\":%d,\"type\":\"DELAY\",\"params\":{\"duration\":1,\"unit\":\"s\"}}", id);
        }
        n += (size_t)snprintf(prog + n, sizeof(prog) - n, "],\"connections\":[");
        bool first = true;
        for (int v = 2; v <= 5; v++) {
            n += (size_t)snprintf(prog + n, sizeof(prog) - n,
                                  "%s{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":%d,\"port\":\"in\"}}", first ? "" : ",", v);
            first = false;
            for (int k = 0; k < 4; k++) {
                n += (size_t)snprintf(prog + n, sizeof(prog) - n,
                                      ",{\"from\":{\"node\":%d,\"port\":\"out\"},\"to\":{\"node\":%d,\"port\":\"in\"}}",
                                      v, 6 + (v - 2) * 4 + k);
            }
        }
        n += (size_t)snprintf(prog + n, sizeof(prog) - n,
                              ",{\"from\":{\"node\":6,\"port\":\"out\"},\"to\":{\"node\":22,\"port\":\"in\"}}"
                              ",{\"from\":{\"node\":6,\"port\":\"out\"},\"to\":{\"node\":23,\"port\":\"in\"}}]}");

        mock_hal_reset();
        tf_device_init(&dev);
        TF_CHECK(r, ok(upload(&dev, prog)));
        TF_CHECK(r, ok(send(&dev, "{\"cmd\":\"START\"}")));
        /* Stopped at once, without waiting for a GET_STATUS (2026-12-30). */
        TF_CHECK(r, dev.scheduler.fault == TF_FAULT_BRANCHES);
        TF_CHECK(r, scheduler_active_context_count(&dev.scheduler) == 0);
        resp = send(&dev, "{\"cmd\":\"GET_STATUS\"}");
        TF_CHECK(r, strstr(resp, "\"state\":\"ERROR\"") != NULL && strstr(resp, "\"fault\":\"branches\"") != NULL);
        TF_CHECK(r, scheduler_active_context_count(&dev.scheduler) == 0); /* stopped */
        /* The fault stays visible until the next START or upload. */
        TF_CHECK(r, strstr(send(&dev, "{\"cmd\":\"GET_STATUS\"}"), "\"fault\":\"branches\"") != NULL);
        TF_CHECK(r, ok(upload(&dev, TWO_VALVES)));
        TF_CHECK(r, strstr(send(&dev, "{\"cmd\":\"GET_STATUS\"}"), "fault") == NULL);
    }

    /* ---- journal overrun reported once ---- */
    tf_log_reset();
    for (uint32_t i = 0; i < TF_LOG_CAPACITY + 3; i++) tf_log_push(TF_LOG_PULSE, i, 0, 0);
    TF_CHECK(r, strstr(send(&dev, "{\"cmd\":\"GET_LOG\"}"), "\"dropped\":3") != NULL);
    TF_CHECK(r, strstr(send(&dev, "{\"cmd\":\"GET_LOG\"}"), "dropped") == NULL);
    tf_log_reset();
}
