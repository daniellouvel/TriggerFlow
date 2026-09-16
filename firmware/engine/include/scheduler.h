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

/* Sentinel for "this output port was never wired" -- distinguishes an
 * intentionally-unconnected branch (e.g. IF's "false" left unwired) from
 * a legitimate edge to compiled node index 0. Only meaningful for
 * EXEC_BRANCH; fan-out nodes (EXEC_CONTINUE) use out_edge_count instead
 * and never read past it. */
#define TF_NO_EDGE 0xFFFFu

/* One entry per node in the compiled graph. A node with in_edge_count > 1
 * is either an explicit join point (docs/08-synchronisation.md §8.3,
 * descriptor->counting_gate == false: the scheduler won't run exec()
 * until that many distinct arrivals have been observed) or a LOOP/COUNTER
 * re-entry point (descriptor->counting_gate == true: every arrival runs
 * exec() immediately, no barrier -- see scheduler_bump_counter). A node
 * with out_edge_count > 1 is a fan-out: the extra branches are spawned as
 * new contexts (true parallel execution, not software-simulated) --
 * unrelated to EXEC_BRANCH's exclusive port selection, which reads
 * out_edges[ctx->chosen_port] directly and ignores out_edge_count. */
typedef struct NodeIR {
    const BlockDescriptor *descriptor;
    uint32_t duration_ticks;               /* TIME-category blocks */
    uint16_t channel;                      /* IO / OUTPUT / SPECIALIZED blocks; first operand for AND/OR/NOT/IF/COMPARE */
    uint16_t channel_b;                    /* AND/OR: second operand channel */
    uint8_t  out_state;                    /* OUTPUT-category: level to write */
    uint8_t  compare_op;                   /* COMPARE: 0..5 for ==,!=,<,>,<=,>= */
    int32_t  compare_value;                /* COMPARE: threshold to compare the reading against */
    uint16_t repeat_count;                 /* LOOP/COUNTER: target iteration count */
    uint16_t out_edges[TF_MAX_OUT_EDGES];
    uint8_t  out_edge_count;
    uint8_t  in_edge_count;
} NodeIR;

typedef struct {
    const NodeIR *nodes;
    uint16_t node_count;
} Graph;

typedef enum { CTX_FREE, CTX_RUNNING, CTX_WAITING_TIMER, CTX_WAITING_INPUT } ctx_state_t;

typedef struct ExecContext {
    ctx_state_t state;
    uint16_t node_index;
    uint32_t wait_until_tick; /* valid when state == CTX_WAITING_TIMER */
    uint16_t waiting_channel; /* valid when state == CTX_WAITING_INPUT */
    uint8_t  chosen_port;     /* valid after exec() returns EXEC_BRANCH */
} ExecContext;

typedef struct Scheduler {
    const Graph *graph;
    ExecContext contexts[TF_MAX_CONTEXTS];
    uint8_t join_arrivals[TF_MAX_NODES];
    uint16_t loop_counters[TF_MAX_NODES]; /* per-node iteration count for counting_gate blocks */
} Scheduler;

void scheduler_init(Scheduler *s, const Graph *g);

/* Spawns the first context at start_node_index and runs it (and anything
 * it fans out into) until every resulting context is parked or halted. */
void scheduler_start(Scheduler *s, uint16_t start_node_index);

/* Call from the GPTimer alarm ISR (real firmware) or directly from a test
 * (mock HAL): wakes every context whose wait_until_tick <= now_ticks. */
void scheduler_on_timer_tick(Scheduler *s, uint32_t now_ticks);

/* Call from the GPIO/capture ISR (real firmware) or directly from a test:
 * wakes every context waiting on this channel. */
void scheduler_on_input_event(Scheduler *s, uint16_t channel);

/* Introspection helpers for tests/debug -- not part of the hot path. */
int scheduler_active_context_count(const Scheduler *s);

/* LOOP/COUNTER support: increments and returns this node's iteration
 * counter. Called from within exec_loop/exec_counter (block_registry.c),
 * never from the scheduler's own dispatch loop -- the exec function
 * decides continue-vs-done by comparing the returned value against
 * node->repeat_count. */
uint16_t scheduler_bump_counter(Scheduler *s, uint16_t node_index);

/* Immediately frees every execution context (STOP/RESET command,
 * docs/04-protocole-communication.md §4.4). Does NOT force any output to
 * a safe state -- docs/04 says STOP should leave outputs in "un état de
 * repos sûr défini par le programme", which needs a per-program safe-state
 * spec this engine doesn't have yet. Flagged here rather than silently
 * assumed. */
void scheduler_stop_all(Scheduler *s);

#endif /* TF_SCHEDULER_H */
