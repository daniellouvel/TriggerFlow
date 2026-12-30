#include "tf_program_compiler.h"
#include "block.h"
#include <string.h>
#include <stdlib.h>

/* Was 1024 -- below what a full 32-node program with its connections and
 * editor positions needs (~1500 tokens for the 8 KB TF_RAW_PROGRAM_MAX_LEN),
 * so a big program was refused as malformed (2026-11-01). */
#define TF_COMPILE_MAX_TOKENS 1600

typedef struct {
    char name[24];
} tf_channel_entry_t;

static int intern_channel(tf_channel_entry_t *table, int *count, int max, const char *name) {
    for (int i = 0; i < *count; i++) {
        if (strcmp(table[i].name, name) == 0) return i;
    }
    if (*count >= max) return -1;
    strncpy(table[*count].name, name, sizeof(table[*count].name) - 1);
    table[*count].name[sizeof(table[*count].name) - 1] = '\0';
    return (*count)++;
}

static int find_node_index(const int *json_ids, int node_count, int json_id) {
    for (int i = 0; i < node_count; i++) {
        if (json_ids[i] == json_id) return i;
    }
    return -1;
}

/* Integer param that may arrive as a JSON number or as a numeric string
 * (the editor's select fields always export strings). `fallback` when the
 * key is absent. */
static int32_t param_int(const char *js, const tf_json_token_t *toks, int params_idx, const char *key, int32_t fallback) {
    int idx = tf_json_object_get(js, toks, params_idx, key);
    if (idx < 0) return fallback;
    if (toks[idx].type == TF_JSON_STRING) {
        char buf[16];
        tf_json_string(js, &toks[idx], buf, sizeof(buf));
        return (int32_t)atoi(buf);
    }
    return (int32_t)tf_json_number(js, &toks[idx]);
}

/* Numeric param that may arrive as a JSON number or as a numeric string
 * (2026-11-12). tf_json_number() alone reads a string token as 0, which
 * turned e.g. "count":"3" into a LOOP that never ran its body. */
static double param_number(const char *js, const tf_json_token_t *tok) {
    if (tok->type == TF_JSON_STRING) {
        char buf[24];
        tf_json_string(js, tok, buf, sizeof(buf));
        return atof(buf);
    }
    return tf_json_number(js, tok);
}

static bool type_needs_channel(const char *type) {
    static const char *const TYPES[] = {
        "DIGITAL_OUTPUT", "VALVE", "PWM", "PULSE_OUTPUT", "FLASH_TRIGGER", "CAMERA_TRIGGER",
        "DIGITAL_INPUT", "INPUT_EDGE", "TRIGGER", "PIEZO", "INPUT", "CHRONO",
    };
    for (size_t i = 0; i < sizeof(TYPES) / sizeof(TYPES[0]); i++) {
        if (strcmp(type, TYPES[i]) == 0) return true;
    }
    return false;
}

static tf_compile_result_t error_result(tf_compile_status_t status, int node_index, const char *msg) {
    tf_compile_result_t res;
    res.status = status;
    res.node_index = node_index;
    strncpy(res.message, msg, sizeof(res.message) - 1);
    res.message[sizeof(res.message) - 1] = '\0';
    return res;
}

static tf_compile_result_t ok_result(void) {
    tf_compile_result_t res;
    res.status = TF_COMPILE_OK;
    res.node_index = -1;
    res.message[0] = '\0';
    return res;
}

/* LOGIC's free-form formula (2026-09-21). Recursive-descent parser over
 *   expr   := term ('+' term)*
 *   term   := factor ('.' factor)*
 *   factor := '!' factor | '(' expr ')' | [a-d]
 * emitting reverse Polish directly as each rule returns (postorder), so
 * '.' (AND) binds tighter than '+' (OR) and '!' (NOT) tighter still --
 * ordinary boolean-algebra precedence, matching this project's existing
 * E1.E2/E1+E2 notation (see LOGIC's on-canvas summary). Spaces are
 * skipped; anything else unrecognized is a syntax error, not a silent
 * best-effort guess. */
static bool formula_emit(uint8_t *rpn, uint8_t *len, uint8_t tok) {
    if (*len >= TF_LOGIC_MAX_RPN) return false;
    rpn[(*len)++] = tok;
    return true;
}

static void formula_skip_ws(const char **p) {
    while (**p == ' ' || **p == '\t') (*p)++;
}

static bool formula_parse_expr(const char **p, uint8_t *rpn, uint8_t *len);

static bool formula_parse_factor(const char **p, uint8_t *rpn, uint8_t *len) {
    formula_skip_ws(p);
    if (**p == '!') {
        (*p)++;
        return formula_parse_factor(p, rpn, len) && formula_emit(rpn, len, TF_RPN_NOT);
    }
    if (**p == '(') {
        (*p)++;
        if (!formula_parse_expr(p, rpn, len)) return false;
        formula_skip_ws(p);
        if (**p != ')') return false;
        (*p)++;
        return true;
    }
    if (**p >= 'a' && **p <= 'd') {
        uint8_t tok = (uint8_t)(**p - 'a'); /* TF_RPN_VAR_A..D are 0..3 */
        (*p)++;
        return formula_emit(rpn, len, tok);
    }
    return false;
}

static bool formula_parse_term(const char **p, uint8_t *rpn, uint8_t *len) {
    if (!formula_parse_factor(p, rpn, len)) return false;
    for (;;) {
        formula_skip_ws(p);
        if (**p != '.') return true;
        (*p)++;
        if (!formula_parse_factor(p, rpn, len)) return false;
        if (!formula_emit(rpn, len, TF_RPN_AND)) return false;
    }
}

static bool formula_parse_expr(const char **p, uint8_t *rpn, uint8_t *len) {
    if (!formula_parse_term(p, rpn, len)) return false;
    for (;;) {
        formula_skip_ws(p);
        if (**p != '+') return true;
        (*p)++;
        if (!formula_parse_term(p, rpn, len)) return false;
        if (!formula_emit(rpn, len, TF_RPN_OR)) return false;
    }
}

static bool parse_formula(const char *f, uint8_t *rpn, uint8_t *out_len) {
    const char *p = f;
    uint8_t len = 0;
    if (!formula_parse_expr(&p, rpn, &len)) return false;
    formula_skip_ws(&p);
    if (*p != '\0') return false; /* trailing garbage after a complete expression */
    if (len == 0) return false;
    *out_len = len;
    return true;
}

/* A plug address is an IP or a local name: nothing that could change the request
 * path (2026-11-13). Same rule as the HAL and PLUG_CONFIG. */
static bool plug_text_ok(const char *text) {
    for (const char *p = text; *p != '\0'; p++) {
        bool ok = (*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') ||
                  (*p >= 'A' && *p <= 'Z') || *p == '.' || *p == '-';
        if (!ok) return false;
    }
    return true;
}

/* Execution plan (2026-12-04, E2): classifies every reachable node and gives
 * the STATIC ones their date relative to a reference (START or an input
 * wait). Pure analysis: nothing in the engine reads it yet, so a program runs
 * exactly as before. Rules, same as arm_shots() uses at run time:
 *  - a chain continues only through nodes with a single incoming edge;
 *  - DELAY adds its duration (the live trim is added when it is armed,
 *    never here); a native output keeps the offset of its predecessor;
 *  - an output that waits after itself (response time, pulseWait) ends the
 *    chain: what follows it is DYNAMIC;
 *  - every other block, and every join, is DYNAMIC, and so is whatever
 *    follows it, until an input wait starts a new reference. */
static void add_offset(NodePlan *p, uint32_t add, bool *overflow) {
    uint64_t sum = (uint64_t)p->offset_ticks + add;
    if (sum > 0xFFFFFFFFull) {
        *overflow = true;
    } else {
        p->offset_ticks = (uint32_t)sum;
    }
}

static void analyze_plan(Graph *g) {
    const NodeIR *nodes = g->nodes;
    int count = g->node_count;
    uint16_t stack[TF_MAX_NODES];
    bool no_extend[TF_MAX_NODES] = { false };
    int sp = 0;

    for (int i = 0; i < count; i++) {
        TfBlockRole role = block_plan_role(&nodes[i]);
        if (role == TF_ROLE_START || role == TF_ROLE_EVENT) {
            g->plan[i].klass = (role == TF_ROLE_START) ? TF_PLAN_STATIC : TF_PLAN_EVENT;
            g->plan[i].ref_node = (uint16_t)i;
            g->plan[i].offset_ticks = 0;
            stack[sp++] = (uint16_t)i;
        }
    }
    while (sp > 0) {
        uint16_t n = stack[--sp];
        for (uint8_t k = 0; k < nodes[n].out_edge_count && k < TF_MAX_OUT_EDGES; k++) {
            uint16_t m = nodes[n].out_edges[k];
            if (m == TF_NO_EDGE || m >= count || g->plan[m].klass != TF_PLAN_NONE) {
                continue;
            }
            if (no_extend[n] || nodes[m].in_edge_count != 1) {
                g->plan[m].klass = TF_PLAN_DYNAMIC;
                continue;
            }
            TfBlockRole role = block_plan_role(&nodes[m]);
            if (role != TF_ROLE_DELAY && role != TF_ROLE_OUTPUT) {
                g->plan[m].klass = TF_PLAN_DYNAMIC;
                continue;
            }
            NodePlan *pm = &g->plan[m];
            pm->ref_node = g->plan[n].ref_node;
            pm->offset_ticks = g->plan[n].offset_ticks;
            bool overflow = false;
            if (role == TF_ROLE_DELAY) {
                add_offset(pm, nodes[m].duration_ticks, &overflow);
            } else {
                add_offset(pm, nodes[m].pre_wait_ticks, &overflow);
                pm->armable = (nodes[m].pre_wait_ticks == 0);
                no_extend[m] = nodes[m].latency_ticks > 0 || nodes[m].out_pulse_wait;
            }
            if (overflow) {
                pm->klass = TF_PLAN_DYNAMIC;
                pm->armable = 0;
                continue;
            }
            pm->klass = TF_PLAN_STATIC;
            stack[sp++] = m;
        }
    }
    /* What follows a DYNAMIC node is DYNAMIC too (an input wait, already a
     * root above, keeps its own class). Fixed point: at most one pass per node. */
    for (int pass = 0; pass < count; pass++) {
        bool changed = false;
        for (int n = 0; n < count; n++) {
            if (g->plan[n].klass != TF_PLAN_DYNAMIC) continue;
            for (uint8_t k = 0; k < nodes[n].out_edge_count && k < TF_MAX_OUT_EDGES; k++) {
                uint16_t m = nodes[n].out_edges[k];
                if (m != TF_NO_EDGE && m < count && g->plan[m].klass == TF_PLAN_NONE) {
                    g->plan[m].klass = TF_PLAN_DYNAMIC;
                    changed = true;
                }
            }
        }
        if (!changed) break;
    }
}

tf_compile_result_t tf_compile_program(const char *js, size_t len,
                                        NodeIR *out_nodes, uint16_t max_nodes,
                                        Graph *out_graph, uint16_t *start_node_index) {
    static tf_json_token_t toks[TF_COMPILE_MAX_TOKENS];
    static int json_ids[TF_COMPILE_MAX_NODES];
    static tf_channel_entry_t channels[TF_COMPILE_MAX_CHANNELS];
    int channel_count = 0;

    /* Graph carries the channel safe-state tables (decided 2026-09-16);
     * clear them (and the rest) before populating below. */
    memset(out_graph, 0, sizeof(*out_graph));

    int n = tf_json_parse(js, len, toks, TF_COMPILE_MAX_TOKENS);
    if (n < 0 || toks[0].type != TF_JSON_OBJECT) {
        return error_result(TF_COMPILE_BAD_JSON, -1, "malformed JSON, too many tokens, or root is not an object");
    }

    int version_idx = tf_json_object_get(js, toks, 0, "version");
    if (version_idx < 0 || (int)tf_json_number(js, &toks[version_idx]) != 1) {
        return error_result(TF_COMPILE_UNSUPPORTED_VERSION, -1, "unsupported or missing program \"version\"");
    }

    int nodes_idx = tf_json_object_get(js, toks, 0, "nodes");
    if (nodes_idx < 0 || toks[nodes_idx].type != TF_JSON_ARRAY) {
        return error_result(TF_COMPILE_BAD_JSON, -1, "missing \"nodes\" array");
    }
    int node_count = toks[nodes_idx].size;
    if (node_count > max_nodes || node_count > TF_COMPILE_MAX_NODES) {
        return error_result(TF_COMPILE_TOO_MANY_NODES, -1, "program has more than 32 blocks (TF_MAX_NODES)");
    }

    int cursor = nodes_idx + 1;
    for (int i = 0; i < node_count; i++) {
        int node_obj = cursor;
        cursor = tf_json_skip(toks, node_obj);
        if (toks[node_obj].type != TF_JSON_OBJECT) {
            return error_result(TF_COMPILE_BAD_JSON, i, "node is not an object");
        }

        int id_idx = tf_json_object_get(js, toks, node_obj, "id");
        if (id_idx < 0) return error_result(TF_COMPILE_BAD_JSON, i, "node missing \"id\"");
        int json_id = (int)tf_json_number(js, &toks[id_idx]);
        if (find_node_index(json_ids, i, json_id) >= 0) {
            return error_result(TF_COMPILE_DUPLICATE_NODE_ID, i, "duplicate node id");
        }
        json_ids[i] = json_id;

        int type_idx = tf_json_object_get(js, toks, node_obj, "type");
        if (type_idx < 0) return error_result(TF_COMPILE_BAD_JSON, i, "node missing \"type\"");
        char type_buf[32];
        tf_json_string(js, &toks[type_idx], type_buf, sizeof(type_buf));
        const BlockDescriptor *desc = block_registry_find(type_buf);
        if (!desc) return error_result(TF_COMPILE_UNKNOWN_BLOCK_TYPE, i, "block type not compiled by this firmware build");

        NodeIR node;
        memset(&node, 0, sizeof(node));
        node.descriptor = desc;
        for (int k = 0; k < TF_MAX_OUT_EDGES; k++) {
            node.out_edges[k] = TF_NO_EDGE; /* "port left unwired", not "edge to node 0" */
        }
        for (int k = 0; k < TF_MAX_VALUE_INPUTS; k++) {
            node.value_sources[k] = TF_NO_EDGE;
        }

        bool has_channel = false;
        bool has_channel2 = false;
        bool variable_capture = false;
        int params_idx = tf_json_object_get(js, toks, node_obj, "params");
        if (params_idx >= 0 && toks[params_idx].type == TF_JSON_OBJECT) {
            /* Duration is normalized to microseconds at compile time
             * (docs/05-format-programme.md §5.3): 1 tick == 1 us
             * throughout the engine (docs/07-timing-esp32s3.md §7.7). */
            int duration_idx = tf_json_object_get(js, toks, params_idx, "duration");
            if (duration_idx >= 0) {
                double value = param_number(js, &toks[duration_idx]);
                double multiplier = 1.0;
                int unit_idx = tf_json_object_get(js, toks, params_idx, "unit");
                if (unit_idx >= 0) {
                    char unit_buf[4];
                    tf_json_string(js, &toks[unit_idx], unit_buf, sizeof(unit_buf));
                    if (strcmp(unit_buf, "ms") == 0) multiplier = 1000.0;
                    else if (strcmp(unit_buf, "s") == 0) multiplier = 1000000.0;
                }
                double ticks = value * multiplier;
                if (!(ticks >= 0.0) || ticks > (double)TF_MAX_WAIT_US) {
                    return error_result(TF_COMPILE_BAD_DURATION, i, "duration must be between 0 and 30 minutes");
                }
                node.duration_ticks = (uint32_t)(ticks + 0.5); /* rounded, not truncated */
            }

            /* Channel names ("OUT 1", "PHOTOGATE 1", ...) are interned into
             * small per-program indices; mapping those indices to real
             * GPIO/peripherals is a HAL-level concern for Phase 6, not
             * this compiler's. */
            int channel_idx = tf_json_object_get(js, toks, params_idx, "channel");
            if (channel_idx >= 0) {
                char chan_buf[24];
                tf_json_string(js, &toks[channel_idx], chan_buf, sizeof(chan_buf));
                int ch = intern_channel(channels, &channel_count, TF_COMPILE_MAX_CHANNELS, chan_buf);
                if (ch < 0) return error_result(TF_COMPILE_TOO_MANY_CHANNELS, i, "too many distinct channels in this program");
                node.channel = (uint16_t)ch;
                has_channel = true;
            }

            /* CHRONO's arrival input (2026-11-02), same interning as
             * "channel" (its start input). Read for edges like any input. */
            int channel2_idx = tf_json_object_get(js, toks, params_idx, "channel2");
            if (channel2_idx >= 0 && strcmp(type_buf, "CHRONO") == 0) {
                char chan_buf[24];
                tf_json_string(js, &toks[channel2_idx], chan_buf, sizeof(chan_buf));
                int ch = intern_channel(channels, &channel_count, TF_COMPILE_MAX_CHANNELS, chan_buf);
                if (ch < 0) return error_result(TF_COMPILE_TOO_MANY_CHANNELS, i, "too many distinct channels in this program");
                node.channel2 = (uint16_t)ch;
                has_channel2 = true;
                out_graph->channel_is_input[ch] = true;
                int edge2_idx = tf_json_object_get(js, toks, params_idx, "front2");
                if (edge2_idx >= 0) {
                    char edge_buf[8];
                    tf_json_string(js, &toks[edge2_idx], edge_buf, sizeof(edge_buf));
                    out_graph->channel_edge_falling[ch] = (strcmp(edge_buf, "falling") == 0);
                }
            }

            /* CHRONO: gap between its sensors; DELAY_CALC: distance from
             * the arrival sensor to the target, its motion and the
             * correction (flash latency, resolved by the editor). mm and
             * us, as numbers or numeric strings. */
            if (strcmp(type_buf, "CHRONO") == 0 || strcmp(type_buf, "DELAY_CALC") == 0) {
                int32_t distance = param_int(js, toks, params_idx, "distance", 0);
                node.distance_mm = (uint32_t)(distance > 0 ? distance : 0);
            }
            if (strcmp(type_buf, "DELAY_CALC") == 0) {
                int motion_idx = tf_json_object_get(js, toks, params_idx, "motion");
                if (motion_idx >= 0) node.motion_fall = tf_json_streq(js, &toks[motion_idx], "fall");
                /* "correction" is the user's own figure, "flash_latency" the
                 * one the editor looks up in its flash table for the
                 * compensated output -- kept apart so a downloaded program
                 * still shows what the user typed. */
                node.correction_us = param_int(js, toks, params_idx, "correction", 0) +
                                     param_int(js, toks, params_idx, "flash_latency", 0);
            }

            /* Impulsion mode (2026-09-18): state=="pulse" reuses the
             * exact one-shot mechanism PULSE_OUTPUT etc. already use
             * (out_pulse, checked by exec_digital_output) instead of
             * holding a level -- out_state is left at its default (0)
             * in that case, it's simply not consulted. */
            int state_idx = tf_json_object_get(js, toks, params_idx, "state");
            if (state_idx >= 0) {
                char state_buf[8];
                tf_json_string(js, &toks[state_idx], state_buf, sizeof(state_buf));
                if (strcmp(state_buf, "pulse") == 0) {
                    node.out_pulse = true;
                } else {
                    node.out_state = (strcmp(state_buf, "on") == 0) ? 1 : 0;
                }
            } else if (strcmp(type_buf, "FLASH_TRIGGER") == 0 || strcmp(type_buf, "CAMERA_TRIGGER") == 0) {
                /* 2026-09-21: these two gained on/off/pulse settings (same
                 * as VALVE) today, replacing their old always-pulse-only
                 * behavior. A program saved before today never had a
                 * reason to send "state" at all -- silently switching it
                 * to a held-off level in that case (out_pulse's ordinary
                 * zero-init default) would be exactly the kind of silent
                 * behavior change this project has repeatedly caught and
                 * fixed as real bugs. Defaulting to pulse here preserves
                 * every existing program's actual behavior; only an
                 * explicit "state" (which the editor now always sends,
                 * default "pulse") opts into on/off. */
                node.out_pulse = true;
            }

            /* latency_us (2026-11-12): response time of a valve or flash,
             * written by the editor from its library. Compensated after the
             * connections are known (see below). */
            if (strcmp(type_buf, "VALVE") == 0 || strcmp(type_buf, "FLASH_TRIGGER") == 0) {
                int lat_idx = tf_json_object_get(js, toks, params_idx, "latency_us");
                if (lat_idx >= 0) {
                    double lat = param_number(js, &toks[lat_idx]);
                    if (lat > 0) node.latency_ticks = (uint32_t)(lat + 0.5);
                }
            }

            /* pulseWait (2026-11-06): "on" makes a pulse-mode output hold the
             * graph until its impulsion ends (exec_digital_output). Absent or
             * "off" keeps the old fire-and-continue behavior. */
            if (node.out_pulse) {
                int pw_idx = tf_json_object_get(js, toks, params_idx, "pulseWait");
                if (pw_idx >= 0) {
                    char pw_buf[8];
                    tf_json_string(js, &toks[pw_idx], pw_buf, sizeof(pw_buf));
                    node.out_pulse_wait = (strcmp(pw_buf, "on") == 0);
                }
            }

            /* STOP/RESET safe state (decided 2026-09-16, docs/04 §4.4):
             * only meaningful for level-holding outputs -- a momentary
             * pulse (FLASH_TRIGGER etc., and now a VALVE-family node in
             * impulsion mode, 2026-09-18) already returns to idle on its
             * own once the autonomous peripheral finishes. Defaults to
             * "off" (de-energized) when the param is absent, matching the
             * electrical-safety convention in docs/03 §3.4. */
            bool is_pwm_output = strcmp(type_buf, "PWM") == 0;
            bool is_level_output = (strcmp(type_buf, "VALVE") == 0 || strcmp(type_buf, "DIGITAL_OUTPUT") == 0 ||
                                   strcmp(type_buf, "FLASH_TRIGGER") == 0 || strcmp(type_buf, "CAMERA_TRIGGER") == 0 ||
                                   is_pwm_output) && !node.out_pulse; /* PWM added 2026-09-17: a continuous carrier, not a one-shot pulse.
                                   FLASH_TRIGGER/CAMERA_TRIGGER added 2026-09-21: same settings as VALVE now (see block_registry.c),
                                   so a channel left "on" (not pulse mode) needs a safe state forced at STOP same as any other level output. */
            if (is_level_output && channel_idx >= 0) {
                bool safe_on = false;
                int safe_idx = tf_json_object_get(js, toks, params_idx, "safeState");
                if (safe_idx >= 0) {
                    char safe_buf[8];
                    tf_json_string(js, &toks[safe_idx], safe_buf, sizeof(safe_buf));
                    safe_on = strcmp(safe_buf, "on") == 0;
                }
                out_graph->channel_has_safe_state[node.channel] = true;
                out_graph->channel_safe_state[node.channel] = safe_on;
            }

            /* Pulse-driven channels (2026-09-18): the level is held by the
             * RMT transmission, not by a GPIO register, so STOP/RESET has
             * to abort the transmission instead of writing a safe level --
             * see Graph.channel_is_pulse and scheduler_stop_all(). Covers
             * both the always-momentary family and a VALVE-family node put
             * in impulsion mode, since a long impulsion holds a real load
             * open for its whole width. PULSE_OUTPUT is the only type left
             * that's unconditionally a pulse by name -- FLASH_TRIGGER/
             * CAMERA_TRIGGER dropped out of this list 2026-09-21 (same
             * settings as VALVE now: state on/off/pulse, not always
             * pulse), so they fall through to the node.out_pulse check
             * below like VALVE/DIGITAL_OUTPUT/PWM already do. */
            bool is_pulse_output = strcmp(type_buf, "PULSE_OUTPUT") == 0 ||
                                   node.out_pulse;
            if (is_pulse_output && channel_idx >= 0) {
                out_graph->channel_is_pulse[node.channel] = true;
            }

            if (is_pwm_output && channel_idx >= 0) {
                out_graph->channel_is_pwm[node.channel] = true;

                int duty_idx = tf_json_object_get(js, toks, params_idx, "duty");
                if (duty_idx >= 0) {
                    node.pwm_duty_pct = (uint16_t)param_number(js, &toks[duty_idx]);
                }
                int freq_idx = tf_json_object_get(js, toks, params_idx, "freq");
                if (freq_idx >= 0) {
                    node.pwm_freq_hz = (uint32_t)param_number(js, &toks[freq_idx]);
                }
            }

            /* GET_INPUTS/SET_OUTPUT/GET_LOG bookkeeping (decided
             * 2026-09-17): which channels are read, and whether digitally
             * or as an analog level. IF/COMPARE/LOGIC/NOT moved to wired
             * value operands the same day and no longer read a channel
             * param at all (see the value_ins handling in the connection
             * loop below); VARIABLE is the new direct-hardware reader for
             * capture mode -- mode is parsed further down, so this only
             * marks the channel when a mode was actually given as
             * "capture". */
            bool is_variable = strcmp(type_buf, "VARIABLE") == 0;
            int mode_idx = tf_json_object_get(js, toks, params_idx, "mode");
            char mode_buf[24] = "";
            if (mode_idx >= 0) {
                tf_json_string(js, &toks[mode_idx], mode_buf, sizeof(mode_buf));
            }
            bool is_digital_reader = strcmp(type_buf, "DIGITAL_INPUT") == 0 || strcmp(type_buf, "INPUT_EDGE") == 0 ||
                                      strcmp(type_buf, "TRIGGER") == 0 ||
                                      strcmp(type_buf, "PIEZO") == 0 ||
                                      strcmp(type_buf, "INPUT") == 0 || /* unified editor block, 2026-09-18/21 */
                                      strcmp(type_buf, "CHRONO") == 0 || /* start input; channel2 marked above */
                                      (is_variable && strcmp(mode_buf, "capture_digital") == 0);
            bool is_analog_reader = is_variable && strcmp(mode_buf, "capture_analog") == 0;
            if ((is_digital_reader || is_analog_reader) && channel_idx >= 0) {
                out_graph->channel_is_input[node.channel] = true;
                if (is_analog_reader) {
                    out_graph->channel_is_analog[node.channel] = true;
                }
            }

            /* VARIABLE's mode/literal (2026-09-17). variable_mode: 0 =
             * capture_digital, 1 = capture_analog, 2 = constant
             * (default -- matches the editor's own default param). */
            if (is_variable) {
                if (strcmp(mode_buf, "capture_digital") == 0) node.variable_mode = 0;
                else if (strcmp(mode_buf, "capture_analog") == 0) node.variable_mode = 1;
                else node.variable_mode = 2;
                variable_capture = node.variable_mode != 2;

                int value_idx = tf_json_object_get(js, toks, params_idx, "value");
                if (value_idx >= 0) {
                    node.variable_literal = (int32_t)param_number(js, &toks[value_idx]);
                }
            }

            /* Edge direction (2026-09-17): only INPUT_EDGE/PHOTOGATE ever
             * carried this param from the editor, under "edge" -- absent
             * means rising (Graph is memset to 0, and channel_edge_falling's
             * false is the "rising" state -- see its doc comment in
             * scheduler.h). The unified INPUT block (2026-09-18 editor
             * redesign) renamed the field to "front" without updating this
             * side to match -- found 2026-09-21 while wiring INPUT into the
             * compiler: any program built with the new editor silently kept
             * every channel on the rising-edge default, Front dropdown or
             * not. Check "front" first (what the current editor actually
             * exports), "edge" as a fallback for old INPUT_EDGE/PHOTOGATE
             * saves -- a program only ever has one or the other, never both. */
            if (channel_idx >= 0) {
                int edge_idx = tf_json_object_get(js, toks, params_idx, "front");
                if (edge_idx < 0) {
                    edge_idx = tf_json_object_get(js, toks, params_idx, "edge");
                }
                if (edge_idx >= 0) {
                    char edge_buf[8];
                    tf_json_string(js, &toks[edge_idx], edge_buf, sizeof(edge_buf));
                    out_graph->channel_edge_falling[node.channel] = (strcmp(edge_buf, "falling") == 0);
                }
            }

            /* Manual analog settings of a sensor input (2026-11-01, V3
             * board). Only for INPUT with "tuning":"manual"; absent or
             * "auto" leaves the channel on the board's automatic choice.
             * The editor's gain dropdown exports a string ("8"), threshold
             * a number -- param_int() takes either. Out-of-range values
             * are clamped rather than rejected: the board rounds the gain
             * down to a real MCP6S91 step anyway. */
            if (channel_idx >= 0 && strcmp(type_buf, "INPUT") == 0) {
                int tuning_idx = tf_json_object_get(js, toks, params_idx, "tuning");
                char tuning_buf[8] = "";
                if (tuning_idx >= 0) {
                    tf_json_string(js, &toks[tuning_idx], tuning_buf, sizeof(tuning_buf));
                }
                if (strcmp(tuning_buf, "manual") == 0) {
                    int32_t gain = param_int(js, toks, params_idx, "gain", 1);
                    int32_t threshold = param_int(js, toks, params_idx, "threshold", 1650);
                    int pullup_idx = tf_json_object_get(js, toks, params_idx, "pullup");
                    char pullup_buf[8] = "";
                    if (pullup_idx >= 0) {
                        tf_json_string(js, &toks[pullup_idx], pullup_buf, sizeof(pullup_buf));
                    }
                    out_graph->channel_input_manual[node.channel] = true;
                    out_graph->channel_input_gain[node.channel] = (uint8_t)(gain < 1 ? 1 : (gain > 32 ? 32 : gain));
                    out_graph->channel_input_threshold_mv[node.channel] =
                        (uint16_t)(threshold < 0 ? 0 : (threshold > 3300 ? 3300 : threshold));
                    out_graph->channel_input_pullup[node.channel] = strcmp(pullup_buf, "on") == 0;
                }
            }

            /* COMPARE's operator + threshold. Canonical operator tokens
             * match pc-editor/src/model/blocks.ts's COMPARE field options. */
            int operator_idx = tf_json_object_get(js, toks, params_idx, "operator");
            if (operator_idx >= 0) {
                char op_buf[4];
                tf_json_string(js, &toks[operator_idx], op_buf, sizeof(op_buf));
                if (strcmp(op_buf, "eq") == 0) node.compare_op = 0;
                else if (strcmp(op_buf, "ne") == 0) node.compare_op = 1;
                else if (strcmp(op_buf, "lt") == 0) node.compare_op = 2;
                else if (strcmp(op_buf, "gt") == 0) node.compare_op = 3;
                else if (strcmp(op_buf, "le") == 0) node.compare_op = 4;
                else if (strcmp(op_buf, "ge") == 0) node.compare_op = 5;
                else return error_result(TF_COMPILE_BAD_JSON, i, "unknown COMPARE operator");
            }
            int threshold_idx = tf_json_object_get(js, toks, params_idx, "threshold");
            if (threshold_idx >= 0) {
                node.compare_value = (int32_t)param_number(js, &toks[threshold_idx]);
            }

            /* LOGIC's free-form formula (2026-09-21, replaces the old
             * fixed AND/OR selector): variables a-d, '.'=AND, '+'=OR,
             * '!'=NOT, parentheses, ordinary precedence. Required for a
             * LOGIC node specifically, unlike COMPARE's operator above --
             * there's no sensible default expression to fall back to. */
            if (strcmp(type_buf, "LOGIC") == 0) {
                int formula_idx = tf_json_object_get(js, toks, params_idx, "formula");
                if (formula_idx < 0) {
                    return error_result(TF_COMPILE_BAD_FORMULA, i, "LOGIC requires a \"formula\" param");
                }
                char formula_buf[32];
                tf_json_string(js, &toks[formula_idx], formula_buf, sizeof(formula_buf));
                if (!parse_formula(formula_buf, node.formula_rpn, &node.formula_rpn_len)) {
                    return error_result(TF_COMPILE_BAD_FORMULA, i, "malformed LOGIC formula");
                }
            }

            /* LOOP's target iteration count. */
            int count_idx = tf_json_object_get(js, toks, params_idx, "count");
            if (count_idx >= 0) {
                double count = param_number(js, &toks[count_idx]);
                if (!(count >= 0.0 && count <= TF_LOOP_MAX_COUNT) || count != (double)(int)count) {
                    return error_result(TF_COMPILE_BAD_LOOP_COUNT, i, "LOOP \"count\" must be a whole number from 0 to 65534");
                }
                node.repeat_count = (uint16_t)count;
            }
        }

        if ((type_needs_channel(type_buf) || variable_capture) && !has_channel) {
            return error_result(TF_COMPILE_MISSING_CHANNEL, i, "this block needs a \"channel\" param");
        }
        /* SMART_PLUG (2026-11-13): an address (IP or name on the local network,
         * under 40 characters) and an action "on" or "off". No default action:
         * a plug that switches a load must be told what to do explicitly. */
        if (strcmp(type_buf, "SMART_PLUG") == 0) {
            int addr_idx = tf_json_object_get(js, toks, params_idx, "address");
            int act_idx = tf_json_object_get(js, toks, params_idx, "action");
            char addr_buf[48] = "";
            char act_buf[8] = "";
            if (addr_idx >= 0) {
                tf_json_string(js, &toks[addr_idx], addr_buf, sizeof(addr_buf));
            }
            if (act_idx >= 0) {
                tf_json_string(js, &toks[act_idx], act_buf, sizeof(act_buf));
            }
            if (addr_buf[0] == '\0' || strlen(addr_buf) >= sizeof(out_nodes[i].plug_address)) {
                return error_result(TF_COMPILE_BAD_PLUG, i, "smart plug needs an \"address\" under 40 characters");
            }
            if (strcmp(act_buf, "on") != 0 && strcmp(act_buf, "off") != 0) {
                return error_result(TF_COMPILE_BAD_PLUG, i, "smart plug needs an \"action\" of on or off");
            }
            strcpy(node.plug_address, addr_buf);
            node.plug_on = (strcmp(act_buf, "on") == 0);
        }
        /* Shooting mode (2026-12-03): a START param, "on" or "off", off when
         * absent. On the START block rather than at the top of the file so the
         * editor saves and sends it with the graph like any other param. The
         * board switches its Wi-Fi off while such a program runs; smart plug
         * commands are held meanwhile and sent once it is back (hal_esp32s3.c).
         * "shoot_max_min": how long the Wi-Fi may stay off, in minutes, so the
         * phone can stop a program that never ends (the board's buttons are
         * inside the enclosure). 5 when absent, 0 = no limit, at most
         * TF_SHOOT_MAX_MIN. */
        if (strcmp(type_buf, "START") == 0) {
            out_graph->shoot_max_min = TF_SHOOT_DEFAULT_MIN;
        }
        if (strcmp(type_buf, "START") == 0 && params_idx >= 0 && toks[params_idx].type == TF_JSON_OBJECT) {
            int shoot_idx = tf_json_object_get(js, toks, params_idx, "shoot_mode");
            if (shoot_idx >= 0) {
                if (tf_json_streq(js, &toks[shoot_idx], "on")) {
                    out_graph->shoot_mode = true;
                } else if (!tf_json_streq(js, &toks[shoot_idx], "off")) {
                    return error_result(TF_COMPILE_BAD_SHOOT_MODE, i, "START \"shoot_mode\" must be on or off");
                }
            }
            int max_idx = tf_json_object_get(js, toks, params_idx, "shoot_max_min");
            if (max_idx >= 0) {
                double minutes = param_number(js, &toks[max_idx]);
                if (!(minutes >= 0.0 && minutes <= TF_SHOOT_MAX_MIN) || minutes != (double)(int)minutes) {
                    return error_result(TF_COMPILE_BAD_SHOOT_MODE, i, "START \"shoot_max_min\" must be a whole number of minutes from 0 to 1440");
                }
                out_graph->shoot_max_min = (uint16_t)minutes;
            }
        }
        if (strcmp(type_buf, "CHRONO") == 0 && !has_channel2) {
            return error_result(TF_COMPILE_MISSING_CHANNEL, i, "CHRONO needs a \"channel2\" param");
        }

        out_nodes[i] = node;
    }

    /* Plug table of the program (2026-11-13): name, address, and the state a plug
     * takes when STOP stops the sequence ("none", "on" or "off"). Optional. */
    int plugs_idx = tf_json_object_get(js, toks, 0, "plugs");
    if (plugs_idx >= 0) {
        if (toks[plugs_idx].type != TF_JSON_ARRAY || toks[plugs_idx].size > TF_MAX_PLUGS) {
            return error_result(TF_COMPILE_BAD_PLUG, -1, "plug table must be an array of at most 4 plugs");
        }
        for (int p = 0; p < toks[plugs_idx].size; p++) {
            int el = tf_json_array_get(toks, plugs_idx, p);
            if (el < 0 || toks[el].type != TF_JSON_OBJECT) {
                return error_result(TF_COMPILE_BAD_PLUG, -1, "plug table entries must be objects");
            }
            TfPlug *plug = &out_graph->plugs[out_graph->plug_count];
            int name_idx = tf_json_object_get(js, toks, el, "name");
            int addr_idx = tf_json_object_get(js, toks, el, "address");
            int stop_idx = tf_json_object_get(js, toks, el, "stop");
            char addr_buf[48] = "";
            if (name_idx >= 0) {
                tf_json_string(js, &toks[name_idx], plug->name, sizeof(plug->name));
            }
            if (addr_idx >= 0) {
                tf_json_string(js, &toks[addr_idx], addr_buf, sizeof(addr_buf));
            }
            if (addr_buf[0] == '\0' || strlen(addr_buf) >= sizeof(plug->address) || !plug_text_ok(addr_buf)) {
                return error_result(TF_COMPILE_BAD_PLUG, -1, "plug table: address must be an IP or a local name under 40 characters");
            }
            strcpy(plug->address, addr_buf);
            if (stop_idx >= 0) {
                char stop_buf[8] = "";
                tf_json_string(js, &toks[stop_idx], stop_buf, sizeof(stop_buf));
                if (strcmp(stop_buf, "on") == 0) {
                    plug->stop_set = true;
                    plug->stop_on = true;
                } else if (strcmp(stop_buf, "off") == 0) {
                    plug->stop_set = true;
                    plug->stop_on = false;
                } else if (stop_buf[0] != '\0' && strcmp(stop_buf, "none") != 0) {
                    return error_result(TF_COMPILE_BAD_PLUG, -1, "plug table: stop must be none, on or off");
                }
            }
            out_graph->plug_count++;
        }
    }

    int conns_idx = tf_json_object_get(js, toks, 0, "connections");
    if (conns_idx < 0 || toks[conns_idx].type != TF_JSON_ARRAY) {
        return error_result(TF_COMPILE_BAD_JSON, -1, "missing \"connections\" array");
    }
    int conn_count = toks[conns_idx].size;
    cursor = conns_idx + 1;
    for (int i = 0; i < conn_count; i++) {
        int conn_obj = cursor;
        cursor = tf_json_skip(toks, conn_obj);

        int from_idx = tf_json_object_get(js, toks, conn_obj, "from");
        int to_idx = tf_json_object_get(js, toks, conn_obj, "to");
        if (from_idx < 0 || to_idx < 0) {
            return error_result(TF_COMPILE_BAD_JSON, -1, "connection missing \"from\"/\"to\"");
        }

        int from_node_field = tf_json_object_get(js, toks, from_idx, "node");
        int from_port_field = tf_json_object_get(js, toks, from_idx, "port");
        int to_node_field = tf_json_object_get(js, toks, to_idx, "node");
        int to_port_field = tf_json_object_get(js, toks, to_idx, "port");
        if (from_node_field < 0 || from_port_field < 0 || to_node_field < 0 || to_port_field < 0) {
            return error_result(TF_COMPILE_BAD_JSON, -1, "connection endpoint missing \"node\"/\"port\"");
        }

        int from_json_id = (int)tf_json_number(js, &toks[from_node_field]);
        int to_json_id = (int)tf_json_number(js, &toks[to_node_field]);
        int from_node = find_node_index(json_ids, node_count, from_json_id);
        int to_node = find_node_index(json_ids, node_count, to_json_id);
        if (from_node < 0 || to_node < 0) {
            return error_result(TF_COMPILE_NODE_ID_NOT_FOUND, -1, "connection references an unknown node id");
        }

        char from_port[16];
        tf_json_string(js, &toks[from_port_field], from_port, sizeof(from_port));

        const BlockDescriptor *from_desc = out_nodes[from_node].descriptor;

        int port_slot = -1;
        for (int p = 0; p < from_desc->outs; p++) {
            if (from_desc->out_ports[p] && strcmp(from_desc->out_ports[p], from_port) == 0) {
                port_slot = p;
                break;
            }
        }
        if (port_slot < 0) {
            return error_result(TF_COMPILE_UNKNOWN_PORT, from_node, "unknown output port name for this block type");
        }

        if (from_desc->outs > 1) {
            /* Exclusive named ports (IF/COMPARE/LOGIC/NOT/LOOP):
             * each port is its own out_edges slot, chosen at runtime by
             * exec() via EXEC_BRANCH -- never fan-out. A second wire on
             * the same port would be ambiguous (which one fires?), so
             * it's rejected rather than silently overwriting the first. */
            if (out_nodes[from_node].out_edges[port_slot] != TF_NO_EDGE) {
                return error_result(TF_COMPILE_TOO_MANY_OUT_EDGES, from_node,
                                     "this output port already has a connection");
            }
            out_nodes[from_node].out_edges[port_slot] = (uint16_t)to_node;
        } else {
            /* Single generic "out" port: positional append, since any
             * number of wires from it are all taken every time
             * (true fan-out, docs/08 §8.3), not a choice between them. */
            if (out_nodes[from_node].out_edge_count >= TF_MAX_OUT_EDGES) {
                return error_result(TF_COMPILE_TOO_MANY_OUT_EDGES, from_node, "too many outgoing connections from one node");
            }
            out_nodes[from_node].out_edges[out_nodes[from_node].out_edge_count++] = (uint16_t)to_node;
        }
        out_nodes[to_node].in_edge_count++;

        /* Value consumers (2026-09-18, unified wire model): a block that
         * reads value operands (IF/COMPARE/LOGIC/NOT, value_ins != 0) no
         * longer has a separate "value" port to wire -- every ordinary
         * source wired into its "in" IS one of its operands. Same
         * validation/error codes as the old dedicated from_port=="value"
         * branch, just triggered from here instead. */
        const BlockDescriptor *to_desc = out_nodes[to_node].descriptor;
        if (to_desc->value_ins != 0) {
            if (!from_desc->produces_value) {
                return error_result(TF_COMPILE_UNKNOWN_VALUE_SOURCE, from_node,
                                     "this block type doesn't produce a value");
            }
            NodeIR *to_node_ir = &out_nodes[to_node];
            if (to_desc->value_port_names[0] != NULL) {
                /* Named ports (LOGIC's formula, 2026-09-21): resolved by
                 * matching the connection's to.port string against
                 * value_port_names, not by wiring order -- operand order
                 * changes the result once the formula isn't symmetric
                 * (a+b+c.d != d+c.a+b). */
                char to_port[16];
                tf_json_string(js, &toks[to_port_field], to_port, sizeof(to_port));
                int slot = -1;
                for (int p = 0; p < TF_MAX_PORTS && to_desc->value_port_names[p] != NULL; p++) {
                    if (strcmp(to_desc->value_port_names[p], to_port) == 0) {
                        slot = p;
                        break;
                    }
                }
                if (slot < 0) {
                    return error_result(TF_COMPILE_UNKNOWN_PORT, to_node,
                                         "unknown value input port name for this block type");
                }
                if (to_node_ir->value_sources[slot] != TF_NO_EDGE) {
                    return error_result(TF_COMPILE_TOO_MANY_VALUE_INPUTS, to_node,
                                         "this value input already has a connection");
                }
                to_node_ir->value_sources[slot] = (uint16_t)from_node;
                to_node_ir->value_source_count++;
            } else if (to_desc->value_ins > 0) {
                /* Fixed arity (IF/NOT/COMPARE): exactly one operand. */
                if (to_node_ir->value_source_count >= 1) {
                    return error_result(TF_COMPILE_TOO_MANY_VALUE_INPUTS, to_node,
                                         "this value input already has a connection");
                }
                to_node_ir->value_sources[0] = (uint16_t)from_node;
                to_node_ir->value_source_count = 1;
            } else {
                /* Dynamic arity, positional (no other current user):
                 * append, capped at TF_MAX_VALUE_INPUTS. */
                if (to_node_ir->value_source_count >= TF_MAX_VALUE_INPUTS) {
                    return error_result(TF_COMPILE_TOO_MANY_VALUE_INPUTS, to_node,
                                         "too many value inputs on this node");
                }
                to_node_ir->value_sources[to_node_ir->value_source_count++] = (uint16_t)from_node;
            }
        }
    }

    /* Response-time compensation (2026-11-12). A valve or flash with a latency
     * fires its command early and then holds for that latency, so the event
     * lands on the programmed instant and everything after it keeps its time.
     * The DELAY feeding such nodes is shortened by the largest latency among
     * them; each node then waits (largest - its own latency) before its
     * command, so the faster ones are not commanded too early. Applies only
     * when the DELAY's every output is such a node: otherwise the DELAY is
     * left alone and the nodes just hold (their arrival cannot move). */
    for (int i = 0; i < node_count; i++) {
        NodeIR *d = &out_nodes[i];
        if (strcmp(d->descriptor->type_name, "DELAY") != 0 || d->out_edge_count == 0) {
            continue;
        }
        /* A target with no response time (a plain output, or any other block)
         * counts as 0: it is still waited for, so it keeps its programmed time. */
        uint32_t largest = 0;
        bool any_latency = false;
        bool all_single_entry = true;
        for (uint8_t k = 0; k < d->out_edge_count; k++) {
            NodeIR *t = &out_nodes[d->out_edges[k]];
            if (t->in_edge_count != 1) {
                all_single_entry = false;
                break;
            }
            if (t->latency_ticks > 0) {
                any_latency = true;
            }
            if (t->latency_ticks > largest) {
                largest = t->latency_ticks;
            }
        }
        if (!any_latency || !all_single_entry || d->duration_ticks < largest) {
            continue;
        }
        d->duration_ticks -= largest;
        for (uint8_t k = 0; k < d->out_edge_count; k++) {
            NodeIR *t = &out_nodes[d->out_edges[k]];
            t->pre_wait_ticks = largest - t->latency_ticks;
        }
    }

    for (int i = 0; i < node_count; i++) {
        if (out_nodes[i].in_edge_count > 1 && !out_nodes[i].descriptor->join_capable) {
            return error_result(TF_COMPILE_ILLEGAL_JOIN, i, "multiple incoming connections into a non-join block");
        }
        /* Value wiring (2026-09-17): unlike TF_NO_EDGE's "unwired branch
         * is a legitimate dead end", a value input left unwired is a
         * hard error -- it's an operand the gate needs to mean
         * anything, not an optional exit. */
        int8_t value_ins = out_nodes[i].descriptor->value_ins;
        if (value_ins > 0 && out_nodes[i].value_source_count != (uint8_t)value_ins) {
            return error_result(TF_COMPILE_VALUE_INPUT_COUNT_MISMATCH, i,
                                 "this block requires exactly one wired value input");
        }
        if (value_ins < 0 && out_nodes[i].value_source_count < 1) {
            return error_result(TF_COMPILE_VALUE_INPUT_COUNT_MISMATCH, i,
                                 "this block requires at least one wired value input");
        }
        /* DELAY_CALC needs a CHRONO's measure and its sensor gap: any
         * other value source would give a meaningless delay. */
        if (strcmp(out_nodes[i].descriptor->type_name, "DELAY_CALC") == 0 &&
            strcmp(out_nodes[out_nodes[i].value_sources[0]].descriptor->type_name, "CHRONO") != 0) {
            return error_result(TF_COMPILE_UNKNOWN_VALUE_SOURCE, i, "DELAY_CALC must follow a CHRONO");
        }
    }

    int start_index = -1;
    for (int i = 0; i < node_count; i++) {
        if (strcmp(out_nodes[i].descriptor->type_name, "START") == 0) {
            start_index = i;
            break;
        }
    }
    if (start_index < 0) {
        return error_result(TF_COMPILE_NO_START_NODE, -1, "program has no START node");
    }
    *start_node_index = (uint16_t)start_index;

    out_graph->nodes = out_nodes;
    out_graph->node_count = (uint16_t)node_count;
    out_graph->channel_count = (uint16_t)channel_count;
    for (int c = 0; c < channel_count; c++) {
        strncpy(out_graph->channel_names[c], channels[c].name, sizeof(out_graph->channel_names[c]) - 1);
    }
    analyze_plan(out_graph);
    return ok_result();
}
