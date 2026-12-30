#ifndef TF_BLOCK_H
#define TF_BLOCK_H

#include <stdint.h>
#include <stdbool.h>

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
    EXEC_HALT,

    /* Exclusive conditional branch (IF/COMPARE/LOGIC/NOT/LOOP,
     * decided 2026-09-16): exec() has set ctx->chosen_port to the index of
     * the ONE output port to take. Unlike EXEC_CONTINUE, this never fans
     * out to the other ports -- a condition's untaken branch is simply not
     * followed, not run in parallel. If out_edges[chosen_port] is
     * TF_NO_EDGE (that port was left unwired), the context is freed, same
     * as reaching a dead end. */
    EXEC_BRANCH,

    /* CHRONO (2026-11-02): exec() has set ctx->waiting_channel (and maybe
     * ctx->has_timeout + wait_until_tick) and ctx->phase. The context
     * waits like EXEC_WAIT_INPUT, but on the event (or the timeout) the
     * scheduler runs exec() again on this SAME node instead of moving on
     * -- how a block waits for two things in turn. ctx->ref_tick is the
     * event's timestamp (or the deadline) when exec() runs again. */
    EXEC_WAIT_INPUT_REENTER
} exec_result_t;

typedef exec_result_t (*block_exec_fn)(Scheduler *s, ExecContext *ctx, const NodeIR *node);

#define TF_MAX_PORTS 4

typedef struct {
    /* Stable machine identifier, e.g. "DELAY", "VALVE", "WAIT_INPUT".
     * Matches the JSON "type" field (docs/05-format-programme.md). Never
     * translated or shown to the user as-is -- the GUI maps it to a
     * display label via the i18n key table (docs/10-internationalisation.md
     * §10.2/§10.3). */
    const char *type_name;
    block_exec_fn exec;

    /* Port shape, mirrored from the GUI catalog (pc-editor/src/model/blocks.ts)
     * so the JSON->IR compiler (program_compiler.c) can map port name
     * strings ("out", "true", "false", ...) to a deterministic out_edges[]
     * slot, and validate the number of connections against the schema
     * instead of trusting the incoming JSON blindly. */
    uint8_t ins;   /* 0 or 1 in this engine -- multiple incoming edges into
                     * the single "in" port is the join case (docs/08 §8.3),
                     * not multiple distinct input ports. */
    uint8_t outs;  /* number of distinct output ports */
    const char *out_ports[TF_MAX_PORTS]; /* NULL past index `outs`; a single
                                           * unnamed output port is {"out"} */

    /* Mirrors the GUI's joinCapable flag (pc-editor/src/model/blocks.ts):
     * whether this block type may legally have more than one incoming
     * connection (an explicit join point, docs/08 §8.3). The compiler
     * (program_compiler.c) rejects an uploaded program that gives a
     * non-join-capable block multiple incoming edges, rather than
     * trusting the client to have enforced this already. */
    bool join_capable;

    /* LOOP (decided 2026-09-16; its COUNTER alias was removed 2026-09-18)
     * and LOGIC (decided 2026-09-21, for short-circuit evaluation -- see
     * exec_logic's doc comment in block_registry.c): this node may have >1
     * incoming edge WITHOUT behaving as a barrier join -- every arrival
     * runs exec() immediately instead of waiting for all incoming edges
     * before proceeding. LOOP bumps a per-node iteration counter
     * (scheduler_bump_counter); LOGIC re-evaluates its formula with
     * 3-valued logic and only actually branches once it's determined,
     * latching that itself so later same-round arrivals are absorbed. See
     * scheduler.c's join-check for exactly where this matters. */
    bool counting_gate;

    /* Value wiring (2026-09-17, VARIABLE + real logic-gate inputs):
     * 0 = this block has no value input; N > 0 = exactly N value inputs
     * required (IF/NOT/COMPARE: 1); -1 = dynamic/variadic, 1..
     * TF_MAX_VALUE_INPUTS accepted (AND/OR). Mirrors the GUI's
     * `valueIns` (pc-editor/src/model/blocks.ts). The compiler
     * (program_compiler.c) rejects a node whose wired value_source_count
     * doesn't match this, rather than defaulting a missing operand to 0
     * -- a value input is an operand a gate needs to mean anything, not
     * an optional branch like TF_NO_EDGE's "left unwired" convention. */
    int8_t value_ins;

    /* Whether this block exposes a "value" output port -- after exec()
     * runs, Scheduler.node_values[this node's index] holds something a
     * downstream value-consumer can read (scheduler_get_node_value()).
     * Mirrors the GUI's `valueOut`. */
    bool produces_value;

    /* MERGE only (decided 2026-09-18): this node may have >1 incoming
     * edge WITHOUT behaving as a barrier join OR a counting gate --
     * the FIRST arrival runs exec() immediately, and every later
     * arrival in the same pass is silently absorbed (freed, exec()
     * never called on it) rather than parked until all have reported
     * in. This exists because "continue as soon as any one branch
     * finishes" has no other safe expression: a naive version of this
     * (fire on first arrival, ignore the rest) would let a second
     * arrival run exec() a second time, which is a live double-free on
     * a branch that ends in END/STOP (free_context() has no re-entrancy
     * guard) -- see scheduler_advance()'s join-check, which absorbs
     * every non-first arrival before exec() is ever reached.
     * Deliberately the LAST field: every existing REGISTRY[] row omits
     * it (C's aggregate init zero-fills trailing members), so adding
     * this didn't require touching ~30 unrelated rows -- only MERGE's
     * new row supplies `true` for it. */
    bool join_race;

    /* Named value-input ports (LOGIC's free-form formula, 2026-09-21):
     * when set, value operands are resolved by matching a connection's
     * to.port string against this array (index = value_sources[] slot)
     * instead of positional append -- needed once operand order changes
     * the result (a+b+c.d isn't symmetric, unlike plain AND/OR).
     * Deliberately the last field, same trailing-field trick as
     * join_race: every pre-existing REGISTRY[] row omits it (NULL in
     * every slot), meaning "positional append", the original behavior
     * IF/NOT/COMPARE's single unambiguous operand still uses. */
    const char *value_port_names[TF_MAX_PORTS];
} BlockDescriptor;

/* Linear lookup is fine here: it only runs once per node, at graph-load
 * time on the real firmware (docs/05-format-programme.md §5.4), never on
 * the timing-critical path. */
const BlockDescriptor *block_registry_find(const char *type_name);

/* Output fired from the interrupt (2026-12-03): fills the channel, kind and
 * width of the output `node` would perform (same computation as its
 * executor) and returns true, or returns false for a block that is not a
 * native output (PWM, plug, anything but DIGITAL_OUTPUT/VALVE/FLASH_TRIGGER/
 * CAMERA_TRIGGER/PULSE_OUTPUT). *ends_chain is true when the node waits
 * after its output (response time, pulseWait): what follows it does not
 * run at the same instant. */
struct hal_shot_s;
bool block_prepare_shot(const NodeIR *node, struct hal_shot_s *shot, bool *ends_chain);

/* A block that does nothing but let the context through (MERGE, 2026-12-04, E5):
 * a join in front of it can arm what follows it. */
bool block_is_passthrough(const NodeIR *node);

/* A DELAY whose wait can be handed to a peripheral (2026-12-03): true with
 * its effective duration (duration + live trim, the same value exec_delay()
 * waits), false for any other block or a zero duration. */
bool block_delay_lead(const NodeIR *node, uint32_t *lead_ticks);

/* What a node is for the execution plan (2026-12-04): decided from its
 * executor, never from its type name, so it follows block_registry.c. */
typedef enum {
    TF_ROLE_OTHER = 0,  /* needs the scheduler */
    TF_ROLE_START,
    TF_ROLE_DELAY,      /* fixed delay (not DELAY_CALC) */
    TF_ROLE_OUTPUT,     /* native output: DIGITAL_OUTPUT/VALVE/FLASH/CAMERA/PULSE_OUTPUT */
    TF_ROLE_EVENT       /* waits for an input edge */
} TfBlockRole;
TfBlockRole block_plan_role(const NodeIR *node);

/* DELAY_CALC (2026-11-02): time for an object to cover `target_mm` past
 * the arrival sensor of a CHRONO, given the `measured_us` it took between
 * that CHRONO's two sensors `gate_mm` apart. At constant speed, or
 * falling freely (gravity 9.81 m/s^2, the speed at the arrival sensor
 * taken as the average speed plus g * measured / 2). 0 if it can't be
 * computed (no measure, no gap). */
uint32_t tf_time_to_target_us(uint32_t measured_us, uint32_t gate_mm, uint32_t target_mm, bool fall);

/* Longest delay DELAY_CALC computes, the 10 s product limit of any wait. */
#define TF_DELAY_CALC_MAX_US 10000000u

#endif /* TF_BLOCK_H */
