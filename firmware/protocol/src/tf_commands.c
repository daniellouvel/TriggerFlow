#include "tf_commands.h"
#include "tf_version.h"
#include "tf_json.h"
#include "tf_event_log.h"
#include "hal.h"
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
        default: return "?";
    }
}

/* Commands that never change the program, the channel bindings, the input
 * settings or the engine state. Anything not listed counts as changing
 * (see tf_device_t.needs_sync): a new command is safe by default. */
static bool is_read_only_cmd(const char *cmd) {
    static const char *const READ_ONLY[] = {
        "CONNECT", "GET_INFO", "GET_STATUS", "DOWNLOAD_PROGRAM",
        "GET_INPUTS", "GET_LOG", "GET_SENSORS", "WATCH_STATUS",
    };
    for (size_t i = 0; i < sizeof(READ_ONLY) / sizeof(READ_ONLY[0]); i++) {
        if (strcmp(cmd, READ_ONLY[i]) == 0) return true;
    }
    return false;
}

size_t tf_dispatch_command(tf_device_t *dev, const char *js, size_t len, char *out_json, size_t out_cap) {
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
    if (!is_read_only_cmd(cmd)) {
        dev->needs_sync = true;
    }

    if (strcmp(cmd, "CONNECT") == 0) {
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "GET_INFO") == 0) {
        return respond(out_json, out_cap,
                        "{\"ok\":true,\"protocol_version\":1,\"firmware_version\":\"" TF_FW_VERSION "\"}");
    }

    if (strcmp(cmd, "GET_STATUS") == 0) {
        /* dev->state only has explicit writers (START/STOP/RESET/PAUSE/
         * RESUME) -- nothing marks a graph that finished on its own (last
         * context ran off the end, zero active contexts left) back to
         * IDLE. Checked here rather than pushed from the scheduler,
         * matching this protocol's pull-only style (GET_LOG is the same:
         * nothing streams, the client polls). The editor already polls
         * GET_STATUS every second, so this surfaces within that window. */
        if (dev->scheduler.context_overflow) {
            /* A branch could not start (more than TF_MAX_CONTEXTS at once):
             * the sequence is not doing what the program says. Stop it,
             * outputs to their safe state, and say why (2026-11-12). */
            scheduler_stop_all(&dev->scheduler);
            dev->scheduler.context_overflow = false;
            dev->state = TF_ENGINE_ERROR;
            dev->fault = "branches";
        }
        if (dev->state == TF_ENGINE_RUNNING && scheduler_active_context_count(&dev->scheduler) == 0) {
            dev->state = TF_ENGINE_IDLE;
        }
        const char *state_name = "IDLE";
        if (dev->state == TF_ENGINE_RUNNING) state_name = "RUNNING";
        else if (dev->state == TF_ENGINE_PAUSED) state_name = "PAUSED";
        else if (dev->state == TF_ENGINE_ERROR) state_name = "ERROR";
        char buf[192];
        int n = snprintf(buf, sizeof(buf), "{\"ok\":true,\"state\":\"%s\",\"program_loaded\":%s,\"waiting_input\":%s",
                         state_name, dev->program_loaded ? "true" : "false",
                         scheduler_waiting_input_count(&dev->scheduler) > 0 ? "true" : "false");
        if (dev->fault != NULL) {
            n += snprintf(buf + n, sizeof(buf) - (size_t)n, ",\"fault\":\"%s\"", dev->fault);
        }
        snprintf(buf + n, sizeof(buf) - (size_t)n, "}");
        return respond(out_json, out_cap, buf);
    }

    if (strcmp(cmd, "UPLOAD_PROGRAM") == 0) {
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
            char buf[192];
            snprintf(buf, sizeof(buf), "{\"ok\":false,\"error\":\"%s\",\"node_index\":%d}",
                     res.message, res.node_index);
            dev->program_loaded = false;
            return respond(out_json, out_cap, buf);
        }
        memcpy(dev->raw_program_json, program_js, program_len);
        dev->raw_program_json[program_len] = '\0';
        dev->raw_program_len = program_len;
        dev->program_loaded = true;
        dev->state = TF_ENGINE_IDLE;
        dev->fault = NULL;
        scheduler_init(&dev->scheduler, &dev->graph);
        tf_log_reset();
        /* Set up every pulse channel now, while nothing is running, so the
         * first pulse of the sequence does not pay for it (2026-11-12). */
        for (uint16_t c = 0; c < dev->graph.channel_count; c++) {
            if (dev->graph.channel_is_pulse[c]) {
                hal_pulse_prepare(c);
            }
        }
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "DOWNLOAD_PROGRAM") == 0) {
        if (!dev->program_loaded) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
        }
        /* An answer that doesn't fit must not go out cut in the middle of
         * the program (sb_append() stops at the cap, which used to make
         * invalid JSON here) -- say so instead. */
        static const char prefix[] = "{\"ok\":true,\"program\":";
        if (sizeof(prefix) - 1 + dev->raw_program_len + 2 > out_cap) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"program too large for the reply buffer\"}");
        }
        tf_strbuf_t sb;
        sb_init(&sb, out_json, out_cap);
        sb_append(&sb, "%s%.*s}", prefix, (int)dev->raw_program_len, dev->raw_program_json);
        return sb.len;
    }

    if (strcmp(cmd, "START") == 0) {
        if (!dev->program_loaded) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
        }
        watch_end(dev); /* the program's own threshold back before it runs */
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
        dev->state = TF_ENGINE_IDLE;
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "PAUSE") == 0) {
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

    if (strcmp(cmd, "SET_OUTPUT") == 0) {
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
        hal_digital_write((uint16_t)ch, strcmp(state_buf, "on") == 0);
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "GET_LOG") == 0) {
        tf_log_event_t events[TF_LOG_DRAIN_MAX];
        size_t count = tf_log_drain(events, TF_LOG_DRAIN_MAX);
        tf_strbuf_t sb;
        sb_init(&sb, out_json, out_cap);
        sb_append(&sb, "{\"ok\":true,\"events\":[");
        for (size_t i = 0; i < count; i++) {
            if (i > 0) sb_append(&sb, ",");
            if (events[i].kind == TF_LOG_NODE_EXEC) {
                /* `channel` holds a compiled node index here, not a HAL
                 * channel -- shaped differently so the PC editor can tell
                 * it apart without guessing from "channel" being empty. */
                sb_append(&sb, "{\"tick\":%u,\"kind\":\"node_exec\",\"node_index\":%u}",
                           (unsigned)events[i].tick, (unsigned)events[i].channel);
                continue;
            }
            if (events[i].kind == TF_LOG_MEASURE || events[i].kind == TF_LOG_DELAY_CALC) {
                /* Same node_index shape (2026-11-02): a CHRONO's measure or
                 * a DELAY_CALC's delay, in microseconds. */
                sb_append(&sb, "{\"tick\":%u,\"kind\":\"%s\",\"node_index\":%u,\"value\":%u}",
                           (unsigned)events[i].tick, log_kind_name(events[i].kind),
                           (unsigned)events[i].channel, (unsigned)events[i].value);
                continue;
            }
            const char *chan_name = events[i].channel < dev->graph.channel_count
                                         ? dev->graph.channel_names[events[i].channel]
                                         : "";
            sb_append(&sb, "{\"tick\":%u,\"kind\":\"%s\",\"channel\":\"%s\",\"value\":%u}",
                       (unsigned)events[i].tick, log_kind_name(events[i].kind), chan_name,
                       (unsigned)events[i].value);
        }
        sb_append(&sb, "]");
        uint32_t dropped = tf_log_take_dropped();
        if (dropped > 0) {
            /* Events overwritten before this drain: the journal has a hole. */
            sb_append(&sb, ",\"dropped\":%u", (unsigned)dropped);
        }
        sb_append(&sb, "}");
        return sb.len;
    }

    /* Mise à jour firmware par USB (2026-11-06, docs/04 §4.8). Refusée pendant
     * une séquence : la carte redémarre à la fin. */
    if (strcmp(cmd, "UPDATE_BEGIN") == 0) {
        if (!dev->update_io_set) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"update not supported\"}");
        }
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
