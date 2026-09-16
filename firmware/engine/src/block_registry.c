#include "block.h"
#include "scheduler.h"
#include "hal.h"
#include <string.h>

/*
 * Executors for the block types this engine currently compiles and runs.
 *
 * Scope note (2026-09-16): every entry below is a direct application of a
 * mapping already decided in the Phase 1 docs -- docs/03-architecture-materielle.md
 * §3.3 (which specialized block reuses which generic executor) and
 * docs/06-moteur-de-blocs.md §6.3 (which category behaves as a timer-wait
 * vs an input-wait vs a plain output write). Nothing here invents new
 * control-flow semantics.
 *
 * Deliberately NOT implemented yet, because they need semantics that
 * aren't decided (a value-carrying wire model, variable storage, loop/
 * iteration bookkeeping): LOOP, COUNTER, VARIABLE, IF, COMPARE, AND, OR,
 * NOT, ANALOG_INPUT, PWM. program_compiler.c rejects a program that uses
 * one of these with a clear error rather than guessing at behavior.
 */

static exec_result_t exec_start(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx; (void)node;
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
    return EXEC_CONTINUE;
}

static const BlockDescriptor REGISTRY[] = {
    { "START",           exec_start,          0, 1, { "out", NULL, NULL, NULL }, false },
    { "END",             exec_end,            1, 0, { NULL, NULL, NULL, NULL },  false },
    { "STOP",            exec_end,            1, 0, { NULL, NULL, NULL, NULL },  false },

    { "DELAY",           exec_delay,          1, 1, { "out", NULL, NULL, NULL }, false },
    { "TIMER",           exec_delay,          1, 1, { "out", NULL, NULL, NULL }, false },
    { "PULSE",           exec_delay,          1, 1, { "out", NULL, NULL, NULL }, false },
    { "TIMEOUT",         exec_delay,          1, 1, { "out", NULL, NULL, NULL }, false },

    { "DIGITAL_OUTPUT",  exec_digital_output, 1, 1, { "out", NULL, NULL, NULL }, false },
    { "VALVE",           exec_digital_output, 1, 1, { "out", NULL, NULL, NULL }, false },
    { "LASER",           exec_digital_output, 1, 1, { "out", NULL, NULL, NULL }, false },
    { "SOLENOID",        exec_digital_output, 1, 1, { "out", NULL, NULL, NULL }, false },

    { "WAIT",            exec_wait_input,     1, 1, { "out", NULL, NULL, NULL }, true  },
    { "PHOTOGATE",       exec_wait_input,     1, 1, { "out", NULL, NULL, NULL }, true  },
    { "DIGITAL_INPUT",   exec_wait_input,     1, 1, { "out", NULL, NULL, NULL }, false },
    { "INPUT_EDGE",      exec_wait_input,     1, 1, { "out", NULL, NULL, NULL }, false },
    { "TRIGGER",         exec_wait_input,     1, 1, { "out", NULL, NULL, NULL }, false },
    { "SENSOR",          exec_wait_input,     1, 1, { "out", NULL, NULL, NULL }, false },
    { "PIEZO",           exec_wait_input,     1, 1, { "out", NULL, NULL, NULL }, false },

    { "PULSE_OUTPUT",    exec_pulse_output,   1, 1, { "out", NULL, NULL, NULL }, false },
    { "FLASH_TRIGGER",   exec_pulse_output,   1, 1, { "out", NULL, NULL, NULL }, false },
    { "STROBE",          exec_pulse_output,   1, 1, { "out", NULL, NULL, NULL }, false },
    { "CAMERA_TRIGGER",  exec_pulse_output,   1, 1, { "out", NULL, NULL, NULL }, false },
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
