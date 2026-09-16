#include "tf_commands.h"
#include "tf_json.h"
#include "hal.h"
#include <string.h>
#include <stdio.h>

/* Must be large enough to hold the outer {"cmd":...} envelope AND, for
 * UPLOAD_PROGRAM, the entire embedded program object -- this parse walks
 * the whole payload once just to find "cmd" and "program"'s span. */
#define TF_CMD_MAX_TOKENS 1100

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

        tf_compile_result_t res = tf_compile_program(program_js, program_len, dev->nodes,
                                                       TF_COMPILE_MAX_NODES, &dev->graph, &dev->start_node);
        if (res.status != TF_COMPILE_OK) {
            char buf[192];
            snprintf(buf, sizeof(buf), "{\"ok\":false,\"error\":\"%s\",\"node_index\":%d}",
                     res.message, res.node_index);
            dev->program_loaded = false;
            return respond(out_json, out_cap, buf);
        }
        dev->program_loaded = true;
        dev->state = TF_ENGINE_IDLE;
        scheduler_init(&dev->scheduler, &dev->graph);
        return respond(out_json, out_cap, "{\"ok\":true}");
    }

    if (strcmp(cmd, "START") == 0) {
        if (!dev->program_loaded) {
            return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"no program loaded\"}");
        }
        scheduler_init(&dev->scheduler, &dev->graph);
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

    return respond(out_json, out_cap, "{\"ok\":false,\"error\":\"unknown or unsupported command\"}");
}
