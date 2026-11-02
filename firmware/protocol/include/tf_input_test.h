#ifndef TF_INPUT_TEST_H
#define TF_INPUT_TEST_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Input level measurement and trigger test (2026-11-02), to help set an
 * input's threshold: see the sound, light or beam level before choosing
 * where to trigger.
 *
 * The V3 board cannot read a sensor's analog signal: after the gain stage
 * (MCP6S91) it only reaches a comparator (TLV3501, signal on IN+, DAC
 * threshold on IN-), and the CPU sees just the comparator output. The
 * level is found instead by moving the threshold and watching whether the
 * comparator ever reports "above" or "below" during a short window -- a
 * binary search for the highest and the lowest value the signal reaches.
 * That needs a signal that lasts or repeats (ambient noise, ambient light,
 * a beam on or off); a single short event such as a balloon burst is
 * checked with the edge counter instead (WATCH_INPUT).
 *
 * The board supplies the operations (board_v3.c); this file holds the
 * search itself, so it runs in the host tests too.
 */

typedef struct {
    /* Hands input `index` (0-based) over to the test with this gain and
     * pull-up, threshold at full scale. False if the board can't (no +5V,
     * no such input). */
    bool (*begin)(int index, uint8_t gain, bool pullup);
    /* Moves the test input's threshold; returns once the comparator has
     * settled on it. */
    void (*set_threshold)(uint16_t mv);
    /* Watches the comparator for `window_ms`: whether the signal was above
     * the threshold at any moment, and whether it was below. */
    void (*observe)(uint32_t window_ms, bool *seen_above, bool *seen_below);
    /* Starts counting threshold crossings from zero: rising (signal going
     * above) or falling (going below). */
    bool (*count_start)(bool falling);
    uint32_t (*count_read)(void);
    /* Returns the input to the settings the program or the sensor code
     * gives it. */
    void (*end)(void);
    /* Flash latency (FLASH_TEST, 2026-11-02): fires a `pulse_us` pulse on
     * output `name` through channel index `spare_channel` (free in the
     * loaded program), then waits up to `timeout_ms` for the test input's
     * comparator to go above the threshold (below if `falling`) -- the
     * light sensor seeing the flash. *latency_us is the time from the
     * pulse command to that edge. Returns a TF_FLASH_TEST_* code. */
    int (*flash_latency)(const char *name, uint16_t spare_channel, uint32_t pulse_us, uint32_t timeout_ms,
                         bool falling, uint32_t *latency_us);
} tf_input_test_ops_t;

#define TF_FLASH_TEST_OK          0
#define TF_FLASH_TEST_NO_OUTPUT   1 /* no such output on this board */
#define TF_FLASH_TEST_ALREADY_ON  2 /* the sensor saw light before the flash */
#define TF_FLASH_TEST_NO_FLASH    3 /* nothing within timeout_ms */
#define TF_FLASH_TEST_TIMEOUT_MAX_MS 1000

#define TF_PROBE_FULL_SCALE_MV 3300
/* 3300 mV / 2^8 = 13 mV, below the comparator's ~48 mV hysteresis. */
#define TF_PROBE_STEPS 8
#define TF_PROBE_WINDOW_MS 20
#define TF_PROBE_WINDOW_MIN_MS 5
#define TF_PROBE_WINDOW_MAX_MS 200

typedef struct {
    uint16_t min_mv;
    uint16_t max_mv;
} tf_level_range_t;

/* Lowest and highest level of the test input's signal, after its gain.
 * Calls ops->set_threshold and ops->observe 2 * TF_PROBE_STEPS times, so it
 * takes about 2 * TF_PROBE_STEPS * window_ms. ops->begin must have
 * succeeded; the threshold is left wherever the search ended. */
tf_level_range_t tf_probe_levels(const tf_input_test_ops_t *ops, uint32_t window_ms);

#endif /* TF_INPUT_TEST_H */
