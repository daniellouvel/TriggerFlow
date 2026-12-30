#include "hal.h"
#include "hal_esp32s3.h"
#include "board_pins.h"
#include "board_v3.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_private/rmt.h" /* rmt_get_channel_id(), for the preloaded pulse */
#include "hal/rmt_ll.h"
#include "hal/gpio_ll.h" /* gpio_ll_set_level(), from the output-firing ISRs */
#include "soc/gpio_reg.h" /* GPIO_OUT_REG, GPIO_OUT1_REG: what the valve pins are driven to */
#include "tf_valve_limit.h"
#include "driver/mcpwm_prelude.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_timer.h"
#include "esp_check.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/soc_caps.h"
#include "sdkconfig.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <inttypes.h>
#include <string.h>

/* Logical channel -> GPIO, filled by hal_esp32s3_bind_channel() each time
 * a program is loaded (2026-11-01). On the DevKit build the name is
 * ignored and the index picks GPIO4..11, exactly as before; on the
 * TriggerFlow V3 board the name picks a fixed pin (board_pins.c). Whether
 * a pin then acts as a digital output, digital input, analog input, pulse
 * or PWM output depends only on which hal_* function is first called for
 * it; each is configured lazily below.
 *
 * Everything that configures hardware is tracked per GPIO, not per
 * channel: with name binding, channel 0 of one program and channel 0 of
 * the next can be two different pins, and a per-channel "already
 * configured" flag would leave the new pin untouched. */
#define TF_ESP32S3_MAX_CHANNELS 32 /* = TF_MAX_CHANNELS, scheduler.h */
#define TF_GPIO_COUNT SOC_GPIO_PIN_COUNT

static const char *TAG = "tf_hal";

static gpio_num_t s_channel_gpio[TF_ESP32S3_MAX_CHANNELS];
/* V3 board entry the channel is bound to, NULL on the DevKit build or for
 * an unknown name. Needed beyond the GPIO for the channels that live on
 * the MCP23017 (no GPIO at all) and for the servo's supply switch. */
static const tf_board_pin_t *s_channel_pin[TF_ESP32S3_MAX_CHANNELS];

/* Pulses on MCP23017 outputs: the end is an I2C write, so this timer is
 * dispatched from the esp_timer task, never from its ISR. One per bit. */
static esp_timer_handle_t s_expander_pulse_timer[16];

static gptimer_handle_t s_gptimer;
static bool s_digital_configured[TF_GPIO_COUNT];

static adc_oneshot_unit_handle_t s_adc_unit;
static bool s_adc_configured[TF_GPIO_COUNT];
static adc_channel_t s_adc_channel[TF_GPIO_COUNT];

/* One RMT symbol carries two 15-bit durations (a real hardware layout,
 * docs/07-timing-esp32s3.md §7.3): 32767 ticks = 32.767ms each, so a
 * single symbol tops out at ~65.5ms of HIGH. Anything longer is sent as
 * a train of symbols instead of being silently truncated -- which is
 * what this HAL did until 2026-09-18, making a VALVE's 5s impulsion
 * actually last 32.7ms while the journal reported 5000000. The 10s
 * ceiling below is a chosen, documented product limit (nothing in this
 * project opens a valve longer) that bounds the static per-slot buffer
 * -- not a hardware one. */
#define TF_ESP32S3_RMT_MAX_TICKS    32767u
#define TF_ESP32S3_PULSE_MAX_TICKS  10000000u /* 10s */
#define TF_ESP32S3_PULSE_MAX_SYMBOLS ((TF_ESP32S3_PULSE_MAX_TICKS / (2u * TF_ESP32S3_RMT_MAX_TICKS)) + 2u)

/* The ESP32-S3 has exactly 4 RMT TX channels (RMT_LL_TX_CANDIDATES_PER_
 * INST in esp_hal_rmt). Before 2026-11-01 every pulse channel asked for
 * its own one with ESP_ERROR_CHECK, so a 5th pulse output would have
 * aborted the firmware -- harmless on the 8-pin DevKit layout nobody
 * loaded that far, fatal on the V3 board's 4 flashes + 2 camera lines +
 * 6 valves. Pins that don't get a slot pulse through the esp_timer
 * fallback instead (see hal_pulse_output()). */
#define TF_ESP32S3_RMT_SLOTS 4
static gpio_num_t s_rmt_slot_gpio[TF_ESP32S3_RMT_SLOTS];
static rmt_channel_handle_t s_rmt_channel[TF_ESP32S3_RMT_SLOTS];
static rmt_encoder_handle_t s_rmt_copy_encoder;
/* Per slot, because rmt_transmit() is asynchronous: the payload must stay
 * valid until that slot's transmission completes, so slots can't share
 * one scratch buffer. ~2.5KB of static RAM in total. */
static rmt_symbol_word_t s_rmt_symbols[TF_ESP32S3_RMT_SLOTS][TF_ESP32S3_PULSE_MAX_SYMBOLS];

/* Preloaded pulse (0.3.7, 2026-12-03). rmt_transmit() cost about 20 us of
 * the 49 us input -> Flash 1 latency measured on the V3 board (cycle
 * counters, 160 MHz): encoder, queue and driver bookkeeping at every shot.
 * A pulse that fits in the channel's own memory block (48 words, so up to
 * about 3 s) is instead written there once per width, with the driver's TX
 * interrupts off for that channel; a shot is then only "rewind the read
 * pointer, start", and the symbols stay in place for the next one. Longer
 * pulses, and the first shot after anything else wrote the block, go through
 * rmt_transmit() as before. Measured with the essai image (240 MHz + this):
 * 21.42 us median, docs/09-strategie-test-timing.md §9.4.1.
 *
 * A shot on a channel still sending the previous preloaded pulse restarts
 * it (the output stays high and the new width counts from now); the
 * rmt_transmit() path queued it behind instead, which with the 1-tick low
 * tail between them also read as one long pulse. */
#define TF_ESP32S3_RMT_BLOCK_WORDS SOC_RMT_MEM_WORDS_PER_CHANNEL
extern uint32_t RMTMEM; /* RMT memory base, esp32s3.peripherals.ld; TX channel n owns block n */
static int s_rmt_hw_channel[TF_ESP32S3_RMT_SLOTS];        /* -1 = not known yet */
static uint32_t s_rmt_loaded_width[TF_ESP32S3_RMT_SLOTS]; /* width in the block, 0 = none */
static uint32_t s_rmt_loaded_lead[TF_ESP32S3_RMT_SLOTS];  /* rest before that pulse (2026-12-03), 0 = none */

/* Fallback pulse: GPIO high now, a one-shot esp_timer drives it low.
 * Dispatched from the timer interrupt when the build allows it
 * (CONFIG_ESP_TIMER_SUPPORTS_ISR_DISPATCH_METHOD, sdkconfig.defaults),
 * otherwise from the esp_timer task. No accuracy figure is claimed for
 * either: unmeasured, docs/09-strategie-test-timing.md. */
static esp_timer_handle_t s_soft_pulse_timer[TF_GPIO_COUNT];

/* Outputs fired from the interrupt (2026-12-03), see hal_output_schedule()
 * further down. Declared here for the two ISRs and the RMT helpers. */
static void shots_fire_timer(void);
static void shots_fire_input(uint16_t channel, uint32_t now);
static void shots_drop_rmt(int hw_channel, uint32_t keep_lead, uint32_t keep_width);

/* 2 MCPWM groups x 3 operators/timers each (docs/07-timing-esp32s3.md
 * §7.4) -- a real hardware ceiling on concurrent PWM channels, not a
 * made-up one. */
#define TF_ESP32S3_PWM_RESOLUTION_HZ 1000000 /* 1 tick = 1us, same convention as everywhere else */
#define TF_ESP32S3_PWM_MAX_CONCURRENT 6
static mcpwm_timer_handle_t s_pwm_timer[TF_GPIO_COUNT];
static mcpwm_oper_handle_t s_pwm_oper[TF_GPIO_COUNT];
static mcpwm_cmpr_handle_t s_pwm_cmpr[TF_GPIO_COUNT];
static mcpwm_gen_handle_t s_pwm_gen[TF_GPIO_COUNT];
static int s_pwm_configured_count;

static hal_input_event_cb_t s_input_cb;
static void *s_input_cb_ctx;
static bool s_gpio_isr_service_installed;
static bool s_input_isr_attached[TF_GPIO_COUNT];

/* Real-time ISRs (GPTimer alarm, GPIO photogate edge, RMT end) at level 3,
 * above the TinyUSB/comms ISR (docs/08-synchronisation.md §8.5). Level 3
 * is still C-callable, so the FromISR calls in the handlers stay valid. */
#define RT_INTR_PRIORITY 3
#define RT_ISR_FLAGS (ESP_INTR_FLAG_IRAM | ESP_INTR_FLAG_LEVEL3)

static gptimer_alarm_cb_t s_alarm_cb;
static void *s_alarm_cb_ctx;

static gpio_num_t channel_gpio(uint16_t channel) {
    return (channel < TF_ESP32S3_MAX_CHANNELS) ? s_channel_gpio[channel] : GPIO_NUM_NC;
}

/* MCP23017 bit of a channel, or -1 if it is an ordinary GPIO channel. */
static int channel_expander_bit(uint16_t channel) {
    if (channel >= TF_ESP32S3_MAX_CHANNELS || s_channel_pin[channel] == NULL) {
        return -1;
    }
    return s_channel_pin[channel]->expander_bit;
}

int hal_esp32s3_channel_input_index(uint16_t channel) {
    if (channel >= TF_ESP32S3_MAX_CHANNELS || s_channel_pin[channel] == NULL) {
        return -1;
    }
    return s_channel_pin[channel]->input_index;
}

/* --- Valve limit (2026-12-30, tf_valve_limit.h) -----------------------
 *
 * What is open is read from the GPIO output registers, never from a copy
 * kept here: whoever closes a valve (esp_timer, STOP, manual command) needs
 * no bookkeeping, and nothing can drift. Only the date a pulse is due to end
 * is kept, to let one valve take over from another. "Count, then open" is
 * done under s_shot_lock, the lock of the interrupt shots: an interrupt can
 * never open a valve between the engine's count and its write. */
static portMUX_TYPE s_shot_lock = portMUX_INITIALIZER_UNLOCKED;
static volatile uint8_t s_valve_limit; /* 0 = no limit */
static uint8_t s_valve_gpio[TF_VALVE_COUNT];
static int s_valve_count; /* 0 on the DevKit build: no named valve, no limit */
static tf_valve_pulse_t s_valve_pulse[TF_VALVE_COUNT];
static volatile uint32_t s_valve_pwm_mask; /* valves driven by the MCPWM, which the output register does not show */

static int valve_index_of(gpio_num_t gpio) {
    for (int i = 0; i < s_valve_count; i++) {
        if (s_valve_gpio[i] == (uint8_t)gpio) {
            return i;
        }
    }
    return -1;
}

/* s_shot_lock held. Register reads only: also called from the ISRs. */
static bool IRAM_ATTR valve_may_open(int valve, uint32_t now) {
    if (s_valve_limit == 0) {
        return true;
    }
    uint32_t out0 = REG_READ(GPIO_OUT_REG);
    uint32_t out1 = REG_READ(GPIO_OUT1_REG);
    uint32_t open = s_valve_pwm_mask;
    for (int i = 0; i < s_valve_count; i++) {
        uint8_t gpio = s_valve_gpio[i];
        if (((gpio < 32 ? out0 >> gpio : out1 >> (gpio - 32)) & 1u) != 0) {
            open |= 1u << i;
        }
    }
    return tf_valve_may_open(s_valve_limit, open, s_valve_pulse, valve, now);
}

/* Drives a valve pin high if the limit allows it. width 0 = held open. */
static bool valve_open(int valve, gpio_num_t gpio, uint32_t width) {
    portENTER_CRITICAL(&s_shot_lock);
    uint32_t now = hal_now_ticks();
    bool ok = valve_may_open(valve, now);
    if (ok) {
        gpio_ll_set_level(&GPIO, gpio, 1);
        s_valve_pulse[valve] = (tf_valve_pulse_t){ .timed = width > 0, .start = now, .width = width };
    }
    portEXIT_CRITICAL(&s_shot_lock);
    return ok;
}

static void valve_limit_init(void) {
    size_t count = 0;
    const tf_board_pin_t *pins = tf_board_pins(&count);
    s_valve_count = 0;
    for (size_t i = 0; i < count && s_valve_count < TF_VALVE_COUNT; i++) {
        if (pins[i].is_valve) {
            s_valve_gpio[s_valve_count++] = (uint8_t)pins[i].gpio;
        }
    }
    memset(s_valve_pulse, 0, sizeof(s_valve_pulse));
    s_valve_pwm_mask = 0;
    s_valve_limit = 0;

    /* The stored limit is read here, before anything can open a valve. Same
     * recovery as wifi_start_from_nvs(), which runs later. */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        if (nvs_flash_erase() == ESP_OK) err = nvs_flash_init();
    }
    nvs_handle_t handle;
    uint8_t stored = 0;
    if (err == ESP_OK) {
        err = nvs_open("valves", NVS_READONLY, &handle);
        if (err == ESP_OK) {
            err = nvs_get_u8(handle, "max_open", &stored);
            nvs_close(handle);
        }
    }
    if (err == ESP_OK && stored <= TF_VALVE_LIMIT_MAX) {
        s_valve_limit = stored;
    } else if (err != ESP_ERR_NVS_NOT_FOUND) { /* not found: never set, no limit */
        ESP_LOGW(TAG, "valve limit unreadable (%s): no limit in force", esp_err_to_name(err));
    }
}

uint8_t hal_valve_limit(void) {
    return s_valve_limit;
}

bool hal_valve_limit_store(uint8_t max_open) {
    nvs_handle_t handle;
    if (nvs_open("valves", NVS_READWRITE, &handle) != ESP_OK) {
        return false;
    }
    bool ok = nvs_set_u8(handle, "max_open", max_open) == ESP_OK && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    if (ok) {
        s_valve_limit = max_open;
    }
    return ok;
}

static bool channel_is_servo(uint16_t channel) {
    return channel < TF_ESP32S3_MAX_CHANNELS && s_channel_pin[channel] != NULL &&
           strcmp(s_channel_pin[channel]->name, "Servo") == 0;
}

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
    shots_fire_timer(); /* first: the armed outputs are the point of the alarm */
    if (s_alarm_cb != NULL) {
        return s_alarm_cb(timer, edata, s_alarm_cb_ctx);
    }
    return false;
}

/* V3 board only: every named pin gets a defined level at boot, before any
 * program is loaded -- outputs driven low (the de-energised state of every
 * driver on the board), inputs as plain inputs. The board's own pull
 * resistors already hold the loads off through reset; this just stops the
 * firmware from leaving a pin floating once it is running. */
static void init_board_pins(void) {
    size_t count = 0;
    const tf_board_pin_t *pins = tf_board_pins(&count);
    for (size_t i = 0; i < count; i++) {
        /* Relais / Sortie réserve live on the MCP23017 (GPIO_NUM_NC): no
         * native GPIO to configure. 1ULL << -1 made gpio_config() return
         * ESP_ERR_INVALID_ARG and ESP_ERROR_CHECK abort() at every boot
         * (boot loop found on the V3 board, 2026-11-06). */
        if (pins[i].gpio == GPIO_NUM_NC) {
            continue;
        }
        gpio_config_t cfg = {
            .pin_bit_mask = 1ULL << pins[i].gpio,
            .mode = pins[i].is_input ? GPIO_MODE_INPUT : GPIO_MODE_INPUT_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&cfg));
        if (!pins[i].is_input) {
            gpio_set_level(pins[i].gpio, 0);
        }
        s_digital_configured[pins[i].gpio] = true;
    }
}

/* An interrupt belongs to the core that allocates it (esp_intr_alloc), and
 * the GPIO driver also takes the core of the first caller as the one that
 * serves every GPIO interrupt. app_main() and the TinyUSB task run on
 * Core 0, but the engine task is pinned to Core 1 and Core 0 is where
 * Wi-Fi/BLE and USB will compete for time: both time-critical interrupts
 * (GPTimer alarm, GPIO edge) are therefore allocated from a short-lived
 * task pinned to Core 1 (2026-11-04 audit). A plain task rather than
 * esp_ipc_call_blocking(): the IPC task's stack is small and this code
 * logs and allocates. */
typedef struct {
    void (*fn)(void);
    TaskHandle_t waiter;
} core1_job_t;

static void core1_job_task(void *arg) {
    core1_job_t *job = (core1_job_t *)arg;
    job->fn();
    TaskHandle_t waiter = job->waiter; /* job lives on the waiter's stack: not touched after the notify */
    xTaskNotifyGive(waiter);
    vTaskDelete(NULL);
}

static void run_on_core1(void (*fn)(void)) {
    core1_job_t job = { .fn = fn, .waiter = xTaskGetCurrentTaskHandle() };
    BaseType_t ok = xTaskCreatePinnedToCore(core1_job_task, "tf_isr_init", 4096, &job, 5, NULL, 1);
    ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

/* Runs on Core 1 (see above). */
static void init_isr_resources_core1(void) {
    gptimer_config_t timer_cfg = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000, /* 1 tick = 1us, matches the engine's own convention exactly */
        .intr_priority = RT_INTR_PRIORITY,
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_cfg, &s_gptimer));

    gptimer_event_callbacks_t cbs = { .on_alarm = gptimer_trampoline };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(s_gptimer, &cbs, NULL));

    ESP_ERROR_CHECK(gptimer_enable(s_gptimer));
    ESP_ERROR_CHECK(gptimer_start(s_gptimer));

    /* Installed here, before any gpio_intr_enable() could run on another
     * core: the first caller decides which core serves GPIO interrupts. */
    ESP_ERROR_CHECK(gpio_install_isr_service(RT_ISR_FLAGS));
}

void hal_esp32s3_init(void) {
    for (int ch = 0; ch < TF_ESP32S3_MAX_CHANNELS; ch++) {
        s_channel_gpio[ch] = GPIO_NUM_NC;
        s_channel_pin[ch] = NULL;
    }
    memset(s_expander_pulse_timer, 0, sizeof(s_expander_pulse_timer));
    for (int slot = 0; slot < TF_ESP32S3_RMT_SLOTS; slot++) {
        s_rmt_slot_gpio[slot] = GPIO_NUM_NC;
        s_rmt_hw_channel[slot] = -1;
        s_rmt_loaded_width[slot] = 0;
        s_rmt_loaded_lead[slot] = 0;
    }
    memset(s_digital_configured, 0, sizeof(s_digital_configured));
    memset(s_adc_configured, 0, sizeof(s_adc_configured));
    memset(s_rmt_channel, 0, sizeof(s_rmt_channel));
    memset(s_soft_pulse_timer, 0, sizeof(s_soft_pulse_timer));
    memset(s_pwm_timer, 0, sizeof(s_pwm_timer));
    memset(s_input_isr_attached, 0, sizeof(s_input_isr_attached));
    s_adc_unit = NULL;
    s_rmt_copy_encoder = NULL;
    s_pwm_configured_count = 0;
    s_input_cb = NULL;
    s_input_cb_ctx = NULL;
    s_alarm_cb = NULL;
    s_alarm_cb_ctx = NULL;

    run_on_core1(init_isr_resources_core1);
    s_gpio_isr_service_installed = true;

    init_board_pins();
    valve_limit_init();
}

static void detach_input_isr(gpio_num_t gpio) {
    if (gpio == GPIO_NUM_NC || !s_input_isr_attached[gpio]) {
        return;
    }
    gpio_intr_disable(gpio);
    gpio_isr_handler_remove(gpio);
    s_input_isr_attached[gpio] = false;
    s_digital_configured[gpio] = false; /* next hal_digital_* reconfigures it */
}

bool hal_esp32s3_bind_channel(uint16_t channel, const char *name) {
    if (channel >= TF_ESP32S3_MAX_CHANNELS) {
        return false;
    }
    gpio_num_t gpio = GPIO_NUM_NC;
    const tf_board_pin_t *pin = NULL;
    if (tf_board_is_named()) {
        pin = tf_board_find(name);
        if (pin != NULL) {
            gpio = pin->gpio;
        }
    } else {
        gpio = tf_board_devkit_gpio(channel);
    }
    if (gpio == s_channel_gpio[channel] && pin == s_channel_pin[channel]) {
        return false;
    }
    s_channel_pin[channel] = pin;
    if (tf_board_is_named() && pin == NULL && name != NULL && name[0] != '\0') {
        /* Logged once per binding change, not per access: the editor's
         * channel lists should make this impossible, so seeing it means
         * the editor and board_pins.c have drifted apart. */
        ESP_LOGW(TAG, "channel \"%s\" does not exist on this board, ignored", name);
    }
    /* The previous pin may still carry this channel's input interrupt;
     * left attached, it would keep firing events for a channel index that
     * now means something else. */
    detach_input_isr(s_channel_gpio[channel]);
    s_channel_gpio[channel] = gpio;
    return true;
}

void hal_esp32s3_arm_alarm(uint32_t target_tick, gptimer_alarm_cb_t callback, void *user_ctx) {
    s_alarm_cb = callback;
    s_alarm_cb_ctx = user_ctx;
    /* The GPTimer counts on 64 bits, the engine on 32 (hal_now_ticks()
     * truncates). Until 2026-11-01 the 32-bit target went straight into
     * the 64-bit alarm, which is wrong once the counter passes 2^32 us
     * (~71.6 min uptime): every alarm then lands "in the past" of the 64-bit
     * count. Rebuild the 64-bit target from the signed 32-bit distance
     * instead -- same wrap-safe arithmetic as tf_tick_reached(). A target
     * already due is set one tick ahead; main.c's rearm loop handles that
     * case itself anyway. */
    uint64_t now64 = 0;
    gptimer_get_raw_count(s_gptimer, &now64);
    int32_t ahead = (int32_t)(target_tick - (uint32_t)now64);
    if (ahead < 1) {
        ahead = 1;
    }
    gptimer_alarm_config_t alarm_cfg = {
        .alarm_count = now64 + (uint64_t)ahead,
        .flags.auto_reload_on_alarm = false, /* one-shot: exec()/hal_esp32s3_arm_alarm() re-arms for the next deadline */
    };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(s_gptimer, &alarm_cfg));
}

/* True for a pin the board wires to something that drives it (the V3
 * comparator outputs). Such a pin must never be set up as an output: a
 * hal_digital_read() on it would otherwise go through
 * ensure_digital_configured() below and fight the comparator. */
static bool board_pin_is_input(gpio_num_t gpio) {
    size_t count = 0;
    const tf_board_pin_t *pins = tf_board_pins(&count);
    for (size_t i = 0; i < count; i++) {
        if (pins[i].gpio == gpio) {
            return pins[i].is_input;
        }
    }
    return false;
}

static void ensure_digital_configured(gpio_num_t gpio) {
    if (gpio == GPIO_NUM_NC || s_digital_configured[gpio]) {
        return;
    }
    bool input_only = board_pin_is_input(gpio);
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = input_only ? GPIO_MODE_INPUT : GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
    if (!input_only) {
        gpio_set_level(gpio, 0);
    }
    s_digital_configured[gpio] = true;
}

bool hal_digital_write(uint16_t channel, bool level) {
    int bit = channel_expander_bit(channel);
    if (bit >= 0) {
        tf_v3_expander_write(bit, level);
        return true;
    }
    gpio_num_t gpio = channel_gpio(channel);
    if (gpio == GPIO_NUM_NC) {
        return true;
    }
    ensure_digital_configured(gpio);
    int valve = level ? valve_index_of(gpio) : -1;
    if (valve >= 0) {
        return valve_open(valve, gpio, 0);
    }
    gpio_set_level(gpio, level ? 1 : 0);
    return true;
}

bool hal_digital_read(uint16_t channel) {
    gpio_num_t gpio = channel_gpio(channel);
    if (gpio == GPIO_NUM_NC) {
        return false;
    }
    ensure_digital_configured(gpio);
    return gpio_get_level(gpio) != 0;
}

/* IRAM: also called from the GPIO edge ISR in main.c, to timestamp the
 * edge before it is queued (2026-11-01). */
uint32_t IRAM_ATTR hal_now_ticks(void) {
    uint64_t value = 0;
    gptimer_get_raw_count(s_gptimer, &value);
    return (uint32_t)value;
}

static void ensure_adc_configured(gpio_num_t gpio) {
    if (gpio == GPIO_NUM_NC || s_adc_configured[gpio]) {
        return;
    }
    if (s_adc_unit == NULL) {
        /* The V3 board already owns ADC1 (+5V sense): a second
         * adc_oneshot_new_unit() would fail and abort(). */
        s_adc_unit = (adc_oneshot_unit_handle_t)tf_v3_adc_unit();
    }
    if (s_adc_unit == NULL) {
        adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
        ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &s_adc_unit));
    }
    adc_unit_t resolved_unit;
    adc_channel_t resolved_channel;
    esp_err_t err = adc_oneshot_io_to_channel(gpio, &resolved_unit, &resolved_channel);
    if (err != ESP_OK || resolved_unit != ADC_UNIT_1) {
        /* Not an ADC1 pin -- a program that routes COMPARE at this
         * channel onto it is a configuration mistake this HAL can't fix;
         * hal_analog_read() just returns 0 for it below rather than
         * crash. ADC2 is excluded because it is shared with Wi-Fi. */
        return;
    }
    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc_unit, resolved_channel, &chan_cfg));
    s_adc_channel[gpio] = resolved_channel;
    s_adc_configured[gpio] = true;
}

uint16_t hal_analog_read(uint16_t channel) {
    gpio_num_t gpio = channel_gpio(channel);
    ensure_adc_configured(gpio);
    if (gpio == GPIO_NUM_NC || !s_adc_configured[gpio]) {
        return 0;
    }
    int raw = 0;
    esp_err_t err = adc_oneshot_read(s_adc_unit, s_adc_channel[gpio], &raw);
    return (err == ESP_OK) ? (uint16_t)raw : 0;
}

static int rmt_slot_of(gpio_num_t gpio) {
    for (int slot = 0; slot < TF_ESP32S3_RMT_SLOTS; slot++) {
        if (s_rmt_slot_gpio[slot] == gpio) {
            return slot;
        }
    }
    return -1;
}

/* Returns the RMT slot driving `gpio`, claiming a free one if the pin is
 * allowed to have one, or -1 for "use the esp_timer fallback". On the V3
 * board only pins marked precise_pulse may claim (the four flashes); on
 * the DevKit build the first four pins prepared do. A slot is never
 * handed back: the pin stays owned by RMT for the life of the firmware.
 * Only hal_pulse_prepare() calls this, never the engine task. */
static int ensure_rmt_configured(gpio_num_t gpio) {
    int slot = rmt_slot_of(gpio);
    if (slot >= 0) {
        return slot;
    }
    if (tf_board_is_named()) {
        bool precise = false;
        size_t count = 0;
        const tf_board_pin_t *pins = tf_board_pins(&count);
        for (size_t i = 0; i < count; i++) {
            if (pins[i].gpio == gpio) {
                precise = pins[i].precise_pulse;
                break;
            }
        }
        if (!precise) {
            return -1;
        }
    }
    slot = rmt_slot_of(GPIO_NUM_NC);
    if (slot < 0) {
        return -1;
    }
    if (s_rmt_copy_encoder == NULL) {
        rmt_copy_encoder_config_t encoder_cfg = { };
        ESP_ERROR_CHECK(rmt_new_copy_encoder(&encoder_cfg, &s_rmt_copy_encoder));
    }
    rmt_tx_channel_config_t chan_cfg = {
        .gpio_num = gpio,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 1000000, /* 1 tick = 1us, same convention as the GPTimer above */
        .mem_block_symbols = 48,  /* Espressif's own documented minimum, docs/07-timing-esp32s3.md §7.3 */
        /* Raised from 1 to 4 on 2026-09-18: a depth of 1 meant a second
         * pulse on a still-busy channel had nowhere to go. Two or more
         * chained pulses on one channel is an ordinary thing for a
         * program to do (it is exactly what hung the board before the
         * engine moved out of the timer ISR), so give the driver room to
         * queue them back to back instead of failing. */
        .trans_queue_depth = 4,
        .intr_priority = RT_INTR_PRIORITY,
    };
    esp_err_t err = rmt_new_tx_channel(&chan_cfg, &s_rmt_channel[slot]);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "no RMT channel for GPIO%d (%s), using the timer fallback", (int)gpio, esp_err_to_name(err));
        s_rmt_channel[slot] = NULL;
        return -1;
    }
    ESP_ERROR_CHECK(rmt_enable(s_rmt_channel[slot]));
    int hw = -1;
    if (rmt_get_channel_id(s_rmt_channel[slot], &hw) != ESP_OK || hw < 0) {
        hw = -1; /* no preloaded pulse on this slot: rmt_transmit() only */
    }
    s_rmt_hw_channel[slot] = hw;
    s_rmt_loaded_width[slot] = 0;
    s_rmt_slot_gpio[slot] = gpio;
    /* RMT now owns the pad: plain gpio_set_level() no longer reaches it. */
    s_digital_configured[gpio] = true;
    return slot;
}

/* Fills `symbols` with a HIGH pulse of `width_ticks` ending LOW, at most
 * `max` words. Returns the word count, or 0 if it did not fit. */
static size_t rmt_build_pulse(rmt_symbol_word_t *symbols, size_t max, uint32_t width_ticks) {
    size_t count = 0;
    uint32_t remaining = width_ticks;
    while (remaining > 0) {
        if (count >= max) {
            return 0;
        }
        uint16_t first = (remaining > TF_ESP32S3_RMT_MAX_TICKS) ? (uint16_t)TF_ESP32S3_RMT_MAX_TICKS
                                                                : (uint16_t)remaining;
        remaining -= first;
        symbols[count].duration0 = first;
        symbols[count].level0 = 1;
        if (remaining > 0) {
            uint16_t second = (remaining > TF_ESP32S3_RMT_MAX_TICKS) ? (uint16_t)TF_ESP32S3_RMT_MAX_TICKS
                                                                    : (uint16_t)remaining;
            remaining -= second;
            symbols[count].duration1 = second;
            symbols[count].level1 = 1;
        } else {
            symbols[count].duration1 = 1; /* LOW tail: back to rest */
            symbols[count].level1 = 0;
        }
        count++;
    }
    if (count > 0 && symbols[count - 1].level1 != 0) {
        if (count >= max) {
            return 0;
        }
        symbols[count].duration0 = 1;
        symbols[count].level0 = 0;
        symbols[count].duration1 = 1;
        symbols[count].level1 = 0;
        count++;
    }
    return count;
}

/* Fills `symbols` with `lead_ticks` at rest (LOW), at most `max` words
 * (2026-12-03): the wait of Entrée -> DELAY -> pulse, timed by the RMT so the
 * input interrupt can start both. Both halves of every word are used, so
 * the lead is split into an even number of halves of at most
 * TF_ESP32S3_RMT_MAX_TICKS (a half can't be 0). Returns the word count, 0
 * if it does not fit or lead_ticks is too short to split (1 tick). */
static size_t rmt_build_lead(rmt_symbol_word_t *symbols, size_t max, uint32_t lead_ticks) {
    uint32_t halves = (lead_ticks + TF_ESP32S3_RMT_MAX_TICKS - 1u) / TF_ESP32S3_RMT_MAX_TICKS;
    if (halves & 1u) {
        halves++;
    }
    if (lead_ticks < halves || halves / 2u > max) {
        return 0;
    }
    uint32_t base = lead_ticks / halves;
    uint32_t extra = lead_ticks % halves;
    for (uint32_t h = 0; h < halves; h++) {
        uint16_t d = (uint16_t)(base + (h < extra ? 1u : 0u));
        if ((h & 1u) == 0) {
            symbols[h / 2u].duration0 = d;
            symbols[h / 2u].level0 = 0;
        } else {
            symbols[h / 2u].duration1 = d;
            symbols[h / 2u].level1 = 0;
        }
    }
    return halves / 2u;
}

/* Writes the pulse into the channel's memory block, followed by the
 * all-zero end marker. `lead_ticks` of rest come first (0 = none). false if it does not fit (or the slot has no known
 * hardware channel): the caller then uses rmt_transmit(). Runs only when
 * the width changes, so the build on the stack is not on the usual path. */
static bool rmt_preload(int slot, uint32_t lead_ticks, uint32_t width_ticks) {
    int ch = s_rmt_hw_channel[slot];
    if (ch < 0) {
        return false;
    }
    rmt_symbol_word_t words[TF_ESP32S3_RMT_BLOCK_WORDS];
    size_t count = 0;
    if (lead_ticks > 0) {
        count = rmt_build_lead(words, TF_ESP32S3_RMT_BLOCK_WORDS - 1, lead_ticks);
        if (count == 0) {
            return false;
        }
    }
    size_t pulse = rmt_build_pulse(words + count, TF_ESP32S3_RMT_BLOCK_WORDS - 1 - count, width_ticks);
    if (pulse == 0) {
        return false;
    }
    count += pulse;
    words[count].val = 0; /* end marker */
    count++;
    /* An output armed for the interrupt with another width must not start
     * this one: withdrawn, the engine fires it itself. */
    shots_drop_rmt(ch, lead_ticks, width_ticks);
    rmt_ll_tx_stop(&RMT, ch);
    volatile uint32_t *mem = &RMTMEM + (size_t)ch * TF_ESP32S3_RMT_BLOCK_WORDS;
    for (size_t i = 0; i < count; i++) {
        mem[i] = words[i].val;
    }
    /* The driver does not know about these shots: its end-of-transmission
     * interrupt must not fire for them. rmt_transmit() enables it again
     * for its own transactions (rmt_tx_do_transaction). */
    rmt_ll_enable_interrupt(&RMT, RMT_LL_EVENT_TX_MASK(ch), false);
    rmt_ll_clear_interrupt_status(&RMT, RMT_LL_EVENT_TX_MASK(ch));
    rmt_ll_tx_enable_loop(&RMT, ch, false);
    rmt_ll_tx_fix_idle_level(&RMT, ch, 0, true);
    s_rmt_loaded_width[slot] = width_ticks;
    s_rmt_loaded_lead[slot] = lead_ticks;
    return true;
}

/* One shot of the preloaded pulse. false = not possible, use rmt_pulse(). */
static bool rmt_preloaded_pulse(int slot, uint32_t width_ticks) {
    if ((s_rmt_loaded_width[slot] != width_ticks || s_rmt_loaded_lead[slot] != 0) &&
        !rmt_preload(slot, 0, width_ticks)) {
        return false;
    }
    int ch = s_rmt_hw_channel[slot];
    rmt_ll_tx_reset_pointer(&RMT, ch);
    rmt_ll_tx_start(&RMT, ch);
    return true;
}

static void rmt_pulse(int slot, uint32_t width_ticks) {
    int ch = s_rmt_hw_channel[slot];
    if (ch >= 0) {
        shots_drop_rmt(ch, 0, 0); /* the driver rewrites the block an armed shot would start */
    }
    if (s_rmt_loaded_width[slot] != 0 && ch >= 0) {
        /* Hand the channel back to the driver: stop a preloaded shot that
         * may still run, and drop the end-of-transmission flags those
         * shots left behind, or the driver would see its own transaction
         * as finished the moment it enables the interrupt. */
        rmt_ll_tx_stop(&RMT, ch);
        rmt_ll_clear_interrupt_status(&RMT, RMT_LL_EVENT_TX_MASK(ch));
    }
    s_rmt_loaded_width[slot] = 0; /* the driver rewrites the block */
    rmt_symbol_word_t *symbols = s_rmt_symbols[slot];
    /* hal_pulse_output() clamps the width to TF_ESP32S3_PULSE_MAX_TICKS,
     * which TF_ESP32S3_PULSE_MAX_SYMBOLS is sized for. Before 0.3.7 a
     * width ending exactly on a full symbol had its last 32767-tick half
     * replaced by the 1-tick LOW tail (pulse too short); the builder now
     * adds a separate LOW word instead. */
    size_t count = rmt_build_pulse(symbols, TF_ESP32S3_PULSE_MAX_SYMBOLS, width_ticks);
    if (count == 0) {
        ESP_LOGW(TAG, "pulse of %" PRIu32 " ticks does not fit on GPIO%d", width_ticks, (int)s_rmt_slot_gpio[slot]);
        return;
    }

    rmt_transmit_config_t tx_cfg = { .loop_count = 0 };
    esp_err_t err = rmt_transmit(s_rmt_channel[slot], s_rmt_copy_encoder, symbols,
                                 count * sizeof(rmt_symbol_word_t), &tx_cfg);
    if (err != ESP_OK) {
        /* Used to be discarded outright. A dropped pulse is a real
         * missed shot for this project, so make it visible in the
         * monitor rather than leaving the next investigation blind. */
        ESP_LOGW(TAG, "rmt_transmit failed on GPIO%d: %s", (int)s_rmt_slot_gpio[slot], esp_err_to_name(err));
    }
}

static void IRAM_ATTR soft_pulse_end(void *arg) {
    gpio_set_level((gpio_num_t)(uintptr_t)arg, 0);
}

/* Creates the pin's end-of-pulse timer once. false if it cannot. */
static bool ensure_soft_pulse_timer(gpio_num_t gpio) {
    if (s_soft_pulse_timer[gpio] == NULL) {
        esp_timer_create_args_t args = {
            .callback = soft_pulse_end,
            .arg = (void *)(uintptr_t)gpio,
#if CONFIG_ESP_TIMER_SUPPORTS_ISR_DISPATCH_METHOD
            .dispatch_method = ESP_TIMER_ISR,
#else
            .dispatch_method = ESP_TIMER_TASK,
#endif
            .name = "tf_pulse",
        };
        esp_err_t err = esp_timer_create(&args, &s_soft_pulse_timer[gpio]);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "esp_timer_create failed for GPIO%d: %s", (int)gpio, esp_err_to_name(err));
            s_soft_pulse_timer[gpio] = NULL;
            return false;
        }
    }
    return true;
}

/* false: a valve the limit does not let open; it is closed. */
static bool soft_pulse(gpio_num_t gpio, uint32_t width_ticks) {
    if (!ensure_soft_pulse_timer(gpio)) {
        return true;
    }
    ensure_digital_configured(gpio);
    /* A pulse still running is restarted from now with the new width,
     * not queued behind the first as RMT would. */
    esp_timer_stop(s_soft_pulse_timer[gpio]);
    int valve = valve_index_of(gpio);
    if (valve < 0) {
        gpio_set_level(gpio, 1);
    } else if (!valve_open(valve, gpio, width_ticks)) {
        /* An open valve is only refused in the last TF_VALVE_HANDOVER_US of
         * its pulse, whose end was just cancelled: close it now. */
        gpio_set_level(gpio, 0);
        return false;
    }
    esp_err_t err = esp_timer_start_once(s_soft_pulse_timer[gpio], width_ticks);
    if (err != ESP_OK) {
        gpio_set_level(gpio, 0); /* never leave a load on without its end */
        ESP_LOGW(TAG, "esp_timer_start_once failed on GPIO%d: %s", (int)gpio, esp_err_to_name(err));
    }
    return true;
}

/* Fire-and-forget calibrated pulse (docs/06-moteur-de-blocs.md §6.2):
 * HIGH for width_ticks, then LOW.
 *
 * On a pin that holds an RMT slot the peripheral does the whole pulse.
 * Up to ~65.5ms that is one RMT symbol; beyond it, the width is spread
 * over a train of symbols whose halves are BOTH high, so the output
 * simply stays asserted across symbol boundaries -- the copy encoder
 * streams them into the 48-symbol memory block as it drains (the
 * driver's standard ping-pong refill), so a 5s impulsion costs the CPU
 * nothing beyond building the buffer once. Any other pin goes high here
 * and an esp_timer brings it back low. Widths above
 * TF_ESP32S3_PULSE_MAX_TICKS are clamped, which is a real truncation and
 * therefore logged rather than silent.
 *
 * Must not be called from an ISR: the RMT driver's transmit path isn't
 * ISR-safe, and calling it from the GPTimer alarm is exactly what hung
 * the board before the engine moved onto its own task (see
 * example_app/main/main.c). */
static void expander_pulse_end(void *arg) {
    tf_v3_expander_write((int)(uintptr_t)arg, false);
}

/* Pulse on an MCP23017 output (relay, spare): both edges are I2C writes,
 * so the width is only as good as the esp_timer task and the bus allow --
 * fine for a relay, which is all this board puts there. */
static void expander_pulse(int bit, uint32_t width_ticks) {
    if (s_expander_pulse_timer[bit] == NULL) {
        esp_timer_create_args_t args = {
            .callback = expander_pulse_end,
            .arg = (void *)(uintptr_t)bit,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "tf_exp_pulse",
        };
        if (esp_timer_create(&args, &s_expander_pulse_timer[bit]) != ESP_OK) {
            s_expander_pulse_timer[bit] = NULL;
            return;
        }
    }
    esp_timer_stop(s_expander_pulse_timer[bit]);
    tf_v3_expander_write(bit, true);
    if (esp_timer_start_once(s_expander_pulse_timer[bit], width_ticks) != ESP_OK) {
        tf_v3_expander_write(bit, false);
    }
}

bool hal_pulse_output(uint16_t channel, uint32_t width_ticks) {
    if (width_ticks == 0) {
        return true;
    }
    if (width_ticks > TF_ESP32S3_PULSE_MAX_TICKS) {
        ESP_LOGW(TAG, "pulse width %" PRIu32 "us on channel %u clamped to %uus",
                 width_ticks, (unsigned)channel, (unsigned)TF_ESP32S3_PULSE_MAX_TICKS);
        width_ticks = TF_ESP32S3_PULSE_MAX_TICKS;
    }
    int bit = channel_expander_bit(channel);
    if (bit >= 0) {
        expander_pulse(bit, width_ticks);
        return true;
    }
    gpio_num_t gpio = channel_gpio(channel);
    if (gpio == GPIO_NUM_NC) {
        return true;
    }
    /* Never creates the RMT channel here (2026-12-02): this runs in the
     * engine task on Core 1, where creating one failed on the V3 board, and
     * a failed creation was retried -- and logged on the UART console -- at
     * every pulse, holding the engine 10-20 ms each time. The channel is
     * created beforehand by hal_pulse_prepare(), from Core 0; a pin without
     * one gets the esp_timer pulse. */
    int slot = rmt_slot_of(gpio);
    if (slot >= 0) {
        if (!rmt_preloaded_pulse(slot, width_ticks)) {
            rmt_pulse(slot, width_ticks);
        }
    } else {
        return soft_pulse(gpio, width_ticks);
    }
    return true;
}

/* Creates the RMT channel for `channel` before any pulse, out of the engine
 * task: hal_pulse_output() only uses a channel that already exists. Must be
 * called once the channel is bound to its pin (hal_esp32s3_bind_channel()):
 * main.c's after_command() does it for every pulse channel of the loaded
 * program, right after binding. The expander (V3 MCP23017) pulses and pins
 * without a precise RMT channel have nothing to prepare --
 * ensure_rmt_configured() returns -1 and the soft path is used.
 *
 * History: added 2026-11-12 after "the first pulse on a pin took 11-21 ms".
 * Found 2026-12-02 that the call made at UPLOAD_PROGRAM (tf_commands.c) runs
 * before the new program's channels are bound, so on the V3 board it
 * prepared nothing after a boot, and the 11-21 ms was the failed creation
 * in the engine described in hal_pulse_output(), repeated at every pulse. */
void hal_pulse_prepare(uint16_t channel) {
    if (channel_expander_bit(channel) >= 0) {
        return;
    }
    gpio_num_t gpio = channel_gpio(channel);
    if (gpio == GPIO_NUM_NC) {
        return;
    }
    (void)ensure_rmt_configured(gpio);
}

/* Cancel whatever is in flight and leave the output at rest. For RMT,
 * disable/enable is the driver's documented way to drop a pending
 * transmission (there is no per-transaction cancel), and it also clears
 * anything still queued behind it. Same non-ISR constraint as
 * hal_pulse_output().
 *
 * Verified on the real board 2026-09-18 against a 3s RMT pulse aborted at
 * 1s: the driver accepts the sequence mid-transmission and logs nothing
 * -- which is the part worth checking, since an invalid call against a
 * driver state machine is exactly what crashed the GPTimer on the very
 * first hardware run. What is NOT verified is the resulting pad LEVEL;
 * that needs a scope (Phase 7, docs/09-strategie-test-timing.md). If it
 * turns out not to settle LOW, this needs an explicit all-low symbol
 * transmitted after re-enabling. The esp_timer fallback has never run on
 * hardware at all (added 2026-11-01). */
void hal_pulse_abort(uint16_t channel) {
    int bit = channel_expander_bit(channel);
    if (bit >= 0) {
        if (s_expander_pulse_timer[bit] != NULL) {
            esp_timer_stop(s_expander_pulse_timer[bit]);
            tf_v3_expander_write(bit, false);
        }
        return;
    }
    gpio_num_t gpio = channel_gpio(channel);
    if (gpio == GPIO_NUM_NC) {
        return;
    }
    int slot = rmt_slot_of(gpio);
    if (slot >= 0) {
        if (s_rmt_hw_channel[slot] >= 0) {
            /* A preloaded shot is invisible to the driver: stop it here.
             * Reload at the next shot, whatever disable/enable does to
             * the block. */
            shots_drop_rmt(s_rmt_hw_channel[slot], 0, 0);
            rmt_ll_tx_stop(&RMT, s_rmt_hw_channel[slot]);
        }
        s_rmt_loaded_width[slot] = 0;
        ESP_ERROR_CHECK_WITHOUT_ABORT(rmt_disable(s_rmt_channel[slot]));
        ESP_ERROR_CHECK_WITHOUT_ABORT(rmt_enable(s_rmt_channel[slot]));
        return;
    }
    if (s_soft_pulse_timer[gpio] == NULL) {
        return; /* nothing ever pulsed on this pin -- no-op, by contract */
    }
    esp_timer_stop(s_soft_pulse_timer[gpio]);
    gpio_set_level(gpio, 0);
}

/* --- Outputs fired from the interrupt (2026-12-03) ---------------------
 *
 * The engine arms, while a context starts waiting, the outputs that follow
 * its DELAY or input edge (hal_output_schedule(), from the engine task);
 * the GPTimer alarm or the GPIO edge interrupt then does them at once
 * (shots_fire_*()), and the engine, reaching the block ~20 us later, only
 * takes note (hal_output_claim()). Measured before: ~21 us from the edge,
 * or the end of a DELAY, to Flash 1, nearly all of it the hop to the engine
 * task (docs/09-strategie-test-timing.md). An earlier test image firing the
 * flash from the input ISR measured 3.92 us median -- not this code.
 *
 * What an ISR does here is register writes only, no driver call, no
 * allocation (firmware/CLAUDE.md): starting a pulse already written in the
 * RMT memory block (same two calls as rmt_preloaded_pulse()), or setting a
 * pin level. A valve pulse on a plain pin is only raised in the ISR; its end
 * is an esp_timer started by hal_output_claim(), counted from the real start.
 *
 * Every entry is guarded by one spinlock, shared by the ISRs (Core 1 for
 * the GPTimer and the GPIO service, see init_isr_resources_core1) and the
 * engine task: an entry is either fired by the ISR or withdrawn by the
 * engine, never both -- there is no double output. */
#define TF_SHOT_MAX 32
enum { SHOT_FREE = 0, SHOT_ARMED, SHOT_FIRED };
enum { SHOT_RMT = 0, SHOT_LEVEL, SHOT_SOFT_PULSE };
typedef struct {
    uint8_t  state;
    uint8_t  kind;
    bool     on_input;
    bool     level;
    int8_t   rmt_hw;
    int8_t   valve;      /* valve this shot opens (tf_valve_limit.h), -1 = none */
    uint8_t  gpio;
    uint16_t seq;
    uint16_t node;
    uint16_t input_channel;
    uint32_t tick;
    uint32_t width;
    uint32_t lead;       /* rest the RMT holds before the pulse (2026-12-03), 0 = none */
    uint32_t fired_tick; /* start of the pulse: the firing tick + lead */
} tf_shot_t;
static DRAM_ATTR tf_shot_t s_shots[TF_SHOT_MAX];
static DRAM_ATTR volatile int s_shots_armed; /* ARMED entries: lets the ISRs skip the scan */
static void IRAM_ATTR shot_fire(tf_shot_t *e, uint32_t now) {
    switch (e->kind) {
    case SHOT_RMT:
        rmt_ll_tx_reset_pointer(&RMT, e->rmt_hw);
        rmt_ll_tx_start(&RMT, e->rmt_hw);
        break;
    case SHOT_LEVEL:
        gpio_ll_set_level(&GPIO, e->gpio, e->level ? 1 : 0);
        break;
    default: /* SHOT_SOFT_PULSE: raised now, ended by hal_output_claim() */
        gpio_ll_set_level(&GPIO, e->gpio, 1);
        break;
    }
    if (e->valve >= 0) {
        s_valve_pulse[e->valve] = (tf_valve_pulse_t){
            .timed = e->kind == SHOT_SOFT_PULSE, .start = now, .width = e->width };
    }
    e->state = SHOT_FIRED;
    e->fired_tick = now + e->lead;
    s_shots_armed--;
}

/* Inlined: 32 calls per interrupt would show in the flash latency. */
FORCE_INLINE_ATTR bool shot_due(const tf_shot_t *e, bool on_input, uint16_t channel, uint32_t now) {
    if (e->state != SHOT_ARMED || e->on_input != on_input) {
        return false;
    }
    return on_input ? e->input_channel == channel : (int32_t)(now - e->tick) >= 0;
}

/* Fires every shot due, s_shot_lock held. With a valve limit, the shots that
 * open a valve go last: the flashes are not held up by the count, and a valve
 * closed by this same interrupt has already made room. One that finds no room
 * is withdrawn, not fired; the engine then tries it itself (hal.h). */
FORCE_INLINE_ATTR void shots_fire_due(bool on_input, uint16_t channel, uint32_t now) {
    bool limited = s_valve_limit != 0;
    bool valves_left = false;
    for (int i = 0; i < TF_SHOT_MAX; i++) {
        tf_shot_t *e = &s_shots[i];
        if (!shot_due(e, on_input, channel, now)) {
            continue;
        }
        if (limited && e->valve >= 0) {
            valves_left = true;
            continue;
        }
        shot_fire(e, now);
    }
    if (!valves_left) {
        return;
    }
    for (int i = 0; i < TF_SHOT_MAX; i++) {
        tf_shot_t *e = &s_shots[i];
        if (!shot_due(e, on_input, channel, now)) {
            continue;
        }
        if (valve_may_open(e->valve, now)) {
            shot_fire(e, now);
        } else {
            e->state = SHOT_FREE;
            s_shots_armed--;
        }
    }
}

static void IRAM_ATTR shots_fire_timer(void) {
    if (s_shots_armed == 0) {
        return;
    }
    uint32_t now = hal_now_ticks();
    portENTER_CRITICAL_ISR(&s_shot_lock);
    shots_fire_due(false, 0, now);
    portEXIT_CRITICAL_ISR(&s_shot_lock);
}

static void IRAM_ATTR shots_fire_input(uint16_t channel, uint32_t now) {
    if (s_shots_armed == 0) {
        return;
    }
    portENTER_CRITICAL_ISR(&s_shot_lock);
    shots_fire_due(true, channel, now);
    portEXIT_CRITICAL_ISR(&s_shot_lock);
}

/* Withdraws the armed RMT shots on hw_channel whose (lead, width) is not
 * (keep_lead, keep_width) (keep_width 0 = all): something is about to
 * rewrite that memory block, or stop the channel. A shot already started
 * with a lead goes too, whatever its shape: the caller stops the channel, so
 * its pulse may never come -- unclaimed, the engine does the pulse itself. */
static void shots_drop_rmt(int hw_channel, uint32_t keep_lead, uint32_t keep_width) {
    portENTER_CRITICAL(&s_shot_lock);
    for (int i = 0; i < TF_SHOT_MAX; i++) {
        tf_shot_t *e = &s_shots[i];
        if (e->kind != SHOT_RMT || e->rmt_hw != hw_channel) {
            continue;
        }
        if (e->state == SHOT_ARMED &&
            (keep_width == 0 || e->width != keep_width || e->lead != keep_lead)) {
            e->state = SHOT_FREE;
            s_shots_armed--;
        } else if (e->state == SHOT_FIRED && e->lead > 0) {
            e->state = SHOT_FREE;
        }
    }
    portEXIT_CRITICAL(&s_shot_lock);
}

/* End of a valve pulse the ISR started: low at fired_tick + width, or now
 * if that is already past. Engine task only (esp_timer is not ISR-safe). */
static void soft_shot_finish(gpio_num_t gpio, uint32_t fired_tick, uint32_t width) {
    uint32_t elapsed = hal_now_ticks() - fired_tick;
    if (elapsed >= width || s_soft_pulse_timer[gpio] == NULL) {
        gpio_set_level(gpio, 0);
        return;
    }
    esp_timer_stop(s_soft_pulse_timer[gpio]);
    if (esp_timer_start_once(s_soft_pulse_timer[gpio], width - elapsed) != ESP_OK) {
        gpio_set_level(gpio, 0); /* never leave a load on without its end */
    }
}

bool hal_output_schedule(const hal_shot_t *shot) {
    if (channel_expander_bit(shot->channel) >= 0) {
        return false; /* MCP23017 over I2C: not from an interrupt */
    }
    gpio_num_t gpio = channel_gpio(shot->channel);
    if (gpio == GPIO_NUM_NC || board_pin_is_input(gpio)) {
        return false;
    }
    tf_shot_t e;
    memset(&e, 0, sizeof(e));
    e.state = SHOT_ARMED;
    e.on_input = shot->on_input;
    e.level = shot->level;
    e.gpio = (uint8_t)gpio;
    e.seq = shot->seq;
    e.node = shot->node;
    e.input_channel = shot->input_channel;
    e.tick = shot->tick;
    e.width = shot->width_ticks;
    e.lead = shot->lead_ticks;
    e.rmt_hw = -1;
    e.valve = (int8_t)((shot->pulse || shot->level) ? valve_index_of(gpio) : -1);
    if (shot->lead_ticks > 0 && (!shot->pulse || rmt_slot_of(gpio) < 0)) {
        return false; /* only the RMT can time the rest before the pulse */
    }
    if (shot->pulse) {
        if (shot->width_ticks == 0 || shot->width_ticks > TF_ESP32S3_PULSE_MAX_TICKS) {
            return false; /* hal_pulse_output() clamps and logs these */
        }
        int slot = rmt_slot_of(gpio);
        if (slot >= 0) {
            int hw = s_rmt_hw_channel[slot];
            if (hw < 0) {
                return false;
            }
            /* One memory block per channel: two armed shots of different
             * shapes on it can't both be right. The second is refused. A shot
             * started with a lead and still running owns the block too. */
            bool clash = false;
            portENTER_CRITICAL(&s_shot_lock);
            for (int i = 0; i < TF_SHOT_MAX; i++) {
                const tf_shot_t *o = &s_shots[i];
                if (o->kind != SHOT_RMT || o->rmt_hw != hw) {
                    continue;
                }
                if ((o->state == SHOT_ARMED && (o->width != shot->width_ticks || o->lead != shot->lead_ticks)) ||
                    (o->state == SHOT_FIRED && o->lead > 0)) {
                    clash = true;
                }
            }
            portEXIT_CRITICAL(&s_shot_lock);
            if (clash) {
                return false;
            }
            if ((s_rmt_loaded_width[slot] != shot->width_ticks || s_rmt_loaded_lead[slot] != shot->lead_ticks) &&
                !rmt_preload(slot, shot->lead_ticks, shot->width_ticks)) {
                return false; /* longer than the block holds: rmt_transmit() by the engine */
            }
            e.kind = SHOT_RMT;
            e.rmt_hw = (int8_t)hw;
        } else {
            if (!ensure_soft_pulse_timer(gpio)) {
                return false;
            }
            ensure_digital_configured(gpio);
            e.kind = SHOT_SOFT_PULSE;
        }
    } else {
        ensure_digital_configured(gpio);
        e.kind = SHOT_LEVEL;
    }
    bool stored = false;
    portENTER_CRITICAL(&s_shot_lock);
    for (int i = 0; i < TF_SHOT_MAX; i++) {
        if (s_shots[i].state == SHOT_FREE) {
            s_shots[i] = e;
            s_shots_armed++;
            stored = true;
            break;
        }
    }
    portEXIT_CRITICAL(&s_shot_lock);
    return stored;
}

bool hal_output_claim(uint16_t seq, uint16_t node, uint32_t *fired_tick) {
    tf_shot_t e;
    bool found = false;
    portENTER_CRITICAL(&s_shot_lock);
    for (int i = 0; i < TF_SHOT_MAX; i++) {
        tf_shot_t *c = &s_shots[i];
        if (c->state != SHOT_FREE && c->seq == seq && c->node == node) {
            e = *c;
            if (c->state == SHOT_ARMED) {
                s_shots_armed--;
            }
            c->state = SHOT_FREE;
            found = true;
            break;
        }
    }
    portEXIT_CRITICAL(&s_shot_lock);
    if (!found || e.state != SHOT_FIRED) {
        return false;
    }
    if (e.kind == SHOT_SOFT_PULSE) {
        soft_shot_finish((gpio_num_t)e.gpio, e.fired_tick, e.width);
    }
    *fired_tick = e.fired_tick;
    return true;
}

bool hal_output_fired(uint16_t seq, uint16_t node) {
    bool fired = false;
    portENTER_CRITICAL(&s_shot_lock);
    for (int i = 0; i < TF_SHOT_MAX; i++) {
        const tf_shot_t *c = &s_shots[i];
        if (c->state == SHOT_FIRED && c->seq == seq && c->node == node) {
            fired = true;
            break;
        }
    }
    portEXIT_CRITICAL(&s_shot_lock);
    return fired;
}

/* Withdraws matching entries. A valve pulse the ISR already raised gets its
 * end anyway: dropping it would leave the valve open. A pulse the RMT is
 * still holding back (lead) or still sending is stopped: after STOP, PAUSE
 * or a cancelled branch it must not come. */
static void shots_drop(bool all, uint16_t seq) {
    tf_shot_t ended[TF_SHOT_MAX];
    int n = 0;
    portENTER_CRITICAL(&s_shot_lock);
    for (int i = 0; i < TF_SHOT_MAX; i++) {
        tf_shot_t *c = &s_shots[i];
        if (c->state == SHOT_FREE || (!all && c->seq != seq)) {
            continue;
        }
        if (c->state == SHOT_ARMED) {
            s_shots_armed--;
        } else if (c->kind == SHOT_SOFT_PULSE) {
            ended[n++] = *c;
        } else if (c->kind == SHOT_RMT && c->lead > 0 && c->rmt_hw >= 0) {
            rmt_ll_tx_stop(&RMT, c->rmt_hw);
        }
        c->state = SHOT_FREE;
    }
    portEXIT_CRITICAL(&s_shot_lock);
    for (int i = 0; i < n; i++) {
        soft_shot_finish((gpio_num_t)ended[i].gpio, ended[i].fired_tick, ended[i].width);
    }
}

void hal_output_unschedule(uint16_t seq) {
    shots_drop(false, seq);
}

void hal_output_unschedule_all(void) {
    shots_drop(true, 0);
}

static void ensure_pwm_configured(gpio_num_t gpio) {
    if (gpio == GPIO_NUM_NC || s_pwm_timer[gpio] != NULL) {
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
    ESP_ERROR_CHECK(mcpwm_new_timer(&timer_cfg, &s_pwm_timer[gpio]));

    mcpwm_operator_config_t oper_cfg = { .group_id = group_id };
    ESP_ERROR_CHECK(mcpwm_new_operator(&oper_cfg, &s_pwm_oper[gpio]));
    ESP_ERROR_CHECK(mcpwm_operator_connect_timer(s_pwm_oper[gpio], s_pwm_timer[gpio]));

    mcpwm_comparator_config_t cmpr_cfg = { .flags.update_cmp_on_tez = true };
    ESP_ERROR_CHECK(mcpwm_new_comparator(s_pwm_oper[gpio], &cmpr_cfg, &s_pwm_cmpr[gpio]));

    mcpwm_generator_config_t gen_cfg = { .gen_gpio_num = gpio };
    ESP_ERROR_CHECK(mcpwm_new_generator(s_pwm_oper[gpio], &gen_cfg, &s_pwm_gen[gpio]));

    /* HIGH when the timer crosses zero, LOW when it reaches the compare
     * value -- the standard up-counting PWM waveform. */
    ESP_ERROR_CHECK(mcpwm_generator_set_action_on_timer_event(
        s_pwm_gen[gpio],
        MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, MCPWM_TIMER_EVENT_EMPTY, MCPWM_GEN_ACTION_HIGH)));
    ESP_ERROR_CHECK(mcpwm_generator_set_action_on_compare_event(
        s_pwm_gen[gpio],
        MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, s_pwm_cmpr[gpio], MCPWM_GEN_ACTION_LOW)));

    ESP_ERROR_CHECK(mcpwm_timer_enable(s_pwm_timer[gpio]));
    s_pwm_configured_count++;
    s_digital_configured[gpio] = true; /* MCPWM now owns the pad */
}

/* Continuous carrier, not a one-shot pulse (decided 2026-09-17) -- turning
 * off stops the timer and forces the generator low rather than just
 * leaving it wherever the waveform happened to be mid-cycle, so "off" is
 * always a clean, deterministic level. */
bool hal_pwm_write(uint16_t channel, bool on, uint16_t duty_pct, uint32_t freq_hz) {
    gpio_num_t gpio = channel_gpio(channel);
    ensure_pwm_configured(gpio);
    if (gpio == GPIO_NUM_NC || s_pwm_timer[gpio] == NULL) {
        return true;
    }
    int valve = valve_index_of(gpio);
    if (!on) {
        mcpwm_timer_start_stop(s_pwm_timer[gpio], MCPWM_TIMER_STOP_EMPTY);
        mcpwm_generator_set_force_level(s_pwm_gen[gpio], 0, true);
        if (valve >= 0) {
            portENTER_CRITICAL(&s_shot_lock);
            s_valve_pwm_mask &= ~(1u << valve);
            portEXIT_CRITICAL(&s_shot_lock);
        }
        if (channel_is_servo(channel)) {
            /* V3: the servo's 6 V supply (LM2596, ON/OFF from the
             * MCP23017) follows its PWM, so a stopped servo draws nothing
             * and can't twitch on noise. */
            tf_v3_expander_write(TF_V3_EXP_SERVO_OFF, true);
        }
        return true;
    }
    if (channel_is_servo(channel)) {
        tf_v3_expander_write(TF_V3_EXP_SERVO_OFF, false);
        /* Garde-fou servo (2026-11-18) : une commande de servo est toujours à 50 Hz,
         * et son impulsion reste entre 0,6 et 2,4 ms (3 à 12 %, pourcents entiers),
         * même si le programme n'a pas été écrit par l'éditeur. Les bornes propres à
         * chaque type de servo restent dans l'éditeur (model/servoLibrary.ts). */
        freq_hz = 50;
        if (duty_pct < 3) duty_pct = 3;
        if (duty_pct > 12) duty_pct = 12;
    }
    uint32_t period_ticks = (freq_hz == 0) ? 0 : TF_ESP32S3_PWM_RESOLUTION_HZ / freq_hz;
    if (period_ticks == 0) {
        return true; /* freq_hz of 0, or too high to represent at this resolution -- no-op rather than divide by zero */
    }
    uint16_t clamped_duty = (duty_pct > 100) ? 100 : duty_pct;

    /* The editor offers PWM on the servo only, but a program written by hand
     * can name a valve: it counts like any other opening. */
    if (valve >= 0) {
        portENTER_CRITICAL(&s_shot_lock);
        bool ok = valve_may_open(valve, hal_now_ticks());
        if (ok) {
            s_valve_pwm_mask |= 1u << valve;
            s_valve_pulse[valve].timed = false;
        }
        portEXIT_CRITICAL(&s_shot_lock);
        if (!ok) {
            return false;
        }
    }

    mcpwm_generator_set_force_level(s_pwm_gen[gpio], -1, false); /* release any force-low left by a previous "off" */
    mcpwm_timer_set_period(s_pwm_timer[gpio], period_ticks);
    mcpwm_comparator_set_compare_value(s_pwm_cmpr[gpio], (uint32_t)(((uint64_t)period_ticks * clamped_duty) / 100));
    mcpwm_timer_start_stop(s_pwm_timer[gpio], MCPWM_TIMER_START_NO_STOP);
    return true;
}

/* Runs in ISR context (gpio_isr_handler_add()'s own contract, same as
 * hal_esp32s3_arm_alarm()'s GPTimer callback) -- `arg` is the channel
 * index, smuggled through as a pointer-sized integer since GPIO ISR
 * handlers only get one opaque argument. */
static void IRAM_ATTR on_gpio_input_isr(void *arg) {
    uint16_t channel = (uint16_t)(uintptr_t)arg;
    /* The edge's time, read before anything else (2026-12-03): firing the
     * armed outputs first and reading the time after made the engine count a
     * DELAY from ~6 us after the edge (a valve after Entrée -> Délai opened
     * +14 us late instead of +8, measured at 0.3.11 with a lead flash armed
     * on the same input). One tick for the shots and the engine. */
    uint32_t now = hal_now_ticks();
    shots_fire_input(channel, now); /* before handing the edge to the engine */
    if (s_input_cb != NULL) {
        s_input_cb(channel, now, s_input_cb_ctx);
    }
}

void hal_esp32s3_register_input_callback(uint16_t channel, bool falling, hal_input_event_cb_t callback, void *user_ctx) {
    gpio_num_t gpio = channel_gpio(channel);
    if (gpio == GPIO_NUM_NC) {
        return;
    }
    /* Configure as a REAL input, not via ensure_digital_configured()
     * (2026-09-18). That helper sets GPIO_MODE_INPUT_OUTPUT and then
     * actively drives the pin LOW -- correct for an output, but it turns
     * an input pin into a short circuit the moment anything external
     * pulls it to 3V3 (a pushbutton, a sensor's push-pull output), with
     * the pad's own output transistor taking the current. Found while
     * writing the bench-test procedure, before anything was wired up.
     *
     * The pull also matters: every digital pin here was configured with
     * both pulls disabled, so an input with nothing connected floats and
     * picks up enough noise to fire the edge interrupt on its own.
     * Enabling the pull *opposite* the edge we're waiting for gives the
     * pin a defined resting level and means a bare pushbutton to 3V3
     * (rising) or GND (falling) works with no external resistor. On the
     * V3 board the TLV3501 drives the pin push-pull, so the weak pull
     * changes nothing there. */
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = falling ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = falling ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE,
        .intr_type = falling ? GPIO_INTR_NEGEDGE : GPIO_INTR_POSEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    /* Claim the pin so a later hal_digital_read() on it doesn't send
     * ensure_digital_configured() back over this with INPUT_OUTPUT. */
    s_digital_configured[gpio] = true;

    if (!s_gpio_isr_service_installed) {
        ESP_ERROR_CHECK(gpio_install_isr_service(RT_ISR_FLAGS));
        s_gpio_isr_service_installed = true;
    }
    s_input_cb = callback;
    s_input_cb_ctx = user_ctx;
    if (s_input_isr_attached[gpio]) {
        gpio_isr_handler_remove(gpio); /* re-registration with a new edge: replace, don't stack */
    }
    /* intr_type already set by gpio_config() above -- kept as one call
     * rather than two so the edge and the matching pull can't drift
     * apart. */
    ESP_ERROR_CHECK(gpio_isr_handler_add(gpio, on_gpio_input_isr, (void *)(uintptr_t)channel));
    ESP_ERROR_CHECK(gpio_intr_enable(gpio));
    s_input_isr_attached[gpio] = true;
}

/* Hands a channel back, so a newly uploaded program can use it as an
 * ordinary output (2026-09-18). Without this, a channel that was an
 * input in the previous program would stay in GPIO_MODE_INPUT with its
 * ISR attached, and hal_digital_write() on it would silently do nothing
 * -- ensure_digital_configured() skips pins it has already set up. */
void hal_esp32s3_release_input(uint16_t channel) {
    detach_input_isr(channel_gpio(channel));
}


/* Wi-Fi credentials for the smart plugs (2026-11-13), kept in the NVS partition
 * under their own namespace. They are written once by SET_WIFI and read back by
 * the Wi-Fi code when it is added. */
bool hal_wifi_store(const char *ssid, const char *password, const char *ip, const char *mask) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_INVALID_STATE) {
        err = ESP_OK; /* already initialised by another component */
    }
    if (err != ESP_OK) {
        return false;
    }
    nvs_handle_t handle;
    if (nvs_open("wifi", NVS_READWRITE, &handle) != ESP_OK) {
        return false;
    }
    bool ok = nvs_set_str(handle, "ssid", ssid) == ESP_OK &&
              nvs_set_str(handle, "password", password) == ESP_OK &&
              nvs_set_str(handle, "ip", ip) == ESP_OK &&
              nvs_set_str(handle, "mask", mask) == ESP_OK &&
              nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return ok;
}

/* Name and address of the network the board creates, for GET_WIFI (2026-11-13).
 * The password is deliberately not read back. */
bool hal_wifi_read(char *ssid, size_t ssid_cap, char *ip, size_t ip_cap) {
    nvs_handle_t handle;
    if (nvs_open("wifi", NVS_READONLY, &handle) != ESP_OK) return false;
    size_t ssid_len = ssid_cap;
    size_t ip_len = ip_cap;
    bool ok = nvs_get_str(handle, "ssid", ssid, &ssid_len) == ESP_OK && ssid[0] != '\0';
    if (nvs_get_str(handle, "ip", ip, &ip_len) != ESP_OK) {
        strncpy(ip, "192.168.4.1", ip_cap - 1);
        ip[ip_cap - 1] = '\0';
    }
    nvs_close(handle);
    return ok;
}

/* ---- Smart plugs over Wi-Fi (2026-11-13) ----------------------------------
 * The engine calls hal_plug_set() and returns at once. The request goes into a
 * small queue; a task on the communication core sends it over HTTP to the plug
 * (Shelly Plug S Gen1: GET /relay/0?turn=on|off). Nothing here touches the
 * scheduler, and a full queue or an unreachable plug only loses that command. */
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "freertos/queue.h"

#define TF_PLUG_QUEUE_LEN 8
#define TF_PLUG_TIMEOUT_MS 2000
#define TF_PLUG_RETRY_MS 30000

typedef struct {
    char address[40];
    bool on;
} plug_request_t;

static QueueHandle_t s_plug_queue;
static bool s_wifi_started;

/* A plug address is an IP or a local host name: anything else (a slash, a
 * space) could change the path of the request, so it is refused here. */
static bool plug_address_ok(const char *address) {
    if (address[0] == '\0') return false;
    for (const char *p = address; *p != '\0'; p++) {
        bool ok = (*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') ||
                  (*p >= 'A' && *p <= 'Z') || *p == '.' || *p == '-';
        if (!ok) return false;
    }
    return true;
}

static bool wifi_start_from_nvs(void) {
    char ssid[40] = "";
    char password[72] = "";
    nvs_handle_t handle;
    /* At boot nothing else has initialised NVS, the network stack or the default
     * event loop yet (only hal_wifi_store() did, and only after a SET_WIFI).
     * Without these calls nvs_open() fails and the Wi-Fi never starts (2026-11-13). */
    esp_err_t init_err = nvs_flash_init();
    if (init_err == ESP_ERR_NVS_NO_FREE_PAGES || init_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        if (nvs_flash_erase() == ESP_OK) init_err = nvs_flash_init();
    }
    if (init_err != ESP_OK && init_err != ESP_ERR_INVALID_STATE) return false;
    if (esp_netif_init() != ESP_OK) return false;
    esp_err_t loop_err = esp_event_loop_create_default(); /* ESP_ERR_INVALID_STATE: already created, fine */
    if (loop_err != ESP_OK && loop_err != ESP_ERR_INVALID_STATE) return false;
    if (nvs_open("wifi", NVS_READONLY, &handle) != ESP_OK) return false;
    size_t ssid_len = sizeof(ssid);
    size_t pass_len = sizeof(password);
    bool have = nvs_get_str(handle, "ssid", ssid, &ssid_len) == ESP_OK &&
                nvs_get_str(handle, "password", password, &pass_len) == ESP_OK;
    nvs_close(handle);
    if (!have || ssid[0] == '\0') return false;

    /* The board's own address and mask on that network (2026-11-13). They were
     * checked by SET_WIFI; the defaults apply when they were never stored. */
    char ip[16] = "192.168.4.1";
    char mask[16] = "255.255.255.0";
    size_t ip_len = sizeof(ip);
    size_t mask_len = sizeof(mask);
    if (nvs_open("wifi", NVS_READONLY, &handle) == ESP_OK) {
        nvs_get_str(handle, "ip", ip, &ip_len);
        nvs_get_str(handle, "mask", mask, &mask_len);
        nvs_close(handle);
    }

    /* The board creates its own network (access point), so it works away from
     * home: the plugs join this network, not the owner's home Wi-Fi (2026-11-13).
     * The SET_WIFI name and password become this network's name and password. */
    esp_netif_t *netif = esp_netif_create_default_wifi_ap();
    if (netif == NULL) return false;
    esp_netif_ip_info_t info = {0};
    if (esp_netif_str_to_ip4(ip, &info.ip) != ESP_OK || esp_netif_str_to_ip4(mask, &info.netmask) != ESP_OK) return false;
    info.gw = info.ip;
    esp_netif_dhcps_stop(netif);
    if (esp_netif_set_ip_info(netif, &info) != ESP_OK) return false;
    esp_netif_dhcps_start(netif);
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&init_cfg) != ESP_OK) return false;
    wifi_config_t cfg = {0};
    strncpy((char *)cfg.ap.ssid, ssid, sizeof(cfg.ap.ssid) - 1);
    cfg.ap.ssid_len = strlen(ssid);
    strncpy((char *)cfg.ap.password, password, sizeof(cfg.ap.password) - 1);
    cfg.ap.max_connection = 4;
    cfg.ap.authmode = (password[0] == '\0') ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    if (esp_wifi_set_mode(WIFI_MODE_AP) != ESP_OK) return false;
    if (esp_wifi_set_config(WIFI_IF_AP, &cfg) != ESP_OK) return false;
    return esp_wifi_start() == ESP_OK;
}

/* Plug commands acknowledged / failed since boot (2026-11-13). Written only by
 * the plug task, read by GET_WIFI through hal_wifi_status(). */
static volatile uint32_t s_plug_acks;
static volatile uint32_t s_plug_failures;

/* Recent failures for GET_LOG (2026-11-13): a small ring, written by the plug task,
 * emptied by GET_LOG, both under one short critical section. */
#define TF_PLUG_FAIL_RING 8
static hal_plug_failure_t s_fail_ring[TF_PLUG_FAIL_RING];
static uint8_t s_fail_head;
static uint8_t s_fail_count;
static portMUX_TYPE s_fail_mux = portMUX_INITIALIZER_UNLOCKED;

static void record_plug_failure(const char *address) {
    portENTER_CRITICAL(&s_fail_mux);
    hal_plug_failure_t *slot = &s_fail_ring[s_fail_head];
    slot->tick = hal_now_ticks();
    strncpy(slot->address, address, sizeof(slot->address) - 1);
    slot->address[sizeof(slot->address) - 1] = '\0';
    s_fail_head = (uint8_t)((s_fail_head + 1) % TF_PLUG_FAIL_RING);
    if (s_fail_count < TF_PLUG_FAIL_RING) s_fail_count++;
    portEXIT_CRITICAL(&s_fail_mux);
}

size_t hal_plug_failures_take(hal_plug_failure_t *out, size_t max) {
    size_t n = 0;
    portENTER_CRITICAL(&s_fail_mux);
    uint8_t start = (uint8_t)((s_fail_head + TF_PLUG_FAIL_RING - s_fail_count) % TF_PLUG_FAIL_RING);
    while (n < s_fail_count && n < max) {
        out[n] = s_fail_ring[(start + n) % TF_PLUG_FAIL_RING];
        n++;
    }
    s_fail_count = 0;
    portEXIT_CRITICAL(&s_fail_mux);
    return n;
}

/* Wi-Fi switched off by the shooting mode (2026-12-03). Written only by
 * hal_wifi_set_off(), from one task. */
static volatile bool s_wifi_off;
/* When the Wi-Fi last came back on (2026-12-03): plug requests are retried for
 * TF_PLUG_RETRY_MS after it, while the plugs join the network again. */
static volatile TickType_t s_wifi_back_tick;
static volatile bool s_wifi_back_set;

void hal_wifi_set_off(bool off) {
    if (!s_wifi_started || s_wifi_off == off) return;
    esp_err_t err = off ? esp_wifi_stop() : esp_wifi_start();
    if (err == ESP_OK) {
        if (!off) {
            s_wifi_back_tick = xTaskGetTickCount();
            s_wifi_back_set = true;
        }
        s_wifi_off = off;
        ESP_LOGI(TAG, "shooting mode: Wi-Fi %s", off ? "off" : "back on");
    } else {
        ESP_LOGW(TAG, "shooting mode: Wi-Fi %s failed (%s)", off ? "stop" : "start", esp_err_to_name(err));
    }
}

void hal_wifi_status(hal_wifi_status_t *out) {
    out->active = s_wifi_started && !s_wifi_off;
    out->clients = 0;
    wifi_sta_list_t list;
    if (out->active && esp_wifi_ap_get_sta_list(&list) == ESP_OK) {
        out->clients = list.num;
    }
    out->plug_acks = s_plug_acks;
    out->plug_failures = s_plug_failures;
}

/* One attempt at a plug request. True when it is done with: acknowledged, or
 * an address that can never work. A failed attempt is counted as a failure
 * only when it is the last one (last_try); otherwise the caller retries. */
static bool plug_send(const plug_request_t *req, bool last_try) {
    if (!plug_address_ok(req->address)) {
        ESP_LOGW(TAG, "smart plug address refused: %s", req->address);
        s_plug_failures++;
        record_plug_failure(req->address);
        return true;
    }
    char url[96];
    snprintf(url, sizeof(url), "http://%s/relay/0?turn=%s", req->address, req->on ? "on" : "off");
    esp_http_client_config_t cfg = { .url = url, .timeout_ms = TF_PLUG_TIMEOUT_MS };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    esp_err_t err = ESP_FAIL;
    int status = 0;
    if (client != NULL) {
        err = esp_http_client_perform(client);
        status = esp_http_client_get_status_code(client);
        esp_http_client_cleanup(client);
    }
    if (err == ESP_OK && status == 200) {
        s_plug_acks++;
        ESP_LOGI(TAG, "smart plug %s acknowledged", req->address);
        return true;
    }
    if (last_try) {
        s_plug_failures++;
        record_plug_failure(req->address);
        ESP_LOGW(TAG, "smart plug %s did not acknowledge (%s, HTTP %d)", req->address, esp_err_to_name(err), status);
    } else {
        ESP_LOGI(TAG, "smart plug %s not reachable yet, retrying", req->address);
    }
    return false;
}

/* Shooting mode (2026-12-03). While the Wi-Fi is off (hal_wifi_set_off), the
 * request at the head of the queue is held, not sent. Once the Wi-Fi is back,
 * the plugs need some seconds to join the board's network again: a failed
 * request is retried every second for TF_PLUG_RETRY_MS after the restart.
 * Outside that window a request gets one attempt, as before. The request stays
 * in the queue until it is done with (peek, then receive), so hal_plug_idle()
 * also covers the one being sent. */
static void plug_task(void *arg) {
    (void)arg;
    plug_request_t req;
    for (;;) {
        if (xQueuePeek(s_plug_queue, &req, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        for (;;) {
            while (s_wifi_off) {
                vTaskDelay(pdMS_TO_TICKS(50));
            }
            bool in_window = s_wifi_back_set &&
                             (xTaskGetTickCount() - s_wifi_back_tick) < pdMS_TO_TICKS(TF_PLUG_RETRY_MS);
            if (plug_send(&req, !in_window)) break;
            /* Cut while it was being sent: keep it for when the Wi-Fi is back. */
            if (s_wifi_off) continue;
            if (!in_window) break;
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        xQueueReceive(s_plug_queue, &req, 0);
    }
}

bool hal_plug_idle(void) {
    return s_plug_queue == NULL || uxQueueMessagesWaiting(s_plug_queue) == 0;
}

bool hal_plug_http(const char *address, const char *path) {
    if (!plug_address_ok(address)) return false;
    char url[160];
    snprintf(url, sizeof(url), "http://%s%s", address, path);
    esp_http_client_config_t cfg = { .url = url, .timeout_ms = TF_PLUG_TIMEOUT_MS };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client == NULL) return false;
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    return err == ESP_OK && status == 200;
}

void hal_plug_init(void) {
    s_plug_queue = xQueueCreate(TF_PLUG_QUEUE_LEN, sizeof(plug_request_t));
    if (s_plug_queue == NULL) return;
    s_wifi_started = wifi_start_from_nvs();
    if (!s_wifi_started) {
        ESP_LOGW(TAG, "no Wi-Fi stored (SET_WIFI): smart plugs will not be commanded");
    }
    xTaskCreatePinnedToCore(plug_task, "tf_plug", 6144, NULL, 3, NULL, 0);
}

void hal_plug_set(const char *address, bool on) {
    if (s_plug_queue == NULL) return;
    plug_request_t req;
    strncpy(req.address, address, sizeof(req.address) - 1);
    req.address[sizeof(req.address) - 1] = '\0';
    req.on = on;
    /* Never waits: a full queue drops the command rather than stall the engine. */
    if (xQueueSend(s_plug_queue, &req, 0) != pdTRUE) {
        ESP_LOGW(TAG, "smart plug queue full: command to %s dropped", address);
    }
}
