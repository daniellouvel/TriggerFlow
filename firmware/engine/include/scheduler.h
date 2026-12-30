#ifndef TF_SCHEDULER_H
#define TF_SCHEDULER_H

#include <stdint.h>
#include <stdbool.h>
#include "block.h"

/*
 * Cooperative scheduler over lightweight execution contexts
 * (docs/06-moteur-de-blocs.md §6.2) -- NOT one RTOS task per branch.
 *
 * Every array here is fixed-size and statically allocated: no malloc/new
 * anywhere on this path (docs/08-synchronisation.md §8.6), and the sizes
 * are compile-time limits of this scaffold, not an architectural ceiling
 * (the real ESP32 IR compiler will size its pools from the actual graph,
 * docs/05-format-programme.md §5.4).
 */

#define TF_MAX_CONTEXTS  16
#define TF_MAX_NODES     32
#define TF_MAX_OUT_EDGES 4
#define TF_MAX_CHANNELS  32
/* VARIABLE + real logic-gate wiring (decided 2026-09-17): how many
 * value-carrying wires one AND/OR can grow to. Matches TF_MAX_OUT_EDGES
 * -- a compile-time ceiling for this device class, not an architectural
 * limit, same status as every other TF_MAX_* here. */
#define TF_MAX_VALUE_INPUTS 4

/* LOGIC's free-form formula (2026-09-21, replaces the old fixed AND/OR
 * selector): compiled to a small reverse-Polish token sequence by
 * tf_program_compiler.c's parse_formula(), evaluated by exec_logic()
 * (block_registry.c). 15 tokens comfortably covers any expression over
 * 4 variables with unary NOT and parentheses that this device class
 * needs -- a compile-time ceiling for this build, not an architectural
 * limit, same status as every other TF_MAX_ constant here. */
#define TF_LOGIC_MAX_RPN 15
#define TF_RPN_VAR_A 0
#define TF_RPN_VAR_B 1
#define TF_RPN_VAR_C 2
#define TF_RPN_VAR_D 3
#define TF_RPN_AND   4
#define TF_RPN_OR    5
#define TF_RPN_NOT   6

/* Sentinel for "this output port was never wired" -- distinguishes an
 * intentionally-unconnected branch (e.g. LOGIC's "false" left unwired) from
 * a legitimate edge to compiled node index 0. Only meaningful for
 * EXEC_BRANCH; fan-out nodes (EXEC_CONTINUE) use out_edge_count instead
 * and never read past it. */
#define TF_NO_EDGE 0xFFFFu

/* One entry per node in the compiled graph. A node with in_edge_count > 1
 * is either an explicit join point (docs/08-synchronisation.md §8.3,
 * descriptor->counting_gate == false: the scheduler won't run exec()
 * until that many distinct arrivals have been observed) or a LOOP
 * re-entry point (descriptor->counting_gate == true: every arrival runs
 * exec() immediately, no barrier -- see scheduler_bump_counter). A node
 * with out_edge_count > 1 is a fan-out: the extra branches are spawned as
 * new contexts (true parallel execution, not software-simulated) --
 * unrelated to EXEC_BRANCH's exclusive port selection, which reads
 * out_edges[ctx->chosen_port] directly and ignores out_edge_count. */
typedef struct NodeIR {
    const BlockDescriptor *descriptor;
    uint32_t duration_ticks;               /* TIME-category blocks */
    uint16_t channel;                      /* IO / OUTPUT / SPECIALIZED blocks; VARIABLE's capture source */
    uint8_t  out_state;                    /* OUTPUT-category: level to write */
    bool     out_pulse_wait;               /* pulseWait "on": hold the graph for duration_ticks after firing (out_pulse only) */
    char     plug_address[40];             /* SMART_PLUG (2026-11-13): IP or name of the plug on the local network */
    bool     plug_on;                      /* SMART_PLUG: requested state */
    uint32_t pre_wait_ticks;               /* 2026-11-12: a valve sharing its DELAY with a slower valve waits this long BEFORE its command (see compiler post-pass) */
    uint32_t latency_ticks;                /* VALVE/FLASH_TRIGGER response time (2026-11-12): the command fires early by this much (the preceding DELAY is shortened at compile time) and the graph then holds this long, so the real event lands on the programmed instant */
    bool     out_pulse;                     /* VALVE/DIGITAL_OUTPUT: state=="pulse" -- fire via hal_pulse_output(duration_ticks) instead of holding out_state as a level */
    uint8_t  compare_op;                   /* COMPARE: 0..5 for ==,!=,<,>,<=,>= */
    int32_t  compare_value;                /* COMPARE: threshold to compare the reading against */
    uint8_t  formula_rpn[TF_LOGIC_MAX_RPN]; /* LOGIC: compiled formula (a-d, AND/OR/NOT), reverse Polish */
    uint8_t  formula_rpn_len;
    uint16_t repeat_count;                 /* LOOP: target iteration count */
    uint16_t channel2;                     /* CHRONO: arrival input (`channel` is the start input) */
    uint32_t distance_mm;                  /* CHRONO: gap between its two sensors; DELAY_CALC: distance from the arrival sensor to the target */
    bool     motion_fall;                  /* DELAY_CALC: object falling freely (gravity) instead of moving at constant speed */
    int32_t  correction_us;                /* DELAY_CALC: subtracted from the computed delay (flash latency, from the editor) */
    /* DELAY / DELAY_CALC: fine adjustment added to the delay, changed live
     * by SET_TRIM while shooting (2026-11-02) -- the only NodeIR field
     * written after compilation, see tf_commands.c. */
    int32_t  trim_us;
    uint16_t pwm_duty_pct;                 /* PWM: duty cycle, 0..100 */
    uint32_t pwm_freq_hz;                  /* PWM: carrier frequency in Hz */
    uint8_t  variable_mode;                /* VARIABLE: 0=capture_digital, 1=capture_analog, 2=constant */
    int32_t  variable_literal;             /* VARIABLE: constant-mode literal; unused otherwise */
    uint16_t value_sources[TF_MAX_VALUE_INPUTS]; /* node indices this node reads its value input(s) from -- TF_NO_EDGE for unused slots */
    uint8_t  value_source_count;
    uint16_t out_edges[TF_MAX_OUT_EDGES];
    uint8_t  out_edge_count;
    uint8_t  in_edge_count;
} NodeIR;

/* channel_has_safe_state/channel_safe_state (decided 2026-09-16): STOP
 * should leave outputs "in un état de repos sûr défini par le programme"
 * (docs/04-protocole-communication.md §4.4) rather than wherever they
 * happened to be. Populated by the compiler (program_compiler.c) from
 * each output block's optional "safeState" param, indexed by the same
 * interned channel index as NodeIR.channel -- only channels that are
 * actually driven by a level-holding output block (VALVE/
 * DIGITAL_OUTPUT/PWM, the last added 2026-09-17 since a PWM carrier is a
 * continuous signal, not a one-shot pulse) get an entry; a channel only
 * ever read (an input, or a
 * momentary pulse output that returns to idle on its own) has none, and
 * scheduler_stop_all() leaves it alone. tf_compile_program() memsets the
 * whole Graph before populating it, so a hand-built Graph (as in
 * test_linear_sequence.c) must do the same if it will ever be passed to
 * scheduler_stop_all(). */
/* channel_names/channel_is_input/channel_is_analog (decided 2026-09-17,
 * for GET_INPUTS/SET_OUTPUT/GET_LOG): the compiler already interns every
 * channel name it sees into a small index -- these tables just keep the
 * name (for human-readable responses/logs) and how the channel is used,
 * indexed the same way. channel_is_input is set for any channel read by
 * a PHOTOGATE/DIGITAL_INPUT/TRIGGER/PIEZO/INPUT_EDGE block, or a
 * VARIABLE in capture mode; channel_is_analog additionally for COMPARE. A channel
 * can be both (nothing stops a program from misusing one), in which case
 * these tables just reflect whatever the program actually did -- no
 * extra validation here.
 *
 * channel_is_pwm (2026-09-17): set for any channel a PWM node writes to.
 * A PWM carrier is generated by a continuously-running peripheral
 * (MCPWM), not a GPIO level -- scheduler_stop_all() needs this to know
 * to call hal_pwm_write(ch, false, 0, 0) instead of hal_digital_write()
 * for that channel's safe state, since forcing a plain GPIO level would
 * leave the MCPWM operator still oscillating underneath it.
 *
 * channel_is_pulse (2026-09-18): set for any channel written by a pulse
 * -- the PULSE_OUTPUT/FLASH_TRIGGER/CAMERA_TRIGGER family, and a
 * VALVE/DIGITAL_OUTPUT node in "pulse" mode. Exactly the
 * same reason as channel_is_pwm: the level is driven by an autonomous
 * peripheral (RMT), not by a GPIO register, so scheduler_stop_all() has
 * to call hal_pulse_abort() rather than hal_digital_write() -- forcing a
 * GPIO level would be overridden by the RMT transmission still running
 * underneath. Only became necessary once a pulse could last seconds
 * (see hal_pulse_output()'s long-pulse path): a momentary microsecond
 * pulse was over before STOP could ever matter, a VALVE held open for
 * 5s is a real load that STOP must be able to cut. These channels
 * deliberately have no channel_has_safe_state entry -- there is no
 * stable level to restore, only a transmission to stop.
 *
 * channel_edge_falling (2026-09-17): which edge a real GPIO interrupt
 * should be configured for on this input channel -- false (default,
 * matches the zeroed Graph) means rising, true means falling. The
 * engine itself has no notion of edge direction at all: scheduler_
 * on_input_event() is a bare "this channel had an event" signal with no
 * direction info, by design (docs/06-moteur-de-blocs.md §6.2 -- the
 * scheduler never sits in the fine-timing/detection loop). Filtering by
 * edge happens entirely at the ISR that decides *whether* to call
 * scheduler_on_input_event() in the first place (see
 * hal_esp32s3_register_input_callback() in hal/esp32s3/) -- this field
 * only exists so that integration code knows which way to configure
 * each channel's interrupt. Only INPUT_EDGE and PHOTOGATE ever set this
 * explicitly (the only two blocks with an "edge" param in the editor);
 * every other input-reading block type defaults to rising. If two
 * nodes disagree on direction for the same channel, whichever compiles
 * last wins -- the same accepted last-writer-wins limitation as
 * channel_safe_state, not finely arbitrated.
 *
 * channel_input_manual/_gain/_threshold_mv/_pullup (2026-11-01): manual
 * analog settings of a sensor input, from an INPUT block whose "tuning"
 * param is "manual". Like channel_edge_falling, nothing in the engine
 * reads them -- they ride along in the compiled program so the board
 * integration (main.c on the TriggerFlow V3 board) can program the
 * input's amplifier gain, comparator threshold and pull-up. Unset
 * (zeroed) means "automatic", i.e. chosen by the board from the
 * identification of the sensor that is plugged in. Last writer wins if
 * two INPUT nodes disagree on the same channel. */
/* One smart plug of the program's plug table (2026-11-13). */
#define TF_MAX_PLUGS 4
typedef struct {
    char name[24];
    char address[40];
    bool stop_set;  /* put the plug in stop_on when STOP stops the sequence */
    bool stop_on;
} TfPlug;

/* Execution plan (2026-12-04, E2 of the hybrid-engine plan). Computed once by
 * tf_compile_program(), read by GET_PLAN; the engine does NOT use it yet, so
 * it changes nothing at run time. 0 = not analysed (unreachable, or a Graph
 * built by hand), which must keep meaning "behave as before". */
typedef enum {
    TF_PLAN_NONE = 0,
    TF_PLAN_STATIC,   /* date known from a reference: ref + offset_ticks */
    TF_PLAN_EVENT,    /* waits for an input: defines a new reference */
    TF_PLAN_DYNAMIC   /* needs the scheduler: condition, join, value, loop... */
} TfPlanClass;

typedef struct {
    uint8_t klass;         /* TfPlanClass */
    uint8_t armable;       /* STATIC output that arm_shots() could hand to the HAL */
    uint16_t ref_node;     /* START or EVENT node whose time this offset counts from */
    uint32_t offset_ticks; /* sum of the DELAYs since ref_node, without the live trim */
} NodePlan;

typedef struct {
    const NodeIR *nodes;
    uint16_t node_count;
    NodePlan plan[TF_MAX_NODES];
    bool channel_has_safe_state[TF_MAX_CHANNELS];
    bool channel_safe_state[TF_MAX_CHANNELS];
    char channel_names[TF_MAX_CHANNELS][24];
    bool channel_is_input[TF_MAX_CHANNELS];
    bool channel_is_analog[TF_MAX_CHANNELS];
    bool channel_is_pwm[TF_MAX_CHANNELS];
    bool channel_is_pulse[TF_MAX_CHANNELS];
    bool channel_edge_falling[TF_MAX_CHANNELS];
    bool channel_input_manual[TF_MAX_CHANNELS];
    uint8_t channel_input_gain[TF_MAX_CHANNELS];
    uint16_t channel_input_threshold_mv[TF_MAX_CHANNELS];
    bool channel_input_pullup[TF_MAX_CHANNELS];
    uint16_t channel_count;
    /* Smart plugs of the program (2026-11-13): the plug table, as written in the
     * program file. Each plug has the state it takes when STOP stops the sequence
     * (stop_set false = leave it alone). Filled by tf_compile_program(), read by
     * the STOP command in the communication task, never by the engine. */
    TfPlug plugs[TF_MAX_PLUGS];
    uint8_t plug_count;
    /* Shooting mode (2026-12-03, START param "shoot_mode":"on"): the program
     * asks for the board's Wi-Fi to be switched off while it runs, back on when
     * it ends or stops. Read by the board layer (main.c on the ESP32-S3), never
     * by the engine. Smart plug commands issued meanwhile are held by the HAL
     * and sent once the Wi-Fi is back. shoot_max_min: the Wi-Fi comes back
     * after that many minutes even if the program still runs, so the phone
     * can stop it; 0 = no limit. */
    bool shoot_mode;
    uint16_t shoot_max_min;
} Graph;

typedef enum { CTX_FREE, CTX_RUNNING, CTX_WAITING_TIMER, CTX_WAITING_INPUT } ctx_state_t;

typedef struct ExecContext {
    ctx_state_t state;
    uint16_t node_index;
    uint32_t wait_until_tick; /* valid when state == CTX_WAITING_TIMER */
    uint16_t waiting_channel; /* valid when state == CTX_WAITING_INPUT */
    uint8_t  chosen_port;     /* valid after exec() returns EXEC_BRANCH */
    /* Waited-on value (2026-09-21): the DELAY/WAIT_INPUT-family node that
     * put this context into CTX_WAITING_TIMER/CTX_WAITING_INPUT --
     * scheduler_advance() records it right before pre-advancing
     * node_index to the successor (that node's own exec() only ever runs
     * BEFORE the wait starts, never again when it ends, so it can't set
     * its own "elapsed"/"event happened" value itself). Valid whenever
     * state is one of those two; scheduler_on_timer_tick()/
     * scheduler_on_input_event() use it to mark that node's value 1
     * right as they resume the context, so a downstream value consumer
     * (LOGIC etc.) sees a real "has this fired yet" signal rather than
     * always reading the pre-wait default of 0. */
    uint16_t waited_node_index;
    /* The node this context came from to reach node_index (2026-11-12),
     * TF_NO_EDGE at START. Lets a LOGIC node know WHICH of its operands
     * has just arrived, per pass -- see Scheduler.logic_seen. */
    uint16_t prev_node;
    /* Time reference (2026-11-01): the instant this context's path last
     * "happened" -- the START, the deadline of the DELAY it just woke from
     * (the deadline itself, not the slightly later moment the engine got
     * round to it), or the timestamp of the input edge it waited for, as
     * captured in the ISR. exec_delay() counts from here instead of from
     * hal_now_ticks(), so the engine's own wake-up latency is no longer
     * added to every DELAY: chained DELAYs don't drift, and a
     * sensor -> DELAY -> FLASH chain measures its delay from the edge, as
     * docs/08-synchronisation.md §8.4's common t0 intended. A fan-out
     * branch inherits its parent's reference. */
    uint32_t ref_tick;
    /* Multi-step blocks (CHRONO, 2026-11-02): exec() returns
     * EXEC_WAIT_INPUT_REENTER to wait for an input and then run again on
     * the same node, at the next `phase` -- 0 on every arrival at a node.
     * While such a wait has `has_timeout`, it also ends at wait_until_tick,
     * with `timed_out` set for that next exec(). mark_tick is CHRONO's
     * start-edge timestamp. */
    uint8_t  phase;
    bool     reenter;
    bool     has_timeout;
    bool     timed_out;
    bool     pre_waited;   /* 2026-11-12: a pre-command wait (NodeIR.pre_wait_ticks) already ran for this node */
    uint32_t mark_tick;
    /* Outputs fired from the interrupt (2026-12-03, see hal_output_schedule()):
     * the arming number given to the outputs that follow this context's last
     * wait, 0 = none. Copied to the branches spawned from that wait, so each
     * output finds its own shot with hal_output_claim(shot_seq, node). */
    uint16_t shot_seq;
    /* Arming number of the input wait whose outputs the input interrupt
     * started with a lead (Entrée -> DELAY -> pulse, 2026-12-03), still to be
     * claimed once the DELAY ends. 0 = none. Copied like shot_seq. */
    uint16_t carry_seq;
} ExecContext;

/* Tick comparison that survives the 32-bit microsecond counter wrapping
 * every ~71.6 minutes (2026-11-01): plain `a <= b` on uint32_t was wrong
 * for any DELAY straddling the wrap -- its deadline wrapped to a small
 * value and compared as already due, ending the delay at once. Valid as
 * long as the two ticks are less than ~35 minutes apart, which the 10 s
 * product limit on any single wait keeps true. */
static inline bool tf_tick_reached(uint32_t now, uint32_t deadline) {
    return (int32_t)(now - deadline) >= 0;
}

/* Blocks the engine may run in a row without a real wait (2026-12-30). A LOOP
 * whose body never waits, or waits less than the engine needs to run it, keeps
 * the engine task (highest priority) and its lock: STOP could not get through,
 * for ever with nested loops. Past this count the sequence is stopped with
 * TF_FAULT_LOOP. About 0.1 s of work, estimated from the ~7 us per block
 * measured in 2026-09, not measured for this limit. */
#define TF_BURST_MAX_STEPS 10000u

typedef enum {
    TF_FAULT_NONE = 0,
    TF_FAULT_BRANCHES, /* a fan-out needed more than TF_MAX_CONTEXTS contexts */
    TF_FAULT_LOOP,     /* TF_BURST_MAX_STEPS blocks run without a real wait */
} tf_fault_t;

typedef struct Scheduler {
    const Graph *graph;
    ExecContext contexts[TF_MAX_CONTEXTS];
    uint8_t join_arrivals[TF_MAX_NODES];
    uint16_t loop_counters[TF_MAX_NODES]; /* per-node iteration count for counting_gate blocks */
    /* VARIABLE + logic-gate value wiring (2026-09-17): the value each
     * node last computed, indexed by node index -- a snapshot, not a
     * live signal (this engine executes blocks once, at discrete
     * moments; it doesn't simulate a continuously-updating circuit). 0
     * until that node has executed at least once since the last START
     * (scheduler_init()'s blanket memset, and scheduler_stop_all(),
     * both zero this array) -- see scheduler_get_node_value(). Reading a
     * value from a node that hasn't run yet on this execution path is a
     * documented responsibility of how the graph is wired, not
     * something the compiler verifies (same tolerance as
     * channel_safe_state's last-writer-wins). */
    int32_t node_values[TF_MAX_NODES];
    /* LOGIC short-circuit evaluation: per LOGIC node, one bit per operand
     * slot (a-d) whose source has arrived during the current round. An
     * operand that is wired but not seen yet is UNKNOWN to exec_logic().
     * Kept per consumer and cleared when the node's round ends
     * (2026-11-12): the earlier per-source "value_ready" flag was only
     * cleared at START, so a LOGIC inside a LOOP read its operands as
     * ready from the previous pass. Zeroed by scheduler_init() and
     * scheduler_stop_all(). */
    uint8_t logic_seen[TF_MAX_NODES];
    /* Why the scheduler stopped the sequence by itself, TF_FAULT_NONE if it
     * did not (2026-12-30). The outputs are then already at their safe state:
     * the board does this alone, with no PC or phone asking for its status.
     * Read, reported and cleared by the command layer; cleared by
     * scheduler_init(). */
    tf_fault_t fault;
    uint32_t burst_steps;    /* blocks run since the engine last really waited, see TF_BURST_MAX_STEPS */
    bool paused;             /* PAUSE/RESUME, decided 2026-09-16 */
    uint16_t shot_seq_last;  /* last arming number handed out (2026-12-03), never 0 once used */
    /* Folded joins (2026-12-04, E5): per join node, the arming number of the
     * outputs armed for the instant its wait ends, 0 = nothing armed. Taken by
     * the context that passes the join (scheduler_advance()), so its output
     * finds the shot with hal_output_claim(). Zeroed by scheduler_init(),
     * scheduler_stop_all() and scheduler_pause(). */
    uint16_t join_seq[TF_MAX_NODES];
    /* Input edges that reached the engine but moved nothing (2026-12-04, E0
     * of the hybrid-engine plan): no event used to be lost without a trace.
     * Zeroed by scheduler_init(), so they count from the last START.
     * - lost_while_paused: edge received during PAUSE (by design, now visible).
     * - lost_no_waiter: edge on a channel no context was waiting on, e.g. a
     *   drop that arrives before the engine reached its wait block. */
    uint32_t lost_while_paused;
    uint32_t lost_no_waiter;
    /* - lost_stale: edge stamped before the current run's START (left in the
     *   ISR queue by the previous run), discarded. */
    uint32_t lost_stale;
    /* Valves left closed because the limit was reached (hal_valve_limit(),
     * 2026-12-30), since the last START. Shown by GET_STATUS. */
    uint32_t valves_refused;
    uint32_t start_tick;     /* hal_now_ticks() at scheduler_start() */
    bool started;            /* scheduler_start() was called since scheduler_init() */
    uint32_t paused_at_tick;
} Scheduler;

void scheduler_init(Scheduler *s, const Graph *g);

/* Spawns the first context at start_node_index and runs it (and anything
 * it fans out into) until every resulting context is parked or halted. */
void scheduler_start(Scheduler *s, uint16_t start_node_index);

/* Call from the GPTimer alarm ISR (real firmware) or directly from a test
 * (mock HAL): wakes every context whose wait_until_tick <= now_ticks. */
void scheduler_on_timer_tick(Scheduler *s, uint32_t now_ticks);

/* Same, when the next deadline was already past and no alarm could be armed:
 * the blocks run count towards the same burst (TF_BURST_MAX_STEPS) instead of
 * starting a new one. The integration's "already due" loop must call this one. */
void scheduler_catch_up(Scheduler *s, uint32_t now_ticks);

/* Call from the GPIO/capture ISR (real firmware) or directly from a test:
 * wakes every context waiting on this channel. Uses hal_now_ticks() as
 * the event time -- see scheduler_on_input_event_at(). */
void scheduler_on_input_event(Scheduler *s, uint16_t channel);

/* Same, with the event's own timestamp (2026-11-01): the real firmware
 * reads the time inside the GPIO ISR and passes it along through its
 * queue, so whatever follows the input (typically a DELAY then a FLASH)
 * is timed from the edge, not from when the engine task woke up. */
void scheduler_on_input_event_at(Scheduler *s, uint16_t channel, uint32_t event_tick);

/* Introspection helpers for tests/debug -- not part of the hot path. */
int scheduler_active_context_count(const Scheduler *s);

/* Contextes en attente d'une entrée (WAIT_INPUT : PHOTOGATE, DIGITAL_INPUT,
 * CHRONO...). Une attente sans délai d'expiration reste active tant que
 * l'entrée n'arrive pas (2026-11-06, affiché par GET_STATUS). */
int scheduler_waiting_input_count(const Scheduler *s);

/* Earliest pending timer deadline across every CTX_WAITING_TIMER context,
 * if any. This is what a real HAL uses to arm exactly one hardware
 * one-shot alarm for that tick (the "arm and forget" pattern,
 * docs/06-moteur-de-blocs.md §6.2) instead of polling
 * scheduler_on_timer_tick() at a fixed period -- a fixed-period poll adds
 * quantization jitter bounded by the poll interval, which is not the
 * engine's fault but the integration's. Returns false (and leaves
 * *out_tick untouched) if nothing is waiting on a timer right now. */
bool scheduler_next_wakeup(const Scheduler *s, uint32_t *out_tick);

/* LOOP support: increments and returns this node's iteration
 * counter. Called from within exec_loop/exec_counter (block_registry.c),
 * never from the scheduler's own dispatch loop -- the exec function
 * decides continue-vs-done by comparing the returned value against
 * node->repeat_count. */
uint16_t scheduler_bump_counter(Scheduler *s, uint16_t node_index);

/* VARIABLE + logic-gate value wiring support (2026-09-17). Called from
 * within exec_variable/exec_if/exec_and/exec_or/exec_not/exec_compare
 * (block_registry.c) -- never from the scheduler's own dispatch loop.
 * scheduler_set_node_value() records what `node_index` just computed;
 * scheduler_get_node_value() reads what some upstream node last
 * recorded (0 if it never has, see Scheduler.node_values's doc
 * comment). */
void    scheduler_set_node_value(Scheduler *s, uint16_t node_index, int32_t value);
int32_t scheduler_get_node_value(const Scheduler *s, uint16_t node_index);

/* Sibling cancellation (2026-09-22): frees every OTHER context (not
 * `except`) currently parked (CTX_WAITING_TIMER/CTX_WAITING_INPUT) whose
 * next stop, once woken, is `node_index` -- a direct sibling of a join
 * that has just been decided (MERGE's first arrival, LOGIC's
 * short-circuit determining a result) and will never contribute anything
 * once it does resume, since the join already fired (and for LOGIC,
 * latched). Found necessary in practice: a real INPUT wait has no
 * timeout at all, so a discriminant OR fed by one real sensor input and
 * two DELAYs used to fire correctly but then sit "RUNNING" forever
 * waiting for a sensor event that would have been a no-op anyway.
 *
 * Deliberately scoped to DIRECT siblings only -- a context still several
 * hops upstream of the same join (e.g. INPUT -> DELAY -> LOGIC, parked
 * on the DELAY, not on LOGIC itself) is left alone; it still reaches the
 * join under its own control flow and gets silently absorbed there as
 * before, just not as early as this can manage. Doesn't touch any HAL
 * resource (e.g. a still-registered GPIO interrupt for a canceled input
 * wait) -- that stays armed for the channel's whole program lifetime
 * regardless, decided by the compiled graph, not by how many contexts
 * happen to be waiting on it right now (see hal/esp32s3/example_app/
 * main.c's sync_input_pins_locked()). Exposed here for exec_logic()
 * (block_registry.c) to call; MERGE's own use is internal to
 * scheduler_advance().
 *
 * Returns how many contexts it freed (2026-11-12): each one is an arrival
 * that will now never happen, so the caller counts it towards the end of
 * the join's round. Without that, a MERGE or LOGIC inside a LOOP never
 * re-armed for the next pass. */
int scheduler_cancel_siblings_at(Scheduler *s, uint16_t node_index, const ExecContext *except);

/* Immediately frees every execution context and clears `paused`
 * (STOP/RESET command, docs/04-protocole-communication.md §4.4), then
 * writes graph->channel_safe_state to every channel that has
 * channel_has_safe_state set (decided 2026-09-16 -- see Graph's doc
 * comment). A channel with no declared safe state is left exactly as it
 * was. */
void scheduler_stop_all(Scheduler *s);

/* PAUSE/RESUME (decided 2026-09-16: "suspendre et reprendre pile où ça
 * s'était arrêté"). scheduler_pause() just records `now_ticks`; while
 * paused, scheduler_on_timer_tick()/scheduler_on_input_event() are no-ops
 * (a real hardware event arriving during a pause is missed, not queued --
 * a deliberately simpler behavior than the timer case, see block_registry.c
 * if that turns out not to be good enough). scheduler_resume() shifts
 * every CTX_WAITING_TIMER context's wait_until_tick forward by the
 * elapsed pause duration, so the remaining wait is preserved exactly
 * rather than the timer firing immediately or drifting. */
/* Folded joins (E5, 2026-12-04), OFF by default. On, a join whose every
 * incoming branch is a timer wait (DELAY, valve hold...) has its output armed
 * for the interrupt at the date the last branch (MERGE: the first) ends, as a
 * DELAY's outputs are. Anything else about the join (an input wait, a branch
 * still far from it) keeps the engine path. Global, not in Scheduler:
 * scheduler_init() zeroes the whole struct. */
void scheduler_set_fold_joins(bool enabled);

void scheduler_pause(Scheduler *s, uint32_t now_ticks);
void scheduler_resume(Scheduler *s, uint32_t now_ticks);

#endif /* TF_SCHEDULER_H */
