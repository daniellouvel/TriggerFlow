#include "tf_valve_limit.h"
#include "tf_program_compiler.h"
#include "tf_commands.h"
#include "tf_event_log.h"
#include "scheduler.h"
#include "hal.h"
#include "hal_mock.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

/*
 * Limite du nombre de vannes ouvertes ensemble (2026-12-30, firmware 0.3.15).
 * La règle (tf_valve_limit.h) est le code même de la carte ; les registres,
 * les vraies interruptions et le verrou de hal_esp32s3.c ne sont PAS couverts
 * ici : le HAL de test en joue le rôle.
 */

#define START_NODE "{\"id\":1,\"type\":\"START\",\"params\":{}}"
#define DELAY(id, us) "{\"id\":" #id ",\"type\":\"DELAY\",\"params\":{\"duration\":" #us ",\"unit\":\"us\"}}"
#define VALVE(id, name, st) "{\"id\":" #id ",\"type\":\"VALVE\",\"params\":{\"channel\":\"" name "\",\"state\":\"" st "\"}}"
#define PULSE(id, name, us) "{\"id\":" #id ",\"type\":\"VALVE\",\"params\":{\"channel\":\"" name "\",\"state\":\"pulse\",\"duration\":" #us ",\"unit\":\"us\"}}"
#define FLASH(id) "{\"id\":" #id ",\"type\":\"FLASH_TRIGGER\",\"params\":{\"channel\":\"Flash 1\",\"state\":\"pulse\",\"duration\":100,\"unit\":\"us\"}}"
#define EDGE(a, b) "{\"from\":{\"node\":" #a ",\"port\":\"out\"},\"to\":{\"node\":" #b ",\"port\":\"in\"}}"
#define PROGRAM(nodes, edges) "{\"version\":1,\"nodes\":[" nodes "],\"connections\":[" edges "]}"

static NodeIR g_nodes[16];
static Graph g_graph;
static Scheduler g_sched;

static int ch(const char *name) {
    for (int i = 0; i < g_graph.channel_count; i++) {
        if (strcmp(g_graph.channel_names[i], name) == 0) return i;
    }
    return -1;
}

static bool out(const char *name) {
    return mock_hal_get_output((uint16_t)ch(name));
}

static int pulses_on(const char *name) {
    int n = 0;
    for (int p = 0; p < mock_hal_pulse_count(); p++) {
        if (mock_hal_pulse(p)->channel == ch(name)) n++;
    }
    return n;
}

static void add_valves(const Graph *g) {
    for (int i = 0; i < g->channel_count; i++) {
        if (strncmp(g->channel_names[i], "Vanne", 5) == 0) mock_hal_add_valve((uint16_t)i);
    }
}

static bool run(const char *json, uint8_t limit, bool shots) {
    uint16_t start;
    mock_hal_reset();
    tf_log_reset();
    mock_hal_set_shots_enabled(shots);
    if (tf_compile_program(json, strlen(json), g_nodes, 16, &g_graph, &start).status != TF_COMPILE_OK) return false;
    add_valves(&g_graph);
    hal_valve_limit_store(limit);
    scheduler_init(&g_sched, &g_graph);
    scheduler_start(&g_sched, start);
    return true;
}

/* Avance jusqu'à l'échéance ; l'interruption d'abord, le moteur 20 µs après. */
static void advance(uint32_t us, bool isr) {
    mock_hal_advance_time(us);
    if (isr) {
        mock_hal_fire_timer_shots();
        mock_hal_advance_time(20);
    }
    scheduler_on_timer_tick(&g_sched, hal_now_ticks());
}

static int refused_events(const char *name) {
    tf_log_event_t ev[32];
    size_t n = tf_log_peek_recent(ev, 32);
    int found = 0;
    for (size_t i = 0; i < n; i++) {
        if (ev[i].kind == TF_LOG_VALVE_REFUSED && ev[i].channel == ch(name)) found++;
    }
    return found;
}

static void test_rule(TestResult *r) {
    tf_valve_pulse_t p[TF_VALVE_COUNT];
    memset(p, 0, sizeof(p));
    TF_CHECK(r, tf_valve_may_open(0, 0x3E, p, 0, 0));  /* 0 = sans limite */
    TF_CHECK(r, tf_valve_may_open(2, 0x02, p, 0, 0));
    TF_CHECK(r, !tf_valve_may_open(2, 0x06, p, 0, 0));
    TF_CHECK(r, tf_valve_may_open(2, 0x07, p, 0, 0));  /* déjà ouverte : pas de courant en plus */
    TF_CHECK(r, tf_valve_may_open(6, 0x3E, p, 0, 0));

    /* Passage de relais : une impulsion de 5 ms qui finit ne compte plus. */
    p[1] = (tf_valve_pulse_t){ .timed = true, .start = 1000, .width = 5000 };
    TF_CHECK(r, !tf_valve_may_open(1, 0x02, p, 0, 1000 + 4799));
    TF_CHECK(r, tf_valve_may_open(1, 0x02, p, 0, 1000 + 4800));
    TF_CHECK(r, tf_valve_may_open(1, 0x02, p, 0, 1000 + 5010)); /* fin due, broche pas encore redescendue */
    /* Impulsion très courte : comptée au départ malgré le délai de relais. */
    p[1].width = 100;
    TF_CHECK(r, !tf_valve_may_open(1, 0x02, p, 0, 1000));
    TF_CHECK(r, !tf_valve_may_open(1, 0x02, p, 0, 998)); /* front daté juste avant l'ouverture */
    /* Débordement du compteur de microsecondes pendant l'impulsion. */
    p[1] = (tf_valve_pulse_t){ .timed = true, .start = 0xFFFFFF00u, .width = 5000 };
    TF_CHECK(r, !tf_valve_may_open(1, 0x02, p, 0, 100));
    TF_CHECK(r, tf_valve_may_open(1, 0x02, p, 0, 4900));
}

static void test_engine(TestResult *r) {
    /* Trois vannes « on » à la suite, puis un flash. */
    static const char *LEVELS = PROGRAM(
        START_NODE "," VALVE(2, "Vanne 1", "on") "," VALVE(3, "Vanne 2", "on") "," VALVE(4, "Vanne 3", "on") "," FLASH(5),
        EDGE(1, 2) "," EDGE(2, 3) "," EDGE(3, 4) "," EDGE(4, 5));
    TF_CHECK(r, run(LEVELS, 0, false)); /* sans limite : comme avant */
    TF_CHECK(r, mock_hal_open_valve_count() == 3 && g_sched.valves_refused == 0);

    TF_CHECK(r, run(LEVELS, 2, false));
    TF_CHECK(r, out("Vanne 1") && out("Vanne 2") && !out("Vanne 3"));
    TF_CHECK(r, g_sched.valves_refused == 1 && refused_events("Vanne 3") == 1);
    TF_CHECK(r, scheduler_get_node_value(&g_sched, 2) == 1 && scheduler_get_node_value(&g_sched, 3) == 0);
    TF_CHECK(r, pulses_on("Flash 1") == 1); /* la séquence continue */
    scheduler_stop_all(&g_sched);
    TF_CHECK(r, mock_hal_open_valve_count() == 0);
    scheduler_init(&g_sched, &g_graph); /* nouveau START : compteur à zéro */
    TF_CHECK(r, g_sched.valves_refused == 0);

    /* Impulsions en parallèle, et PULSE_OUTPUT nommé sur une vanne. */
    static const char *PULSES = PROGRAM(
        START_NODE "," PULSE(2, "Vanne 1", 5000) "," PULSE(3, "Vanne 2", 5000) ","
        "{\"id\":4,\"type\":\"PULSE_OUTPUT\",\"params\":{\"channel\":\"Vanne 3\",\"duration\":5000,\"unit\":\"us\"}}",
        EDGE(1, 2) "," EDGE(1, 3) "," EDGE(1, 4));
    TF_CHECK(r, run(PULSES, 0, false));
    TF_CHECK(r, mock_hal_pulse_count() == 3);
    TF_CHECK(r, run(PULSES, 1, false));
    TF_CHECK(r, mock_hal_pulse_count() == 1 && mock_hal_open_valve_count() == 1);
    TF_CHECK(r, g_sched.valves_refused == 2);

    /* PWM sur une vanne (programme écrit à la main). */
    static const char *PWM = PROGRAM(
        START_NODE "," VALVE(2, "Vanne 1", "on") ","
        "{\"id\":3,\"type\":\"PWM\",\"params\":{\"channel\":\"Vanne 2\",\"state\":\"on\",\"duty\":50,\"freq\":100}}",
        EDGE(1, 2) "," EDGE(2, 3));
    TF_CHECK(r, run(PWM, 1, false));
    TF_CHECK(r, !mock_hal_pwm_on((uint16_t)ch("Vanne 2")) && g_sched.valves_refused == 1);

    /* L'impulsion refusée garde l'heure de la suite (pulseWait). */
    static const char *WAIT = PROGRAM(
        START_NODE "," VALVE(2, "Vanne 1", "on") ","
        "{\"id\":3,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 2\",\"state\":\"pulse\",\"duration\":5000,\"unit\":\"us\",\"pulseWait\":\"on\"}},"
        FLASH(4),
        EDGE(1, 2) "," EDGE(2, 3) "," EDGE(3, 4));
    TF_CHECK(r, run(WAIT, 1, false));
    TF_CHECK(r, pulses_on("Vanne 2") == 0);
    advance(4999, false);
    TF_CHECK(r, pulses_on("Flash 1") == 0);
    advance(1, false);
    TF_CHECK(r, pulses_on("Flash 1") == 1);
}

static void test_interrupt(TestResult *r) {
    /* Trois vannes et un flash au même DELAY, tirés par l'interruption. */
    static const char *FAN = PROGRAM(
        START_NODE "," DELAY(2, 1000) "," PULSE(3, "Vanne 1", 5000) "," PULSE(4, "Vanne 2", 5000) ","
        VALVE(5, "Vanne 3", "on") "," FLASH(6),
        EDGE(1, 2) "," EDGE(2, 3) "," EDGE(2, 4) "," EDGE(2, 5) "," EDGE(2, 6));
    for (int limit = 0; limit <= 3; limit++) {
        int expected = limit == 0 ? 3 : limit;
        TF_CHECK(r, run(FAN, (uint8_t)limit, true));
        mock_hal_advance_time(1000);
        TF_CHECK(r, mock_hal_fire_timer_shots() == expected + 1);
        TF_CHECK(r, mock_hal_open_valve_count() == expected);
        TF_CHECK(r, pulses_on("Flash 1") == 1);
        mock_hal_advance_time(20);
        scheduler_on_timer_tick(&g_sched, hal_now_ticks());
        TF_CHECK(r, mock_hal_open_valve_count() == expected); /* le moteur n'en ouvre pas une de plus */
        TF_CHECK(r, pulses_on("Flash 1") == 1 && pulses_on("Vanne 1") <= 1 && pulses_on("Vanne 2") <= 1);
        TF_CHECK(r, g_sched.valves_refused == (uint32_t)(3 - expected));
        TF_CHECK(r, mock_hal_armed_shot_count() == 0);
    }

    /* Sur un front d'entrée. */
    static const char *INPUT = PROGRAM(
        START_NODE ",{\"id\":2,\"type\":\"INPUT\",\"params\":{\"channel\":\"IN 1\"}}," PULSE(3, "Vanne 1", 5000) "," PULSE(4, "Vanne 2", 5000),
        EDGE(1, 2) "," EDGE(2, 3) "," EDGE(2, 4));
    TF_CHECK(r, run(INPUT, 1, true));
    TF_CHECK(r, mock_hal_fire_input_shots((uint16_t)ch("IN 1")) == 1);
    scheduler_on_input_event_at(&g_sched, (uint16_t)ch("IN 1"), 0);
    TF_CHECK(r, mock_hal_pulse_count() == 1 && g_sched.valves_refused == 1);

    /* Relais au même instant : Vanne 2 s'ouvre quand Vanne 1 se ferme, même si
     * l'ouverture est câblée avant la fermeture. */
    static const char *SWAP = PROGRAM(
        START_NODE "," VALVE(2, "Vanne 1", "on") "," DELAY(3, 1000) "," VALVE(4, "Vanne 2", "on") "," VALVE(5, "Vanne 1", "off"),
        EDGE(1, 2) "," EDGE(2, 3) "," EDGE(3, 4) "," EDGE(3, 5));
    TF_CHECK(r, run(SWAP, 1, true));
    advance(1000, true);
    TF_CHECK(r, !out("Vanne 1") && out("Vanne 2") && g_sched.valves_refused == 0);

    /* Impulsions qui s'enchaînent sans pause, limite 1, avec et sans interruption. */
    static const char *CHAIN = PROGRAM(
        START_NODE "," DELAY(2, 1000) "," PULSE(3, "Vanne 1", 5000) "," DELAY(4, 5000) "," PULSE(5, "Vanne 2", 5000),
        EDGE(1, 2) "," EDGE(2, 3) "," EDGE(3, 4) "," EDGE(4, 5));
    for (int isr = 0; isr <= 1; isr++) {
        TF_CHECK(r, run(CHAIN, 1, isr != 0));
        if (isr) {
            advance(1000, true);
            advance(4980, true);
        } else {
            advance(1030, false); /* moteur en retard : Vanne 1 ferme après l'heure de Vanne 2 */
            advance(4975, false);
        }
        TF_CHECK(r, pulses_on("Vanne 1") == 1 && pulses_on("Vanne 2") == 1);
        TF_CHECK(r, g_sched.valves_refused == 0);
    }
}

static void test_stop_safe_on(TestResult *r) {
    /* Vanne 1 « ouverte à l'arrêt » (canal lu en premier), Vanne 2 ouverte. */
    static const char *SAFE_ON = PROGRAM(
        START_NODE ",{\"id\":2,\"type\":\"VALVE\",\"params\":{\"channel\":\"Vanne 1\",\"state\":\"off\",\"safeState\":\"on\"}}," VALVE(3, "Vanne 2", "on"),
        EDGE(1, 2) "," EDGE(2, 3));
    TF_CHECK(r, run(SAFE_ON, 1, false));
    TF_CHECK(r, !out("Vanne 1") && out("Vanne 2"));
    scheduler_stop_all(&g_sched);
    TF_CHECK(r, out("Vanne 1") && !out("Vanne 2"));
}

static tf_device_t g_dev;
static char g_reply[1024];

static bool says(const char *command, const char *expected) {
    tf_dispatch_command(&g_dev, command, strlen(command), g_reply, sizeof(g_reply));
    return strstr(g_reply, expected) != NULL;
}

static void test_commands_side(TestResult *r) {
    mock_hal_reset();
    tf_device_init(&g_dev);
    TF_CHECK(r, says("{\"cmd\":\"GET_STATUS\"}", "\"valve_limit\":0,\"valves_refused\":0"));
    TF_CHECK(r, says("{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":2}", "\"ok\":true"));
    TF_CHECK(r, says("{\"cmd\":\"GET_STATUS\"}", "\"valve_limit\":2"));

    /* Valeurs refusées : la limite en place ne bouge pas. */
    static const char *const BAD[] = {
        "{\"cmd\":\"SET_VALVE_LIMIT\"}", "{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":7}",
        "{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":-1}", "{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":1.5}",
        "{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":\"3\"}", "{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":null}",
        "{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":false}",
    };
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        TF_CHECK(r, says(BAD[i], "max must be a whole number from 0 to 6"));
    }
    mock_hal_set_valve_store_ok(false);
    TF_CHECK(r, says("{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":0}", "could not store the valve limit"));
    mock_hal_set_valve_store_ok(true);
    TF_CHECK(r, hal_valve_limit() == 2);

    /* Commande manuelle. */
    TF_CHECK(r, says("{\"cmd\":\"UPLOAD_PROGRAM\",\"program\":" PROGRAM(
        START_NODE ",{\"id\":2,\"type\":\"INPUT\",\"params\":{\"channel\":\"IN 1\"}}," VALVE(3, "Vanne 1", "on") "," VALVE(4, "Vanne 2", "on") "," VALVE(5, "Vanne 3", "on"),
        EDGE(1, 2) "," EDGE(2, 3) "," EDGE(3, 4) "," EDGE(4, 5)) "}", "\"ok\":true"));
    add_valves(&g_dev.graph);
    TF_CHECK(r, says("{\"cmd\":\"SET_OUTPUT\",\"channel\":\"Vanne 1\",\"state\":\"on\"}", "\"ok\":true"));
    TF_CHECK(r, says("{\"cmd\":\"SET_OUTPUT\",\"channel\":\"Vanne 2\",\"state\":\"on\"}", "\"ok\":true"));
    TF_CHECK(r, says("{\"cmd\":\"SET_OUTPUT\",\"channel\":\"Vanne 3\",\"state\":\"on\"}", "too many valves open"));
    TF_CHECK(r, mock_hal_open_valve_count() == 2);
    TF_CHECK(r, says("{\"cmd\":\"SET_OUTPUT\",\"channel\":\"Vanne 1\",\"state\":\"on\"}", "\"ok\":true"));
    TF_CHECK(r, says("{\"cmd\":\"SET_OUTPUT\",\"channel\":\"Vanne 1\",\"state\":\"off\"}", "\"ok\":true"));
    TF_CHECK(r, says("{\"cmd\":\"SET_OUTPUT\",\"channel\":\"Vanne 3\",\"state\":\"on\"}", "\"ok\":true"));

    /* Pas de changement pendant une séquence ; le refus se voit dans l'état et le journal. */
    TF_CHECK(r, says("{\"cmd\":\"START\"}", "\"ok\":true"));
    TF_CHECK(r, says("{\"cmd\":\"SET_VALVE_LIMIT\",\"max\":0}", "sequence active"));
    for (int ci = 0; ci < g_dev.graph.channel_count; ci++) {
        if (strcmp(g_dev.graph.channel_names[ci], "IN 1") == 0) scheduler_on_input_event(&g_dev.scheduler, (uint16_t)ci);
    }
    TF_CHECK(r, says("{\"cmd\":\"GET_STATUS\"}", "\"valve_limit\":2,\"valves_refused\":1}"));
    TF_CHECK(r, says("{\"cmd\":\"PEEK_LOG\"}", "\"kind\":\"valve_refused\",\"channel\":\"Vanne 1\",\"value\":2"));
}

void test_valve_limit(TestResult *r) {
    printf("test_valve_limit\n");
    test_rule(r);
    test_engine(r);
    test_interrupt(r);
    test_stop_safe_on(r);
    test_commands_side(r);
    mock_hal_reset();
}
