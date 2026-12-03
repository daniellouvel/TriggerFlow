#include "tf_program_compiler.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "tf_commands.h"
#include "tf_event_log.h"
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

    /* The journal names each command's block (2026-11-13): node index in
     * channel, value 0 = off, 1 = on. The editor draws the chronogram from it. */
    tf_log_event_t ev[64];
    size_t n = tf_log_drain(ev, 64);
    int off_at_block = 0;
    int on_at_block = 0;
    for (size_t i = 0; i < n; i++) {
        if (ev[i].kind == TF_LOG_PLUG && ev[i].channel == 1 && ev[i].value == 0) off_at_block = 1;
        if (ev[i].kind == TF_LOG_PLUG && ev[i].channel == 3 && ev[i].value == 1) on_at_block = 1;
    }
    TF_CHECK(r, off_at_block == 1);
    TF_CHECK(r, on_at_block == 1);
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

    /* The reply must stay valid JSON: the message quotes "address", so the
     * quotes are escaped (2026-11-13). */
    static tf_device_t dev;
    static char resp[512];
    char cmd[1024];
    tf_device_init(&dev);
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", NO_ADDRESS);
    tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);
    TF_CHECK(r, strstr(resp, "\\\"address\\\"") != NULL);
}

/* PLUG_CONFIG (2026-11-13): the board builds the plug's request paths itself, from
 * checked values only. */
void test_plug_config(TestResult *r) {
    printf("test_plug_config\n");
    static tf_device_t dev;
    static char resp[256];
    static const char *OK_CMD =
        "{\"cmd\":\"PLUG_CONFIG\",\"address\":\"192.168.4.50\",\"driver\":\"shelly_gen1\","
        "\"settings\":{\"led_status_disable\":true,\"led_power_disable\":false,\"default_state\":\"on\"}}";
    mock_hal_reset();
    tf_device_init(&dev);
    tf_dispatch_command(&dev, OK_CMD, strlen(OK_CMD), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
    TF_CHECK(r, mock_hal_plug_http_count() == 2);
    TF_CHECK(r, strcmp(mock_hal_plug_http_path(0), "/settings?led_status_disable=true&led_power_disable=false") == 0);
    TF_CHECK(r, strcmp(mock_hal_plug_http_path(1), "/settings/relay/0?default_state=on") == 0);

    static const char *BAD_DRIVER =
        "{\"cmd\":\"PLUG_CONFIG\",\"address\":\"192.168.4.50\",\"driver\":\"other\",\"settings\":{\"default_state\":\"off\"}}";
    tf_dispatch_command(&dev, BAD_DRIVER, strlen(BAD_DRIVER), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);

    static const char *BAD_STATE =
        "{\"cmd\":\"PLUG_CONFIG\",\"address\":\"192.168.4.50\",\"driver\":\"shelly_gen1\",\"settings\":{\"default_state\":\"auto\"}}";
    tf_dispatch_command(&dev, BAD_STATE, strlen(BAD_STATE), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);

    static const char *BAD_ADDRESS =
        "{\"cmd\":\"PLUG_CONFIG\",\"address\":\"192.168.4.50/x\",\"driver\":\"shelly_gen1\",\"settings\":{\"default_state\":\"off\"}}";
    tf_dispatch_command(&dev, BAD_ADDRESS, strlen(BAD_ADDRESS), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);
    TF_CHECK(r, mock_hal_plug_http_count() == 2);   /* refused requests sent nothing */

    /* A sequence that ended on its own does not block the next upload, even when
     * nobody polled GET_STATUS in between (2026-11-13, found on the real board). */
    static const char *ENDS_ALONE =
        "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}},{\"id\":2,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}";
    char upload[1024];
    snprintf(upload, sizeof(upload), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", ENDS_ALONE);
    tf_dispatch_command(&dev, upload, strlen(upload), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
    static const char *START_CMD = "{\"cmd\":\"START\"}";
    tf_dispatch_command(&dev, START_CMD, strlen(START_CMD), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
    tf_dispatch_command(&dev, upload, strlen(upload), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);

    mock_hal_set_plug_http_ok(false);
    static const char *SILENT =
        "{\"cmd\":\"PLUG_CONFIG\",\"address\":\"192.168.4.50\",\"driver\":\"shelly_gen1\",\"settings\":{\"default_state\":\"off\"}}";
    tf_dispatch_command(&dev, SILENT, strlen(SILENT), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "did not answer") != NULL);
}

/* Plug table in the program, STOP puts the plugs in their stop state, PING_PLUG
 * (2026-11-13). */
void test_plug_table(TestResult *r) {
    printf("test_plug_table\n");
    static const char *WITH_PLUGS =
        "{\"version\":1,\"plugs\":[{\"name\":\"Lampe\",\"address\":\"192.168.4.50\",\"stop\":\"off\"},"
        "{\"name\":\"Chauffage\",\"address\":\"192.168.4.60\"}],"
        "\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}},"
        "{\"id\":2,\"type\":\"DELAY\",\"params\":{\"duration\":5,\"unit\":\"s\"}},{\"id\":3,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}]}";
    NodeIR nodes[8];
    Graph g;
    uint16_t start;
    tf_compile_result_t res = tf_compile_program(WITH_PLUGS, strlen(WITH_PLUGS), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    TF_CHECK(r, g.plug_count == 2);
    TF_CHECK(r, strcmp(g.plugs[0].name, "Lampe") == 0 && g.plugs[0].stop_set && !g.plugs[0].stop_on);
    TF_CHECK(r, !g.plugs[1].stop_set);   /* no stop state given: left alone */

    static const char *BAD_ADDR =
        "{\"version\":1,\"plugs\":[{\"name\":\"X\",\"address\":\"a/b\"}],"
        "\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{}},{\"id\":2,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}";
    res = tf_compile_program(BAD_ADDR, strlen(BAD_ADDR), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_BAD_PLUG);

    static tf_device_t dev;
    static char resp[512];
    char upload[1024];
    mock_hal_reset();
    tf_device_init(&dev);
    snprintf(upload, sizeof(upload), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", WITH_PLUGS);
    tf_dispatch_command(&dev, upload, strlen(upload), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
    static const char *START_CMD = "{\"cmd\":\"START\"}";
    tf_dispatch_command(&dev, START_CMD, strlen(START_CMD), resp, sizeof(resp));
    int before = mock_hal_plug_count();
    static const char *STOP_CMD = "{\"cmd\":\"STOP\"}";
    tf_dispatch_command(&dev, STOP_CMD, strlen(STOP_CMD), resp, sizeof(resp));
    /* Only the plug with a stop state is commanded: Lampe goes off. */
    TF_CHECK(r, mock_hal_plug_count() == before + 1);
    TF_CHECK(r, mock_hal_plug(mock_hal_plug_count() - 1)->on == false);

    static const char *PING =
        "{\"cmd\":\"PING_PLUG\",\"address\":\"192.168.4.50\"}";
    int http_before = mock_hal_plug_http_count();
    tf_dispatch_command(&dev, PING, strlen(PING), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"answered\":true") != NULL);
    TF_CHECK(r, mock_hal_plug_http_count() == http_before + 1);
    TF_CHECK(r, strcmp(mock_hal_plug_http_path(http_before), "/relay/0") == 0);

    /* A plug command that was not acknowledged shows in the journal once (2026-11-13). */
    mock_hal_plug_failure("192.168.4.99");
    static const char *GET_LOG_CMD = "{\"cmd\":\"GET_LOG\"}";
    tf_dispatch_command(&dev, GET_LOG_CMD, strlen(GET_LOG_CMD), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"kind\":\"plug_fail\",\"address\":\"192.168.4.99\"") != NULL);
    tf_dispatch_command(&dev, GET_LOG_CMD, strlen(GET_LOG_CMD), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "plug_fail") == NULL);
}

/* SET_WIFI (2026-11-13): credentials are checked, stored, never echoed back. */
void test_set_wifi(TestResult *r) {
    printf("test_set_wifi\n");
    static tf_device_t dev;
    char resp[256];
    mock_hal_reset();
    tf_device_init(&dev);

    static const char *OK_CMD =
        "{\"cmd\":\"SET_WIFI\",\"ssid\":\"Maison\",\"password\":\"motdepasse\"}";
    tf_dispatch_command(&dev, OK_CMD, strlen(OK_CMD), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
    TF_CHECK(r, strcmp(mock_hal_wifi_ssid(), "Maison") == 0);
    TF_CHECK(r, strcmp(mock_hal_wifi_password(), "motdepasse") == 0);
    TF_CHECK(r, strstr(resp, "motdepasse") == NULL);

    static const char *SHORT_PASS =
        "{\"cmd\":\"SET_WIFI\",\"ssid\":\"Maison\",\"password\":\"court\"}";
    tf_dispatch_command(&dev, SHORT_PASS, strlen(SHORT_PASS), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);
    TF_CHECK(r, strcmp(mock_hal_wifi_password(), "motdepasse") == 0);

    static const char *NO_SSID =
        "{\"cmd\":\"SET_WIFI\",\"password\":\"motdepasse\"}";
    tf_dispatch_command(&dev, NO_SSID, strlen(NO_SSID), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);

    /* The board's own address and mask (2026-11-13): defaults when absent. */
    TF_CHECK(r, strcmp(mock_hal_wifi_ip(), "192.168.4.1") == 0);
    TF_CHECK(r, strcmp(mock_hal_wifi_mask(), "255.255.255.0") == 0);

    static const char *WITH_IP =
        "{\"cmd\":\"SET_WIFI\",\"ssid\":\"Maison\",\"password\":\"motdepasse\","
        "\"ip\":\"10.0.0.1\",\"mask\":\"255.255.0.0\"}";
    tf_dispatch_command(&dev, WITH_IP, strlen(WITH_IP), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
    TF_CHECK(r, strcmp(mock_hal_wifi_ip(), "10.0.0.1") == 0);
    TF_CHECK(r, strcmp(mock_hal_wifi_mask(), "255.255.0.0") == 0);

    /* GET_WIFI reads the name and address back, never the password (2026-11-13). */
    static const char *GET_WIFI_CMD = "{\"cmd\":\"GET_WIFI\"}";
    tf_dispatch_command(&dev, GET_WIFI_CMD, strlen(GET_WIFI_CMD), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ssid\":\"Maison\"") != NULL);
    TF_CHECK(r, strstr(resp, "\"ip\":\"10.0.0.1\"") != NULL);
    TF_CHECK(r, strstr(resp, "\"active\":true") != NULL);
    TF_CHECK(r, strstr(resp, "\"plug_acks\":0") != NULL);
    TF_CHECK(r, strstr(resp, "motdepasse") == NULL);

    static const char *BAD_IP =
        "{\"cmd\":\"SET_WIFI\",\"ssid\":\"Maison\",\"password\":\"motdepasse\",\"ip\":\"10.0.0\"}";
    tf_dispatch_command(&dev, BAD_IP, strlen(BAD_IP), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);
    TF_CHECK(r, strcmp(mock_hal_wifi_ip(), "10.0.0.1") == 0);

    static const char *BAD_MASK =
        "{\"cmd\":\"SET_WIFI\",\"ssid\":\"Maison\",\"password\":\"motdepasse\",\"mask\":\"255.255.255.300\"}";
    tf_dispatch_command(&dev, BAD_MASK, strlen(BAD_MASK), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":false") != NULL);
}

/*
 * Shooting mode (2026-12-03): START's "shoot_mode":"on" is
 * kept in Graph.shoot_mode for the board layer; absent means false; a SMART_PLUG
 * block is accepted with it (the board holds its commands while the Wi-Fi is
 * off), and a value other than "on"/"off" is refused.
 */
void test_shoot_mode(TestResult *r) {
    printf("test_shoot_mode\n");
    static const char *ON =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{\"shoot_mode\":\"on\"}},{\"id\":2,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}";
    static const char *OFF =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{\"shoot_mode\":\"off\"}},{\"id\":2,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}";
    static const char *ABSENT =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{}},{\"id\":2,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}";
    static const char *BAD =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{\"shoot_mode\":true}},{\"id\":2,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}";
    static const char *WITH_PLUG =
        "{\"version\":1,\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{\"shoot_mode\":\"on\"}},"
        "{\"id\":2,\"type\":\"SMART_PLUG\",\"params\":{\"address\":\"192.168.1.50\",\"action\":\"on\"}},"
        "{\"id\":3,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}},"
        "{\"from\":{\"node\":2,\"port\":\"out\"},\"to\":{\"node\":3,\"port\":\"in\"}}]}";
    /* With the plug table too (stop states). */
    static const char *WITH_TABLE =
        "{\"version\":1,\"plugs\":[{\"name\":\"Lampe\",\"address\":\"192.168.1.50\",\"stop\":\"off\"}],\"nodes\":["
        "{\"id\":1,\"type\":\"START\",\"params\":{\"shoot_mode\":\"on\"}},{\"id\":2,\"type\":\"END\",\"params\":{}}],"
        "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}";

    NodeIR nodes[8];
    Graph g;
    uint16_t start;
    tf_compile_result_t res = tf_compile_program(ON, strlen(ON), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    TF_CHECK(r, g.shoot_mode == true);
    TF_CHECK(r, g.shoot_max_min == TF_SHOOT_DEFAULT_MIN);
    res = tf_compile_program(OFF, strlen(OFF), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    TF_CHECK(r, g.shoot_mode == false);
    res = tf_compile_program(ABSENT, strlen(ABSENT), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    TF_CHECK(r, g.shoot_mode == false);
    res = tf_compile_program(BAD, strlen(BAD), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_BAD_SHOOT_MODE);
    TF_CHECK(r, res.node_index == 0);
    res = tf_compile_program(WITH_PLUG, strlen(WITH_PLUG), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    TF_CHECK(r, g.shoot_mode == true);
    TF_CHECK(r, nodes[1].plug_on == true);
    res = tf_compile_program(WITH_TABLE, strlen(WITH_TABLE), nodes, 8, &g, &start);
    TF_CHECK(r, res.status == TF_COMPILE_OK);
    TF_CHECK(r, g.shoot_mode == true);
    TF_CHECK(r, g.plug_count == 1);

    /* Longest Wi-Fi cut: whole minutes, 0 (no limit) to 1440. */
    static const char *const MAX_OK[] = { "0", "30", "1440" };
    static const uint16_t MAX_VAL[] = { 0, 30, 1440 };
    for (int k = 0; k < 3; k++) {
        char js[512];
        snprintf(js, sizeof(js),
                 "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{\"shoot_mode\":\"on\",\"shoot_max_min\":%s}},"
                 "{\"id\":2,\"type\":\"END\",\"params\":{}}],"
                 "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}", MAX_OK[k]);
        res = tf_compile_program(js, strlen(js), nodes, 8, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_OK);
        TF_CHECK(r, g.shoot_max_min == MAX_VAL[k]);
    }
    static const char *const MAX_BAD[] = { "-1", "1441", "2.5" };
    for (int k = 0; k < 3; k++) {
        char js[512];
        snprintf(js, sizeof(js),
                 "{\"version\":1,\"nodes\":[{\"id\":1,\"type\":\"START\",\"params\":{\"shoot_mode\":\"on\",\"shoot_max_min\":%s}},"
                 "{\"id\":2,\"type\":\"END\",\"params\":{}}],"
                 "\"connections\":[{\"from\":{\"node\":1,\"port\":\"out\"},\"to\":{\"node\":2,\"port\":\"in\"}}]}", MAX_BAD[k]);
        res = tf_compile_program(js, strlen(js), nodes, 8, &g, &start);
        TF_CHECK(r, res.status == TF_COMPILE_BAD_SHOOT_MODE);
    }

    /* GET_STATUS reports the loaded program's shooting mode, so the phone page
     * can warn before START. */
    static tf_device_t dev;
    tf_device_init(&dev);
    char cmd[1024];
    char resp[512];
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", ON);
    tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"ok\":true") != NULL);
    static const char status_cmd[] = "{\"cmd\":\"GET_STATUS\"}";
    tf_dispatch_command(&dev, status_cmd, sizeof(status_cmd) - 1, resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "\"shoot_mode\":true,\"shoot_max_min\":5") != NULL);
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":%s}", ABSENT);
    tf_dispatch_command(&dev, cmd, strlen(cmd), resp, sizeof(resp));
    tf_dispatch_command(&dev, status_cmd, sizeof(status_cmd) - 1, resp, sizeof(resp));
    TF_CHECK(r, strstr(resp, "shoot_mode") == NULL);
}
