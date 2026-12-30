#include "scheduler.h"
#include "hal.h"
#include "tf_event_log.h"
#include <string.h>

static ExecContext *alloc_context(Scheduler *s) {
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        if (s->contexts[i].state == CTX_FREE) {
            memset(&s->contexts[i], 0, sizeof(s->contexts[i])); /* no phase/timeout left over from its last use */
            return &s->contexts[i];
        }
    }
    /* Pool exhausted. On the real firmware this is a compile-time-checked
     * limit derived from the graph's actual max concurrent branches
     * (docs/05-format-programme.md §5.4); here it means the test graph
     * needs a bigger TF_MAX_CONTEXTS, not a dynamic allocation. */
    return NULL;
}

static void free_context(ExecContext *ctx) {
    ctx->state = CTX_FREE;
}

/* Outputs fired from the interrupt (2026-12-03): at most this many outputs
 * are armed per wait. Beyond, the engine fires the rest itself, as before. */
#define TF_SHOTS_PER_WAIT 8

/* Arms, for the interrupt that will end ctx's wait, the outputs that run
 * right after it: the wait node's successors, and the outputs chained after
 * them with nothing in between (fan-outs included). Each output so armed is
 * then done by the HAL from the interrupt; the engine, when it gets there,
 * only takes note (exec_digital_output()/exec_pulse_output()).
 *
 * A node is armed only if it runs at the very instant the wait ends: a
 * native output, not a join (a join runs on its last arrival, not this
 * one), no pre-command wait. The walk stops at anything else, at a node the
 * HAL cannot fire (the engine must keep the order of the chain), and after
 * an output that waits itself (response time, pulseWait). */
static void arm_shots(Scheduler *s, ExecContext *ctx, uint16_t wait_node, bool on_input) {
    /* A DELAY's wait: the outputs the input interrupt already started with a
     * lead belong to the arming that led here; keep their number so the
     * outputs find them, and do not arm them a second time. */
    uint16_t inherited = on_input ? 0 : ctx->shot_seq;
    bool carried = false;
    ctx->shot_seq = 0;
    uint16_t seq = ++s->shot_seq_last;
    if (seq == 0) {
        seq = ++s->shot_seq_last;
    }
    hal_shot_t base;
    memset(&base, 0, sizeof(base));
    base.seq = seq;
    base.on_input = on_input;
    base.input_channel = ctx->waiting_channel;
    base.tick = ctx->wait_until_tick;

    uint16_t stack[TF_SHOTS_PER_WAIT * TF_MAX_OUT_EDGES];
    int depth = 0;
    int armed = 0;
    const NodeIR *wait = &s->graph->nodes[wait_node];
    for (uint8_t i = 0; i < wait->out_edge_count && i < TF_MAX_OUT_EDGES; i++) {
        stack[depth++] = wait->out_edges[i];
    }
    while (depth > 0 && armed < TF_SHOTS_PER_WAIT) {
        uint16_t index = stack[--depth];
        if (index == TF_NO_EDGE || index >= s->graph->node_count) continue;
        const NodeIR *node = &s->graph->nodes[index];
        if (node->in_edge_count != 1 || node->pre_wait_ticks > 0) continue;
        /* Entrée -> DELAY -> pulse (2026-12-03): the input interrupt starts
         * the pulse with the DELAY as its lead, so the peripheral times both.
         * Only the DELAY's direct successors; whatever the HAL refuses (no
         * peripheral to time it) is armed on the DELAY's alarm instead. */
        uint32_t lead = 0;
        if (on_input && block_delay_lead(node, &lead)) {
            for (uint8_t i = 0; i < node->out_edge_count && i < TF_MAX_OUT_EDGES && armed < TF_SHOTS_PER_WAIT; i++) {
                uint16_t next = node->out_edges[i];
                if (next == TF_NO_EDGE || next >= s->graph->node_count) continue;
                const NodeIR *out = &s->graph->nodes[next];
                if (out->in_edge_count != 1 || out->pre_wait_ticks > 0) continue;
                hal_shot_t shot = base;
                shot.node = next;
                shot.lead_ticks = lead;
                bool ends = false;
                if (block_prepare_shot(out, &shot, &ends) && shot.pulse && hal_output_schedule(&shot)) {
                    armed++;
                }
            }
            continue;
        }
        hal_shot_t shot = base;
        shot.node = index;
        bool ends_chain = false;
        if (!block_prepare_shot(node, &shot, &ends_chain)) continue;
        if (inherited != 0 && hal_output_fired(inherited, index)) {
            carried = true; /* already started by the input interrupt */
        } else {
            /* A lead shot the input interrupt did not start (the edge came
             * before it was armed) must not wait for the next edge: withdrawn,
             * and armed on this DELAY's alarm instead. */
            uint32_t unused;
            if (inherited != 0) (void)hal_output_claim(inherited, index, &unused);
            if (!hal_output_schedule(&shot)) continue;
            armed++;
        }
        if (ends_chain) continue;
        for (uint8_t i = 0; i < node->out_edge_count && i < TF_MAX_OUT_EDGES; i++) {
            if (depth < (int)(sizeof(stack) / sizeof(stack[0]))) {
                stack[depth++] = node->out_edges[i];
            }
        }
    }
    if (armed > 0) {
        ctx->shot_seq = seq;
    }
    if (!on_input) {
        ctx->carry_seq = carried ? inherited : 0;
    }
}

/* Folded joins (E5, 2026-12-04), off unless scheduler_set_fold_joins(true). */
static bool g_fold_joins = false;

void scheduler_set_fold_joins(bool enabled) {
    g_fold_joins = enabled;
}

/* Arms what runs when join `join` is passed, for the instant `tick`: the join
 * itself if it is a native output, or, for a pass-through join (MERGE), the
 * outputs chained after it. Same walk and same stops as arm_shots(). Returns
 * the arming number, 0 when nothing could be armed (the engine then keeps the
 * join as before). */
static uint16_t arm_join_shots(Scheduler *s, uint16_t join, uint32_t tick) {
    const NodeIR *root = &s->graph->nodes[join];
    if (root->pre_wait_ticks > 0) {
        return 0; /* the join parks again before running: not at `tick` */
    }
    uint16_t seq = ++s->shot_seq_last;
    if (seq == 0) {
        seq = ++s->shot_seq_last;
    }
    hal_shot_t base;
    memset(&base, 0, sizeof(base));
    base.seq = seq;
    base.tick = tick;

    uint16_t stack[TF_SHOTS_PER_WAIT * TF_MAX_OUT_EDGES];
    int depth = 0;
    int armed = 0;
    stack[depth++] = join;
    while (depth > 0 && armed < TF_SHOTS_PER_WAIT) {
        uint16_t index = stack[--depth];
        if (index == TF_NO_EDGE || index >= s->graph->node_count) continue;
        const NodeIR *node = &s->graph->nodes[index];
        bool is_root = (index == join);
        if (!is_root && (node->in_edge_count != 1 || node->pre_wait_ticks > 0)) continue;
        hal_shot_t shot = base;
        shot.node = index;
        bool ends_chain = false;
        if (!block_prepare_shot(node, &shot, &ends_chain)) {
            if (is_root && block_is_passthrough(node)) {
                for (uint8_t i = 0; i < node->out_edge_count && i < TF_MAX_OUT_EDGES; i++) {
                    if (depth < (int)(sizeof(stack) / sizeof(stack[0]))) stack[depth++] = node->out_edges[i];
                }
            } else if (is_root) {
                return 0; /* something the HAL cannot fire: no folding */
            }
            continue;
        }
        if (!hal_output_schedule(&shot)) {
            if (is_root) return 0;
            continue;
        }
        armed++;
        if (ends_chain) continue;
        for (uint8_t i = 0; i < node->out_edge_count && i < TF_MAX_OUT_EDGES; i++) {
            if (depth < (int)(sizeof(stack) / sizeof(stack[0]))) stack[depth++] = node->out_edges[i];
        }
    }
    return armed > 0 ? seq : 0;
}

/* After the engine moved: arms the outputs of every join that is certain to
 * end at a known date. A join J qualifies when every incoming branch is
 * accounted for -- parked on a timer wait whose next stop is J, or already
 * arrived (join_arrivals) -- and nothing else (an input wait, a branch still
 * upstream) could arrive. The date is the latest wake-up (barrier) or the
 * earliest one (MERGE, only before its first arrival of the pass). Anything
 * less sure stays on the engine path, exactly as without folding. */
static void arm_joins(Scheduler *s) {
    if (!g_fold_joins || s->paused) {
        return;
    }
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        const ExecContext *c = &s->contexts[i];
        if (c->state != CTX_WAITING_TIMER || c->node_index == TF_NO_EDGE || c->node_index >= s->graph->node_count) {
            continue;
        }
        uint16_t join = c->node_index;
        const NodeIR *jn = &s->graph->nodes[join];
        if (jn->in_edge_count < 2 || jn->descriptor->counting_gate || s->join_seq[join] != 0) {
            continue;
        }
        bool race = jn->descriptor->join_race;
        if (race && s->join_arrivals[join] != 0) {
            continue; /* the first arrival of this pass already went through */
        }
        int parked = 0;
        bool sure = true;
        uint32_t when = 0;
        for (int k = 0; k < TF_MAX_CONTEXTS && sure; k++) {
            const ExecContext *d = &s->contexts[k];
            if (d->state == CTX_FREE || d->node_index != join) continue;
            if (d->state != CTX_WAITING_TIMER || d->waited_node_index == d->node_index ||
                d->waited_node_index >= s->graph->node_count ||
                s->graph->nodes[d->waited_node_index].out_edge_count != 1) {
                sure = false; /* an input wait, a pre-command wait, a fan-out wait */
                break;
            }
            if (parked == 0 || (race ? (int32_t)(d->wait_until_tick - when) < 0
                                     : (int32_t)(d->wait_until_tick - when) > 0)) {
                when = d->wait_until_tick;
            }
            parked++;
        }
        if (!sure || parked + s->join_arrivals[join] != jn->in_edge_count) {
            continue;
        }
        s->join_seq[join] = arm_join_shots(s, join, when);
    }
}

/* Sibling cancellation (2026-09-22) -- see scheduler.h's doc comment for
 * the full reasoning and scope. Frees every OTHER parked context (not
 * `except`) whose very next stop, once woken, is `node_index`: a direct
 * sibling of a join that has just been decided and will never contribute
 * anything once it does resume. */
int scheduler_cancel_siblings_at(Scheduler *s, uint16_t node_index, const ExecContext *except) {
    int cancelled = 0;
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        ExecContext *c = &s->contexts[i];
        if (c == except) continue;
        if ((c->state == CTX_WAITING_TIMER || c->state == CTX_WAITING_INPUT) && c->node_index == node_index) {
            /* Its wait will never end: what it armed must not fire either. */
            if (c->shot_seq != 0) hal_output_unschedule(c->shot_seq);
            if (c->carry_seq != 0) hal_output_unschedule(c->carry_seq);
            free_context(c);
            cancelled++;
        }
    }
    return cancelled;
}

/* Runs ctx forward through CONTINUE-type nodes until it parks (waiting on a
 * timer or an input event) or halts. Fan-out spawns additional contexts for
 * every extra outgoing edge and advances each of them the same way -- all
 * within this same call, i.e. all branches of a fan-out start from the same
 * instant (docs/08-synchronisation.md §8.4: single read of "now", no
 * per-branch software drift). */
static void scheduler_advance(Scheduler *s, ExecContext *ctx) {
    for (;;) {
        /* The sequence is being stopped (settle()): nothing more may run. */
        if (s->fault != TF_FAULT_NONE) {
            free_context(ctx);
            return;
        }
        /* A wait block (DELAY, INPUT, a pulse with pulseWait) left with no
         * successor: its wait is over and there is nowhere to go. Without
         * this check, nodes[TF_NO_EDGE] was read -- a crash (2026-11-12). */
        if (ctx->node_index == TF_NO_EDGE) {
            free_context(ctx);
            return;
        }
        const NodeIR *node = &s->graph->nodes[ctx->node_index];

        /* Back on the same node after an EXEC_WAIT_INPUT_REENTER wait: not
         * a new arrival, so no join bookkeeping. */
        bool resuming = ctx->reenter;
        ctx->reenter = false;

        if (!resuming && node->in_edge_count > 1 && !node->descriptor->counting_gate) {
            /* Explicit join point (docs/08-synchronisation.md §8.3): park
             * every arrival except the last one, which carries on. LOOP
             * also has in_edge_count > 1 (upstream + back-edge) but is
             * excluded here -- it runs exec() on every arrival instead
             * of waiting for all of them (see counting_gate). */
            uint8_t *arrivals = &s->join_arrivals[ctx->node_index];
            (*arrivals)++;
            if (node->descriptor->join_race) {
                /* MERGE only (2026-09-18): opposite of the barrier below --
                 * the FIRST arrival of this pass runs exec() immediately,
                 * every later one is absorbed here and never reaches
                 * exec()/EXEC_HALT, so a branch ending in END/STOP can't
                 * double-free its context. Still reuses join_arrivals[] as
                 * a plain counter so this node re-arms once every incoming
                 * branch has reported in for this pass. */
                bool is_first = (*arrivals == 1);
                if (is_first) {
                    /* This arrival wins the pass: a sibling still parked
                     * one step from here is moot, so free it instead of
                     * leaving the sequence "active" on a wait that would
                     * be a no-op (2026-09-22). Each one freed counts as
                     * its arrival (2026-11-12), or the node would never
                     * re-arm for the next pass of a LOOP. */
                    *arrivals = (uint8_t)(*arrivals + scheduler_cancel_siblings_at(s, ctx->node_index, ctx));
                }
                if (*arrivals >= node->in_edge_count) {
                    *arrivals = 0;
                }
                if (!is_first) {
                    free_context(ctx);
                    return;
                }
            } else {
                if (*arrivals < node->in_edge_count) {
                    free_context(ctx);
                    return;
                }
                *arrivals = 0;
            }
            /* Folded join (E5): this arrival passes it, so its output was
             * armed for this very instant; the context takes that arming. */
            if (s->join_seq[ctx->node_index] != 0) {
                ctx->shot_seq = s->join_seq[ctx->node_index];
                s->join_seq[ctx->node_index] = 0;
            }
        }

        /* Pre-command wait (2026-11-12): a valve fed by a DELAY shared with a
         * slower valve waits here first, so its command leaves at its own
         * response-time point. The wait keeps this node as the context's
         * position; on wake the same node is reached again with pre_waited
         * set and runs its command. */
        if (node->pre_wait_ticks > 0 && !ctx->pre_waited) {
            ctx->pre_waited = true;
            ctx->waited_node_index = ctx->node_index;
            ctx->wait_until_tick = ctx->ref_tick + node->pre_wait_ticks;
            ctx->state = CTX_WAITING_TIMER;
            return;
        }
        ctx->pre_waited = false;

        if (++s->burst_steps > TF_BURST_MAX_STEPS) {
            s->fault = TF_FAULT_LOOP;
            continue;
        }

        ctx->state = CTX_RUNNING;
        tf_log_push(TF_LOG_NODE_EXEC, hal_now_ticks(), ctx->node_index, 0);
        exec_result_t r = node->descriptor->exec(s, ctx, node);

        switch (r) {
        case EXEC_CONTINUE:
            if (node->out_edge_count == 0) {
                free_context(ctx);
                return;
            }
            for (uint8_t i = 1; i < node->out_edge_count; i++) {
                ExecContext *branch = alloc_context(s);
                if (branch == NULL) {
                    s->fault = TF_FAULT_BRANCHES; /* pool exhausted: settle() stops the sequence */
                    break;
                }
                branch->node_index = node->out_edges[i]; /* phase 0: fresh from alloc_context() */
                branch->prev_node = ctx->node_index;
                branch->ref_tick = ctx->ref_tick; /* every branch of a fan-out shares one t0 */
                branch->shot_seq = ctx->shot_seq; /* an output armed past this fan-out finds its shot */
                branch->carry_seq = ctx->carry_seq;
                scheduler_advance(s, branch);
            }
            ctx->prev_node = ctx->node_index;
            ctx->node_index = node->out_edges[0];
            ctx->phase = 0;
            continue;

        case EXEC_WAIT_TIMER:
            /* exec() already set ctx->wait_until_tick. Record which node
             * this wait belongs to (2026-09-21: DELAY's own "elapsed"
             * value, set by scheduler_on_timer_tick() on wake-up, not by
             * exec_delay() itself -- see ExecContext's doc comment)
             * before pre-advancing to the successor: on wake-up,
             * scheduler_on_timer_tick() resumes this same loop with no
             * special-cased re-entry into node. */
            ctx->waited_node_index = ctx->node_index;
            ctx->prev_node = ctx->node_index;
            ctx->node_index = node->out_edges[0];
            ctx->phase = 0;
            ctx->state = CTX_WAITING_TIMER;
            arm_shots(s, ctx, ctx->waited_node_index, false);
            return;

        case EXEC_WAIT_INPUT:
            /* Same reasoning as EXEC_WAIT_TIMER above, for the
             * WAIT_INPUT-family blocks' own "event happened" value. */
            ctx->waited_node_index = ctx->node_index;
            ctx->prev_node = ctx->node_index;
            ctx->node_index = node->out_edges[0];
            ctx->phase = 0;
            ctx->state = CTX_WAITING_INPUT;
            arm_shots(s, ctx, ctx->waited_node_index, true);
            return;

        case EXEC_WAIT_INPUT_REENTER:
            /* Stays on this node: exec() runs again on the event. */
            ctx->reenter = true;
            ctx->state = CTX_WAITING_INPUT;
            return;

        case EXEC_HALT:
            free_context(ctx);
            return;

        case EXEC_BRANCH: {
            /* Exclusive conditional branch (IF/COMPARE/LOGIC/NOT/LOOP):
             * take exactly the chosen port, never fan out to the others
             * (docs decision 2026-09-16). */
            uint16_t target = node->out_edges[ctx->chosen_port];
            if (target == TF_NO_EDGE) {
                free_context(ctx);
                return;
            }
            ctx->prev_node = ctx->node_index;
            ctx->node_index = target;
            ctx->phase = 0;
            continue;
        }
        }
    }
}

/* End of every call that moved the engine: on a fault, outputs to their safe
 * state at once (2026-12-30; it used to wait for the next GET_STATUS, which may
 * never come in shooting mode without USB). Otherwise arms the joins. */
static void settle(Scheduler *s) {
    if (s->fault != TF_FAULT_NONE) {
        scheduler_stop_all(s);
        return;
    }
    arm_joins(s);
}

void scheduler_init(Scheduler *s, const Graph *g) {
    hal_output_unschedule_all(); /* nothing armed for a previous program may fire */
    memset(s, 0, sizeof(*s));
    s->graph = g;
}

void scheduler_start(Scheduler *s, uint16_t start_node_index) {
    ExecContext *ctx = alloc_context(s);
    ctx->node_index = start_node_index;
    ctx->prev_node = TF_NO_EDGE;
    ctx->ref_tick = hal_now_ticks();
    s->start_tick = ctx->ref_tick;
    s->started = true;
    scheduler_advance(s, ctx);
    settle(s);
}

/* Au réveil d'une attente (EXEC_WAIT_TIMER / EXEC_WAIT_INPUT), le contexte
 * continue déjà vers out_edges[0] ; les autres sorties du nœud d'attente
 * (out_edges[1..]) doivent recevoir leur propre branche, toutes avec la même
 * référence de temps (fan-out, docs/08 §8.3). Sans ça, seule la première
 * sortie part (régression test_wait_fanout.c). */
static void spawn_wait_branches(Scheduler *s, uint16_t wait_node, uint32_t ref_tick, uint16_t shot_seq,
                                uint16_t carry_seq) {
    const NodeIR *node = &s->graph->nodes[wait_node];
    for (uint8_t i = 1; i < node->out_edge_count; i++) {
        ExecContext *branch = alloc_context(s);
        if (branch == NULL) {
            s->fault = TF_FAULT_BRANCHES; /* pool exhausted: settle() stops the sequence */
            break;
        }
        branch->node_index = node->out_edges[i];
        branch->prev_node = wait_node;
        branch->ref_tick = ref_tick;
        branch->shot_seq = shot_seq;
        branch->carry_seq = carry_seq;
        scheduler_advance(s, branch);
    }
}

void scheduler_on_timer_tick(Scheduler *s, uint32_t now_ticks) {
    s->burst_steps = 0;
    scheduler_catch_up(s, now_ticks);
}

void scheduler_catch_up(Scheduler *s, uint32_t now_ticks) {
    if (s->paused) {
        return; /* a real hardware event arriving while paused is missed, not queued */
    }
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        ExecContext *ctx = &s->contexts[i];
        if (ctx->state == CTX_WAITING_TIMER && tf_tick_reached(now_ticks, ctx->wait_until_tick)) {
            /* 2026-09-21: mark the DELAY that owned this wait as "elapsed"
             * before resuming -- a single array write, same cost class as
             * the tf_log_push() every node exec already does, negligible
             * next to anything timing-relevant here. */
            scheduler_set_node_value(s, ctx->waited_node_index, 1);
            /* The deadline, not now_ticks: the next DELAY on this path
             * starts where this one was due to end. */
            ctx->ref_tick = ctx->wait_until_tick;
            uint16_t waited = ctx->waited_node_index;
            uint32_t deadline = ctx->wait_until_tick;
            uint16_t seq = ctx->shot_seq;
            uint16_t carry = ctx->carry_seq;
            scheduler_advance(s, ctx);
            spawn_wait_branches(s, waited, deadline, seq, carry);
        } else if (ctx->state == CTX_WAITING_INPUT && ctx->has_timeout &&
                   tf_tick_reached(now_ticks, ctx->wait_until_tick)) {
            /* A REENTER input wait that ran out (CHRONO's arrival never
             * came): exec() runs again on the same node and sees it. */
            ctx->has_timeout = false;
            ctx->timed_out = true;
            ctx->ref_tick = ctx->wait_until_tick;
            scheduler_advance(s, ctx);
        }
    }
    settle(s);
}

void scheduler_on_input_event(Scheduler *s, uint16_t channel) {
    scheduler_on_input_event_at(s, channel, hal_now_ticks());
}

void scheduler_on_input_event_at(Scheduler *s, uint16_t channel, uint32_t event_tick) {
    if (s->paused) {
        s->lost_while_paused++;
        return;
    }
    /* An edge stamped before this run started was queued by an earlier run
     * (the queue isn't flushed by STOP/START): it must not satisfy the new
     * run's first wait. Signed difference, so the 32-bit tick may wrap. */
    if (s->started && (int32_t)(event_tick - s->start_tick) < 0) {
        s->lost_stale++;
        return;
    }
    s->burst_steps = 0;
    bool logged = false;
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        ExecContext *ctx = &s->contexts[i];
        if (ctx->state == CTX_WAITING_INPUT && ctx->waiting_channel == channel) {
            if (!logged) {
                /* Once per call, not once per matching context -- several
                 * branches can legitimately wait on the same channel. */
                tf_log_push(TF_LOG_INPUT_EVENT, event_tick, channel, 1);
                logged = true;
            }
            /* 2026-09-21: same reasoning as scheduler_on_timer_tick() --
             * mark the WAIT_INPUT-family node that owned this wait as
             * "event happened" before resuming. A REENTER wait has no such
             * node: its own exec() runs again and sets its own value. */
            if (ctx->reenter) {
                ctx->has_timeout = false;
                ctx->timed_out = false;
            } else {
                scheduler_set_node_value(s, ctx->waited_node_index, 1);
            }
            ctx->ref_tick = event_tick;
            uint16_t waited = ctx->waited_node_index;
            bool was_reenter = ctx->reenter;
            uint16_t seq = ctx->shot_seq;
            uint16_t carry = ctx->carry_seq;
            scheduler_advance(s, ctx);
            if (!was_reenter) spawn_wait_branches(s, waited, event_tick, seq, carry);
        }
    }
    if (!logged) {
        s->lost_no_waiter++;
    }
    settle(s);
}

int scheduler_waiting_input_count(const Scheduler *s) {
    int n = 0;
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        if (s->contexts[i].state == CTX_WAITING_INPUT) {
            n++;
        }
    }
    return n;
}

int scheduler_active_context_count(const Scheduler *s) {
    int n = 0;
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        if (s->contexts[i].state != CTX_FREE) {
            n++;
        }
    }
    return n;
}

void scheduler_set_node_value(Scheduler *s, uint16_t node_index, int32_t value) {
    s->node_values[node_index] = value;
}

int32_t scheduler_get_node_value(const Scheduler *s, uint16_t node_index) {
    return s->node_values[node_index];
}

void scheduler_stop_all(Scheduler *s) {
    /* First: an output armed for the interrupt must not fire after STOP. */
    hal_output_unschedule_all();
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        s->contexts[i].state = CTX_FREE;
    }
    memset(s->join_arrivals, 0, sizeof(s->join_arrivals));
    memset(s->loop_counters, 0, sizeof(s->loop_counters));
    memset(s->node_values, 0, sizeof(s->node_values)); /* clean values on restart, same treatment as loop_counters */
    memset(s->logic_seen, 0, sizeof(s->logic_seen));
    memset(s->join_seq, 0, sizeof(s->join_seq));
    s->paused = false;

    /* Outputs that go off first, then those whose safe state is "on"
     * (2026-12-30): with a valve limit, a valve kept open at STOP must find
     * the others already closed, or it would be refused. */
    for (int pass = 0; pass < 2 && s->graph != NULL; pass++) {
        for (int ch = 0; ch < TF_MAX_CHANNELS; ch++) {
            bool goes_on = !s->graph->channel_is_pulse[ch] && s->graph->channel_has_safe_state[ch] &&
                           s->graph->channel_safe_state[ch];
            if (goes_on != (pass == 1)) continue;
            if (s->graph->channel_is_pulse[ch]) {
                /* No safe *state* to restore -- just cut the transmission
                 * short (2026-09-18, see Graph.channel_is_pulse). Checked
                 * before channel_has_safe_state on purpose: a pulse channel
                 * never gets one, and this way the loop visits it anyway. */
                hal_pulse_abort((uint16_t)ch);
                continue;
            }
            if (!s->graph->channel_has_safe_state[ch]) continue;
            if (s->graph->channel_is_pwm[ch]) {
                /* No duty/freq to recall for a PWM safe state -- fine for
                 * the recommended/default "off" (duty/freq irrelevant
                 * when off); a program declaring safeState "on" for a PWM
                 * channel gets a degenerate on-at-0%/0Hz, an accepted
                 * limitation rather than a reason to store more state. */
                hal_pwm_write((uint16_t)ch, s->graph->channel_safe_state[ch], 0, 0);
            } else {
                hal_digital_write((uint16_t)ch, s->graph->channel_safe_state[ch]);
            }
        }
    }
}

uint16_t scheduler_bump_counter(Scheduler *s, uint16_t node_index) {
    return ++s->loop_counters[node_index];
}

bool scheduler_next_wakeup(const Scheduler *s, uint32_t *out_tick) {
    bool found = false;
    uint32_t earliest = 0;
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        const ExecContext *c = &s->contexts[i];
        if (c->state == CTX_WAITING_TIMER || (c->state == CTX_WAITING_INPUT && c->has_timeout)) {
            /* Wrap-safe "earlier than" (see tf_tick_reached()). */
            if (!found || (int32_t)(s->contexts[i].wait_until_tick - earliest) < 0) {
                earliest = s->contexts[i].wait_until_tick;
                found = true;
            }
        }
    }
    if (found) {
        *out_tick = earliest;
    }
    return found;
}

void scheduler_pause(Scheduler *s, uint32_t now_ticks) {
    /* The deadlines move by the length of the pause (scheduler_resume()): the
     * armed outputs would fire at the old ones. Withdrawn; after RESUME the
     * engine fires those outputs itself, as without arming. */
    hal_output_unschedule_all();
    memset(s->join_seq, 0, sizeof(s->join_seq)); /* re-armed by scheduler_resume() */
    s->paused = true;
    s->paused_at_tick = now_ticks;
}

void scheduler_resume(Scheduler *s, uint32_t now_ticks) {
    if (!s->paused) {
        return;
    }
    uint32_t elapsed = now_ticks - s->paused_at_tick;
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        ExecContext *c = &s->contexts[i];
        if (c->state == CTX_WAITING_TIMER || (c->state == CTX_WAITING_INPUT && c->has_timeout)) {
            c->wait_until_tick += elapsed;
        }
    }
    s->paused = false;
    /* Re-arm (E3, 2026-12-04): scheduler_pause() withdrew every shot, so after
     * RESUME the engine would fire those outputs itself (25 to 38 us instead of
     * ~6 us). A context that had armed shots before the pause (shot_seq or
     * carry_seq set; the old numbers are dead) gets them armed again, at its
     * shifted deadline. A wait that never armed anything, or a re-entering
     * input wait, has nothing to re-arm. */
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        ExecContext *c = &s->contexts[i];
        if (c->shot_seq == 0 && c->carry_seq == 0) continue;
        if (c->state == CTX_WAITING_TIMER) {
            arm_shots(s, c, c->waited_node_index, false);
        } else if (c->state == CTX_WAITING_INPUT && !c->reenter) {
            arm_shots(s, c, c->waited_node_index, true);
        }
    }
    arm_joins(s);
}
