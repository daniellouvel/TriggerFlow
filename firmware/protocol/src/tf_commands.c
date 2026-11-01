#include "tf_commands.h"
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

void tf_device_init(tf_device_t *dev) {
    memset(dev, 0, sizeof(*dev));
    dev->state = TF_ENGINE_IDLE;
    dev->program_loaded = false;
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

static const char *log_kind_name(tf_log_kind_t k) {
    switch (k) {
        case TF_LOG_START: return "start";
        case TF_LOG_OUTPUT_WRITE: return "output";
        case TF_LOG_PULSE: return "pulse";
        case TF_LOG_INPUT_EVENT: return "input";
        case TF_LOG_NODE_EXEC: return "node_exec";
        default: return "?";
    }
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

    if (strcmp(cmd, "CONNECT") == 0) {
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "GET_INFO") == 0) {
        return respond(out_json, out_cap,
                        "{\"ok\":true,\"protocol_version\":1,\"firmware_version\":\"0.1.0-dev\"}");
    }

    if (strcmp(cmd, "GET_STATUS") == 0) {
        /* dev->state only has explicit writers (START/STOP/RESET/PAUSE/
         * RESUME) -- nothing marks a graph that finished on its own (last
         * context ran off the end, zero active contexts left) back to
         * IDLE. Checked here rather than pushed from the scheduler,
         * matching this protocol's pull-only style (GET_LOG is the same:
         * nothing streams, the client polls). The editor already polls
         * GET_STATUS every second, so this surfaces within that window. */
        if (dev->state == TF_ENGINE_RUNNING && scheduler_active_context_count(&dev->scheduler) == 0) {
            dev->state = TF_ENGINE_IDLE;
        }
        const char *state_name = "IDLE";
        if (dev->state == TF_ENGINE_RUNNING) state_name = "RUNNING";
        else if (dev->state == TF_ENGINE_PAUSED) state_name = "PAUSED";
        else if (dev->state == TF_ENGINE_ERROR) state_name = "ERROR";
        char buf[128];
        snprintf(buf, sizeof(buf), "{\"ok\":true,\"state\":\"%s\",\"program_loaded\":%s}",
                 state_name, dev->program_loaded ? "true" : "false");
        return respond(out_json, out_cap, buf);
    }

    if (strcmp(cmd, "UPLOAD_PROGRAM") == 0) {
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
        scheduler_init(&dev->scheduler, &dev->graph);
        tf_log_reset();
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
            const char *chan_name = events[i].channel < dev->graph.channel_count
                                         ? dev->graph.channel_names[events[i].channel]
                                         : "";
            sb_append(&sb, "{\"tick\":%u,\"kind\":\"%s\",\"channel\":\"%s\",\"value\":%u}",
                       (unsigned)events[i].tick, log_kind_name(events[i].kind), chan_name,
                       (unsigned)events[i].value);
        }
        sb_append(&sb, "]}");
        return sb.len;
    }

    if (strcmp(cmd, "GET_SENSORS") == 0) {
        if (dev->sensors_json == NULL) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no sensor inputs on this board\"}");
        }
        return dev->sensors_json(out_json, out_cap);
    }

    return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"unknown or unsupported command\"}");
}
