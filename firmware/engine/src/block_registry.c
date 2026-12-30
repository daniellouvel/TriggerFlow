#include "block.h"
#include "scheduler.h"
#include "hal.h"
#include "tf_event_log.h"
#include <math.h>
#include <string.h>

/*
 * Executors for the block types this engine currently compiles and runs.
 *
 * Scope note (2026-09-16): most entries below are a direct application of
 * a mapping already decided in the Phase 1 docs -- docs/03-architecture-materielle.md
 * §3.3 (which specialized block reuses which generic executor) and
 * docs/06-moteur-de-blocs.md §6.3 (which category behaves as a timer-wait
 * vs an input-wait vs a plain output write).
 *
 * IF/COMPARE/LOGIC/NOT and LOOP were added 2026-09-16 after
 * three explicit decisions: LOOP repeats its body N times via a back-edge
 * then falls through; there is no general VARIABLE storage (LOOP
 * keep their own counter internally); and conditions read hardware
 * directly, with no value-carrying wire model at all.
 *
 * That last piece changed 2026-09-17: IF/COMPARE/AND/OR/NOT now read
 * their operand(s) from `node->value_sources[]` (via
 * scheduler_get_node_value()) instead of `hal_digital_read`/
 * `hal_analog_read` directly -- real logic gates with real wired inputs,
 * fed by a new VARIABLE block (captures a channel, or holds a manual
 * constant) or by another gate's own result (all five also set their own
 * `produces_value`, so they chain: NOT(AND(...)) is now expressible).
 * See EXEC_BRANCH in block.h, counting_gate's doc comment, and
 * Scheduler.node_values's doc comment (scheduler.h) for the mechanics.
 * A value input left unwired is a compile-time error
 * (TF_COMPILE_VALUE_INPUT_COUNT_MISMATCH), not a silent default -- an
 * operand a gate needs to mean anything is not the same kind of "legal
 * dead end" as an unwired EXEC_BRANCH port (TF_NO_EDGE).
 *
 * Extended 2026-09-18: DIGITAL_OUTPUT/VALVE/PWM also set
 * `produces_value` now (exec_digital_output/exec_pwm), so a gate can
 * read what a *specific* one of these nodes last commanded -- "Vanne 1
 * OU Vanne 2 -> déclenche Vanne 3" needs the value of a particular VALVE
 * node, not a hardware channel some sensor watches. Same snapshot
 * semantics as everywhere else: whatever that node last commanded, not
 * a live GPIO read-back -- if a channel has two nodes writing to it
 * (an ON node and an OFF node, this project's usual pattern), each is
 * its own separate value; there's no single "current state of the
 * channel" distinct from "what did this one node last do."
 */

static exec_result_t exec_start(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx; (void)node;
    tf_log_push(TF_LOG_START, hal_now_ticks(), 0, 0);
    return EXEC_CONTINUE;
}

static exec_result_t exec_end(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx; (void)node;
    return EXEC_HALT;
}

/* MERGE (2026-09-18): pure control-flow relay, no HAL/value side effect at
 * all -- the actual "first arrival wins, rest absorbed" logic lives in
 * scheduler_advance()'s join-check (descriptor->join_race), not here. By
 * the time exec() runs on this node, that check has already guaranteed
 * this is the one and only arrival for this pass. */
static exec_result_t exec_merge(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx; (void)node;
    return EXEC_CONTINUE;
}

/* DELAY / PULSE / TIMEOUT: grouped under "Temporel" in
 * docs/06-moteur-de-blocs.md §6.3 and share the same scheduling contract
 * -- read the clock once, park until that absolute tick. PULSE and
 * TIMEOUT are aliased here rather than given a distinct executor (a real
 * TIMEOUT that races another branch, in particular, is a real feature
 * gap -- see the docs). TIMER (identical alias) was removed 2026-09-17:
 * it was exactly the same executor as DELAY with no behavioral
 * difference, and its own "Mode" field (Relatif/Absolu) never had a
 * backend effect either -- see docs/11-reference-blocs.md for why an
 * "absolute" delay turned out to be unnecessary (a parallel branch off
 * the desired reference point plus a join already gives the same
 * effect, and is how docs/08-synchronisation.md's anti-drift strategy
 * already works). */
static exec_result_t exec_delay(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    /* From the path's time reference, not hal_now_ticks() (2026-11-01,
     * see ExecContext.ref_tick): the engine's wake-up latency must not
     * stretch the delay. If the reference is already more than
     * duration_ticks in the past, the deadline is simply already due. */
    /* trim_us: live adjustment while shooting (SET_TRIM, 2026-11-02),
     * never taking the delay below zero. */
    int64_t duration = (int64_t)node->duration_ticks + node->trim_us;
    ctx->wait_until_tick = ctx->ref_tick + (uint32_t)(duration > 0 ? duration : 0);
    return EXEC_WAIT_TIMER;
}

uint32_t tf_time_to_target_us(uint32_t measured_us, uint32_t gate_mm, uint32_t target_mm, bool fall) {
    if (measured_us == 0 || gate_mm == 0) return 0;
    /* float, not double: the ESP32-S3 FPU is single precision, and 24 bits
     * keep the result within 1 us over the whole 10 s range. */
    float t_us;
    if (!fall) {
        t_us = (float)target_mm * (float)measured_us / (float)gate_mm;
    } else {
        /* SI units. The average speed between the sensors is the speed at
         * the middle of the measured interval; half an interval of gravity
         * more gives the speed at the arrival sensor. Then the time to fall
         * d from speed v: d = v t + g t^2 / 2, solved as
         * t = 2 d / (v + sqrt(v^2 + 2 g d)) -- the form that stays accurate
         * when g t is small next to v (a fast drop). */
        const float g = 9.80665f;
        float dt = (float)measured_us * 1e-6f;
        float v = ((float)gate_mm * 1e-3f) / dt + g * dt / 2.0f;
        float d = (float)target_mm * 1e-3f;
        t_us = 2.0f * d / (v + sqrtf(v * v + 2.0f * g * d)) * 1e6f;
    }
    if (t_us > (float)TF_DELAY_CALC_MAX_US) return TF_DELAY_CALC_MAX_US;
    return (uint32_t)(t_us + 0.5f);
}

/* DELAY_CALC (2026-11-02): waits until the object measured by the CHRONO
 * wired into it reaches the target -- the time from tf_time_to_target_us(),
 * minus the correction (flash latency), plus the live trim. Counted from
 * the context's reference, which after a CHRONO is the arrival edge's own
 * timestamp. A delay that comes out negative (target too close, or a
 * correction larger than the travel time) is due at once. Its value, like
 * DELAY's, becomes "elapsed" when the wait ends; the delay itself goes to
 * the log. */
static exec_result_t exec_delay_calc(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    uint16_t src = node->value_sources[0];
    int32_t measured = scheduler_get_node_value(s, src);
    uint32_t gate_mm = s->graph->nodes[src].distance_mm;
    int64_t delay = (int64_t)tf_time_to_target_us(measured > 0 ? (uint32_t)measured : 0u, gate_mm,
                                                  node->distance_mm, node->motion_fall);
    delay = delay - node->correction_us + node->trim_us;
    if (delay < 0) delay = 0;
    if (delay > (int64_t)TF_DELAY_CALC_MAX_US) delay = TF_DELAY_CALC_MAX_US;
    tf_log_push(TF_LOG_DELAY_CALC, ctx->ref_tick, ctx->node_index, (uint32_t)delay);
    ctx->wait_until_tick = ctx->ref_tick + (uint32_t)delay;
    return EXEC_WAIT_TIMER;
}

/* Generic digital output. VALVE selects ON/OFF via
 * out_state -- docs/03-architecture-materielle.md §3.3. Also records its
 * own commanded state as a value (2026-09-18, extending the 2026-09-17
 * value-wiring decision): "Vanne 1 OU Vanne 2 -> déclenche Vanne 3" needs
 * to read what a specific VALVE node just commanded, not just a
 * hardware channel a sensor watches -- the same snapshot semantics as
 * every other produces_value block (whatever this node last commanded,
 * not a live pin read-back). */
/* Output already done by the interrupt that ended this context's wait
 * (2026-12-03, hal_output_schedule()). Always asked when the context carries
 * an arming number: a shot that did not fire is withdrawn by the same call,
 * so the output below can never happen twice. */
static bool shot_done(const ExecContext *ctx, uint32_t *fired_tick) {
    if (ctx->shot_seq != 0 && hal_output_claim(ctx->shot_seq, ctx->node_index, fired_tick)) {
        return true;
    }
    /* Started by the input interrupt with a lead, before the DELAY in front
     * of this node (see arm_shots() in scheduler.c). */
    return ctx->carry_seq != 0 && hal_output_claim(ctx->carry_seq, ctx->node_index, fired_tick);
}

/* The HAL refused to open a valve: too many open already (2026-12-30). The
 * valve stays closed, the graph goes on at the programmed times, and the
 * refusal is journalled and counted. */
static void valve_refused(Scheduler *s, uint16_t channel) {
    s->valves_refused++;
    tf_log_push(TF_LOG_VALVE_REFUSED, hal_now_ticks(), channel, hal_valve_limit());
}

static exec_result_t exec_digital_output(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    /* Impulsion mode (2026-09-18, state=="pulse"): fires once via the
     * exact same autonomous-peripheral mechanism as exec_pulse_output
     * below, instead of holding a level -- no new HAL primitive, no new
     * behavior, just this one block reusing that existing one-shot
     * path for a single execution. Deliberately does NOT call
     * scheduler_set_node_value() here: a pulse has no stable end state
     * to report (same reasoning that already excludes PULSE_OUTPUT/
     * FLASH_TRIGGER/etc. from produces_value entirely) -- this node's
     * value simply stays at its default (0) while pulsing, an accepted
     * simplification rather than a new per-instance produces_value
     * concept. */
    if (node->out_pulse) {
        /* trim_us (SET_TRIM, 2026-11-07): correction de la DURÉE de l'impulsion, comme pour un
         * délai. Jamais en dessous de zéro. Une sortie ne peut pas partir plus tôt que son arrivée. */
        int64_t pulse = (int64_t)node->duration_ticks + node->trim_us;
        uint32_t ticks = pulse > 0 ? (uint32_t)pulse : 0u;
        /* Stamped BEFORE the call: hal_pulse_output() can block while it sets
         * up its peripheral, and the journal must show when the pulse started
         * (2026-11-12). */
        /* Response time (2026-11-12): the command lasts the response time PLUS
         * the impulsion. It starts `latency` before the valve is due to open
         * (the scheduler arranges that), so the valve opens at the programmed
         * instant and closes when the command ends, `ticks` after opening. Two
         * valves with different response times therefore end their commands
         * together when the faster one is started later. */
        uint32_t command = ticks + node->latency_ticks;
        uint32_t started = hal_now_ticks();
        uint32_t fired = 0;
        bool done = true;
        if (shot_done(ctx, &fired)) {
            started = fired;
        } else {
            done = hal_pulse_output(node->channel, command);
        }
        if (done) {
            tf_log_push(TF_LOG_PULSE, started, node->channel, command);
        } else {
            valve_refused(s, node->channel);
        }
        /* The graph holds for the response time, plus the impulsion under
         * pulseWait "on" (the valve has then closed) -- same ref_tick rule as
         * exec_delay. */
        uint32_t hold = node->latency_ticks + (node->out_pulse_wait ? ticks : 0u);
        if (hold > 0) {
            ctx->wait_until_tick = ctx->ref_tick + hold;
            return EXEC_WAIT_TIMER;
        }
        return EXEC_CONTINUE;
    }
    uint32_t written = 0;
    bool done = true;
    if (!shot_done(ctx, &written)) {
        done = hal_digital_write(node->channel, node->out_state != 0);
        written = hal_now_ticks();
    }
    if (done) {
        tf_log_push(TF_LOG_OUTPUT_WRITE, written, node->channel, node->out_state != 0);
    } else {
        valve_refused(s, node->channel);
    }
    /* A refused valve is closed: a LOGIC reading this block must see 0. */
    scheduler_set_node_value(s, ctx->node_index, done && node->out_state != 0 ? 1 : 0);
    if (node->latency_ticks > 0) {
        /* Response time (2026-11-12): hold so the graph resumes when the
         * valve has actually opened, as the program was written. */
        ctx->wait_until_tick = ctx->ref_tick + node->latency_ticks;
        return EXEC_WAIT_TIMER;
    }
    return EXEC_CONTINUE;
}

/* PWM: a continuous carrier, not a one-shot pulse (decided 2026-09-17) --
 * behaves like exec_digital_output (level-holding, participates in STOP
 * safe state) rather than exec_pulse_output. out_state selects on/off;
 * duty/freq are only meaningful when on. Also records its own on/off
 * state as a value, same reasoning as exec_digital_output above. */
/* SMART_PLUG (2026-11-13): a Wi-Fi plug (lights, heaters -- slow loads only).
 * The command is handed to the HAL and the graph continues at once: nothing
 * in the engine waits for the network, so the sequence keeps its time even
 * when the plug does not answer. */
static exec_result_t exec_smart_plug(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    hal_plug_set(node->plug_address, node->plug_on);
    /* The node index goes in the channel field, like TF_LOG_MEASURE: the editor
     * maps it back to the block and its plug (2026-11-13). Logged after the call,
     * as before, so this adds no latency to the command. */
    tf_log_push(TF_LOG_PLUG, hal_now_ticks(), ctx->node_index, node->plug_on ? 1u : 0u);
    return EXEC_CONTINUE;
}

static exec_result_t exec_pwm(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)ctx;
    bool on = node->out_state != 0;
    if (hal_pwm_write(node->channel, on, node->pwm_duty_pct, node->pwm_freq_hz)) {
        tf_log_push(TF_LOG_OUTPUT_WRITE, hal_now_ticks(), node->channel, on);
    } else {
        valve_refused(s, node->channel);
        on = false;
    }
    scheduler_set_node_value(s, ctx->node_index, on ? 1 : 0);
    return EXEC_CONTINUE;
}

/* DIGITAL_INPUT / INPUT_EDGE / TRIGGER / PIEZO / PHOTOGATE:
 * every "Entrée" block in docs/06-moteur-de-blocs.md §6.3 is documented as
 * "ISR GPIO ou capture matérielle, contexte en WAITING_INPUT" -- they are
 * all the same wait-for-this-channel's-event behavior underneath. (WAIT
 * used to alias this too, but the editor never gave it a channel field
 * -- a real mismatch, not a harmless duplicate like TIMER was -- so it
 * was removed outright 2026-09-17, same day as TIMER.) */
static exec_result_t exec_wait_input(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    ctx->waiting_channel = node->channel;
    return EXEC_WAIT_INPUT;
}

/* CHRONO (2026-11-02): time between an edge on `channel` and the next
 * edge on `channel2` -- a speed measured with two sensors, or a period
 * when both are the same input. Three passes through exec() on the same
 * node (EXEC_WAIT_INPUT_REENTER): wait for the start edge (no time limit,
 * like an INPUT), then for the arrival edge for at most duration_ticks
 * (0 = no limit), then report. Both edges are the ISR timestamps, so the
 * measure doesn't include the engine's latency. The value is the time in
 * microseconds ("measured" port), or 0 with the "timeout" port taken when
 * the arrival didn't come in time. The context's reference becomes the
 * arrival edge, so a DELAY_CALC after it counts from there. */
static exec_result_t exec_chrono(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    switch (ctx->phase) {
    case 0:
        ctx->phase = 1;
        ctx->waiting_channel = node->channel;
        ctx->has_timeout = false;
        return EXEC_WAIT_INPUT_REENTER;
    case 1:
        ctx->mark_tick = ctx->ref_tick;
        ctx->phase = 2;
        ctx->waiting_channel = node->channel2;
        ctx->has_timeout = node->duration_ticks > 0;
        ctx->wait_until_tick = ctx->ref_tick + node->duration_ticks;
        return EXEC_WAIT_INPUT_REENTER;
    default: {
        bool measured = !ctx->timed_out;
        uint32_t elapsed = measured ? ctx->ref_tick - ctx->mark_tick : 0u;
        ctx->timed_out = false;
        scheduler_set_node_value(s, ctx->node_index, (int32_t)elapsed);
        tf_log_push(TF_LOG_MEASURE, ctx->ref_tick, ctx->node_index, elapsed);
        ctx->chosen_port = measured ? 0 : 1;
        return EXEC_BRANCH;
    }
    }
}

/* FLASH_TRIGGER / PULSE_OUTPUT / CAMERA_TRIGGER: hands the whole
 * pulse to an autonomous peripheral and returns immediately -- the "arm
 * and forget" pattern from hal.h and docs/06-moteur-de-blocs.md §6.2. */
static exec_result_t exec_pulse_output(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    uint32_t started = hal_now_ticks(); /* before the call: see exec_digital_output */
    uint32_t fired = 0;
    if (shot_done(ctx, &fired)) {
        started = fired;
    } else {
        if (!hal_pulse_output(node->channel, node->duration_ticks)) {
            valve_refused(s, node->channel);
            return EXEC_CONTINUE;
        }
    }
    tf_log_push(TF_LOG_PULSE, started, node->channel, node->duration_ticks);
    return EXEC_CONTINUE;
}

bool block_prepare_shot(const NodeIR *node, hal_shot_t *shot, bool *ends_chain) {
    *ends_chain = false;
    shot->channel = node->channel;
    if (node->descriptor->exec == exec_pulse_output) {
        shot->pulse = true;
        shot->width_ticks = node->duration_ticks;
        return node->duration_ticks > 0;
    }
    if (node->descriptor->exec != exec_digital_output) {
        return false;
    }
    if (node->out_pulse) {
        /* Same width as exec_digital_output()'s pulse mode. */
        int64_t pulse = (int64_t)node->duration_ticks + node->trim_us;
        uint32_t ticks = pulse > 0 ? (uint32_t)pulse : 0u;
        shot->pulse = true;
        shot->width_ticks = ticks + node->latency_ticks;
        *ends_chain = (node->latency_ticks + (node->out_pulse_wait ? ticks : 0u)) > 0;
        return shot->width_ticks > 0;
    }
    shot->pulse = false;
    shot->level = node->out_state != 0;
    *ends_chain = node->latency_ticks > 0;
    return true;
}

bool block_is_passthrough(const NodeIR *node) {
    return node->descriptor->exec == exec_merge;
}

bool block_delay_lead(const NodeIR *node, uint32_t *lead_ticks) {
    if (node->descriptor->exec != exec_delay) {
        return false;
    }
    int64_t duration = (int64_t)node->duration_ticks + node->trim_us;
    if (duration <= 0) {
        return false;
    }
    *lead_ticks = (uint32_t)duration;
    return true;
}

TfBlockRole block_plan_role(const NodeIR *node) {
    block_exec_fn fn = node->descriptor->exec;
    if (fn == exec_start) return TF_ROLE_START;
    if (fn == exec_delay) return TF_ROLE_DELAY;
    if (fn == exec_digital_output || fn == exec_pulse_output) return TF_ROLE_OUTPUT;
    if (fn == exec_wait_input) return TF_ROLE_EVENT;
    return TF_ROLE_OTHER;
}

/* VARIABLE (2026-09-17): the only block that originates a value -- every
 * other value-producing block (IF/AND/OR/NOT/COMPARE below) derives its
 * value from operands, this one is the source. capture_digital/
 * capture_analog read node->channel once, right now; constant just uses
 * the literal typed into the properties panel. Either way, stores the
 * result via scheduler_set_node_value() and continues -- an ordinary
 * control-flow node that happens to also record a value as a side
 * effect, same "read the clock/channel once at this instant" contract as
 * every other block here (no polling, no live updates). */
static exec_result_t exec_variable(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    int32_t value;
    switch (node->variable_mode) {
        case 0:  value = hal_digital_read(node->channel) ? 1 : 0; break;
        case 1:  value = (int32_t)hal_analog_read(node->channel);  break;
        default: value = node->variable_literal;                  break;
    }
    scheduler_set_node_value(s, ctx->node_index, value);
    return EXEC_CONTINUE;
}

/* COMPARE: compares its single wired value input against a literal
 * threshold with the chosen operator (0..5 for ==,!=,<,>,<=,>=); also
 * records its own 0/1 result so it can feed another gate. */
static exec_result_t exec_compare(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    int32_t value = scheduler_get_node_value(s, node->value_sources[0]);
    bool result;
    switch (node->compare_op) {
        case 0: result = value == node->compare_value; break;
        case 1: result = value != node->compare_value; break;
        case 2: result = value <  node->compare_value; break;
        case 3: result = value >  node->compare_value; break;
        case 4: result = value <= node->compare_value; break;
        case 5: result = value >= node->compare_value; break;
        default: result = false; break;
    }
    scheduler_set_node_value(s, ctx->node_index, result ? 1 : 0);
    ctx->chosen_port = result ? 0 : 1;
    return EXEC_BRANCH;
}

/* LOGIC (2026-09-18: merged from the formerly-separate AND/OR block types;
 * 2026-09-21 first pass: AND/OR replaced by a free-form formula over named
 * ports a/b/c/d, since a mixed expression like "a+b+c.d" isn't symmetric --
 * see block.h's value_port_names and tf_program_compiler.c's
 * parse_formula(). 2026-09-21 second pass: real short-circuit evaluation --
 * the barrier join above (in_edge_count > 1, waits for every wired operand
 * before ever calling exec()) meant an OR fed by two independent branches
 * always waited for the SLOWER one even when the FASTER one alone already
 * settled the result -- "on n'a pas un vrai OU", found by direct testing.
 * Fixed by making LOGIC a counting_gate (REGISTRY row below): every arrival
 * runs exec_logic() immediately, and the RPN evaluator below uses 3-valued
 * (Kleene) logic -- UNKNOWN for an operand whose source hasn't reported a
 * value yet THIS round (Scheduler.logic_seen, bit not yet set), FALSE for a
 * port that was simply never wired (TF_NO_EDGE, same convention as before --
 * an intentionally-absent operand, not an unknown one) -- so e.g.
 * OR(UNKNOWN, TRUE) is already TRUE without waiting for the UNKNOWN operand
 * to arrive, and AND(UNKNOWN, FALSE) is already FALSE the same way. Once the
 * formula resolves to a real TRUE/FALSE (never UNKNOWN once every variable
 * it actually depends on has reported in -- a formula built purely from
 * AND/OR/NOT of concrete booleans can't stay UNKNOWN once none of its
 * operands are), this node fires exactly once (EXEC_BRANCH) and latches
 * that via join_arrivals[node_index], repurposed here as this round's
 * arrival count plus an "already fired this round" flag -- LOGIC's counting_gate means the normal
 * barrier code never touches that array for this node, so it's free to
 * reuse (reset by the same scheduler_stop_all() memset as every other
 * join_arrivals use). Every arrival still reaching exec_logic() after that
 * latch is set -- either a not-yet-determined evaluation, or a late arrival
 * after the node already fired -- returns EXEC_HALT, silently absorbing the
 * context with no branch taken (the same free-and-return exec_end() gets,
 * just never logged as "this branch ended" since it's an ordinary internal
 * absorb, not a real terminal block). */
static exec_result_t exec_logic(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    /* Round bookkeeping (2026-11-12). join_arrivals[] holds, for this node,
     * the number of arrivals of the current round in its low 7 bits and
     * "already fired this round" in bit 7. The round ends -- and the node
     * re-arms, for the next pass of a LOOP -- once every incoming branch
     * has arrived or been cancelled. Before this, the fired flag was only
     * cleared at START: a LOGIC inside a LOOP worked on the first pass
     * and silently ended the sequence on the second. */
    uint8_t *state = &s->join_arrivals[ctx->node_index];
    uint8_t *seen = &s->logic_seen[ctx->node_index];
    bool fired = (*state & 0x80u) != 0;
    uint8_t arrivals = (uint8_t)((*state & 0x7Fu) + 1u);

    if (ctx->prev_node != TF_NO_EDGE) {
        for (uint8_t k = 0; k < TF_MAX_VALUE_INPUTS; k++) {
            if (node->value_sources[k] == ctx->prev_node) *seen |= (uint8_t)(1u << k);
        }
    }

    if (fired) {
        /* Late arrival of a round already decided: absorbed, but counted. */
        if (arrivals >= node->in_edge_count) {
            *state = 0;
            *seen = 0;
        } else {
            *state = (uint8_t)(arrivals | 0x80u);
        }
        return EXEC_HALT;
    }

    /* Tri-state: -1 = unknown (wired, not arrived yet), 0 = false, 1 = true. */
    int8_t stack[TF_LOGIC_MAX_RPN];
    uint8_t sp = 0;
    for (uint8_t i = 0; i < node->formula_rpn_len; i++) {
        uint8_t tok = node->formula_rpn[i];
        if (tok <= TF_RPN_VAR_D) {
            uint16_t src = node->value_sources[tok];
            if (src == TF_NO_EDGE) {
                stack[sp++] = 0; /* never wired: fixed false, same as before */
            } else if (!(*seen & (1u << tok))) {
                stack[sp++] = -1; /* wired, hasn't arrived this round yet */
            } else {
                stack[sp++] = (scheduler_get_node_value(s, src) != 0) ? 1 : 0;
            }
        } else if (tok == TF_RPN_NOT) {
            int8_t a = stack[sp - 1];
            stack[sp - 1] = (a == -1) ? -1 : (int8_t)!a;
        } else { /* TF_RPN_AND / TF_RPN_OR, Kleene semantics */
            int8_t b = stack[--sp];
            int8_t a = stack[--sp];
            int8_t r;
            if (tok == TF_RPN_AND) {
                r = (a == 0 || b == 0) ? 0 : (a == 1 && b == 1) ? 1 : -1;
            } else {
                r = (a == 1 || b == 1) ? 1 : (a == 0 && b == 0) ? 0 : -1;
            }
            stack[sp++] = r;
        }
    }

    int8_t final = (sp > 0) ? stack[sp - 1] : (int8_t)0;
    if (final == -1) {
        *state = arrivals; /* not determined yet -- wait for a future arrival */
        return EXEC_HALT;
    }
    /* 2026-09-22: any sibling still parked waiting on a different wired
     * port of this same LOGIC node is now moot -- the formula is already
     * determined and will not change. Free it now instead of leaving it
     * parked (possibly forever, for a real input wait with no timeout);
     * each one freed counts as its arrival, see
     * scheduler_cancel_siblings_at(). */
    arrivals = (uint8_t)(arrivals + scheduler_cancel_siblings_at(s, ctx->node_index, ctx));
    if (arrivals >= node->in_edge_count) {
        *state = 0;
        *seen = 0;
    } else {
        *state = (uint8_t)(arrivals | 0x80u); /* fired: absorb the rest of this round */
    }
    bool result = final != 0;
    scheduler_set_node_value(s, ctx->node_index, result ? 1 : 0);
    ctx->chosen_port = result ? 0 : 1;
    return EXEC_BRANCH;
}

static exec_result_t exec_not(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    int32_t value = scheduler_get_node_value(s, node->value_sources[0]);
    bool result = value == 0;
    scheduler_set_node_value(s, ctx->node_index, result ? 1 : 0);
    ctx->chosen_port = result ? 0 : 1;
    return EXEC_BRANCH;
}

/* LOOP: counting_gate == true means the scheduler runs this on
 * every arrival (upstream entry AND every back-edge return) instead of
 * barrier-joining them. out_ports are ["continue","done"]: chosen_port 0
 * (back into the loop body) while the counter is below repeat_count,
 * then chosen_port 1 (fall through) once it's reached. */
static exec_result_t exec_loop(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    uint16_t count = scheduler_bump_counter(s, ctx->node_index);
    /* count is 1 on the body's first execution -- take "continue" while
     * count <= repeat_count so the body runs exactly repeat_count times
     * (count == repeat_count is still one more pass, not the last). */
    if (count <= node->repeat_count) {
        ctx->chosen_port = 0;
    } else {
        /* Done: count from zero again next time (2026-11-12). Without
         * this, a LOOP nested in another ran its body on the outer loop's
         * first pass only -- its counter stayed past repeat_count. */
        s->loop_counters[ctx->node_index] = 0;
        ctx->chosen_port = 1;
    }
    return EXEC_BRANCH;
}

/* join_capable is true for every block below that can receive an
 * incoming edge (everything except START, ins == 0). Decided 2026-09-17:
 * originally only a handful of block types (END/STOP, WAIT/PHOTOGATE at
 * the time -- WAIT and the STOP *block* have since been removed,
 * PHOTOGATE remains, LOOP) allowed more than one incoming edge, an
 * arbitrary subset
 * that contradicted docs/08-synchronisation.md §8.3's own framing of
 * joins as "first-class" -- users kept hitting blocks where converging
 * branches was silently rejected (TF_COMPILE_ILLEGAL_JOIN) for no
 * behavioral reason. The barrier-join mechanism in scheduler.c
 * (`in_edge_count > 1`) is entirely generic: it parks every early
 * arrival and only actually runs exec() once, on the last one, whatever
 * that block does. There is no block type for which that's wrong, so
 * every ins==1 block is join-capable now. LOOP keeps its separate
 * counting_gate instead (every arrival runs exec(), not just the last)
 * -- a real behavioral difference, not an arbitrary one.
 *
 * Deliberately NOT in this table (2026-09-18): PULSE, TIMEOUT, COUNTER
 * and the STOP *block*, removed as pure duplicates -- each was
 * byte-for-byte the same descriptor as DELAY (x2), LOOP and END
 * respectively, differing only in palette label. The STOP block was the
 * worst of them: its name promised the STOP *command*'s safe-state
 * forcing, which exec_end() has never done. Same treatment as TIMER in
 * 2026-09-17. The STOP/RESET *command* is untouched -- see tf_commands.c. */
/* Column order: type_name, exec, ins, outs, out_ports, join_capable,
 * counting_gate, value_ins, produces_value, join_race. value_ins: 0 = no
 * value input, 1 = exactly one required, -1 = dynamic
 * (1..TF_MAX_VALUE_INPUTS, LOGIC only). join_race: MERGE only (2026-09-18)
 * -- first arrival runs exec(), the rest of that pass are absorbed; see
 * block.h. */
static const BlockDescriptor REGISTRY[] = {
    { "START",           exec_start,          0, 1, { "out", NULL, NULL, NULL },             false, false, 0,  false, false, { NULL, NULL, NULL, NULL } },
    { "END",             exec_end,            1, 0, { NULL, NULL, NULL, NULL },               true,  false, 0,  false, false, { NULL, NULL, NULL, NULL } },

    /* produces_value (2026-09-21): "elapsed", set by scheduler_on_timer_tick()
     * via ExecContext.waited_node_index, not by exec_delay() itself --
     * see scheduler.c/scheduler.h. */
    { "DELAY",           exec_delay,          1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },

    /* DELAY_CALC (2026-11-02): one value input, which must be a CHRONO
     * (checked by the compiler) -- see exec_delay_calc. */
    { "DELAY_CALC",      exec_delay_calc,     1, 1, { "out", NULL, NULL, NULL },             true,  false, 1,  true,  false, { NULL, NULL, NULL, NULL } },

    { "DIGITAL_OUTPUT",  exec_digital_output, 1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },
    { "SMART_PLUG",      exec_smart_plug,     1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  false, false, { NULL, NULL, NULL, NULL } },
    { "VALVE",           exec_digital_output, 1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },
    { "PWM",             exec_pwm,            1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },

    /* produces_value (2026-09-21): "event happened", same mechanism as
     * DELAY above via scheduler_on_input_event(). */
    { "DIGITAL_INPUT",   exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },
    { "INPUT_EDGE",      exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },
    { "TRIGGER",         exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },
    { "PIEZO",           exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },

    /* Unified editor block (added to the compiler 2026-09-21, editor side
     * 2026-09-18): replaces the five rows above going forward -- same
     * exec_wait_input, same produces_value, same ins:1/join_capable:true
     * as its five siblings. Its own "type" param (contact/photogate/
     * trigger/piezo) only ever picks which channel pool the editor's
     * dropdown offers (pc-editor/src/model/channelPools.ts) -- the
     * compiler has never needed to know it, exactly like it's never
     * needed to know which of PHOTOGATE/TRIGGER/etc a channel came from.
     * Was ins:0 (no incoming flow port -- "it IS the physical input")
     * until 2026-09-21: found in practice that this was never actually
     * implemented at the engine level -- scheduler_start() only ever
     * spawns one context, at the single compiled START node, never one
     * per ins:0 node, so a rootless INPUT would simply never execute on
     * real hardware. Reverted to an ordinary "wait for an event on this
     * channel" step wired into a sequence, per the user's own diagnosis. */
    { "INPUT",            exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },

    /* CHRONO (2026-11-02): two inputs in turn, value = time between them;
     * "timeout" when the second edge doesn't come in time. */
    { "CHRONO",          exec_chrono,         1, 2, { "measured", "timeout", NULL, NULL },   true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },

    { "PULSE_OUTPUT",    exec_pulse_output,   1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  false, false, { NULL, NULL, NULL, NULL } },
    /* Same settings as VALVE, decided 2026-09-21 (user request): state
     * on/off/pulse instead of always-pulse, so exec_digital_output
     * (shared with DIGITAL_OUTPUT/VALVE/PWM) replaces exec_pulse_output
     * here -- see that function's out_pulse branch for the pulse path,
     * still hal_pulse_output() underneath either way. produces_value
     * follows, matching the rest of that family. PULSE_OUTPUT itself is
     * untouched -- still always a pulse, no state field in the editor. */
    { "FLASH_TRIGGER",   exec_digital_output, 1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },
    { "CAMERA_TRIGGER",  exec_digital_output, 1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },

    { "VARIABLE",        exec_variable,       1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  true,  false, { NULL, NULL, NULL, NULL } },
    { "MERGE",           exec_merge,          1, 1, { "out", NULL, NULL, NULL },             true,  false, 0,  false, true , { NULL, NULL, NULL, NULL } },

    /* IF removed 2026-09-21: pure duplicate of LOGIC with a
     * single-variable formula "a" (exec_if read value_sources[0],
     * branched nonzero/zero, recorded its own 0/1 -- byte-for-byte what
     * exec_logic now does for RPN [VAR_A]). No field, no channel pool of
     * its own -- the redundancy test from the 2026-09-18 SOLENOID/LASER/
     * STROBE/SENSOR removal applies identically here. Old programs
     * naming "IF" are rejected (TF_COMPILE_UNKNOWN_BLOCK_TYPE), same
     * tolerance as every other removed block. */
    { "COMPARE",         exec_compare,        1, 2, { "true", "false", NULL, NULL },         true,  false, 1,  true,  false, { NULL, NULL, NULL, NULL } },
    /* value_port_names (2026-09-21): named a/b/c/d, not positional --
     * see exec_logic and tf_program_compiler.c's parse_formula.
     * counting_gate (2026-09-21, second pass): true, not false -- LOGIC
     * needs exec() on every arrival to short-circuit, not just the last;
     * see exec_logic's doc comment for how it still only fires once. */
    { "LOGIC",           exec_logic,          1, 2, { "true", "false", NULL, NULL },         true,  true,  -1, true,  false, { "a", "b", "c", "d" } },
    { "NOT",             exec_not,            1, 2, { "true", "false", NULL, NULL },         true,  false, 1,  true,  false, { NULL, NULL, NULL, NULL } },

    { "LOOP",            exec_loop,           1, 2, { "continue", "done", NULL, NULL },      true,  true,  0,  false, false, { NULL, NULL, NULL, NULL } },
};

#define REGISTRY_COUNT (sizeof(REGISTRY) / sizeof(REGISTRY[0]))

const BlockDescriptor *block_registry_find(const char *type_name) {
    for (size_t i = 0; i < REGISTRY_COUNT; i++) {
        if (strcmp(REGISTRY[i].type_name, type_name) == 0) {
            return &REGISTRY[i];
        }
    }
    return NULL;
}
