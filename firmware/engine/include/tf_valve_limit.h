#ifndef TF_VALVE_LIMIT_H
#define TF_VALVE_LIMIT_H

#include <stdbool.h>
#include <stdint.h>

/*
 * How many valves may be open at once (2026-12-30), for a 12 V supply that
 * cannot feed all six (hardware/todo/CORRECTIONS.md, 29/10/2026). A setting
 * of the board, not of a program: it describes the supply that is plugged in.
 * 0 = no limit (default, the behaviour before 0.3.15).
 *
 * Only the rule lives here, without any hardware, so the host tests run the
 * very code the ESP32-S3 HAL and its interrupts use. The caller holds
 * whatever lock makes "count, then open" one single step.
 */

#define TF_VALVE_COUNT     6
#define TF_VALVE_LIMIT_MAX TF_VALVE_COUNT

/* A valve closing at the instant another opens must not make it refused: the
 * end of a pulse comes a few us after its nominal date, the next valve opens
 * between ~5 us (interrupt) and ~100 us (engine task, the longest measured,
 * docs/09 §9.4.1) after its own. So a pulse with no more than this left to
 * run, and at least half of it done, no longer counts. The overlap this
 * allows is at most this long. "At least half done" keeps very short pulses
 * started together from being counted as already closed. */
#define TF_VALVE_HANDOVER_US 200u

typedef struct {
    bool     timed; /* open for a known time (pulse); false: held by a level */
    uint32_t start;
    uint32_t width;
} tf_valve_pulse_t;

#define TF_VALVE_INLINE static inline __attribute__((always_inline))

/* true when the pulse is over or about to be. */
TF_VALVE_INLINE bool tf_valve_closing(const tf_valve_pulse_t *p, uint32_t now) {
    if (!p->timed) {
        return false;
    }
    int32_t elapsed = (int32_t)(now - p->start);
    if (elapsed < 0) {
        return false; /* `now` is an edge stamped just before that pulse began */
    }
    int32_t left = (int32_t)p->width - elapsed;
    return left <= (int32_t)TF_VALVE_HANDOVER_US && elapsed >= left;
}

/* May valve `self` open now? open_mask: bit i set = output i is driven. A
 * valve already open may always be driven again: it adds no current. */
TF_VALVE_INLINE bool tf_valve_may_open(uint8_t limit, uint32_t open_mask, const tf_valve_pulse_t pulses[TF_VALVE_COUNT],
                                       int self, uint32_t now) {
    if (limit == 0) {
        return true;
    }
    int open = 0;
    for (int i = 0; i < TF_VALVE_COUNT; i++) {
        if ((open_mask & (1u << i)) == 0 || tf_valve_closing(&pulses[i], now)) {
            continue;
        }
        if (i == self) {
            return true;
        }
        open++;
    }
    return open < limit;
}

#endif /* TF_VALVE_LIMIT_H */
