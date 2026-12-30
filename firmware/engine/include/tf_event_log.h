#ifndef TF_EVENT_LOG_H
#define TF_EVENT_LOG_H

#include <stdint.h>
#include <stddef.h>

/*
 * Debug/monitoring event ring buffer (docs/02-architecture-logicielle.md
 * §2.3, docs' §12 "mode debug"): the engine pushes timestamped hardware
 * actions here as they happen; GET_LOG (tf_commands.c) drains it. Never
 * blocks the engine -- if the buffer is full, the oldest entry is
 * overwritten, exactly like docs/02 §2.3 describes for the real
 * ring-buffer-to-USB path.
 *
 * Hardware-action events (output writes, pulses, input arrivals -- the
 * concrete actions from the docs/06-moteur-de-blocs.md §12 example:
 * "VALVE1 ON", "PHOTOGATE1", "FLASH ON"/"FLASH OFF") are pushed from
 * block_registry.c's executors and scheduler.c's input dispatch, so it
 * works the same way regardless of which HAL backend (mock today, real
 * hardware later) is behind hal_digital_write/hal_pulse_output.
 *
 * TF_LOG_NODE_EXEC (added 2026-09-17, for the PC editor's per-block
 * "executed" indicator, docs/05 -- a plain GET_LOG-driven progress
 * trace, not a new push channel) is pushed once from scheduler.c's
 * single exec() dispatch point for every node, control-flow blocks
 * (DELAY/IF/LOOP/...) included, unlike the hardware-action kinds above
 * which only cover blocks that actually touch the HAL. `channel` holds
 * the compiled node index (matches the uploaded program JSON's `nodes`
 * array position, tf_program_compiler.c preserves that order 1:1) --
 * `value` is unused for this kind.
 */

/* Was 64 (2026-11-12): every executed block pushes a node_exec event, so a
 * LOOP of a few dozen passes overwrote the start of its own run -- CHRONO
 * measures included -- before the once-a-second GET_LOG could drain it.
 * 16 bytes per entry, 4 KB of static RAM. */
#define TF_LOG_CAPACITY 256

/* Derniers événements gardés pour PEEK_LOG (page web), indépendants du
 * drain de GET_LOG (2026-11-14) : 32 entrées, 512 octets de RAM statique. */
#define TF_LOG_RECENT_CAPACITY 32

typedef enum {
    TF_LOG_START,
    TF_LOG_OUTPUT_WRITE,
    TF_LOG_PULSE,
    TF_LOG_INPUT_EVENT,
    TF_LOG_NODE_EXEC,
    TF_LOG_MEASURE,    /* CHRONO (2026-11-02): node index, measured us (0 = arrival not seen in time) */
    TF_LOG_DELAY_CALC, /* DELAY_CALC: node index, delay actually waited in us */
    TF_LOG_PLUG,       /* SMART_PLUG (2026-11-13): command sent, value = 1 on / 0 off (acknowledgement is not journalled yet) */
    TF_LOG_VALVE_REFUSED /* 2026-12-30: valve left closed, too many open; value = the limit */
} tf_log_kind_t;

typedef struct {
    uint32_t tick;
    tf_log_kind_t kind;
    uint16_t channel;   /* meaningless for TF_LOG_START; node index for TF_LOG_NODE_EXEC */
    uint32_t value;     /* level (0/1) for OUTPUT_WRITE/INPUT_EVENT; width_ticks for PULSE; unused for NODE_EXEC */
} tf_log_event_t;

void tf_log_reset(void);
void tf_log_push(tf_log_kind_t kind, uint32_t tick, uint16_t channel, uint32_t value);

/* Copies up to `max` oldest-first entries into `out` and removes exactly
 * those from the buffer. Entries beyond `max` stay for the next call
 * (this is a drain, not a peek: nothing re-reads the same entry twice). */
size_t tf_log_drain(tf_log_event_t *out, size_t max);

/* Copies up to `max` of the NEWEST entries into `out`, oldest-first, and
 * removes nothing (2026-11-14, for the phone page's live view: the editor's
 * GET_LOG drain must not lose what the page looked at). Returns the count. */
size_t tf_log_peek_recent(tf_log_event_t *out, size_t max);

/* Entries overwritten before anything drained them, since the last call
 * (or tf_log_reset()). Reading it resets it. */
uint32_t tf_log_take_dropped(void);

#endif /* TF_EVENT_LOG_H */
