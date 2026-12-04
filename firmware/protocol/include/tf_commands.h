#ifndef TF_COMMANDS_H
#define TF_COMMANDS_H

#include "scheduler.h"
#include "tf_update.h"
#include "tf_program_compiler.h"
#include "tf_input_test.h"
#include <stddef.h>
#include <stdbool.h>

/*
 * Command dispatch (docs/04-protocole-communication.md §4.4). Takes one
 * decoded JSON command object (already unwrapped from its tf_framing
 * frame by the caller) and returns a JSON response.
 *
 * Covers CONNECT, GET_INFO, GET_STATUS, UPLOAD_PROGRAM, DOWNLOAD_PROGRAM,
 * START, STOP, RESET, PAUSE, RESUME (added 2026-09-16 -- not in the
 * original docs/04 §4.4 table, needed so PAUSE has a way back),
 * GET_INPUTS, SET_OUTPUT, GET_LOG, GET_SENSORS (2026-11-01, see
 * tf_device_t.sensors_json), PROBE_INPUT, WATCH_INPUT, WATCH_STATUS,
 * WATCH_STOP (2026-11-02, see tf_device_t.input_test).
 *
 * GET_INPUTS/SET_OUTPUT/GET_LOG (added 2026-09-17) only know about
 * channels the currently-loaded program actually interned at compile
 * time (Graph.channel_names) -- there is no channel registry
 * independent of a program, so manual I/O testing before any upload
 * isn't possible yet. That's a real gap, not an oversight: it needs a
 * HAL channel registry this project doesn't have before Phase 6 (real
 * GPIO pin mapping) exists anyway.
 */

typedef enum {
    TF_ENGINE_IDLE,
    TF_ENGINE_RUNNING,
    TF_ENGINE_PAUSED,
    TF_ENGINE_ERROR
} tf_engine_state_t;

#define TF_RAW_PROGRAM_MAX_LEN 8192

typedef struct {
    Scheduler scheduler;
    Graph graph;
    NodeIR nodes[TF_COMPILE_MAX_NODES];
    uint16_t start_node;
    bool program_loaded;
    tf_engine_state_t state;
    /* Why the last sequence was stopped by the device itself, NULL if it
     * wasn't (2026-11-12). A short machine word ("branches"), sent as
     * "fault" by GET_STATUS until the next START or UPLOAD_PROGRAM. */
    const char *fault;
    /* Code of the last UPLOAD_PROGRAM refused by the compiler, as its
     * tf_compile_status_t value; 0 when the last upload was accepted or none
     * was made. Read by the status LED (2026-12-01): N blinks = code N. */
    uint8_t upload_error;

    /* Mise à jour firmware par USB (2026-11-06) : état de la mise à jour et
     * E/S vers la partition OTA, fournies par le HAL (tf_device_set_update_io). */
    tf_update_state_t update;
    tf_update_io_t update_io;
    bool update_io_set;

    /* DOWNLOAD_PROGRAM needs the original JSON verbatim, not just the
     * compiled IR (docs/04 §4.4) -- kept as-uploaded, not re-serialized
     * from the IR (which has already lost node positions, names, etc). */
    char raw_program_json[TF_RAW_PROGRAM_MAX_LEN];
    size_t raw_program_len;

    /* GET_SENSORS (2026-11-01): optional board hook, NULL where the board
     * has no sensor front end (DevKit, host tests). Writes the complete
     * JSON response into `out` and returns its length, 0 if it didn't
     * fit. Runs under the engine lock, so it must answer
     * from cached values rather than touch a bus -- the protocol layer
     * stays HAL-agnostic, the board supplies this. */
    size_t (*sensors_json)(char *out, size_t cap);

    /* Chip temperature for GET_STATUS (2026-12-03, thermal measurement): optional
     * board hook, NULL where there is no probe (host tests). Writes the last
     * cached reading in degrees Celsius and returns true, or returns false when
     * none has been read yet. Never touches the sensor: it runs under the
     * engine lock. */
    bool (*chip_temp_c)(float *out);

    /* Edges the GPIO/timer ISR could not queue for the engine task because the
     * queue was full (2026-12-04): optional board hook, NULL on host tests.
     * Counted since boot. Must be a plain atomic read, no lock. */
    uint32_t (*lost_queue_full)(void);

    /* PROBE_INPUT / WATCH_INPUT (2026-11-02): optional board hook, NULL
     * where the inputs have no adjustable threshold (DevKit, host). See
     * tf_input_test.h. Refused while a program runs or is paused: the test
     * takes the input's threshold over. */
    const tf_input_test_ops_t *input_test;
    /* Input (1-based) under WATCH_INPUT, 0 if none. Ended by WATCH_STOP,
     * by a new PROBE_INPUT/WATCH_INPUT and by START. */
    int watch_input;

    /* Set by tf_dispatch_command() for every command that can change what
     * the hardware layer has to follow (program, channel bindings, input
     * settings, engine state); left alone by the read-only ones (GET_STATUS,
     * GET_LOG, ...). The board layer clears it once it has re-synced, so
     * the editor's once-a-second poll costs the engine no lock
     * (2026-11-04). Starts true. */
    volatile bool needs_sync;

    /* Engine lock (2026-12-02), NULL where nothing runs beside the commands
     * (host tests). tf_dispatch_command() takes it itself: for the whole
     * command in general, but only to copy what they read for the commands
     * the web page and the editor poll (GET_STATUS, PEEK_LOG, ...), so the
     * engine never waits for an answer being built. */
    void (*engine_lock)(void *ctx);
    void (*engine_unlock)(void *ctx);
    void *engine_lock_ctx;
} tf_device_t;

void tf_device_init(tf_device_t *dev);

/* Branche le stockage de mise à jour fourni par le HAL (sans lui, les commandes
 * UPDATE_* répondent « non supporté »). */
void tf_device_set_update_io(tf_device_t *dev, const tf_update_io_t *io);

/* Commands must run one at a time: the caller serializes every call (on the
 * board, a command lock shared by USB, the web page and the board task, that
 * the engine never takes). The engine lock is taken here, see
 * tf_device_t.engine_lock.
 *
 * `js`/`len` is one command object, e.g. {"cmd":"START"}. Writes the JSON
 * response into `out_json` (capacity `out_cap`) and returns its length
 * (excluding the NUL terminator, which is still written), or 0 if
 * `out_cap` was too small for the response. */
size_t tf_dispatch_command(tf_device_t *dev, const char *js, size_t len, char *out_json, size_t out_cap);

#endif /* TF_COMMANDS_H */
