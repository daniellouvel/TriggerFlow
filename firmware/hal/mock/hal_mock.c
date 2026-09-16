#include "hal_mock.h"
#include "hal.h"
#include <string.h>

static uint32_t g_now_ticks;
static bool g_outputs[TF_MOCK_MAX_CHANNELS];
static uint16_t g_analog[TF_MOCK_MAX_CHANNELS];
static MockPulseEvent g_pulses[TF_MOCK_MAX_PULSES];
static int g_pulse_count;

void mock_hal_reset(void) {
    g_now_ticks = 0;
    memset(g_outputs, 0, sizeof(g_outputs));
    memset(g_analog, 0, sizeof(g_analog));
    memset(g_pulses, 0, sizeof(g_pulses));
    g_pulse_count = 0;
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
}
