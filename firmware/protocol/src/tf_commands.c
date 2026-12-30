#include "tf_commands.h"
#include "tf_version.h"
#include "tf_json.h"
#include "tf_event_log.h"
#include "hal.h"
#include "tf_valve_limit.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

/* Must be large enough to hold the outer {"cmd":...} envelope AND, for
 * UPLOAD_PROGRAM, the entire embedded program object -- this parse walks
 * the whole payload once just to find "cmd" and "program"'s span. */
#define TF_CMD_MAX_TOKENS 1600 /* was 1100: an 8 KB program with editor positions runs to ~1500 tokens (2026-11-01) */
#define TF_LOG_DRAIN_MAX 32

void tf_device_set_update_io(tf_device_t *dev, const tf_update_io_t *io) {
    dev->update_io = *io;
    dev->update_io_set = true;
}

void tf_device_init(tf_device_t *dev) {
    memset(dev, 0, sizeof(*dev));
    dev->state = TF_ENGINE_IDLE;
    dev->program_loaded = false;
    dev->needs_sync = true;
}

/* A plug address: an IP or a local name, nothing that could change the request
 * path (2026-11-13, PLUG_CONFIG). Same rule as the HAL's plug_address_ok(). */
static bool tf_plug_address_ok(const char *text) {
    if (text[0] == '\0') return false;
    for (const char *p = text; *p != '\0'; p++) {
        bool ok = (*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') ||
                  (*p >= 'A' && *p <= 'Z') || *p == '.' || *p == '-';
        if (!ok) return false;
    }
    return true;
}

/* A sequence that finished on its own (last context ran off the end) is IDLE,
 * not RUNNING. Nothing sets that when it happens, so every check that depends on
 * the state refreshes it first (2026-11-13): before this, an upload right after
 * such a sequence was refused as "sequence active" until someone polled GET_STATUS. */
static void refresh_engine_state(tf_device_t *dev) {
    if (dev->scheduler.fault != TF_FAULT_NONE) {
        /* The scheduler stopped the sequence itself, outputs already at their
         * safe state (2026-12-30): keep the reason until the next START. */
        dev->state = TF_ENGINE_ERROR;
        dev->fault = dev->scheduler.fault == TF_FAULT_LOOP ? "loop" : "branches";
        dev->scheduler.fault = TF_FAULT_NONE;
    }
    if (dev->state == TF_ENGINE_RUNNING && scheduler_active_context_count(&dev->scheduler) == 0) {
        dev->state = TF_ENGINE_IDLE;
    }
}

/* STOP puts each plug of the program in its stop state (2026-11-13). Commands are
 * queued for the plug task, never waited for, so STOP cannot stall on a plug. */
static void put_plugs_to_stop_state(tf_device_t *dev) {
    for (int i = 0; i < dev->graph.plug_count; i++) {
        const TfPlug *plug = &dev->graph.plugs[i];
        if (plug->stop_set) {
            hal_plug_set(plug->address, plug->stop_on);
        }
    }
}

/* JSON true / false: 1, 0, or -1 when the token is neither. */
static int tf_json_bool(const char *js, const tf_json_token_t *tok) {
    size_t len = (size_t)(tok->end - tok->start);
    if (len == 4 && strncmp(js + tok->start, "true", 4) == 0) return 1;
    if (len == 5 && strncmp(js + tok->start, "false", 5) == 0) return 0;
    return -1;
}

/* A dotted IPv4 address or mask, "a.b.c.d" with four numbers from 0 to 255
 * (2026-11-13, SET_WIFI). Anything else is refused, so it never reaches the HAL. */
static bool tf_ipv4_ok(const char *text) {
    int parts = 0;
    int value = -1;
    for (const char *p = text;; p++) {
        if (*p >= '0' && *p <= '9') {
            value = (value < 0 ? 0 : value * 10) + (*p - '0');
            if (value > 255) return false;
        } else if (*p == '.' || *p == '\0') {
            if (value < 0) return false;
            parts++;
            value = -1;
            if (*p == '\0') break;
        } else {
            return false;
        }
    }
    return parts == 4;
}

static size_t respond(char *out, size_t cap, const char *json) {
    size_t len = strlen(json);
    if (len + 1 > cap) return 0;
    memcpy(out, json, len + 1);
    return len;
}

/* Small bounds-checked string builder, for the two responses
 * (GET_INPUTS, GET_LOG) whose shape depends on how many channels/events
 * there are -- everything else is a fixed-shape snprintf. Silently stops
 * appending once `cap` is reached rather than overflowing; a truncated
 * response is still valid-enough JSON as long as callers only append
 * complete key/value pairs at a time (true for both current callers). */
typedef struct {
    char *buf;
    size_t cap;
    size_t len;
} tf_strbuf_t;

static void sb_init(tf_strbuf_t *sb, char *buf, size_t cap) {
    sb->buf = buf;
    sb->cap = cap;
    sb->len = 0;
    if (cap > 0) buf[0] = '\0';
}

static void sb_append(tf_strbuf_t *sb, const char *fmt, ...) {
    if (sb->len + 1 >= sb->cap) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(sb->buf + sb->len, sb->cap - sb->len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t written = (size_t)n < (sb->cap - sb->len) ? (size_t)n : (sb->cap - sb->len - 1);
        sb->len += written;
    }
}

static int find_channel_by_name(const Graph *g, const char *name) {
    for (int i = 0; i < g->channel_count; i++) {
        if (strcmp(g->channel_names[i], name) == 0) return i;
    }
    return -1;
}

/* Optional number / boolean field of the command object, `def` if absent. */
static int field_int(const char *js, const tf_json_token_t *toks, const char *key, int def) {
    int idx = tf_json_object_get(js, toks, 0, key);
    if (idx < 0 || toks[idx].type != TF_JSON_PRIMITIVE) return def;
    return (int)tf_json_number(js, &toks[idx]);
}

static bool field_bool(const char *js, const tf_json_token_t *toks, const char *key, bool def) {
    int idx = tf_json_object_get(js, toks, 0, key);
    if (idx < 0 || toks[idx].type != TF_JSON_PRIMITIVE) return def;
    return js[toks[idx].start] == 't';
}

static void watch_end(tf_device_t *dev) {
    if (dev->watch_input != 0 && dev->input_test != NULL) {
        dev->input_test->end();
    }
    dev->watch_input = 0;
}

/* Common checks and set-up of PROBE_INPUT / WATCH_INPUT: hands the input
 * named in the command over to the test. Returns the 1-based input, or 0
 * after writing the refusal into `out`/`*out_len`. */
static int input_test_begin(tf_device_t *dev, const char *js, const tf_json_token_t *toks,
                            char *out, size_t cap, size_t *out_len) {
    const char *err = NULL;
    int input = field_int(js, toks, "input", 0);
    int gain = field_int(js, toks, "gain", 1);
    if (dev->input_test == NULL) {
        err = "{\"ok\":false,\"error\":\"no adjustable inputs on this board\"}";
    } else if (dev->state == TF_ENGINE_RUNNING || dev->state == TF_ENGINE_PAUSED) {
        err = "{\"ok\":false,\"error\":\"sequence active, stop it first\"}";
    } else if (input < 1 || input > 6) {
        err = "{\"ok\":false,\"error\":\"input must be 1 to 6\"}";
    } else if (gain < 1 || gain > 32) {
        err = "{\"ok\":false,\"error\":\"gain must be 1 to 32\"}";
    }
    if (err == NULL) {
        watch_end(dev);
        if (!dev->input_test->begin(input - 1, (uint8_t)gain, field_bool(js, toks, "pullup", false))) {
            err = "{\"ok\":false,\"error\":\"input not available (no +5V?)\"}";
        }
    }
    if (err != NULL) {
        *out_len = respond(out, cap, err);
        return 0;
    }
    return input;
}

static const char *log_kind_name(tf_log_kind_t k) {
    switch (k) {
        case TF_LOG_START: return "start";
        case TF_LOG_OUTPUT_WRITE: return "output";
        case TF_LOG_PLUG: return "plug";
        case TF_LOG_PULSE: return "pulse";
        case TF_LOG_INPUT_EVENT: return "input";
        case TF_LOG_NODE_EXEC: return "node_exec";
        case TF_LOG_MEASURE: return "measure";
        case TF_LOG_DELAY_CALC: return "delay_calc";
        case TF_LOG_VALVE_REFUSED: return "valve_refused";
        default: return "?";
    }
}

/* Commands that never change the program, the channel bindings, the input
 * settings or the engine state. Anything not listed counts as changing
 * (see tf_device_t.needs_sync): a new command is safe by default. */
static bool is_read_only_cmd(const char *cmd) {
    static const char *const READ_ONLY[] = {
        "CONNECT", "GET_INFO", "GET_STATUS", "DOWNLOAD_PROGRAM",
        "GET_INPUTS", "GET_OUTPUTS", "GET_LOG", "GET_SENSORS", "WATCH_STATUS", "GET_WIFI",
        "PEEK_LOG", "GET_TRIMS", "GET_PLAN",
    };
    for (size_t i = 0; i < sizeof(READ_ONLY) / sizeof(READ_ONLY[0]); i++) {
        if (strcmp(cmd, READ_ONLY[i]) == 0) return true;
    }
    return false;
}

/* Même forme d'événement que GET_LOG (2026-11-14, pour PEEK_LOG) : une liste
 * séparée par des virgules, sans crochets. */
#define PEEK_LOG_MAX 20

static void render_log_events(const tf_device_t *dev, tf_strbuf_t *sb, const tf_log_event_t *events, size_t count) {
    for (size_t i = 0; i < count; i++) {
        if (i > 0) sb_append(sb, ",");
        if (events[i].kind == TF_LOG_NODE_EXEC) {
            sb_append(sb, "{\"tick\":%u,\"kind\":\"node_exec\",\"node_index\":%u}",
                      (unsigned)events[i].tick, (unsigned)events[i].channel);
            continue;
        }
        if (events[i].kind == TF_LOG_MEASURE || events[i].kind == TF_LOG_DELAY_CALC || events[i].kind == TF_LOG_PLUG) {
            sb_append(sb, "{\"tick\":%u,\"kind\":\"%s\",\"node_index\":%u,\"value\":%u}",
                      (unsigned)events[i].tick, log_kind_name(events[i].kind),
                      (unsigned)events[i].channel, (unsigned)events[i].value);
            continue;
        }
        const char *chan_name = events[i].channel < dev->graph.channel_count
                                    ? dev->graph.channel_names[events[i].channel]
                                    : "";
        sb_append(sb, "{\"tick\":%u,\"kind\":\"%s\",\"channel\":\"%s\",\"value\":%u}",
                  (unsigned)events[i].tick, log_kind_name(events[i].kind), chan_name,
                  (unsigned)events[i].value);
    }
}

/* Même règle que SET_TRIM : seuls les délais et les impulsions de vanne ou
 * de flash acceptent un décalage. */
static bool node_accepts_trim(const tf_device_t *dev, uint16_t node) {
    const char *type = dev->nodes[node].descriptor->type_name;
    bool pulse_output = dev->nodes[node].out_pulse &&
                        (strcmp(type, "VALVE") == 0 || strcmp(type, "DIGITAL_OUTPUT") == 0 ||
                         strcmp(type, "FLASH_TRIGGER") == 0 || strcmp(type, "CAMERA_TRIGGER") == 0);
    return strcmp(type, "DELAY") == 0 || strcmp(type, "DELAY_CALC") == 0 || pulse_output;
}

static size_t dispatch_locked(tf_device_t *dev, const char *js, const tf_json_token_t *toks, const char *cmd,
                              char *out_json, size_t out_cap) {
    if (strcmp(cmd, "UPLOAD_PROGRAM") == 0) {
        refresh_engine_state(dev);
        if (dev->state == TF_ENGINE_RUNNING || dev->state == TF_ENGINE_PAUSED) {
            /* Compiling writes over the nodes and the safe-state tables the
             * running sequence is using: an output left on could no longer
             * be brought back by STOP (2026-11-12). */
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"sequence active, stop it first\"}");
        }
        int program_idx = tf_json_object_get(js, toks, 0, "program");
        if (program_idx < 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing program\"}");
        }
        const char *program_js = js + toks[program_idx].start;
        size_t program_len = (size_t)(toks[program_idx].end - toks[program_idx].start);

        if (program_len >= TF_RAW_PROGRAM_MAX_LEN) {
            /* Rejected before compiling: DOWNLOAD_PROGRAM must be able to
             * return exactly what was uploaded, and we can't store this. */
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"program JSON too large to store\"}");
        }

        tf_compile_result_t res = tf_compile_program(program_js, program_len, dev->nodes,
                                                       TF_COMPILE_MAX_NODES, &dev->graph, &dev->start_node);
        if (res.status != TF_COMPILE_OK) {
            /* The message may quote a param name ("address"): escape it so the
             * reply stays valid JSON (2026-11-13, the editor could not parse it). */
            char escaped[160];
            size_t n = 0;
            for (const char *p = res.message; *p != '\0' && n + 2 < sizeof(escaped); p++) {
                if (*p == '"' || *p == '\\') escaped[n++] = '\\';
                escaped[n++] = *p;
            }
            escaped[n] = '\0';
            char buf[256];
            snprintf(buf, sizeof(buf), "{\"ok\":false,\"error\":\"%s\",\"node_index\":%d}",
                     escaped, res.node_index);
            dev->program_loaded = false;
            dev->upload_error = (uint8_t)res.status;
            return respond(out_json, out_cap, buf);
        }
        memcpy(dev->raw_program_json, program_js, program_len);
        dev->raw_program_json[program_len] = '\0';
        dev->raw_program_len = program_len;
        dev->program_loaded = true;
        dev->upload_error = 0;
        dev->state = TF_ENGINE_IDLE;
        dev->fault = NULL;
        scheduler_init(&dev->scheduler, &dev->graph);
        tf_log_reset();
        /* Set up every pulse channel now, while nothing is running, so the
         * first pulse of the sequence does not pay for it (2026-11-12).
         * On the ESP32-S3 HAL this call is not enough on its own: the new
         * program's channels are bound to their pins only after this
         * command returns, so main.c's after_command() prepares them again
         * once bound (2026-12-02). */
        for (uint16_t c = 0; c < dev->graph.channel_count; c++) {
            if (dev->graph.channel_is_pulse[c]) {
                hal_pulse_prepare(c);
            }
        }
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "START") == 0) {
        if (!dev->program_loaded) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
        }
        watch_end(dev); /* the program's own threshold back before it runs */
        refresh_engine_state(dev);
        if (dev->state == TF_ENGINE_RUNNING || dev->state == TF_ENGINE_PAUSED) {
            /* Restart: outputs back to their safe state and pulses cut
             * first, as a STOP would (2026-11-12). They used to stay
             * wherever the interrupted run had left them. */
            scheduler_stop_all(&dev->scheduler);
        }
        dev->fault = NULL;
        scheduler_init(&dev->scheduler, &dev->graph);
        tf_log_reset();
        scheduler_start(&dev->scheduler, dev->start_node);
        dev->state = TF_ENGINE_RUNNING;
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "STOP") == 0 || strcmp(cmd, "RESET") == 0) {
        scheduler_stop_all(&dev->scheduler); /* also writes each channel's safe state, see scheduler.c */
        put_plugs_to_stop_state(dev);
        dev->scheduler.fault = TF_FAULT_NONE;
        dev->state = TF_ENGINE_IDLE;
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "PAUSE") == 0) {
        refresh_engine_state(dev); /* a sequence that ended or was stopped by a fault can't be paused */
        if (dev->state != TF_ENGINE_RUNNING) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"not running\"}");
        }
        scheduler_pause(&dev->scheduler, hal_now_ticks());
        dev->state = TF_ENGINE_PAUSED;
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "RESUME") == 0) {
        if (dev->state != TF_ENGINE_PAUSED) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"not paused\"}");
        }
        scheduler_resume(&dev->scheduler, hal_now_ticks());
        dev->state = TF_ENGINE_RUNNING;
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    /* Niveau réel des sorties numériques du programme (2026-11-15). Lecture seule :
     * aucune sortie n'est modifiée. Les sorties en impulsion et PWM ne sont pas lues. */
    if (strcmp(cmd, "GET_OUTPUTS") == 0) {
        if (!dev->program_loaded) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
        }
        tf_strbuf_t sb;
        sb_init(&sb, out_json, out_cap);
        sb_append(&sb, "{\"ok\":true,\"outputs\":{");
        bool first = true;
        for (int ch = 0; ch < dev->graph.channel_count; ch++) {
            if (dev->graph.channel_is_input[ch] || dev->graph.channel_is_analog[ch]) continue;
            if (!first) sb_append(&sb, ",");
            first = false;
            sb_append(&sb, "\"%s\":%s", dev->graph.channel_names[ch],
                       hal_digital_read((uint16_t)ch) ? "true" : "false");
        }
        sb_append(&sb, "}}");
        return sb.len;
    }

    if (strcmp(cmd, "GET_INPUTS") == 0) {
        if (!dev->program_loaded) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
        }
        tf_strbuf_t sb;
        sb_init(&sb, out_json, out_cap);
        sb_append(&sb, "{\"ok\":true,\"inputs\":{");
        bool first = true;
        for (int ch = 0; ch < dev->graph.channel_count; ch++) {
            if (!dev->graph.channel_is_input[ch]) continue;
            if (!first) sb_append(&sb, ",");
            first = false;
            if (dev->graph.channel_is_analog[ch]) {
                sb_append(&sb, "\"%s\":%u", dev->graph.channel_names[ch], (unsigned)hal_analog_read((uint16_t)ch));
            } else {
                sb_append(&sb, "\"%s\":%s", dev->graph.channel_names[ch],
                           hal_digital_read((uint16_t)ch) ? "true" : "false");
            }
        }
        sb_append(&sb, "}}");
        return sb.len;
    }

    /* Commande manuelle d'une prise du programme (2026-11-15). Même règle que SET_OUTPUT :
     * refusée pendant une séquence, et seulement pour une adresse de prise du programme.
     * La prise n'est pas attendue : la commande part sur le réseau de la carte. */
    if (strcmp(cmd, "SET_PLUG") == 0) {
        refresh_engine_state(dev);
        if (dev->state != TF_ENGINE_IDLE) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"sequence active, stop it first\"}");
        }
        int address_idx = tf_json_object_get(js, toks, 0, "address");
        int action_idx = tf_json_object_get(js, toks, 0, "action");
        if (address_idx < 0 || action_idx < 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing address/action\"}");
        }
        char address[40];
        tf_json_string(js, &toks[address_idx], address, sizeof(address));
        char action[8];
        tf_json_string(js, &toks[action_idx], action, sizeof(action));
        bool known = false;
        for (int i = 0; i < dev->graph.plug_count; i++) {
            if (strcmp(dev->graph.plugs[i].address, address) == 0) known = true;
        }
        if (!known) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"unknown plug\"}");
        }
        if (strcmp(action, "on") != 0 && strcmp(action, "off") != 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"action must be on or off\"}");
        }
        hal_plug_set(address, strcmp(action, "on") == 0);
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "SET_OUTPUT") == 0) {
        refresh_engine_state(dev);
        if (dev->state != TF_ENGINE_IDLE) {
            /* Mode manuel uniquement (docs/04 §4.4): refuse pendant une
             * séquence active, paused ou non. */
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"sequence active, stop it first\"}");
        }
        int channel_idx = tf_json_object_get(js, toks, 0, "channel");
        int state_idx = tf_json_object_get(js, toks, 0, "state");
        if (channel_idx < 0 || state_idx < 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing channel/state\"}");
        }
        char chan_buf[24];
        tf_json_string(js, &toks[channel_idx], chan_buf, sizeof(chan_buf));
        int ch = find_channel_by_name(&dev->graph, chan_buf);
        if (ch < 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"unknown channel\"}");
        }
        char state_buf[8];
        tf_json_string(js, &toks[state_idx], state_buf, sizeof(state_buf));
        if (!hal_digital_write((uint16_t)ch, strcmp(state_buf, "on") == 0)) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"too many valves open\"}");
        }
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    /* Most valves open at once, 0 = no limit (2026-12-30): a setting of the
     * board, kept in its non-volatile memory, for the 12 V supply in use.
     * Applies to the next openings; closes nothing that is already open. */
    if (strcmp(cmd, "SET_VALVE_LIMIT") == 0) {
        refresh_engine_state(dev);
        if (dev->state != TF_ENGINE_IDLE && dev->state != TF_ENGINE_ERROR) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"sequence active, stop it first\"}");
        }
        int max_idx = tf_json_object_get(js, toks, 0, "max");
        /* A number, never a string or null: tf_json_number() reads those as
         * 0, which would silently remove the limit. */
        double max_open = -1.0;
        if (max_idx >= 0 && toks[max_idx].type == TF_JSON_PRIMITIVE) {
            char c = js[toks[max_idx].start];
            if (c >= '0' && c <= '9') max_open = tf_json_number(js, &toks[max_idx]);
        }
        if (!(max_open >= 0.0 && max_open <= TF_VALVE_LIMIT_MAX) || max_open != (double)(int)max_open) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"max must be a whole number from 0 to 6\"}");
        }
        if (!hal_valve_limit_store((uint8_t)max_open)) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"could not store the valve limit\"}");
        }
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "SET_WIFI") == 0) {
        /* Wi-Fi of the local network for the smart plugs (2026-11-13). WPA2
         * passwords are 8 to 63 characters; an SSID is 1 to 32. The password
         * is never echoed back. */
        int ssid_idx = tf_json_object_get(js, toks, 0, "ssid");
        int pass_idx = tf_json_object_get(js, toks, 0, "password");
        if (ssid_idx < 0 || pass_idx < 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing ssid/password\"}");
        }
        char ssid_buf[40];
        char pass_buf[72];
        size_t ssid_len = tf_json_string(js, &toks[ssid_idx], ssid_buf, sizeof(ssid_buf));
        size_t pass_len = tf_json_string(js, &toks[pass_idx], pass_buf, sizeof(pass_buf));
        if (ssid_len < 1 || ssid_len > 32) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"ssid must be 1 to 32 characters\"}");
        }
        if (pass_len < 8 || pass_len > 63) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"password must be 8 to 63 characters\"}");
        }
        /* The board's own address and mask on the network it creates (2026-11-13).
         * Optional: absent means the defaults 192.168.4.1 / 255.255.255.0. */
        char ip_buf[16] = "192.168.4.1";
        char mask_buf[16] = "255.255.255.0";
        int ip_idx = tf_json_object_get(js, toks, 0, "ip");
        int mask_idx = tf_json_object_get(js, toks, 0, "mask");
        if (ip_idx >= 0) {
            tf_json_string(js, &toks[ip_idx], ip_buf, sizeof(ip_buf));
        }
        if (mask_idx >= 0) {
            tf_json_string(js, &toks[mask_idx], mask_buf, sizeof(mask_buf));
        }
        if (!tf_ipv4_ok(ip_buf) || !tf_ipv4_ok(mask_buf)) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"ip and mask must be IPv4 addresses\"}");
        }
        if (!hal_wifi_store(ssid_buf, pass_buf, ip_buf, mask_buf)) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"could not store the Wi-Fi settings\"}");
        }
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    /* Mise à jour firmware par USB (2026-11-06, docs/04 §4.8). Refusée pendant
     * une séquence : la carte redémarre à la fin. */
    if (strcmp(cmd, "UPDATE_BEGIN") == 0) {
        if (!dev->update_io_set) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"update not supported\"}");
        }
        refresh_engine_state(dev);
        if (dev->state != TF_ENGINE_IDLE) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"sequence active, stop it first\"}");
        }
        int size_idx = tf_json_object_get(js, toks, 0, "size");
        int crc_idx = tf_json_object_get(js, toks, 0, "crc32");
        if (size_idx < 0 || crc_idx < 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing size/crc32\"}");
        }
        char err[64];
        if (!tf_update_begin(&dev->update, &dev->update_io, (uint32_t)tf_json_number(js, &toks[size_idx]),
                             (uint32_t)tf_json_number(js, &toks[crc_idx]), err, sizeof(err))) {
            char msg[96];
            snprintf(msg, sizeof(msg), "{\"ok\":false,\"error\":\"%s\"}", err);
            return respond(out_json, out_cap, msg);
        }
        /* Sorties en état sûr avant d'écrire : le redémarrage les coupe. */
        scheduler_stop_all(&dev->scheduler);
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "UPDATE_CHUNK") == 0) {
        int off_idx = tf_json_object_get(js, toks, 0, "offset");
        int data_idx = tf_json_object_get(js, toks, 0, "data");
        if (!dev->update_io_set || off_idx < 0 || data_idx < 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing offset/data\"}");
        }
        /* Morceau brut ≤ TF_UPDATE_CHUNK_MAX => base64 ≤ 1368 caractères. Une
         * chaîne plus longue serait tronquée en silence : on la refuse. */
        static char b64[1400];
        const tf_json_token_t *dt = &toks[data_idx];
        if (dt->type != TF_JSON_STRING || dt->end - dt->start >= (int)sizeof(b64)) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"chunk too large\"}");
        }
        tf_json_string(js, dt, b64, sizeof(b64));
        char err[64];
        if (!tf_update_chunk(&dev->update, &dev->update_io, (uint32_t)tf_json_number(js, &toks[off_idx]),
                             b64, strlen(b64), err, sizeof(err))) {
            char msg[96];
            snprintf(msg, sizeof(msg), "{\"ok\":false,\"error\":\"%s\"}", err);
            return respond(out_json, out_cap, msg);
        }
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "UPDATE_END") == 0) {
        char err[64];
        if (!tf_update_end(&dev->update, &dev->update_io, err, sizeof(err))) {
            char msg[96];
            snprintf(msg, sizeof(msg), "{\"ok\":false,\"error\":\"%s\"}", err);
            return respond(out_json, out_cap, msg);
        }
        /* Le HAL redémarre la carte après cette réponse. */
        return respond(out_json, out_cap, "{\"ok\":true,\"restart\":true}");
    }

    if (strcmp(cmd, "GET_SENSORS") == 0) {
        if (dev->sensors_json == NULL) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no sensor inputs on this board\"}");
        }
        return dev->sensors_json(out_json, out_cap);
    }

    if (strcmp(cmd, "PROBE_INPUT") == 0) {
        /* Blocks for the whole search (~0.35 s at the default window):
         * fine, nothing runs while it is allowed. */
        size_t len = 0;
        int input = input_test_begin(dev, js, toks, out_json, out_cap, &len);
        if (input == 0) return len;
        tf_level_range_t r = tf_probe_levels(dev->input_test,
                                             (uint32_t)field_int(js, toks, "window_ms", TF_PROBE_WINDOW_MS));
        dev->input_test->end();
        char buf[96];
        snprintf(buf, sizeof(buf), "{\"ok\":true,\"input\":%d,\"min_mv\":%u,\"max_mv\":%u}",
                 input, (unsigned)r.min_mv, (unsigned)r.max_mv);
        return respond(out_json, out_cap, buf);
    }

    if (strcmp(cmd, "WATCH_INPUT") == 0) {
        size_t len = 0;
        int input = input_test_begin(dev, js, toks, out_json, out_cap, &len);
        if (input == 0) return len;
        int threshold = field_int(js, toks, "threshold_mv", TF_PROBE_FULL_SCALE_MV);
        if (threshold < 0) threshold = 0;
        if (threshold > TF_PROBE_FULL_SCALE_MV) threshold = TF_PROBE_FULL_SCALE_MV;
        bool falling = false;
        int edge_idx = tf_json_object_get(js, toks, 0, "edge");
        if (edge_idx >= 0) falling = tf_json_streq(js, &toks[edge_idx], "falling");
        dev->input_test->set_threshold((uint16_t)threshold);
        if (!dev->input_test->count_start(falling)) {
            dev->input_test->end();
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"edge counter unavailable\"}");
        }
        dev->watch_input = input;
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "WATCH_STATUS") == 0) {
        char buf[64];
        unsigned edges = (dev->watch_input != 0) ? (unsigned)dev->input_test->count_read() : 0u;
        snprintf(buf, sizeof(buf), "{\"ok\":true,\"input\":%d,\"edges\":%u}", dev->watch_input, edges);
        return respond(out_json, out_cap, buf);
    }

    if (strcmp(cmd, "FLASH_TEST") == 0) {
        /* One flash of a calibration series (2026-11-02): the editor sends
         * one per shot, waiting for the flash to recharge in between, so a
         * series never holds the USB link for long. The pulse goes out
         * through the last channel index, which the loaded program must
         * leave free. */
        if (dev->graph.channel_count >= TF_MAX_CHANNELS) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"program uses every channel\"}");
        }
        int out_idx = tf_json_object_get(js, toks, 0, "output");
        if (out_idx < 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing output\"}");
        }
        char output[24];
        tf_json_string(js, &toks[out_idx], output, sizeof(output));
        size_t len = 0;
        int input = input_test_begin(dev, js, toks, out_json, out_cap, &len);
        if (input == 0) return len;
        int threshold = field_int(js, toks, "threshold_mv", 1650);
        if (threshold < 0) threshold = 0;
        if (threshold > TF_PROBE_FULL_SCALE_MV) threshold = TF_PROBE_FULL_SCALE_MV;
        int pulse = field_int(js, toks, "pulse_us", 1000);
        if (pulse < 1) pulse = 1;
        if (pulse > 100000) pulse = 100000;
        int timeout = field_int(js, toks, "timeout_ms", 100);
        if (timeout < 1) timeout = 1;
        if (timeout > TF_FLASH_TEST_TIMEOUT_MAX_MS) timeout = TF_FLASH_TEST_TIMEOUT_MAX_MS;
        bool falling = false;
        int edge_idx = tf_json_object_get(js, toks, 0, "edge");
        if (edge_idx >= 0) falling = tf_json_streq(js, &toks[edge_idx], "falling");
        dev->input_test->set_threshold((uint16_t)threshold);
        uint32_t latency = 0;
        int rc = dev->input_test->flash_latency(output, TF_MAX_CHANNELS - 1, (uint32_t)pulse,
                                                (uint32_t)timeout, falling, &latency);
        dev->input_test->end();
        switch (rc) {
            case TF_FLASH_TEST_OK: {
                char buf[64];
                snprintf(buf, sizeof(buf), "{\"ok\":true,\"latency_us\":%u}", (unsigned)latency);
                return respond(out_json, out_cap, buf);
            }
            case TF_FLASH_TEST_NO_OUTPUT:
                return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"unknown output\"}");
            case TF_FLASH_TEST_ALREADY_ON:
                return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"sensor already above threshold before the flash\"}");
            default:
                return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no flash seen\"}");
        }
    }

    if (strcmp(cmd, "SET_TRIM") == 0) {
        /* Live fine adjustment of a DELAY / DELAY_CALC while shooting
         * (2026-11-02): `node` is the compiled index, i.e. the position in
         * the uploaded program's "nodes" array, like GET_LOG's node_index.
         * Accepted while a sequence runs -- it's one number the next pass
         * through that block reads. Lost at the next UPLOAD_PROGRAM: the
         * editor is where a trim gets saved. */
        if (!dev->program_loaded) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
        }
        int node = field_int(js, toks, "node", -1);
        if (node < 0 || node >= dev->graph.node_count) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"unknown node\"}");
        }
        const char *type = dev->nodes[node].descriptor->type_name;
        /* Une sortie en impulsion (state "pulse") se règle sur la durée de son impulsion (2026-11-07). */
        bool pulse_output = dev->nodes[node].out_pulse &&
                            (strcmp(type, "VALVE") == 0 || strcmp(type, "DIGITAL_OUTPUT") == 0 ||
                             strcmp(type, "FLASH_TRIGGER") == 0 || strcmp(type, "CAMERA_TRIGGER") == 0);
        if (strcmp(type, "DELAY") != 0 && strcmp(type, "DELAY_CALC") != 0 && !pulse_output) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"only a delay or a pulse can be trimmed\"}");
        }
        int trim = field_int(js, toks, "trim_us", 0);
        if (trim > 1000000) trim = 1000000;
        if (trim < -1000000) trim = -1000000;
        dev->nodes[node].trim_us = trim;
        char buf[64];
        snprintf(buf, sizeof(buf), "{\"ok\":true,\"node\":%d,\"trim_us\":%d}", node, trim);
        return respond(out_json, out_cap, buf);
    }

    if (strcmp(cmd, "WATCH_STOP") == 0) {
        watch_end(dev);
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"unknown or unsupported command\"}");
}

static void engine_take(tf_device_t *dev) {
    if (dev->engine_lock != NULL) dev->engine_lock(dev->engine_lock_ctx);
}

static void engine_give(tf_device_t *dev) {
    if (dev->engine_unlock != NULL) dev->engine_unlock(dev->engine_lock_ctx);
}

/* PING_PLUG and PLUG_CONFIG wait for the plug's HTTP answer, up to 2 s per
 * request when it is unreachable (2026-12-30). They ran under the engine lock:
 * a sequence froze that long. The request is now sent with the lock released,
 * and refused during a sequence, because the command lock the caller holds
 * would still delay a STOP. */
static size_t dispatch_plug_http(tf_device_t *dev, const char *js, const tf_json_token_t *toks, const char *cmd,
                                 char *out_json, size_t out_cap) {
    engine_take(dev);
    refresh_engine_state(dev);
    bool active = dev->state == TF_ENGINE_RUNNING || dev->state == TF_ENGINE_PAUSED;
    engine_give(dev);
    if (active) {
        return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"sequence active, stop it first\"}");
    }

    if (strcmp(cmd, "PING_PLUG") == 0) {
        /* Is a plug answering on the board's network? (2026-11-13) GET /relay/0 only
         * reads the status: the plug's state is not changed. */
        int addr_idx = tf_json_object_get(js, toks, 0, "address");
        if (addr_idx < 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing address\"}");
        }
        char address[40];
        tf_json_string(js, &toks[addr_idx], address, sizeof(address));
        if (!tf_plug_address_ok(address)) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"plug address refused\"}");
        }
        bool answered = hal_plug_http(address, "/relay/0");
        return respond(out_json, out_cap, answered ? "{\"ok\":true,\"answered\":true}" : "{\"ok\":true,\"answered\":false}");
    }

    if (strcmp(cmd, "PLUG_CONFIG") == 0) {
        /* Device settings of one smart plug (2026-11-13), sent by the board over its
         * own network. Only the Shelly Gen1 driver exists; another plug type gets its
         * own driver here, never a free-form URL from the PC. Every value is checked
         * before a path is built from it. */
        int addr_idx = tf_json_object_get(js, toks, 0, "address");
        int drv_idx = tf_json_object_get(js, toks, 0, "driver");
        int set_idx = tf_json_object_get(js, toks, 0, "settings");
        if (addr_idx < 0 || drv_idx < 0 || set_idx < 0 || toks[set_idx].type != TF_JSON_OBJECT) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing address/driver/settings\"}");
        }
        char address[40];
        char driver[24];
        tf_json_string(js, &toks[addr_idx], address, sizeof(address));
        tf_json_string(js, &toks[drv_idx], driver, sizeof(driver));
        if (strcmp(driver, "shelly_gen1") != 0) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"unknown plug driver\"}");
        }
        if (!tf_plug_address_ok(address)) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"plug address refused\"}");
        }

        /* Lights: /settings?led_status_disable=...&led_power_disable=... */
        char query[96] = "";
        int led_st = tf_json_object_get(js, toks, set_idx, "led_status_disable");
        int led_pw = tf_json_object_get(js, toks, set_idx, "led_power_disable");
        if (led_st >= 0) {
            int v = tf_json_bool(js, &toks[led_st]);
            if (v < 0) return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"led setting must be true or false\"}");
            snprintf(query, sizeof(query), "led_status_disable=%s", v ? "true" : "false");
        }
        if (led_pw >= 0) {
            int v = tf_json_bool(js, &toks[led_pw]);
            if (v < 0) return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"led setting must be true or false\"}");
            size_t used = strlen(query);
            snprintf(query + used, sizeof(query) - used, "%sled_power_disable=%s", used ? "&" : "", v ? "true" : "false");
        }

        /* Power-up state: /settings/relay/0?default_state=on|off|last */
        char state[8] = "";
        int def_idx = tf_json_object_get(js, toks, set_idx, "default_state");
        if (def_idx >= 0) {
            tf_json_string(js, &toks[def_idx], state, sizeof(state));
            if (strcmp(state, "on") != 0 && strcmp(state, "off") != 0 && strcmp(state, "last") != 0) {
                return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"default_state must be on, off or last\"}");
            }
        }
        if (query[0] == '\0' && state[0] == '\0') {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no plug setting to send\"}");
        }

        bool sent = true;
        char path[160];
        if (query[0] != '\0') {
            snprintf(path, sizeof(path), "/settings?%s", query);
            sent = sent && hal_plug_http(address, path);
        }
        if (state[0] != '\0') {
            snprintf(path, sizeof(path), "/settings/relay/0?default_state=%s", state);
            sent = sent && hal_plug_http(address, path);
        }
        if (!sent) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"the plug did not answer\"}");
        }
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"unknown or unsupported command\"}");
}

/* Commands the web page and the editor send all the time (2026-12-02). Each one
 * holds the engine lock only to copy what it reads, then builds its answer with
 * the lock released. Measured on the V3 board, page reloaded without pause:
 * while the whole command ran under the lock, the engine waited for the web
 * server up to 938 us after an input edge (7 reactions in 1000 slower than
 * 80 us). Returns false for any other command.
 *
 * What these read without the engine lock (program text, node trims, channel
 * names) only changes through another command, and the caller runs commands
 * one at a time (see tf_dispatch_command() in tf_commands.h). */
static bool dispatch_short_lock(tf_device_t *dev, const char *cmd, char *out_json, size_t out_cap, size_t *out_len) {
    if (strcmp(cmd, "CONNECT") == 0) {
        *out_len = respond(out_json, out_cap, "{\"ok\":true}");
        return true;
    }

    if (strcmp(cmd, "GET_INFO") == 0) {
        *out_len = respond(out_json, out_cap,
                           "{\"ok\":true,\"protocol_version\":1,\"firmware_version\":\"" TF_FW_VERSION "\"}");
        return true;
    }

    if (strcmp(cmd, "GET_WIFI") == 0) {
        /* The network the board creates (2026-11-13). The name is escaped: it
         * is user text. The password is never sent. */
        /* Live state (2026-11-13): up or not, devices connected, plug commands
         * acknowledged and failed since boot. Nothing of the engine: no lock. */
        hal_wifi_status_t st;
        hal_wifi_status(&st);
        char ssid[40] = "";
        char ip[16] = "";
        bool stored = hal_wifi_read(ssid, sizeof(ssid), ip, sizeof(ip));
        char escaped[80];
        size_t n = 0;
        for (const char *p = ssid; *p != '\0' && n + 2 < sizeof(escaped); p++) {
            if (*p == '"' || *p == '\\') escaped[n++] = '\\';
            escaped[n++] = *p;
        }
        escaped[n] = '\0';
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "{\"ok\":true,\"stored\":%s,\"ssid\":\"%s\",\"ip\":\"%s\",\"active\":%s,"
                 "\"clients\":%u,\"plug_acks\":%u,\"plug_failures\":%u}",
                 stored ? "true" : "false", escaped, ip, st.active ? "true" : "false",
                 (unsigned)st.clients, (unsigned)st.plug_acks, (unsigned)st.plug_failures);
        *out_len = respond(out_json, out_cap, buf);
        return true;
    }

    if (strcmp(cmd, "GET_STATUS") == 0) {
        /* dev->state only has explicit writers (START/STOP/RESET/PAUSE/
         * RESUME) -- nothing marks a graph that finished on its own (last
         * context ran off the end, zero active contexts left) back to
         * IDLE. Checked here rather than pushed from the scheduler,
         * matching this protocol's pull-only style (GET_LOG is the same:
         * nothing streams, the client polls). The editor already polls
         * GET_STATUS every second, so this surfaces within that window. */
        engine_take(dev);
        refresh_engine_state(dev);
        tf_engine_state_t state = dev->state;
        bool loaded = dev->program_loaded;
        bool waiting = scheduler_waiting_input_count(&dev->scheduler) > 0;
        const char *fault = dev->fault;
        bool shoot_mode = loaded && dev->graph.shoot_mode;
        unsigned shoot_max_min = dev->graph.shoot_max_min;
        unsigned lost_paused = (unsigned)dev->scheduler.lost_while_paused;
        unsigned lost_no_waiter = (unsigned)dev->scheduler.lost_no_waiter;
        unsigned lost_stale = (unsigned)dev->scheduler.lost_stale;
        unsigned valves_refused = (unsigned)dev->scheduler.valves_refused;
        engine_give(dev);
        unsigned lost_queue = (dev->lost_queue_full != NULL) ? (unsigned)dev->lost_queue_full() : 0u;

        const char *state_name = "IDLE";
        if (state == TF_ENGINE_RUNNING) state_name = "RUNNING";
        else if (state == TF_ENGINE_PAUSED) state_name = "PAUSED";
        else if (state == TF_ENGINE_ERROR) state_name = "ERROR";
        char buf[448];
        int n = snprintf(buf, sizeof(buf), "{\"ok\":true,\"state\":\"%s\",\"program_loaded\":%s,\"waiting_input\":%s",
                         state_name, loaded ? "true" : "false", waiting ? "true" : "false");
        if (fault != NULL) {
            n += snprintf(buf + n, sizeof(buf) - (size_t)n, ",\"fault\":\"%s\"", fault);
        }
        /* Shooting mode of the loaded program (2026-12-03): the Wi-Fi goes off
         * while it runs, so the phone page warns before START. Absent = false. */
        if (shoot_mode) {
            n += snprintf(buf + n, sizeof(buf) - (size_t)n, ",\"shoot_mode\":true,\"shoot_max_min\":%u", shoot_max_min);
        }
        /* Chip temperature (2026-12-03): last cached reading of the on-chip
         * probe, absent where there is none. Not the enclosure's temperature. */
        float chip_temp = 0.0f;
        if (dev->chip_temp_c != NULL && dev->chip_temp_c(&chip_temp)) {
            n += snprintf(buf + n, sizeof(buf) - (size_t)n, ",\"chip_temp_c\":%.1f", (double)chip_temp);
        }
        /* Input edges that moved nothing (2026-12-04): counted per run, except
         * "queue" which counts since boot. Never lost without a trace. */
        n += snprintf(buf + n, sizeof(buf) - (size_t)n,
                      ",\"lost\":{\"paused\":%u,\"no_waiter\":%u,\"stale\":%u,\"queue\":%u}",
                      lost_paused, lost_no_waiter, lost_stale, lost_queue);
        /* Valve limit in force (0 = none) and valves it left closed since the
         * last START (2026-12-30). */
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, ",\"valve_limit\":%u,\"valves_refused\":%u",
                      (unsigned)hal_valve_limit(), valves_refused);
        snprintf(buf + n, sizeof(buf) - (size_t)n, "}");
        *out_len = respond(out_json, out_cap, buf);
        return true;
    }

    if (strcmp(cmd, "DOWNLOAD_PROGRAM") == 0) {
        /* Written only by UPLOAD_PROGRAM, another command: no engine lock. */
        if (!dev->program_loaded) {
            *out_len = respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
            return true;
        }
        /* An answer that doesn't fit must not go out cut in the middle of
         * the program (sb_append() stops at the cap, which used to make
         * invalid JSON here) -- say so instead. */
        static const char prefix[] = "{\"ok\":true,\"program\":";
        if (sizeof(prefix) - 1 + dev->raw_program_len + 2 > out_cap) {
            *out_len = respond(out_json, out_cap, "{\"ok\":false,\"error\":\"program too large for the reply buffer\"}");
            return true;
        }
        tf_strbuf_t sb;
        sb_init(&sb, out_json, out_cap);
        sb_append(&sb, "%s%.*s}", prefix, (int)dev->raw_program_len, dev->raw_program_json);
        *out_len = sb.len;
        return true;
    }

    /* Lecture seule, sans vider le journal (2026-11-14) : la page web s'en sert
     * pour ses derniers événements, l'éditeur garde GET_LOG pour lui seul. */
    if (strcmp(cmd, "PEEK_LOG") == 0) {
        tf_log_event_t events[PEEK_LOG_MAX];
        engine_take(dev);
        size_t count = tf_log_peek_recent(events, PEEK_LOG_MAX);
        engine_give(dev);
        tf_strbuf_t sb;
        sb_init(&sb, out_json, out_cap);
        sb_append(&sb, "{\"ok\":true,\"events\":[");
        render_log_events(dev, &sb, events, count);
        sb_append(&sb, "]}");
        *out_len = sb.len;
        return true;
    }

    /* Décalage actuel de chaque délai et impulsion (2026-11-14) : la page le
     * montre, au lieu de repartir de zéro à chaque ouverture. Les décalages ne
     * changent que par SET_TRIM ou UPLOAD_PROGRAM, d'autres commandes : pas de
     * verrou du moteur. */
    if (strcmp(cmd, "GET_TRIMS") == 0) {
        if (!dev->program_loaded) {
            *out_len = respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
            return true;
        }
        tf_strbuf_t sb;
        sb_init(&sb, out_json, out_cap);
        sb_append(&sb, "{\"ok\":true,\"trims\":[");
        bool first = true;
        for (uint16_t i = 0; i < dev->graph.node_count; i++) {
            if (!node_accepts_trim(dev, i)) continue;
            sb_append(&sb, "%s{\"node\":%u,\"trim_us\":%d}", first ? "" : ",", (unsigned)i, (int)dev->nodes[i].trim_us);
            first = false;
        }
        sb_append(&sb, "]}");
        *out_len = sb.len;
        return true;
    }

    /* Execution plan of the loaded program (2026-12-04, E2): the class the
     * compiler gave each node, with the date of the STATIC ones relative to
     * their reference. Informational: the engine does not read it yet. Written
     * only by UPLOAD_PROGRAM, another command: no engine lock. The editor shows
     * this instead of re-deriving it, so the two can never disagree. */
    if (strcmp(cmd, "GET_PLAN") == 0) {
        if (!dev->program_loaded) {
            *out_len = respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
            return true;
        }
        tf_strbuf_t sb;
        sb_init(&sb, out_json, out_cap);
        sb_append(&sb, "{\"ok\":true,\"plan\":[");
        for (uint16_t i = 0; i < dev->graph.node_count; i++) {
            const NodePlan *p = &dev->graph.plan[i];
            const char *klass = "none";
            if (p->klass == TF_PLAN_STATIC) klass = "static";
            else if (p->klass == TF_PLAN_EVENT) klass = "event";
            else if (p->klass == TF_PLAN_DYNAMIC) klass = "dynamic";
            sb_append(&sb, "%s{\"node\":%u,\"class\":\"%s\"", i == 0 ? "" : ",", (unsigned)i, klass);
            if (p->klass == TF_PLAN_STATIC || p->klass == TF_PLAN_EVENT) {
                sb_append(&sb, ",\"ref\":%u,\"offset_us\":%u,\"armable\":%s", (unsigned)p->ref_node,
                          (unsigned)p->offset_ticks, p->armable ? "true" : "false");
            }
            sb_append(&sb, "}");
        }
        sb_append(&sb, "]}");
        *out_len = sb.len;
        return true;
    }

    if (strcmp(cmd, "GET_LOG") == 0) {
        tf_log_event_t events[TF_LOG_DRAIN_MAX];
        hal_plug_failure_t fails[TF_PLUG_FAIL_MAX];
        engine_take(dev);
        size_t count = tf_log_drain(events, TF_LOG_DRAIN_MAX);
        /* Plug commands not acknowledged since the last GET_LOG (2026-11-13). */
        size_t nfails = hal_plug_failures_take(fails, TF_PLUG_FAIL_MAX);
        uint32_t dropped = tf_log_take_dropped();
        engine_give(dev);

        tf_strbuf_t sb;
        sb_init(&sb, out_json, out_cap);
        sb_append(&sb, "{\"ok\":true,\"events\":[");
        /* A NODE_EXEC event's `channel` holds a compiled node index, not a HAL
         * channel -- shaped differently so the PC editor can tell it apart
         * (see render_log_events()). */
        render_log_events(dev, &sb, events, count);
        /* Plug failures come from the communication side, so they are
         * appended after the engine's events, not interleaved with them. */
        for (size_t f = 0; f < nfails; f++) {
            if (count > 0 || f > 0) sb_append(&sb, ",");
            sb_append(&sb, "{\"tick\":%u,\"kind\":\"plug_fail\",\"address\":\"%s\"}",
                      (unsigned)fails[f].tick, fails[f].address);
        }
        sb_append(&sb, "]");
        if (dropped > 0) {
            /* Events overwritten before this drain: the journal has a hole. */
            sb_append(&sb, ",\"dropped\":%u", (unsigned)dropped);
        }
        sb_append(&sb, "}");
        *out_len = sb.len;
        return true;
    }

    return false;
}

size_t tf_dispatch_command(tf_device_t *dev, const char *js, size_t len, char *out_json, size_t out_cap) {
    /* Shared between calls: the caller runs one command at a time. */
    static tf_json_token_t toks[TF_CMD_MAX_TOKENS];
    int n = tf_json_parse(js, len, toks, TF_CMD_MAX_TOKENS);
    if (n < 0 || toks[0].type != TF_JSON_OBJECT) {
        return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"malformed command\"}");
    }

    int cmd_idx = tf_json_object_get(js, toks, 0, "cmd");
    if (cmd_idx < 0) {
        return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"missing cmd\"}");
    }
    char cmd[24];
    tf_json_string(js, &toks[cmd_idx], cmd, sizeof(cmd));

    size_t out_len = 0;
    if (dispatch_short_lock(dev, cmd, out_json, out_cap, &out_len)) {
        return out_len;
    }

    if (strcmp(cmd, "PING_PLUG") == 0 || strcmp(cmd, "PLUG_CONFIG") == 0) {
        return dispatch_plug_http(dev, js, toks, cmd, out_json, out_cap);
    }

    engine_take(dev);
    if (!is_read_only_cmd(cmd)) {
        dev->needs_sync = true;
    }
    out_len = dispatch_locked(dev, js, toks, cmd, out_json, out_cap);
    engine_give(dev);
    return out_len;
}
