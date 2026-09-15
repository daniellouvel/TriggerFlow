#ifndef TF_BLOCK_H
#define TF_BLOCK_H

#include <stdint.h>

/*
 * Block descriptor table (docs/06-moteur-de-blocs.md §6.4).
 *
 * Adding a new block TYPE means adding one BlockDescriptor entry in
 * block_registry.c. The scheduler never switches on a block type name --
 * it only ever calls descriptor->exec through this table. That is what
 * keeps the catalogue extensible without touching scheduler.c.
 */

typedef struct Scheduler Scheduler;
typedef struct ExecContext ExecContext;
typedef struct NodeIR NodeIR;

typedef enum {
    /* Pure/software step already done -- engine advances immediately to
     * this node's outgoing edge(s). Used by control blocks (START, IF, ...)
     * and by blocks that armed an autonomous peripheral and don't need to
     * wait for it in software (e.g. FLASH_TRIGGER via hal_pulse_output). */
    EXEC_CONTINUE,

    /* exec() has set ctx->wait_until_tick (via hal_now_ticks() + duration).
     * The scheduler parks this context until scheduler_on_timer_tick()
     * reports a tick >= that target. */
    EXEC_WAIT_TIMER,

    /* exec() has set ctx->waiting_channel. The scheduler parks this
     * context until scheduler_on_input_event() reports that channel. */
    EXEC_WAIT_INPUT,

    /* END/STOP: this branch of the sequence terminates, its context is
     * freed back to the pool. */
    EXEC_HALT
} exec_result_t;

typedef exec_result_t (*block_exec_fn)(Scheduler *s, ExecContext *ctx, const NodeIR *node);

typedef struct {
    /* Stable machine identifier, e.g. "DELAY", "VALVE", "WAIT_INPUT".
     * Matches the JSON "type" field (docs/05-format-programme.md). Never
     * translated or shown to the user as-is -- the GUI maps it to a
     * display label via the i18n key table (docs/10-internationalisation.md
     * §10.2/§10.3). */
    const char *type_name;
    block_exec_fn exec;
} BlockDescriptor;

/* Linear lookup is fine here: it only runs once per node, at graph-load
 * time on the real firmware (docs/05-format-programme.md §5.4), never on
 * the timing-critical path. */
const BlockDescriptor *block_registry_find(const char *type_name);

#endif /* TF_BLOCK_H */
