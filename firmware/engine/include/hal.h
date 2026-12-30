#ifndef TF_HAL_H
#define TF_HAL_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/*
 * Hardware Abstraction Layer -- the only boundary the engine crosses to
 * touch real silicon (docs/02-architecture-logicielle.md §2.1).
 *
 * The engine (scheduler + block executors) calls only these functions.
 * Two implementations exist:
 *   - hal/mock       : host-side, used by the tests in firmware/tests/
 *   - (future) hal/esp32s3 : GPTimer/RMT/MCPWM/GPIO backed, see
 *     docs/07-timing-esp32s3.md for which peripheral backs which call.
 *
 * Swapping implementations must never require touching engine/ code.
 */

/* Single monotonic tick reference every timed event is measured against
 * (docs/07-timing-esp32s3.md §7.7, docs/08-synchronisation.md §8.4). On
 * ESP32-S3 this will be one dedicated GPTimer (or esp_timer). 1 tick = 1 µs
 * by convention across the engine -- durations from the program format are
 * normalized to this unit at compile time (docs/05-format-programme.md §5.4). */
uint32_t hal_now_ticks(void);

/* Generic digital output. VALVE and friends are software
 * abstractions over this single call, never a separate hardware path
 * (docs/03-architecture-materielle.md §3.3). */
/* Returns false when the write was refused because it would open one valve too
 * many (hal_valve_limit(), 2026-12-30): the output is then left as it was.
 * Same meaning for hal_pulse_output() and hal_pwm_write() below. */
bool hal_digital_write(uint16_t channel, bool level);
bool hal_digital_read(uint16_t channel);

/* Generic analog input (docs/07-timing-esp32s3.md §7.6: the ADC1/ADC2
 * 12-bit SAR converters). Used directly by COMPARE (decided
 * 2026-09-16: conditions read hardware directly rather than through a
 * value-carrying wire model) -- there is no separate ANALOG_INPUT block
 * executor, since nothing else consumes its reading. The editor's
 * ANALOG_INPUT block descriptor was removed 2026-09-17 for the same
 * reason VARIABLE never existed here: no defined semantics under this
 * decision, so don't add one back without deciding what it would do
 * first (see GET_INPUTS's channel_is_analog handling, which already
 * covers "read this analog channel by name" without needing a block). */
uint16_t hal_analog_read(uint16_t channel);

/* Fire-and-forget calibrated pulse, handed to an autonomous peripheral
 * (RMT on ESP32-S3, docs/07-timing-esp32s3.md §7.3) that completes the
 * pulse without further CPU involvement -- the "arm and let hardware do
 * the fine timing" principle from docs/06-moteur-de-blocs.md §6.2. This is
 * why a block using it returns EXEC_CONTINUE, not EXEC_WAIT_TIMER: from the
 * scheduler's point of view the action is already done once armed. */
bool hal_pulse_output(uint16_t channel, uint32_t width_ticks);

/* Prepares `channel` for pulses without emitting anything (2026-11-12).
 * Called once per channel at UPLOAD_PROGRAM, outside any execution, so the
 * first real pulse does not pay the cost of setting up its peripheral (on
 * ESP32-S3 the first RMT transmission on a pin used to take 11-21 ms while
 * the engine waited, delaying every branch behind it). Idempotent; a no-op
 * on implementations that have nothing to prepare. */
void hal_pulse_prepare(uint16_t channel);

/* Cancels a pulse still in flight on `channel` and leaves the output at
 * rest (2026-09-18). Only meaningful since pulses became able to last
 * seconds rather than microseconds: a VALVE in "pulse" mode holds a real
 * load open for its whole width, so STOP/RESET must be able to cut it
 * short -- see scheduler_stop_all() and Graph.channel_is_pulse. Calling
 * this on a channel with nothing in flight is a no-op, which is why
 * momentary blocks (FLASH_TRIGGER etc.) can go through the same path
 * without a special case. */
void hal_pulse_abort(uint16_t channel);

/* Output fired from the interrupt (2026-12-03). The engine prepares an output
 * command in advance, while its context starts waiting on a DELAY or an
 * input edge; the HAL then carries it out from the interrupt that ends the
 * wait (GPTimer alarm or GPIO edge), without waiting for the engine task.
 * Measured before this: ~21 us from the edge (or the end of the DELAY) to a
 * flash, nearly all of it the hop from the interrupt to the engine task.
 *
 * A shot is identified by (seq, node): seq is the arming number the
 * scheduler gives to one wait, node the output node it belongs to. When
 * the engine reaches that node it calls hal_output_claim(): true means the
 * interrupt already did the output (the engine must not do it again), false
 * means it did not, and the shot is withdrawn so it can no longer fire --
 * the engine then does the output itself. There is never a double output.
 *
 * Implementations with nothing to fire from an interrupt return false from
 * hal_output_schedule(), and the engine behaves exactly as before. */
typedef struct hal_shot_s {
    uint16_t seq;
    uint16_t node;
    uint16_t channel;
    bool     pulse;          /* true: pulse of width_ticks; false: write `level` */
    bool     level;
    uint32_t width_ticks;
    bool     on_input;       /* true: on the next edge of input_channel; false: at `tick` */
    uint16_t input_channel;
    uint32_t tick;
    /* Wait between the trigger and the start of the pulse (2026-12-03), 0 =
     * none. Lets the input interrupt start Entrée -> DELAY -> pulse at once:
     * the peripheral holds the output at rest for lead_ticks, then pulses.
     * Only for a pulse on a peripheral that can time it (RMT); refused
     * otherwise, and the engine arms the output on the DELAY's alarm. */
    uint32_t lead_ticks;
} hal_shot_t;

/* Arms a shot. false: this output cannot be fired from an interrupt (not a
 * native pin, no preloaded pulse, table full) -- the engine does it itself. */
bool hal_output_schedule(const hal_shot_t *shot);

/* See above. *fired_tick receives the tick the interrupt fired at (only
 * when it returns true), plus lead_ticks: when the pulse began. For a
 * pulse not done by a peripheral (a valve on
 * a plain pin), the interrupt only raised the output: claim schedules its
 * end, counted from *fired_tick, so the pulse keeps its width. */
bool hal_output_claim(uint16_t seq, uint16_t node, uint32_t *fired_tick);

/* true when the interrupt has fired the shot (seq, node) and the engine has
 * not claimed it yet. Lets the engine skip an output already started with a
 * lead_ticks wait when the DELAY in front of it begins. */
bool hal_output_fired(uint16_t seq, uint16_t node);

/* Withdraws every shot of one arming (a cancelled context), or all of them
 * (STOP, PAUSE, new program). A shot already fired is not undone: STOP's
 * own safe-state handling deals with the outputs. */
void hal_output_unschedule(uint16_t seq);
void hal_output_unschedule_all(void);

/* Continuous PWM carrier (MCPWM on ESP32-S3, docs/07-timing-esp32s3.md
 * §7.4) -- unlike hal_pulse_output(), this is not a one-shot: the signal
 * keeps oscillating at `freq_hz`/`duty_pct` until called again with
 * `on = false`. Decided 2026-09-17: PWM behaves like a level-holding
 * output (DIGITAL_OUTPUT/VALVE), not a momentary pulse, since a PWM
 * carrier is inherently continuous. `duty_pct` and `freq_hz` are ignored
 * when `on` is false. */
bool hal_pwm_write(uint16_t channel, bool on, uint16_t duty_pct, uint32_t freq_hz);

/* Most valves allowed open at once, 0 = no limit (2026-12-30, see
 * tf_valve_limit.h). Kept in non-volatile memory by the board. Checked by the
 * HAL itself at every opening, whoever asks: engine, interrupt, manual
 * command, safe state. A shot the interrupt has to refuse is withdrawn, so
 * hal_output_claim() returns false and the engine tries the output itself; it
 * is that second try that settles the refusal and reports it.
 * hal_valve_limit_store() returns false when the value could not be saved; the
 * limit in force is then unchanged. */
uint8_t hal_valve_limit(void);
bool hal_valve_limit_store(uint8_t max_open);

/* Commands a Wi-Fi smart plug on the local network (2026-11-13). Returns at
 * once: the request is handed to the communication side and the graph never
 * waits for it, so an unreachable plug cannot stall a sequence. Not for
 * anything timed -- the network latency is not bounded. */
void hal_plug_set(const char *address, bool on);

/* One HTTP GET to a smart plug, for PLUG_CONFIG (2026-11-13). The path is built by
 * the protocol layer from validated values only. Communication side, never the
 * engine. Returns true when the plug answered with HTTP 200. */
bool hal_plug_http(const char *address, const char *path);

/* A plug command that was not acknowledged (2026-11-13), kept so GET_LOG can
 * show it in the journal. Written by the plug task (communication core), taken
 * by GET_LOG; never by the engine. */
#define TF_PLUG_FAIL_MAX 8
typedef struct {
    uint32_t tick;
    char address[40];
} hal_plug_failure_t;

/* Copies up to `max` recorded failures, oldest first, and clears them. */
size_t hal_plug_failures_take(hal_plug_failure_t *out, size_t max);

/* Keeps the Wi-Fi settings of the network the board creates in non-volatile
 * memory (2026-11-13), for SET_WIFI: its name, password, and the board's own
 * IPv4 address and mask on that network. They never travel in a program.
 * Returns false if they could not be stored. */
bool hal_wifi_store(const char *ssid, const char *password, const char *ip, const char *mask);

/* Reads back the name and the board's address stored by hal_wifi_store()
 * (2026-11-13, GET_WIFI). The password is never read back. Returns false when
 * nothing is stored. */
bool hal_wifi_read(char *ssid, size_t ssid_cap, char *ip, size_t ip_cap);

/* Live state of the board's network, for GET_WIFI (2026-11-13): whether it is
 * up, how many devices are connected to it, and how many plug commands were
 * acknowledged or failed since boot. Read by the communication side only. */
typedef struct {
    bool active;
    uint32_t clients;
    uint32_t plug_acks;
    uint32_t plug_failures;
} hal_wifi_status_t;

void hal_wifi_status(hal_wifi_status_t *out);

#endif /* TF_HAL_H */
