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
                    s->context_overflow = true; /* pool exhausted: reported by GET_STATUS */
                    continue;
                }
                branch->node_index = node->out_edges[i]; /* phase 0: fresh from alloc_context() */
                branch->prev_node = ctx->node_index;
                branch->ref_tick = ctx->ref_tick; /* every branch of a fan-out shares one t0 */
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
            return;

        case EXEC_WAIT_INPUT:
            /* Same reasoning as EXEC_WAIT_TIMER above, for the
             * WAIT_INPUT-family blocks' own "event happened" value. */
            ctx->waited_node_index = ctx->node_index;
            ctx->prev_node = ctx->node_index;
            ctx->node_index = node->out_edges[0];
            ctx->phase = 0;
            ctx->state = CTX_WAITING_INPUT;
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

void scheduler_init(Scheduler *s, const Graph *g) {
    memset(s, 0, sizeof(*s));
    s->graph = g;
}

void scheduler_start(Scheduler *s, uint16_t start_node_index) {
    ExecContext *ctx = alloc_context(s);
    ctx->node_index = start_node_index;
    ctx->prev_node = TF_NO_EDGE;
    ctx->ref_tick = hal_now_ticks();
    scheduler_advance(s, ctx);
}

/* Au réveil d'une attente (EXEC_WAIT_TIMER / EXEC_WAIT_INPUT), le contexte
 * continue déjà vers out_edges[0] ; les autres sorties du nœud d'attente
 * (out_edges[1..]) doivent recevoir leur propre branche, toutes avec la même
 * référence de temps (fan-out, docs/08 §8.3). Sans ça, seule la première
 * sortie part (régression test_wait_fanout.c). */
static void spawn_wait_branches(Scheduler *s, uint16_t wait_node, uint32_t ref_tick) {
    const NodeIR *node = &s->graph->nodes[wait_node];
    for (uint8_t i = 1; i < node->out_edge_count; i++) {
        ExecContext *branch = alloc_context(s);
        if (branch == NULL) {
            s->context_overflow = true; /* pool exhausted: reported by GET_STATUS */
            continue;
        }
        branch->node_index = node->out_edges[i];
        branch->prev_node = wait_node;
        branch->ref_tick = ref_tick;
        scheduler_advance(s, branch);
    }
}

void scheduler_on_timer_tick(Scheduler *s, uint32_t now_ticks) {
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
            scheduler_advance(s, ctx);
            spawn_wait_branches(s, waited, deadline);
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
}

void scheduler_on_input_event(Scheduler *s, uint16_t channel) {
    scheduler_on_input_event_at(s, channel, hal_now_ticks());
}

void scheduler_on_input_event_at(Scheduler *s, uint16_t channel, uint32_t event_tick) {
    if (s->paused) {
        return;
    }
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
            scheduler_advance(s, ctx);
            if (!was_reenter) spawn_wait_branches(s, waited, event_tick);
        }
    }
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
    for (int i = 0; i < TF_MAX_CONTEXTS; i++) {
        s->contexts[i].state = CTX_FREE;
    }
    memset(s->join_arrivals, 0, sizeof(s->join_arrivals));
    memset(s->loop_counters, 0, sizeof(s->loop_counters));
    memset(s->node_values, 0, sizeof(s->node_values)); /* clean values on restart, same treatment as loop_counters */
    memset(s->logic_seen, 0, sizeof(s->logic_seen));
    s->paused = false;

    if (s->graph != NULL) {
        for (int ch = 0; ch < TF_MAX_CHANNELS; ch++) {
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
}
