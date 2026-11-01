#include "tf_input_test.h"

/* One binary search. `want_above` searches for the maximum (the signal
 * went above the threshold: the maximum is at least there), otherwise for
 * the minimum (it went below: the minimum is under it). Each window is a
 * fresh look at the signal, so for noise the result is the peak seen over
 * the whole search, not a single instant. */
static uint16_t search(const tf_input_test_ops_t *ops, uint32_t window_ms, bool want_above) {
    uint16_t lo = 0, hi = TF_PROBE_FULL_SCALE_MV;
    for (int step = 0; step < TF_PROBE_STEPS; step++) {
        uint16_t mid = (uint16_t)((lo + hi) / 2u);
        bool above = false, below = false;
        ops->set_threshold(mid);
        ops->observe(window_ms, &above, &below);
        if (want_above ? above : !below) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return (uint16_t)((lo + hi) / 2u);
}

tf_level_range_t tf_probe_levels(const tf_input_test_ops_t *ops, uint32_t window_ms) {
    if (window_ms < TF_PROBE_WINDOW_MIN_MS) window_ms = TF_PROBE_WINDOW_MIN_MS;
    if (window_ms > TF_PROBE_WINDOW_MAX_MS) window_ms = TF_PROBE_WINDOW_MAX_MS;
    tf_level_range_t r;
    r.max_mv = search(ops, window_ms, true);
    r.min_mv = search(ops, window_ms, false);
    if (r.min_mv > r.max_mv) r.min_mv = r.max_mv; /* a level that moved between the two searches */
    return r;
}
