#ifndef TF_PROGRAM_COMPILER_H
#define TF_PROGRAM_COMPILER_H

#include "tf_json.h"
#include "scheduler.h"
#include <stdint.h>

/*
 * JSON program (docs/05-format-programme.md) -> executable IR
 * (docs/05 §5.4, docs/06-moteur-de-blocs.md §6.1: "le GUI ne manipule et
 * ne sauvegarde que le JSON [...] l'IR est un détail d'implémentation du
 * moteur ESP32"). This is that compilation step.
 *
 * Bounds: TF_COMPILE_MAX_NODES/TF_COMPILE_MAX_CHANNELS are this build's
 * limits on program complexity, independent of whatever `max_nodes` the
 * caller passes for output storage (docs/05 §5.4: "rejeter l'upload avec
 * une erreur explicite si une limite structurelle est dépassée [...]
 * plutôt que de tronquer silencieusement").
 *
 * Not reentrant: tf_compile_program keeps its working tables in static
 * storage to avoid stack/heap use for a moderately large token buffer.
 * Fine for its actual use (one UPLOAD_PROGRAM command processed at a
 * time, docs/04 §4.2), not fine to call concurrently from two contexts.
 */

/* Tied to the engine's own tables (2026-11-01). It was 64 while the
 * Scheduler sizes join_arrivals/loop_counters/node_values/logic_seen by
 * TF_MAX_NODES (32), so a 33-to-64-block program compiled fine and then
 * wrote past those arrays at run time. Decided to stay at 32 blocks;
 * going to 64 is possible and cheap in RAM (raise TF_MAX_NODES in
 * scheduler.h), but such programs would also need TF_RAW_PROGRAM_MAX_LEN
 * (tf_commands.h) raised to ~16 KB -- 8 KB holds about 45 linked blocks
 * with editor positions -- along with the USB buffers derived from it and
 * the JSON token limits (tf_commands.c, tf_program_compiler.c). */
#define TF_COMPILE_MAX_NODES TF_MAX_NODES
#define TF_COMPILE_MAX_CHANNELS TF_MAX_CHANNELS

typedef enum {
    TF_COMPILE_OK = 0,
    TF_COMPILE_BAD_JSON,
    TF_COMPILE_UNSUPPORTED_VERSION,
    TF_COMPILE_TOO_MANY_NODES,
    TF_COMPILE_TOO_MANY_CHANNELS,
    TF_COMPILE_TOO_MANY_OUT_EDGES,
    TF_COMPILE_UNKNOWN_BLOCK_TYPE,
    TF_COMPILE_UNKNOWN_PORT,
    TF_COMPILE_NODE_ID_NOT_FOUND,
    TF_COMPILE_DUPLICATE_NODE_ID,
    TF_COMPILE_ILLEGAL_JOIN,
    TF_COMPILE_NO_START_NODE,
    /* VARIABLE + logic-gate value wiring (2026-09-17): */
    TF_COMPILE_UNKNOWN_VALUE_SOURCE,        /* a "value" edge's source doesn't produce a value */
    TF_COMPILE_TOO_MANY_VALUE_INPUTS,       /* would exceed TF_MAX_VALUE_INPUTS on one node */
    TF_COMPILE_VALUE_INPUT_COUNT_MISMATCH,  /* wired value_source_count doesn't match value_ins */
    /* LOGIC's free-form formula (2026-09-21): missing, empty, or a syntax
     * error (unknown character, unbalanced parentheses, variable outside
     * a-d, or the RPN buffer would overflow -- see TF_LOGIC_MAX_RPN). */
    TF_COMPILE_BAD_FORMULA,
    /* 2026-11-12: a duration that is negative or above TF_MAX_WAIT_US. */
    TF_COMPILE_BAD_DURATION,
    /* 2026-11-12: a block that drives or reads a channel has no "channel"
     * param. It used to fall back to channel 0 in silence. */
    TF_COMPILE_MISSING_CHANNEL,
    TF_COMPILE_BAD_PLUG,  /* SMART_PLUG without a usable address, or action not on/off (2026-11-13) */
    /* 2026-12-03: START's "shoot_mode" other than "on" or "off", or a
     * "shoot_max_min" that is not a whole number from 0 to TF_SHOOT_MAX_MIN. */
    TF_COMPILE_BAD_SHOOT_MODE,
    /* 2026-12-30: LOOP "count" that is not a whole number from 0 to
     * TF_LOOP_MAX_COUNT. 100000 used to run 34464 times in silence, and 65535
     * never ended (the 16-bit counter wrapped before passing it). */
    TF_COMPILE_BAD_LOOP_COUNT
} tf_compile_status_t;

/* Longest duration a program may ask for (DELAY, CHRONO's maximum wait, a
 * pulse): 30 minutes. The engine compares 32-bit microsecond ticks with a
 * signed difference (tf_tick_reached(), scheduler.h), which is only right
 * while a deadline is less than ~35.8 minutes ahead -- a longer DELAY was
 * taken as already due and ended at once. */
#define TF_MAX_WAIT_US 1800000000u

/* Largest LOOP count: the 16-bit counter must be able to go one past it. */
#define TF_LOOP_MAX_COUNT 65534

/* Shooting mode (2026-12-03): longest time the Wi-Fi may stay off, in minutes
 * (START "shoot_max_min"), and the value used when the param is absent. */
#define TF_SHOOT_MAX_MIN 1440
#define TF_SHOOT_DEFAULT_MIN 5

typedef struct {
    tf_compile_status_t status;
    int node_index; /* -1 if not applicable; else the compiled node index involved */
    char message[96];
} tf_compile_result_t;

tf_compile_result_t tf_compile_program(const char *js, size_t len,
                                        NodeIR *out_nodes, uint16_t max_nodes,
                                        Graph *out_graph, uint16_t *start_node_index);

#endif /* TF_PROGRAM_COMPILER_H */
