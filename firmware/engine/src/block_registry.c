#include "block.h"
#include "scheduler.h"
#include "hal.h"
#include "tf_event_log.h"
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
 * IF/COMPARE/AND/OR/NOT and LOOP/COUNTER were added the same day after
 * three explicit decisions: conditions read hardware directly (no
 * value-carrying wire model -- COMPARE reads an analog channel, IF/AND/OR/
 * NOT read digital channels), LOOP repeats its body N times via a
 * back-edge then falls through, and there is no general VARIABLE storage
 * (LOOP/COUNTER keep their own counter internally). See EXEC_BRANCH in
 * block.h and counting_gate's doc comment for the mechanics.
 *
 * Still deliberately NOT implemented -- VARIABLE and general value-wire
 * blocks need a design this project hasn't decided on: program_compiler.c
 * rejects a program that uses one with a clear error rather than
 * guessing at behavior.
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

/* DELAY / TIMER / PULSE / TIMEOUT: all four are grouped under "Temporel"
 * in docs/06-moteur-de-blocs.md §6.3 and share the same scheduling
 * contract -- read the clock once, park until that absolute tick.
 * PULSE and TIMEOUT are aliased here rather than given a distinct executor
 * (a real TIMEOUT that races another branch, in particular, is a real
 * feature gap -- see the docs). */
static exec_result_t exec_delay(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    ctx->wait_until_tick = hal_now_ticks() + node->duration_ticks;
    return EXEC_WAIT_TIMER;
}

/* Generic digital output. VALVE/LASER/SOLENOID select ON/OFF via
 * out_state -- docs/03-architecture-materielle.md §3.3. */
static exec_result_t exec_digital_output(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx;
    hal_digital_write(node->channel, node->out_state != 0);
    tf_log_push(TF_LOG_OUTPUT_WRITE, hal_now_ticks(), node->channel, node->out_state != 0);
    return EXEC_CONTINUE;
}

/* PWM: a continuous carrier, not a one-shot pulse (decided 2026-09-17) --
 * behaves like exec_digital_output (level-holding, participates in STOP
 * safe state) rather than exec_pulse_output. out_state selects on/off;
 * duty/freq are only meaningful when on. */
static exec_result_t exec_pwm(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx;
    bool on = node->out_state != 0;
    hal_pwm_write(node->channel, on, node->pwm_duty_pct, node->pwm_freq_hz);
    tf_log_push(TF_LOG_OUTPUT_WRITE, hal_now_ticks(), node->channel, on);
    return EXEC_CONTINUE;
}

/* WAIT / DIGITAL_INPUT / INPUT_EDGE / TRIGGER / SENSOR / PIEZO / PHOTOGATE:
 * every "Entrée" block in docs/06-moteur-de-blocs.md §6.3 is documented as
 * "ISR GPIO ou capture matérielle, contexte en WAITING_INPUT" -- they are
 * all the same wait-for-this-channel's-event behavior underneath. */
static exec_result_t exec_wait_input(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    ctx->waiting_channel = node->channel;
    return EXEC_WAIT_INPUT;
}

/* FLASH_TRIGGER / PULSE_OUTPUT / STROBE / CAMERA_TRIGGER: hands the whole
 * pulse to an autonomous peripheral and returns immediately -- the "arm
 * and forget" pattern from hal.h and docs/06-moteur-de-blocs.md §6.2. */
static exec_result_t exec_pulse_output(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx;
    hal_pulse_output(node->channel, node->duration_ticks);
    tf_log_push(TF_LOG_PULSE, hal_now_ticks(), node->channel, node->duration_ticks);
    return EXEC_CONTINUE;
}

/* IF: branches on a single digital channel's current state. out_ports
 * are ["true","false"] -- chosen_port 0 when the channel reads HIGH. */
static exec_result_t exec_if(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    ctx->chosen_port = hal_digital_read(node->channel) ? 0 : 1;
    return EXEC_BRANCH;
}

/* COMPARE: reads an analog channel and compares it against a literal
 * threshold with the chosen operator (0..5 for ==,!=,<,>,<=,>=). */
static exec_result_t exec_compare(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    int32_t value = (int32_t)hal_analog_read(node->channel);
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
    ctx->chosen_port = result ? 0 : 1;
    return EXEC_BRANCH;
}

static exec_result_t exec_and(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    ctx->chosen_port = (hal_digital_read(node->channel) && hal_digital_read(node->channel_b)) ? 0 : 1;
    return EXEC_BRANCH;
}

static exec_result_t exec_or(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    ctx->chosen_port = (hal_digital_read(node->channel) || hal_digital_read(node->channel_b)) ? 0 : 1;
    return EXEC_BRANCH;
}

static exec_result_t exec_not(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    ctx->chosen_port = hal_digital_read(node->channel) ? 1 : 0;
    return EXEC_BRANCH;
}

/* LOOP/COUNTER: counting_gate == true means the scheduler runs this on
 * every arrival (upstream entry AND every back-edge return) instead of
 * barrier-joining them. out_ports are ["continue","done"]: chosen_port 0
 * (back into the loop body) while the counter is below repeat_count,
 * then chosen_port 1 (fall through) once it's reached. */
static exec_result_t exec_loop(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    uint16_t count = scheduler_bump_counter(s, ctx->node_index);
    /* count is 1 on the body's first execution -- take "continue" while
     * count <= repeat_count so the body runs exactly repeat_count times
     * (count == repeat_count is still one more pass, not the last). */
    ctx->chosen_port = (count <= node->repeat_count) ? 0 : 1;
    return EXEC_BRANCH;
}

static const BlockDescriptor REGISTRY[] = {
    { "START",           exec_start,          0, 1, { "out", NULL, NULL, NULL },             false, false },
    { "END",             exec_end,            1, 0, { NULL, NULL, NULL, NULL },               false, false },
    { "STOP",            exec_end,            1, 0, { NULL, NULL, NULL, NULL },               false, false },

    { "DELAY",           exec_delay,          1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "TIMER",           exec_delay,          1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "PULSE",           exec_delay,          1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "TIMEOUT",         exec_delay,          1, 1, { "out", NULL, NULL, NULL },             false, false },

    { "DIGITAL_OUTPUT",  exec_digital_output, 1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "VALVE",           exec_digital_output, 1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "LASER",           exec_digital_output, 1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "SOLENOID",        exec_digital_output, 1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "PWM",             exec_pwm,            1, 1, { "out", NULL, NULL, NULL },             false, false },

    { "WAIT",            exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             true,  false },
    { "PHOTOGATE",       exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             true,  false },
    { "DIGITAL_INPUT",   exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "INPUT_EDGE",      exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "TRIGGER",         exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "SENSOR",          exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "PIEZO",           exec_wait_input,     1, 1, { "out", NULL, NULL, NULL },             false, false },

    { "PULSE_OUTPUT",    exec_pulse_output,   1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "FLASH_TRIGGER",   exec_pulse_output,   1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "STROBE",          exec_pulse_output,   1, 1, { "out", NULL, NULL, NULL },             false, false },
    { "CAMERA_TRIGGER",  exec_pulse_output,   1, 1, { "out", NULL, NULL, NULL },             false, false },

    { "IF",              exec_if,             1, 2, { "true", "false", NULL, NULL },         false, false },
    { "COMPARE",         exec_compare,        1, 2, { "true", "false", NULL, NULL },         false, false },
    { "AND",             exec_and,            1, 2, { "true", "false", NULL, NULL },         false, false },
    { "OR",              exec_or,             1, 2, { "true", "false", NULL, NULL },         false, false },
    { "NOT",             exec_not,            1, 2, { "true", "false", NULL, NULL },         false, false },

    { "LOOP",            exec_loop,           1, 2, { "continue", "done", NULL, NULL },      true,  true  },
    { "COUNTER",         exec_loop,           1, 2, { "continue", "done", NULL, NULL },      true,  true  },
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
