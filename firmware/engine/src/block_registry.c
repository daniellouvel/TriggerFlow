#include "block.h"
#include "scheduler.h"
#include "hal.h"
#include <string.h>

/*
 * Executors for the block types exercised by the water-drop examples in
 * docs/04-protocole-communication.md's sibling doc, 03-architecture-materielle.md
 * §4 (the two-valve sequence). This is a starting subset of the full
 * catalogue in the original spec (§3) -- add more BlockDescriptor entries
 * below as new block types are implemented; nothing else needs to change.
 */

static exec_result_t exec_start(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx; (void)node;
    return EXEC_CONTINUE;
}

static exec_result_t exec_end(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx; (void)node;
    return EXEC_HALT;
}

/* DELAY / TIMER: arms nothing itself in this scaffold (a real ESP32 build
 * would arm a GPTimer alarm here, docs/07-timing-esp32s3.md §7.2) but the
 * scheduling contract is identical either way -- set an absolute wake tick
 * computed from a single hal_now_ticks() read, then park. */
static exec_result_t exec_delay(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    ctx->wait_until_tick = hal_now_ticks() + node->duration_ticks;
    return EXEC_WAIT_TIMER;
}

/* Generic digital output. VALVE/LASER/SOLENOID param out_state selects
 * ON/OFF -- docs/03-architecture-materielle.md §3.3: these are all the same
 * executor underneath, distinguished only by channel + out_state. */
static exec_result_t exec_digital_output(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx;
    hal_digital_write(node->channel, node->out_state != 0);
    return EXEC_CONTINUE;
}

/* WAIT_INPUT / PHOTOGATE: parks until scheduler_on_input_event() reports
 * node->channel (the real firmware wires this to a GPIO ISR or an MCPWM
 * capture callback, docs/07-timing-esp32s3.md §7.4/§7.5). */
static exec_result_t exec_wait_input(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s;
    ctx->waiting_channel = node->channel;
    return EXEC_WAIT_INPUT;
}

/* FLASH_TRIGGER / PULSE OUTPUT: hands the whole pulse to an autonomous
 * peripheral and returns immediately -- see the "arm and forget" note in
 * hal.h and docs/06-moteur-de-blocs.md §6.2. */
static exec_result_t exec_pulse_output(Scheduler *s, ExecContext *ctx, const NodeIR *node) {
    (void)s; (void)ctx;
    hal_pulse_output(node->channel, node->duration_ticks);
    return EXEC_CONTINUE;
}

static const BlockDescriptor REGISTRY[] = {
    { "START",          exec_start },
    { "END",            exec_end },
    { "DELAY",          exec_delay },
    { "TIMER",          exec_delay },
    { "DIGITAL_OUTPUT",  exec_digital_output },
    { "VALVE",          exec_digital_output },
    { "WAIT_INPUT",      exec_wait_input },
    { "PHOTOGATE",      exec_wait_input },
    { "PULSE_OUTPUT",    exec_pulse_output },
    { "FLASH_TRIGGER",  exec_pulse_output },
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
