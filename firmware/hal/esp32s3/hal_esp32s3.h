#ifndef TF_HAL_ESP32S3_H
#define TF_HAL_ESP32S3_H

#include <stdint.h>
#include <stdbool.h>
#include "driver/gptimer.h"

/*
 * Real ESP32-S3 HAL -- the actual hal/esp32s3/ port referred to throughout
 * the design docs (docs/07-timing-esp32s3.md, firmware/README.md), not a
 * disposable substitute like firmware/hal/esp32c3_poc/.
 *
 * Status as of 2026-09-17: written and COMPILE-verified against the real
 * esp32s3 target (idf.py set-target esp32s3 build, see example_app/) using
 * real Espressif driver APIs (verified by reading the installed ESP-IDF
 * v6.0 headers, not from memory). The reference board (ESP32-S3-DevKitC-1)
 * arrived the same day and this HAL ran on it for the first time -- which
 * immediately surfaced a real bug no compile-time check could have caught
 * (see hal_esp32s3_arm_alarm()'s comment: gptimer_register_event_callbacks()
 * has a runtime state-machine contract, not just a type signature, and the
 * first version of this file violated it). Every timing *number* here is
 * still unverified per docs/07's own rule -- nothing here should be
 * treated as a measured precision claim until Phase 7 -- but the code
 * paths themselves are no longer purely theoretical.
 *
 * Peripheral choices (docs/07-timing-esp32s3.md):
 *   - hal_now_ticks() and the alarm-driven wakeup: one dedicated GPTimer
 *     (§7.2), resolution_hz = 1,000,000 (1 tick = 1us, matching the
 *     engine's convention exactly -- no scaling).
 *   - hal_pulse_output(): RMT TX (§7.3), same 1MHz resolution, a single
 *     symbol per pulse via the copy encoder. rmt_symbol_word_t's
 *     duration fields are 15 bits each -- this caps a single pulse at
 *     32767 ticks (~32.7ms). Every pulse-style block in the current
 *     catalog (FLASH_TRIGGER, CAMERA_TRIGGER, PULSE_OUTPUT) is
 *     documented with example widths well under that; there is no
 *     runtime check here yet if a program asks for more -- a real gap,
 *     not a silent truncation (see hal_pulse_output's own comment).
 *   - hal_digital_write/read(): plain GPIO (§7.5).
 *   - hal_analog_read(): ADC oneshot (§7.6), raw counts, no calibration
 *     yet (adc_cali_* exists in ESP-IDF but isn't wired up -- deferred,
 *     matches docs/07 §7.6's own note that calibration is a later
 *     implementation detail).
 *   - hal_pwm_write() (added 2026-09-17): MCPWM (§7.4) -- one timer +
 *     operator + comparator + generator per PWM channel, HIGH on
 *     timer-empty then LOW on compare-match. Capped at 6 concurrent
 *     channels (2 MCPWM groups x 3 operators each, real hardware limit
 *     per §7.4, not a made-up one); a 7th concurrent channel silently
 *     no-ops, same failure mode as hal_analog_read() on a non-ADC pin.
 *   - hal_esp32s3_register_input_callback() (added 2026-09-17): GPIO ISR
 *     (§7.5) configured for exactly one edge direction
 *     (GPIO_INTR_POSEDGE/NEGEDGE, a real hardware distinction, not a
 *     software filter) per channel. This closes a real, previously
 *     silent gap: before this, nothing in hal_esp32s3.c ever called
 *     scheduler_on_input_event() at all, so WAIT/PHOTOGATE/etc. blocks
 *     would never have woken up on real hardware even though they
 *     compiled fine and pass every mock-HAL test.
 *
 * Known, real simplification carried over from not having hardware to
 * test against: hal_esp32s3_arm_alarm()'s callback runs in ISR context
 * (the GPTimer driver's own contract), and the intended caller
 * (scheduler_on_timer_tick -> scheduler_advance -> block executors ->
 * hal_digital_write/hal_pulse_output/tf_log_push) all currently run
 * directly from that ISR rather than being deferred to a task. Every
 * function called from there needs to stay ISR-safe (no blocking, no
 * heap) -- true today (all engine code is heap-free and non-blocking by
 * design, docs/08 §8.6), but this should be re-examined once real
 * hardware exposes any problem a compile-time check can't catch.
 */

void hal_esp32s3_init(void);

/* Wi-Fi and the smart-plug sender (2026-11-13). Starts the Wi-Fi station from the
 * credentials stored by SET_WIFI and a task on the communication core that
 * sends the plug requests. Does nothing when no network is stored. Call once
 * from app_main(), after hal_esp32s3_init(). */
void hal_plug_init(void);

/* Shooting mode (2026-12-03): stops (off = true) or restarts the board's Wi-Fi
 * access point. Does nothing when the Wi-Fi never started (no network stored)
 * or is already in the asked state. Blocks for as long as esp_wifi_stop() /
 * esp_wifi_start() take: call from a low-priority task on the communication
 * core, never from the engine task. Smart plug requests are held while the
 * Wi-Fi is off and retried for 30 s once it is back. */
void hal_wifi_set_off(bool off);

/* True when no smart plug request is waiting or being sent (2026-12-03). The
 * shooting mode waits for it before switching the Wi-Fi off. */
bool hal_plug_idle(void);


/* Points `channel` at its physical pin (2026-11-01). Call for every
 * channel of the loaded program after each command, as main.c's
 * sync_channel_bindings_locked() does, and with name == NULL for indexes
 * the program no longer uses. On the DevKit build the name is ignored and
 * the index picks GPIO4..11; on the TriggerFlow V3 board the name picks a
 * fixed pin (board_pins.c) and an unknown name binds to nothing, so every
 * hal_* call on that channel becomes a no-op. Returns true when the pin
 * actually changed -- any input interrupt on the old pin has then been
 * detached, and the caller must forget it had armed one. */
bool hal_esp32s3_bind_channel(uint16_t channel, const char *name);

/* 0-based sensor input (board_v3.h) a channel is bound to, -1 for any
 * other channel and always on the DevKit build. */
int hal_esp32s3_channel_input_index(uint16_t channel);

/* Arms a one-shot alarm for `target_tick` (same tick base as
 * hal_now_ticks()), replacing any previously armed alarm. `callback`
 * runs in ISR context per GPTimer's own contract -- see the ISR-safety
 * note above. This is the "arm and forget" integration point
 * (docs/06-moteur-de-blocs.md §6.2): the intended caller queries
 * scheduler_next_wakeup() and re-arms here after every event, instead of
 * polling scheduler_on_timer_tick() at a fixed period.
 *
 * `callback`/`user_ctx` are stored and forwarded through a single
 * internal ISR handler registered once, in hal_esp32s3_init() -- this
 * function itself never calls gptimer_register_event_callbacks() again.
 * Found on real hardware 2026-09-17: that function may only be called
 * once per timer, before gptimer_enable(); calling it again here (the
 * first version of this file did, on every re-arm) crashes with
 * ESP_ERR_INVALID_STATE the moment a real board actually reaches this
 * code -- the mock HAL and a clean compile can't catch a runtime
 * state-machine contract like this, only real silicon can. */
void hal_esp32s3_arm_alarm(uint32_t target_tick, gptimer_alarm_cb_t callback, void *user_ctx);

/* Fires `callback(channel, user_ctx)` from a GPIO ISR every time
 * `channel` transitions on the edge selected by `falling` (false =
 * GPIO_INTR_POSEDGE/rising, true = GPIO_INTR_NEGEDGE/falling) -- the
 * edge filtering happens entirely in hardware, matching
 * Graph.channel_edge_falling (scheduler.h) so the direction actually
 * armed matches what the compiled program asked for. Mirrors
 * hal_esp32s3_arm_alarm()'s pattern: this HAL stays scheduler-agnostic,
 * the caller supplies a callback that calls into
 * scheduler_on_input_event() itself. `callback` runs in ISR context --
 * see the ISR-safety note above. Call once per input channel (typically
 * right after UPLOAD_PROGRAM, iterating Graph.channel_is_input).
 * `tick` is the edge's time, read first thing in the ISR (2026-12-03):
 * the outputs fired from the same ISR are timed from it too, so a DELAY
 * after the input and a lead started by it share one reference. */
typedef void (*hal_input_event_cb_t)(uint16_t channel, uint32_t tick, void *user_ctx);
void hal_esp32s3_register_input_callback(uint16_t channel, bool falling, hal_input_event_cb_t callback, void *user_ctx);

/* Undoes the above for one channel: detaches its ISR and lets it be
 * reconfigured as an ordinary output by the next hal_digital_* call.
 * Needed because a channel's role is a property of the *currently
 * loaded program*, and a new program can legitimately reuse an old
 * input channel as an output. */
void hal_esp32s3_release_input(uint16_t channel);

#endif /* TF_HAL_ESP32S3_H */
