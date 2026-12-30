/*
 * tf_validate -- compile-only check of an exported program JSON, using the
 * real tf_compile_program() (protocol/src/tf_program_compiler.c), the exact
 * same code that runs on the ESP32-S3. Reports whether UPLOAD_PROGRAM would
 * accept the file, and why not if it wouldn't -- nothing here executes or
 * schedules anything, so this is not the software simulation of the
 * controller CLAUDE.md rules out (see that file's "No software simulation
 * of the controller" entry): it's the same compile step docs/05
 * §5.4/§5.5 already requires the firmware to run before ever touching the
 * scheduler.
 *
 * Usage: tf_validate <program.json>
 *        tf_validate -            (read from stdin)
 */

#include "tf_program_compiler.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *status_name(tf_compile_status_t s) {
    switch (s) {
        case TF_COMPILE_OK: return "OK";
        case TF_COMPILE_BAD_JSON: return "BAD_JSON";
        case TF_COMPILE_UNSUPPORTED_VERSION: return "UNSUPPORTED_VERSION";
        case TF_COMPILE_TOO_MANY_NODES: return "TOO_MANY_NODES";
        case TF_COMPILE_TOO_MANY_CHANNELS: return "TOO_MANY_CHANNELS";
        case TF_COMPILE_TOO_MANY_OUT_EDGES: return "TOO_MANY_OUT_EDGES";
        case TF_COMPILE_UNKNOWN_BLOCK_TYPE: return "UNKNOWN_BLOCK_TYPE";
        case TF_COMPILE_UNKNOWN_PORT: return "UNKNOWN_PORT";
        case TF_COMPILE_NODE_ID_NOT_FOUND: return "NODE_ID_NOT_FOUND";
        case TF_COMPILE_DUPLICATE_NODE_ID: return "DUPLICATE_NODE_ID";
        case TF_COMPILE_ILLEGAL_JOIN: return "ILLEGAL_JOIN";
        case TF_COMPILE_NO_START_NODE: return "NO_START_NODE";
        case TF_COMPILE_UNKNOWN_VALUE_SOURCE: return "UNKNOWN_VALUE_SOURCE";
        case TF_COMPILE_TOO_MANY_VALUE_INPUTS: return "TOO_MANY_VALUE_INPUTS";
        case TF_COMPILE_VALUE_INPUT_COUNT_MISMATCH: return "VALUE_INPUT_COUNT_MISMATCH";
        case TF_COMPILE_BAD_FORMULA: return "BAD_FORMULA";
        case TF_COMPILE_BAD_DURATION: return "BAD_DURATION";
        case TF_COMPILE_MISSING_CHANNEL: return "MISSING_CHANNEL";
        case TF_COMPILE_BAD_PLUG: return "BAD_PLUG";
        case TF_COMPILE_BAD_SHOOT_MODE: return "BAD_SHOOT_MODE";
        case TF_COMPILE_BAD_LOOP_COUNT: return "BAD_LOOP_COUNT";
        default: return "?";
    }
}

static char *read_all(FILE *f, size_t *out_len) {
    size_t cap = 8192, len = 0;
    char *buf = malloc(cap);
    if (!buf) return NULL;
    for (;;) {
        if (len == cap) {
            cap *= 2;
            char *grown = realloc(buf, cap);
            if (!grown) { free(buf); return NULL; }
            buf = grown;
        }
        size_t n = fread(buf + len, 1, cap - len, f);
        len += n;
        if (n == 0) break;
    }
    *out_len = len;
    return buf;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s <program.json>|-\n", argv[0]);
        return 2;
    }

    FILE *f = strcmp(argv[1], "-") == 0 ? stdin : fopen(argv[1], "rb");
    if (!f) {
        fprintf(stderr, "tf_validate: cannot open %s\n", argv[1]);
        return 2;
    }
    size_t len = 0;
    char *js = read_all(f, &len);
    if (f != stdin) fclose(f);
    if (!js) {
        fprintf(stderr, "tf_validate: out of memory reading input\n");
        return 2;
    }

    static NodeIR nodes[TF_COMPILE_MAX_NODES];
    Graph graph;
    uint16_t start_node_index = 0;

    tf_compile_result_t result = tf_compile_program(js, len, nodes, TF_COMPILE_MAX_NODES,
                                                      &graph, &start_node_index);
    free(js);

    if (result.status == TF_COMPILE_OK) {
        printf("OK -- compiles cleanly: %u noeuds, %u canaux, START au noeud %u\n",
               graph.node_count, graph.channel_count, start_node_index);
        return 0;
    }

    fprintf(stderr, "ECHEC [%s]", status_name(result.status));
    if (result.node_index >= 0) {
        fprintf(stderr, " (noeud compile #%d)", result.node_index);
    }
    fprintf(stderr, ": %s\n", result.message);
    return 1;
}
