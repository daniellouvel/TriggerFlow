#include "hal_mock.h"
#include "hal.h"
#include <string.h>

static uint32_t g_now_ticks;
static bool g_outputs[TF_MOCK_MAX_CHANNELS];
static uint16_t g_analog[TF_MOCK_MAX_CHANNELS];
static MockPulseEvent g_pulses[TF_MOCK_MAX_PULSES];
static int g_pulse_count;
static int g_pulse_aborts[TF_MOCK_MAX_CHANNELS];
static int g_pulse_prepares[TF_MOCK_MAX_CHANNELS];
static MockPlugCall g_plugs[TF_MOCK_MAX_PLUG_CALLS];
static int g_plug_count;
static hal_plug_failure_t g_plug_fails[TF_PLUG_FAIL_MAX];
static size_t g_plug_fail_count;
#define TF_MOCK_MAX_HTTP 8
static char g_http_paths[TF_MOCK_MAX_HTTP][160];
static int g_http_count;
static bool g_http_ok = true;
static char g_wifi_ssid[40];
static char g_wifi_password[72];
static char g_wifi_ip[16];
static char g_wifi_mask[16];
static uint32_t g_pulse_cost_ticks;
static bool g_pwm_on[TF_MOCK_MAX_CHANNELS];
static uint16_t g_pwm_duty[TF_MOCK_MAX_CHANNELS];
static uint32_t g_pwm_freq[TF_MOCK_MAX_CHANNELS];

#define TF_MOCK_MAX_SHOTS 32
typedef struct {
    bool used;
    bool fired;
    uint32_t fired_tick;
    int pulse_index; /* recorded pulse of a fired pulse shot, -1 = none */
    hal_shot_t shot;
} MockShot;
static MockShot g_shots[TF_MOCK_MAX_SHOTS];
static bool g_shots_enabled;
static bool g_lead_capable[TF_MOCK_MAX_CHANNELS];
static int g_claimed_fired;

void mock_hal_reset(void) {
    memset(g_shots, 0, sizeof(g_shots));
    g_shots_enabled = false;
    memset(g_lead_capable, 0, sizeof(g_lead_capable));
    g_claimed_fired = 0;
    g_now_ticks = 0;
    memset(g_outputs, 0, sizeof(g_outputs));
    memset(g_analog, 0, sizeof(g_analog));
    memset(g_pulses, 0, sizeof(g_pulses));
    g_pulse_count = 0;
    memset(g_pulse_aborts, 0, sizeof(g_pulse_aborts));
    memset(g_pulse_prepares, 0, sizeof(g_pulse_prepares));
    memset(g_plugs, 0, sizeof(g_plugs));
    g_plug_count = 0;
    memset(g_http_paths, 0, sizeof(g_http_paths));
    g_plug_fail_count = 0;
    g_http_count = 0;
    g_http_ok = true;
    memset(g_wifi_ssid, 0, sizeof(g_wifi_ssid));
    memset(g_wifi_password, 0, sizeof(g_wifi_password));
    memset(g_wifi_ip, 0, sizeof(g_wifi_ip));
    memset(g_wifi_mask, 0, sizeof(g_wifi_mask));
    g_pulse_cost_ticks = 0;
    memset(g_pwm_on, 0, sizeof(g_pwm_on));
    memset(g_pwm_duty, 0, sizeof(g_pwm_duty));
    memset(g_pwm_freq, 0, sizeof(g_pwm_freq));
}

void mock_hal_set_analog(uint16_t channel, uint16_t value) {
    g_analog[channel] = value;
}

void mock_hal_advance_time(uint32_t delta_ticks) {
    g_now_ticks += delta_ticks;
}

bool mock_hal_get_output(uint16_t channel) {
    return g_outputs[channel];
}

int mock_hal_pulse_count(void) {
    return g_pulse_count;
}

const MockPulseEvent *mock_hal_pulse(int index) {
    return &g_pulses[index];
}

int mock_hal_pulse_abort_count(uint16_t channel) {
    return (channel < TF_MOCK_MAX_CHANNELS) ? g_pulse_aborts[channel] : 0;
}

int mock_hal_pulse_prepare_count(uint16_t channel) {
    return (channel < TF_MOCK_MAX_CHANNELS) ? g_pulse_prepares[channel] : 0;
}

void mock_hal_set_pulse_cost(uint32_t ticks) {
    g_pulse_cost_ticks = ticks;
}

bool mock_hal_pwm_on(uint16_t channel) {
    return g_pwm_on[channel];
}

uint16_t mock_hal_pwm_duty(uint16_t channel) {
    return g_pwm_duty[channel];
}

uint32_t mock_hal_pwm_freq(uint16_t channel) {
    return g_pwm_freq[channel];
}

/* ---- hal.h implementation backed by the state above ---- */

uint32_t hal_now_ticks(void) {
    return g_now_ticks;
}

void hal_digital_write(uint16_t channel, bool level) {
    g_outputs[channel] = level;
}

bool hal_digital_read(uint16_t channel) {
    return g_outputs[channel];
}

uint16_t hal_analog_read(uint16_t channel) {
    return g_analog[channel];
}

void hal_pulse_output(uint16_t channel, uint32_t width_ticks) {
    if (g_pulse_count < TF_MOCK_MAX_PULSES) {
        g_pulses[g_pulse_count].channel = channel;
        g_pulses[g_pulse_count].width_ticks = width_ticks;
        g_pulses[g_pulse_count].issued_at_tick = g_now_ticks;
        g_pulse_count++;
    }
    /* Like the real call, this can block for a while before returning. */
    g_now_ticks += g_pulse_cost_ticks;
}

void hal_pulse_prepare(uint16_t channel) {
    if (channel < TF_MOCK_MAX_CHANNELS) {
        g_pulse_prepares[channel]++;
    }
}

void hal_pulse_abort(uint16_t channel) {
    if (channel < TF_MOCK_MAX_CHANNELS) {
        g_pulse_aborts[channel]++;
    }
}

void hal_pwm_write(uint16_t channel, bool on, uint16_t duty_pct, uint32_t freq_hz) {
    g_pwm_on[channel] = on;
    if (on) {
        g_pwm_duty[channel] = duty_pct;
        g_pwm_freq[channel] = freq_hz;
    }
}

int mock_hal_plug_count(void) {
    return g_plug_count;
}

const MockPlugCall *mock_hal_plug(int index) {
    return &g_plugs[index];
}

void hal_plug_set(const char *address, bool on) {
    if (g_plug_count < TF_MOCK_MAX_PLUG_CALLS) {
        strncpy(g_plugs[g_plug_count].address, address, sizeof(g_plugs[0].address) - 1);
        g_plugs[g_plug_count].on = on;
        g_plugs[g_plug_count].issued_at_tick = g_now_ticks;
        g_plug_count++;
    }
}

const char *mock_hal_wifi_ssid(void) {
    return g_wifi_ssid;
}

const char *mock_hal_wifi_password(void) {
    return g_wifi_password;
}

const char *mock_hal_wifi_ip(void) {
    return g_wifi_ip;
}

const char *mock_hal_wifi_mask(void) {
    return g_wifi_mask;
}

static void (*g_http_hook)(void);

void mock_hal_set_plug_http_hook(void (*hook)(void)) {
    g_http_hook = hook;
}

bool hal_plug_http(const char *address, const char *path) {
    (void)address;
    if (g_http_hook != NULL) g_http_hook();
    if (g_http_count < TF_MOCK_MAX_HTTP) {
        strncpy(g_http_paths[g_http_count], path, sizeof(g_http_paths[0]) - 1);
    }
    g_http_count++;
    return g_http_ok;
}

int mock_hal_plug_http_count(void) {
    return g_http_count;
}

const char *mock_hal_plug_http_path(int i) {
    return g_http_paths[i];
}

void mock_hal_set_plug_http_ok(bool ok) {
    g_http_ok = ok;
}

void mock_hal_plug_failure(const char *address) {
    if (g_plug_fail_count < TF_PLUG_FAIL_MAX) {
        hal_plug_failure_t *f = &g_plug_fails[g_plug_fail_count++];
        f->tick = 0;
        strncpy(f->address, address, sizeof(f->address) - 1);
        f->address[sizeof(f->address) - 1] = '\0';
    }
}

size_t hal_plug_failures_take(hal_plug_failure_t *out, size_t max) {
    size_t n = g_plug_fail_count < max ? g_plug_fail_count : max;
    for (size_t i = 0; i < n; i++) {
        out[i] = g_plug_fails[i];
    }
    g_plug_fail_count = 0;
    return n;
}

void hal_wifi_status(hal_wifi_status_t *out) {
    out->active = g_wifi_ssid[0] != '\0';
    out->clients = 0;
    out->plug_acks = 0;
    out->plug_failures = 0;
}

bool hal_wifi_read(char *ssid, size_t ssid_cap, char *ip, size_t ip_cap) {
    if (g_wifi_ssid[0] == '\0') return false;
    strncpy(ssid, g_wifi_ssid, ssid_cap - 1);
    ssid[ssid_cap - 1] = '\0';
    strncpy(ip, g_wifi_ip, ip_cap - 1);
    ip[ip_cap - 1] = '\0';
    return true;
}

bool hal_wifi_store(const char *ssid, const char *password, const char *ip, const char *mask) {
    strncpy(g_wifi_ssid, ssid, sizeof(g_wifi_ssid) - 1);
    strncpy(g_wifi_password, password, sizeof(g_wifi_password) - 1);
    strncpy(g_wifi_ip, ip, sizeof(g_wifi_ip) - 1);
    strncpy(g_wifi_mask, mask, sizeof(g_wifi_mask) - 1);
    return true;
}

/* --- Outputs fired from the interrupt (2026-12-03) --- */

static void record_pulse(uint16_t channel, uint32_t width_ticks) {
    if (g_pulse_count < TF_MOCK_MAX_PULSES) {
        g_pulses[g_pulse_count].channel = channel;
        g_pulses[g_pulse_count].width_ticks = width_ticks;
        g_pulses[g_pulse_count].issued_at_tick = g_now_ticks;
        g_pulse_count++;
    }
}

static void fire(MockShot *e) {
    e->fired = true;
    /* A lead: the peripheral holds the output at rest, then pulses. */
    e->fired_tick = g_now_ticks + e->shot.lead_ticks;
    e->pulse_index = -1;
    if (e->shot.pulse) {
        e->pulse_index = g_pulse_count;
        record_pulse(e->shot.channel, e->shot.width_ticks);
        if (e->pulse_index < g_pulse_count) {
            g_pulses[e->pulse_index].issued_at_tick = e->fired_tick;
        } else {
            e->pulse_index = -1;
        }
    } else {
        g_outputs[e->shot.channel] = e->shot.level;
    }
}

void mock_hal_set_shots_enabled(bool enabled) {
    g_shots_enabled = enabled;
}

void mock_hal_set_lead_capable(uint16_t channel, bool capable) {
    if (channel < TF_MOCK_MAX_CHANNELS) g_lead_capable[channel] = capable;
}

/* Withdrawing a shot fired with a lead whose pulse has not begun stops the
 * peripheral: the recorded pulse never happened (moved to no channel). */
static void drop_shot(MockShot *e) {
    if (e->fired && e->shot.lead_ticks > 0 && e->pulse_index >= 0 &&
        (int32_t)(g_now_ticks - e->fired_tick) < 0) {
        g_pulses[e->pulse_index].channel = 0xFFFF;
    }
    e->used = false;
}

int mock_hal_fire_timer_shots(void) {
    int n = 0;
    for (int i = 0; i < TF_MOCK_MAX_SHOTS; i++) {
        MockShot *e = &g_shots[i];
        if (e->used && !e->fired && !e->shot.on_input && (int32_t)(g_now_ticks - e->shot.tick) >= 0) {
            fire(e);
            n++;
        }
    }
    return n;
}

int mock_hal_fire_input_shots(uint16_t channel) {
    int n = 0;
    for (int i = 0; i < TF_MOCK_MAX_SHOTS; i++) {
        MockShot *e = &g_shots[i];
        if (e->used && !e->fired && e->shot.on_input && e->shot.input_channel == channel) {
            fire(e);
            n++;
        }
    }
    return n;
}

int mock_hal_armed_shot_count(void) {
    int n = 0;
    for (int i = 0; i < TF_MOCK_MAX_SHOTS; i++) {
        if (g_shots[i].used) n++;
    }
    return n;
}

int mock_hal_claimed_fired_count(void) {
    return g_claimed_fired;
}

bool hal_output_schedule(const hal_shot_t *shot) {
    if (!g_shots_enabled) {
        return false;
    }
    if (shot->lead_ticks > 0 &&
        (!shot->pulse || shot->channel >= TF_MOCK_MAX_CHANNELS || !g_lead_capable[shot->channel])) {
        return false; /* like the real HAL: a lead needs a peripheral to time it */
    }
    for (int i = 0; i < TF_MOCK_MAX_SHOTS; i++) {
        if (!g_shots[i].used) {
            memset(&g_shots[i], 0, sizeof(g_shots[i]));
            g_shots[i].used = true;
            g_shots[i].shot = *shot;
            return true;
        }
    }
    return false;
}

bool hal_output_claim(uint16_t seq, uint16_t node, uint32_t *fired_tick) {
    for (int i = 0; i < TF_MOCK_MAX_SHOTS; i++) {
        MockShot *e = &g_shots[i];
        if (e->used && e->shot.seq == seq && e->shot.node == node) {
            bool fired = e->fired;
            if (fired && fired_tick != NULL) *fired_tick = e->fired_tick;
            e->used = false;
            if (fired) g_claimed_fired++;
            return fired;
        }
    }
    return false;
}

bool hal_output_fired(uint16_t seq, uint16_t node) {
    for (int i = 0; i < TF_MOCK_MAX_SHOTS; i++) {
        if (g_shots[i].used && g_shots[i].fired && g_shots[i].shot.seq == seq && g_shots[i].shot.node == node) return true;
    }
    return false;
}

void hal_output_unschedule(uint16_t seq) {
    for (int i = 0; i < TF_MOCK_MAX_SHOTS; i++) {
        if (g_shots[i].used && g_shots[i].shot.seq == seq) drop_shot(&g_shots[i]);
    }
}

void hal_output_unschedule_all(void) {
    for (int i = 0; i < TF_MOCK_MAX_SHOTS; i++) {
        if (g_shots[i].used) drop_shot(&g_shots[i]);
    }
}
