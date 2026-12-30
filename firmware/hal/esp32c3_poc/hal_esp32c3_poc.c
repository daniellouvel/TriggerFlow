#include "hal.h"
#include "hal_esp32c3_poc.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "driver/gpio.h"

/* GPIO4-7: general-purpose, none of them strapping (0/3/45/46), native-USB
 * (19/20), or flash/PSRAM (26-37) pins. */
static const gpio_num_t CHANNEL_TO_GPIO[TF_ESP32C3_POC_MAX_CHANNELS] = {
    GPIO_NUM_4,
    GPIO_NUM_5,
    GPIO_NUM_6,
    GPIO_NUM_7,
};

void hal_esp32c3_poc_init(void) {
    for (int i = 0; i < TF_ESP32C3_POC_MAX_CHANNELS; i++) {
        gpio_config_t cfg = {
            .pin_bit_mask = 1ULL << CHANNEL_TO_GPIO[i],
            .mode = GPIO_MODE_INPUT_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        gpio_config(&cfg);
        gpio_set_level(CHANNEL_TO_GPIO[i], 0);
    }
}

/* esp_timer is itself built on a hardware timer (docs/07-timing-esp32s3.md
 * §7.7 explicitly allows esp_timer as the engine's single monotonic tick
 * source) -- microseconds since boot, matching the engine's 1 tick == 1us
 * convention exactly, no scaling needed. */
uint32_t hal_now_ticks(void) {
    return (uint32_t)esp_timer_get_time();
}

bool hal_digital_write(uint16_t channel, bool level) {
    if (channel < TF_ESP32C3_POC_MAX_CHANNELS) {
        gpio_set_level(CHANNEL_TO_GPIO[channel], level ? 1 : 0);
    }
    return true;
}

bool hal_digital_read(uint16_t channel) {
    if (channel < TF_ESP32C3_POC_MAX_CHANNELS) {
        return gpio_get_level(CHANNEL_TO_GPIO[channel]) != 0;
    }
    return false;
}

uint16_t hal_analog_read(uint16_t channel) {
    (void)channel;
    return 0; /* stub -- not exercised by this proof-of-concept, see header */
}

/* PoC placeholder ONLY: this busy-waits the calling context (blocking the
 * whole cooperative scheduler for width_ticks microseconds) instead of
 * arming an autonomous peripheral. That is exactly the "arm and forget"
 * violation docs/06-moteur-de-blocs.md §6.2 warns against -- acceptable
 * here only because nothing in this test program depends on other
 * branches making progress during the pulse. hal/esp32s3/ MUST use RMT
 * (docs/07-timing-esp32s3.md §7.3) instead; do not copy this function
 * into that port. */
bool hal_pulse_output(uint16_t channel, uint32_t width_ticks) {
    hal_digital_write(channel, true);
    esp_rom_delay_us(width_ticks);
    hal_digital_write(channel, false);
    return true;
}
