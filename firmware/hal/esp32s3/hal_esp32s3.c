#include "hal.h"
#include "hal_esp32s3.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "driver/mcpwm_prelude.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_attr.h"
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

/* 2 MCPWM groups x 3 operators/timers each (docs/07-timing-esp32s3.md
 * §7.4) -- a real hardware ceiling on concurrent PWM channels, not a
 * made-up one. */
#define TF_ESP32S3_PWM_RESOLUTION_HZ 1000000 /* 1 tick = 1us, same convention as everywhere else */
#define TF_ESP32S3_PWM_MAX_CONCURRENT 6
static mcpwm_timer_handle_t s_pwm_timer[TF_ESP32S3_MAX_CHANNELS];
static mcpwm_oper_handle_t s_pwm_oper[TF_ESP32S3_MAX_CHANNELS];
static mcpwm_cmpr_handle_t s_pwm_cmpr[TF_ESP32S3_MAX_CHANNELS];
static mcpwm_gen_handle_t s_pwm_gen[TF_ESP32S3_MAX_CHANNELS];
static int s_pwm_configured_count;

static hal_input_event_cb_t s_input_cb;
static void *s_input_cb_ctx;
static bool s_gpio_isr_service_installed;

static gptimer_alarm_cb_t s_alarm_cb;
static void *s_alarm_cb_ctx;

/* The real GPTimer ISR handler, registered exactly once (see
 * hal_esp32s3_init() below) -- gptimer_register_event_callbacks() may
 * only be called while the timer is in its "init" state, i.e. before
 * gptimer_enable(), and only once per timer (found 2026-09-17 on real
 * hardware: the first version of this file called it again on every
 * hal_esp32s3_arm_alarm(), which crashed with ESP_ERR_INVALID_STATE the
 * very first time it ran for real -- compile-time checks can't catch a
 * runtime state-machine contract like this). hal_esp32s3_arm_alarm()
 * only ever updates these two statics and re-arms via
 * gptimer_set_alarm_action(), which the driver documents as safe to call
 * repeatedly, including from inside the alarm ISR itself. */
static bool IRAM_ATTR gptimer_trampoline(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx) {
    (void)user_ctx;
    if (s_alarm_cb != NULL) {
        return s_alarm_cb(timer, edata, s_alarm_cb_ctx);
    }
    return false;
}

void hal_esp32s3_init(void) {
    gptimer_config_t timer_cfg = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000, /* 1 tick = 1us, matches the engine's own convention exactly */
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_cfg, &s_gptimer));

    gptimer_event_callbacks_t cbs = { .on_alarm = gptimer_trampoline };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(s_gptimer, &cbs, NULL));

    ESP_ERROR_CHECK(gptimer_enable(s_gptimer));
    ESP_ERROR_CHECK(gptimer_start(s_gptimer));

    memset(s_digital_configured, 0, sizeof(s_digital_configured));
    memset(s_adc_configured, 0, sizeof(s_adc_configured));
    memset(s_rmt_channel, 0, sizeof(s_rmt_channel));
    memset(s_pwm_timer, 0, sizeof(s_pwm_timer));
    s_adc_unit = NULL;
    s_rmt_copy_encoder = NULL;
    s_pwm_configured_count = 0;
    s_input_cb = NULL;
    s_input_cb_ctx = NULL;
    s_gpio_isr_service_installed = false;
    s_alarm_cb = NULL;
    s_alarm_cb_ctx = NULL;
}

void hal_esp32s3_arm_alarm(uint32_t target_tick, gptimer_alarm_cb_t callback, void *user_ctx) {
    s_alarm_cb = callback;
    s_alarm_cb_ctx = user_ctx;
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

static void ensure_pwm_configured(uint16_t channel) {
    if (channel >= TF_ESP32S3_MAX_CHANNELS || s_pwm_timer[channel] != NULL) {
        return;
    }
    if (s_pwm_configured_count >= TF_ESP32S3_PWM_MAX_CONCURRENT) {
        /* Hardware only has 6 MCPWM operators total -- a program asking
         * for a 7th concurrent PWM channel hits a real resource limit.
         * hal_pwm_write() below silently no-ops for it, the same failure
         * mode as an ADC read on a non-ADC-capable pin above. */
        return;
    }
    int group_id = s_pwm_configured_count / 3; /* 3 operators per group */

    mcpwm_timer_config_t timer_cfg = {
        .group_id = group_id,
        .clk_src = MCPWM_TIMER_CLK_SRC_DEFAULT,
        .resolution_hz = TF_ESP32S3_PWM_RESOLUTION_HZ,
        .count_mode = MCPWM_TIMER_COUNT_MODE_UP,
        .period_ticks = TF_ESP32S3_PWM_RESOLUTION_HZ / 1000, /* placeholder 1kHz; hal_pwm_write() sets the real period before ever starting the timer */
    };
    ESP_ERROR_CHECK(mcpwm_new_timer(&timer_cfg, &s_pwm_timer[channel]));

    mcpwm_operator_config_t oper_cfg = { .group_id = group_id };
    ESP_ERROR_CHECK(mcpwm_new_operator(&oper_cfg, &s_pwm_oper[channel]));
    ESP_ERROR_CHECK(mcpwm_operator_connect_timer(s_pwm_oper[channel], s_pwm_timer[channel]));

    mcpwm_comparator_config_t cmpr_cfg = { .flags.update_cmp_on_tez = true };
    ESP_ERROR_CHECK(mcpwm_new_comparator(s_pwm_oper[channel], &cmpr_cfg, &s_pwm_cmpr[channel]));

    mcpwm_generator_config_t gen_cfg = { .gen_gpio_num = CHANNEL_GPIO[channel] };
    ESP_ERROR_CHECK(mcpwm_new_generator(s_pwm_oper[channel], &gen_cfg, &s_pwm_gen[channel]));

    /* HIGH when the timer crosses zero, LOW when it reaches the compare
     * value -- the standard up-counting PWM waveform. */
    ESP_ERROR_CHECK(mcpwm_generator_set_action_on_timer_event(
        s_pwm_gen[channel],
        MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, MCPWM_TIMER_EVENT_EMPTY, MCPWM_GEN_ACTION_HIGH)));
    ESP_ERROR_CHECK(mcpwm_generator_set_action_on_compare_event(
        s_pwm_gen[channel],
        MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, s_pwm_cmpr[channel], MCPWM_GEN_ACTION_LOW)));

    ESP_ERROR_CHECK(mcpwm_timer_enable(s_pwm_timer[channel]));
    s_pwm_configured_count++;
}

/* Continuous carrier, not a one-shot pulse (decided 2026-09-17) -- turning
 * off stops the timer and forces the generator low rather than just
 * leaving it wherever the waveform happened to be mid-cycle, so "off" is
 * always a clean, deterministic level. */
void hal_pwm_write(uint16_t channel, bool on, uint16_t duty_pct, uint32_t freq_hz) {
    ensure_pwm_configured(channel);
    if (channel >= TF_ESP32S3_MAX_CHANNELS || s_pwm_timer[channel] == NULL) {
        return;
    }
    if (!on) {
        mcpwm_timer_start_stop(s_pwm_timer[channel], MCPWM_TIMER_STOP_EMPTY);
        mcpwm_generator_set_force_level(s_pwm_gen[channel], 0, true);
        return;
    }
    uint32_t period_ticks = (freq_hz == 0) ? 0 : TF_ESP32S3_PWM_RESOLUTION_HZ / freq_hz;
    if (period_ticks == 0) {
        return; /* freq_hz of 0, or too high to represent at this resolution -- no-op rather than divide by zero */
    }
    uint16_t clamped_duty = (duty_pct > 100) ? 100 : duty_pct;

    mcpwm_generator_set_force_level(s_pwm_gen[channel], -1, false); /* release any force-low left by a previous "off" */
    mcpwm_timer_set_period(s_pwm_timer[channel], period_ticks);
    mcpwm_comparator_set_compare_value(s_pwm_cmpr[channel], (uint32_t)(((uint64_t)period_ticks * clamped_duty) / 100));
    mcpwm_timer_start_stop(s_pwm_timer[channel], MCPWM_TIMER_START_NO_STOP);
}

/* Runs in ISR context (gpio_isr_handler_add()'s own contract, same as
 * hal_esp32s3_arm_alarm()'s GPTimer callback) -- `arg` is the channel
 * index, smuggled through as a pointer-sized integer since GPIO ISR
 * handlers only get one opaque argument. */
static void IRAM_ATTR on_gpio_input_isr(void *arg) {
    uint16_t channel = (uint16_t)(uintptr_t)arg;
    if (s_input_cb != NULL) {
        s_input_cb(channel, s_input_cb_ctx);
    }
}

void hal_esp32s3_register_input_callback(uint16_t channel, bool falling, hal_input_event_cb_t callback, void *user_ctx) {
    if (channel >= TF_ESP32S3_MAX_CHANNELS) {
        return;
    }
    ensure_digital_configured(channel);
    if (!s_gpio_isr_service_installed) {
        ESP_ERROR_CHECK(gpio_install_isr_service(0));
        s_gpio_isr_service_installed = true;
    }
    s_input_cb = callback;
    s_input_cb_ctx = user_ctx;
    ESP_ERROR_CHECK(gpio_set_intr_type(CHANNEL_GPIO[channel], falling ? GPIO_INTR_NEGEDGE : GPIO_INTR_POSEDGE));
    ESP_ERROR_CHECK(gpio_isr_handler_add(CHANNEL_GPIO[channel], on_gpio_input_isr, (void *)(uintptr_t)channel));
    ESP_ERROR_CHECK(gpio_intr_enable(CHANNEL_GPIO[channel]));
}
