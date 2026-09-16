#include "hal.h"
#include "hal_esp32s3.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include <string.h>

/* Logical channel -> GPIO. GPIO4..11: none are strapping (0/3/45/46),
 * native-USB (19/20), or flash/PSRAM (26-37, the range that matters on
 * the N16R8/octal-PSRAM module this project ordered) pins -- see the
 * board-selection discussion in the project history and
 * docs/03-architecture-materielle.md. Whether a given channel is used as
 * a digital output, a digital input, an analog input, or a pulse output
 * depends only on which hal_* function is first called for it; each is
 * configured lazily below. */
#define TF_ESP32S3_MAX_CHANNELS 8
static const gpio_num_t CHANNEL_GPIO[TF_ESP32S3_MAX_CHANNELS] = {
    GPIO_NUM_4, GPIO_NUM_5, GPIO_NUM_6, GPIO_NUM_7,
    GPIO_NUM_8, GPIO_NUM_9, GPIO_NUM_10, GPIO_NUM_11,
};

static gptimer_handle_t s_gptimer;
static bool s_digital_configured[TF_ESP32S3_MAX_CHANNELS];

static adc_oneshot_unit_handle_t s_adc_unit;
static bool s_adc_configured[TF_ESP32S3_MAX_CHANNELS];
static adc_channel_t s_adc_channel[TF_ESP32S3_MAX_CHANNELS];

static rmt_channel_handle_t s_rmt_channel[TF_ESP32S3_MAX_CHANNELS];
static rmt_encoder_handle_t s_rmt_copy_encoder;

void hal_esp32s3_init(void) {
    gptimer_config_t timer_cfg = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000, /* 1 tick = 1us, matches the engine's own convention exactly */
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_cfg, &s_gptimer));
    ESP_ERROR_CHECK(gptimer_enable(s_gptimer));
    ESP_ERROR_CHECK(gptimer_start(s_gptimer));

    memset(s_digital_configured, 0, sizeof(s_digital_configured));
    memset(s_adc_configured, 0, sizeof(s_adc_configured));
    memset(s_rmt_channel, 0, sizeof(s_rmt_channel));
    s_adc_unit = NULL;
    s_rmt_copy_encoder = NULL;
}

void hal_esp32s3_arm_alarm(uint32_t target_tick, gptimer_alarm_cb_t callback, void *user_ctx) {
    gptimer_event_callbacks_t cbs = { .on_alarm = callback };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(s_gptimer, &cbs, user_ctx));
    gptimer_alarm_config_t alarm_cfg = {
        .alarm_count = target_tick,
        .flags.auto_reload_on_alarm = false, /* one-shot: exec()/hal_esp32s3_arm_alarm() re-arms for the next deadline */
    };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(s_gptimer, &alarm_cfg));
}

static void ensure_digital_configured(uint16_t channel) {
    if (channel >= TF_ESP32S3_MAX_CHANNELS || s_digital_configured[channel]) {
        return;
    }
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << CHANNEL_GPIO[channel],
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
    gpio_set_level(CHANNEL_GPIO[channel], 0);
    s_digital_configured[channel] = true;
}

void hal_digital_write(uint16_t channel, bool level) {
    ensure_digital_configured(channel);
    if (channel < TF_ESP32S3_MAX_CHANNELS) {
        gpio_set_level(CHANNEL_GPIO[channel], level ? 1 : 0);
    }
}

bool hal_digital_read(uint16_t channel) {
    ensure_digital_configured(channel);
    if (channel < TF_ESP32S3_MAX_CHANNELS) {
        return gpio_get_level(CHANNEL_GPIO[channel]) != 0;
    }
    return false;
}

uint32_t hal_now_ticks(void) {
    uint64_t value = 0;
    gptimer_get_raw_count(s_gptimer, &value);
    return (uint32_t)value;
}

static void ensure_adc_configured(uint16_t channel) {
    if (channel >= TF_ESP32S3_MAX_CHANNELS || s_adc_configured[channel]) {
        return;
    }
    if (s_adc_unit == NULL) {
        adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
        ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &s_adc_unit));
    }
    adc_unit_t resolved_unit;
    adc_channel_t resolved_channel;
    esp_err_t err = adc_oneshot_io_to_channel(CHANNEL_GPIO[channel], &resolved_unit, &resolved_channel);
    if (err != ESP_OK) {
        /* This GPIO isn't ADC-capable -- a program that routes COMPARE at
         * this channel index onto a non-ADC pin is a configuration
         * mistake this HAL can't fix; hal_analog_read() will just return
         * 0 for it below rather than crash. */
        return;
    }
    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc_unit, resolved_channel, &chan_cfg));
    s_adc_channel[channel] = resolved_channel;
    s_adc_configured[channel] = true;
}

uint16_t hal_analog_read(uint16_t channel) {
    ensure_adc_configured(channel);
    if (channel >= TF_ESP32S3_MAX_CHANNELS || !s_adc_configured[channel]) {
        return 0;
    }
    int raw = 0;
    esp_err_t err = adc_oneshot_read(s_adc_unit, s_adc_channel[channel], &raw);
    return (err == ESP_OK) ? (uint16_t)raw : 0;
}

static void ensure_rmt_configured(uint16_t channel) {
    if (channel >= TF_ESP32S3_MAX_CHANNELS || s_rmt_channel[channel] != NULL) {
        return;
    }
    if (s_rmt_copy_encoder == NULL) {
        rmt_copy_encoder_config_t encoder_cfg = { };
        ESP_ERROR_CHECK(rmt_new_copy_encoder(&encoder_cfg, &s_rmt_copy_encoder));
    }
    rmt_tx_channel_config_t chan_cfg = {
        .gpio_num = CHANNEL_GPIO[channel],
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 1000000, /* 1 tick = 1us, same convention as the GPTimer above */
        .mem_block_symbols = 48,  /* Espressif's own documented minimum, docs/07-timing-esp32s3.md §7.3 */
        .trans_queue_depth = 1,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&chan_cfg, &s_rmt_channel[channel]));
    ESP_ERROR_CHECK(rmt_enable(s_rmt_channel[channel]));
}

/* Fire-and-forget: one RMT symbol, HIGH for width_ticks then LOW, handed
 * to the autonomous peripheral (docs/06-moteur-de-blocs.md §6.2). Caps at
 * 32767 ticks (~32.7ms) -- rmt_symbol_word_t's duration fields are 15
 * bits each (real hardware layout, not a made-up limit). No block in the
 * current catalog asks for more, but there is no runtime guard here yet
 * if one did -- a real gap to close before this leaves "compile-verified
 * only" status. */
void hal_pulse_output(uint16_t channel, uint32_t width_ticks) {
    ensure_rmt_configured(channel);
    if (channel >= TF_ESP32S3_MAX_CHANNELS || s_rmt_channel[channel] == NULL) {
        return;
    }
    uint16_t clamped = (width_ticks > 32767) ? 32767 : (uint16_t)width_ticks;
    rmt_symbol_word_t pulse = {
        .duration0 = clamped,
        .level0 = 1,
        .duration1 = 1,
        .level1 = 0,
    };
    rmt_transmit_config_t tx_cfg = { .loop_count = 0 };
    rmt_transmit(s_rmt_channel[channel], s_rmt_copy_encoder, &pulse, sizeof(pulse), &tx_cfg);
}
