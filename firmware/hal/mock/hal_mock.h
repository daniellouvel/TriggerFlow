#ifndef TF_HAL_MOCK_H
#define TF_HAL_MOCK_H

#include <stdint.h>
#include <stdbool.h>

/*
 * Host-side mock implementation of engine/include/hal.h, used only by
 * firmware/tests/. Lets the scheduler/block logic be exercised and
 * verified on a PC, before any ESP32-S3 hardware exists -- exactly the
 * "engine must build and be testable headless" requirement from
 * docs/02-architecture-logicielle.md §2.1.
 */

#define TF_MOCK_MAX_CHANNELS 32
#define TF_MOCK_MAX_PULSES   16

typedef struct {
    uint16_t channel;
    uint32_t width_ticks;
    uint32_t issued_at_tick;
} MockPulseEvent;

void mock_hal_reset(void);

/* Smart plug commands handed to hal_plug_set() (2026-11-13), in order. */
#define TF_MOCK_MAX_PLUG_CALLS 16
typedef struct {
    char address[40];
    bool on;
    uint32_t issued_at_tick;
} MockPlugCall;
int mock_hal_plug_count(void);

/* Last Wi-Fi credentials stored by hal_wifi_store() (2026-11-13). */
const char *mock_hal_wifi_ssid(void);
const char *mock_hal_wifi_password(void);
/* HTTP requests sent to plugs by hal_plug_http() (2026-11-13), in order. */
int mock_hal_plug_http_count(void);
const char *mock_hal_plug_http_path(int i);
void mock_hal_set_plug_http_ok(bool ok);
/* Called at each request, NULL = none (2026-12-30): lets a test look at the locks. */
void mock_hal_set_plug_http_hook(void (*hook)(void));
/* Simulates a plug command that was not acknowledged (2026-11-13). */
void mock_hal_plug_failure(const char *address);
const char *mock_hal_wifi_ip(void);
const char *mock_hal_wifi_mask(void);
const MockPlugCall *mock_hal_plug(int index);

/* Advances the simulated tick counter (the mock stand-in for the single
 * GPTimer/esp_timer reference from docs/07-timing-esp32s3.md §7.7). Tests
 * then call scheduler_on_timer_tick(&s, hal_now_ticks()) themselves --
 * exactly mirroring how a real GPTimer alarm ISR calls into the scheduler. */
void mock_hal_advance_time(uint32_t delta_ticks);

bool mock_hal_get_output(uint16_t channel);

/* Sets the value hal_analog_read() returns for `channel` until changed
 * again -- unset channels read 0. */
void mock_hal_set_analog(uint16_t channel, uint16_t value);
int mock_hal_pulse_count(void);
const MockPulseEvent *mock_hal_pulse(int index);

/* How many times hal_pulse_abort() was called for `channel` since the
 * last mock_hal_reset() -- lets a test assert that STOP actually cuts a
 * long VALVE pulse short (see Graph.channel_is_pulse). */
int mock_hal_pulse_abort_count(uint16_t channel);

/* How many times hal_pulse_prepare() was called for `channel` (2026-11-12). */
int mock_hal_pulse_prepare_count(uint16_t channel);

/* Simulated cost, in ticks, of each hal_pulse_output() call: the clock
 * advances by this much while the call "blocks" (as the real RMT setup
 * does). Default 0. Lets a test check that logged pulse times are taken
 * before the call, not after it. */
void mock_hal_set_pulse_cost(uint32_t ticks);

/* PWM state as last set by hal_pwm_write() -- duty/freq hold whatever
 * they were last set to even after being turned off (mirrors what a real
 * MCPWM operator register would still contain, for testability). */
bool mock_hal_pwm_on(uint16_t channel);
uint16_t mock_hal_pwm_duty(uint16_t channel);
uint32_t mock_hal_pwm_freq(uint16_t channel);

/* Outputs fired from the interrupt (2026-12-03, hal_output_schedule()).
 * Off by default: hal_output_schedule() then refuses every shot and the
 * engine behaves exactly as before, so the older tests are unaffected.
 * Once enabled, armed shots wait until the test plays the interrupt:
 * mock_hal_fire_timer_shots() fires those whose tick is reached at the
 * current mock time (the GPTimer alarm), mock_hal_fire_input_shots() those
 * waiting on `channel` (the GPIO edge). A fired pulse is recorded like a
 * hal_pulse_output() call, a fired level like a hal_digital_write(). */
void mock_hal_set_shots_enabled(bool enabled);

/* Valve limit (2026-12-30): makes `channel` one of the board's valves. */
void mock_hal_add_valve(uint16_t channel);
int mock_hal_open_valve_count(void);
/* false: hal_valve_limit_store() fails, as with a full flash. */
void mock_hal_set_valve_store_ok(bool ok);
/* Channels whose shots may carry a lead (Entrée -> DELAY -> pulse timed by
 * the peripheral, 2026-12-03): the real HAL only accepts it on an RMT
 * channel. None by default. */
void mock_hal_set_lead_capable(uint16_t channel, bool capable);
int mock_hal_fire_timer_shots(void);
int mock_hal_fire_input_shots(uint16_t channel);
int mock_hal_armed_shot_count(void);   /* shots armed, fired or not, not yet claimed */
int mock_hal_claimed_fired_count(void); /* hal_output_claim() calls that returned true */

#endif /* TF_HAL_MOCK_H */
