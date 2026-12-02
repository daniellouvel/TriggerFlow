#ifndef TF_STATUS_LED_H
#define TF_STATUS_LED_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Status LED patterns (decided 2026-12-01 with the user).
 *
 * Pure logic, no hardware: given the time and a snapshot of the board's
 * state, it returns the level the LED should have. The HAL writes that level
 * to the physical pin. Kept in engine/ so it builds and is tested on the host.
 *
 * Priorities, highest first:
 *   1. A sequence is running  -> LED OFF, whatever else is true. The LED must
 *      not light up during a shoot (photo interference). Errors raised during
 *      a sequence are therefore shown only once it has stopped.
 *   2. First ~1.5 s after power-on -> short double-blink, "board alive".
 *   3. Error code N (N >= 1)  -> N short blinks, then a pause, repeated.
 *   4. USB serial connected   -> fast blink.
 *   5. Idle                   -> slow heartbeat.
 *
 * The fault number N is the existing error code, not a new numbering:
 *   - a program refused at upload: the numeric value of its
 *     tf_compile_status_t (TF_COMPILE_BAD_JSON = 1, ..., TF_COMPILE_BAD_PLUG);
 *   - the engine in TF_ENGINE_ERROR: no specific code exists yet, so the
 *     caller passes a fixed value (decided when the HAL is wired).
 * Nothing here looks those enums up; the caller converts them to N.
 *
 * Timing: these are visual cues only. Nothing here is a timing measurement
 * (docs/09-strategie-test-timing.md), and the engine's real-time loop never
 * calls this module.
 */

typedef struct {
    uint32_t boot_ms;   /* tick (ms) at which tf_status_led_init() was called */
} tf_status_led_t;

typedef struct {
    bool    sequence_running; /* a program has at least one active context */
    bool    usb_connected;    /* a PC has the serial port open */
    uint8_t error_blinks;     /* 0 = no fault, N = N short blinks */
} tf_status_led_inputs_t;

void tf_status_led_init(tf_status_led_t *led, uint32_t now_ms);

/* Level the LED should have at `now_ms`. Call it periodically (every 10-50 ms
 * is plenty). It never blocks. */
bool tf_status_led_level(const tf_status_led_t *led, uint32_t now_ms,
                         const tf_status_led_inputs_t *in);

#endif /* TF_STATUS_LED_H */
