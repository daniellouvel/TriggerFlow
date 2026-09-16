#ifndef TF_COMMANDS_H
#define TF_COMMANDS_H

#include "scheduler.h"
#include "tf_program_compiler.h"
#include <stddef.h>
#include <stdbool.h>

/*
 * Command dispatch (docs/04-protocole-communication.md §4.4). Takes one
 * decoded JSON command object (already unwrapped from its tf_framing
 * frame by the caller) and returns a JSON response.
 *
 * Covers CONNECT, GET_INFO, GET_STATUS, UPLOAD_PROGRAM, START, STOP,
 * RESET, PAUSE, and RESUME (added 2026-09-16 -- not in the original
 * docs/04 §4.4 table, needed so PAUSE has a way back; see scheduler.h's
 * scheduler_pause/scheduler_resume for the "suspendre et reprendre pile
 * où ça s'était arrêté" semantics decided that day). GET_INPUTS/SET_OUTPUT
 * (need a real HAL with real channels wired up, Phase 6), DOWNLOAD_PROGRAM
 * (needs the original JSON kept around, not just the compiled IR) and
 * GET_LOG (needs the event ring buffer from docs/02 §2.3) are not
 * implemented -- they get the generic "unknown or unsupported command"
 * response, not a guess.
 */

typedef enum {
    TF_ENGINE_IDLE,
    TF_ENGINE_RUNNING,
    TF_ENGINE_PAUSED,
    TF_ENGINE_ERROR
} tf_engine_state_t;

typedef struct {
    Scheduler scheduler;
    Graph graph;
    NodeIR nodes[TF_COMPILE_MAX_NODES];
    uint16_t start_node;
    bool program_loaded;
    tf_engine_state_t state;
} tf_device_t;

void tf_device_init(tf_device_t *dev);

/* `js`/`len` is one command object, e.g. {"cmd":"START"}. Writes the JSON
 * response into `out_json` (capacity `out_cap`) and returns its length
 * (excluding the NUL terminator, which is still written), or 0 if
 * `out_cap` was too small for the response. */
size_t tf_dispatch_command(tf_device_t *dev, const char *js, size_t len, char *out_json, size_t out_cap);

#endif /* TF_COMMANDS_H */
