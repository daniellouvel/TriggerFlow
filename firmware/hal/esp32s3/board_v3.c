#include "board_v3.h"
#include "sdkconfig.h"
#include <stdio.h>
#include <string.h>

static const char *const SENSOR_NAMES[TF_SENSOR_COUNT] = {
    "absent", "contact", "laser", "barriere_ir", "lumiere", "audio", "piezo",
    "pir", "emetteur_ir", "module", "module2", "micro_module", "hall", "inconnu",
};

const char *tf_v3_sensor_name(tf_sensor_code_t code) {
    return (code < TF_SENSOR_COUNT) ? SENSOR_NAMES[code] : "inconnu";
}

#if CONFIG_TF_BOARD_TRIGGERFLOW_V3

#include "board_pins.h"
#include "hal.h"
#include "hal_esp32s3.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/pulse_cnt.h"
#include "driver/spi_master.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_rom_sys.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "tf_v3";

#define PIN_SENSE_5V GPIO_NUM_8
#define PIN_SCL      GPIO_NUM_9
#define PIN_SDA      GPIO_NUM_10
#define PIN_LDAC2    GPIO_NUM_11
#define PIN_SCK      GPIO_NUM_17
#define PIN_MOSI     GPIO_NUM_18

#define ADDR_EXPANDER 0x20
#define ADDR_DAC1     0x60
#define ADDR_DAC2     0x61
#define ADDR_ADC      0x48

#define I2C_HZ        400000
#define I2C_TIMEOUT_MS 20

/* +5V present when IO8 reads above 2.4 V, i.e. above 4.0 V on the rail
 * (10k/15k divider, 3.0 V at a nominal 5 V). USB alone leaves it near 0. */
#define SENSE_PRESENT_MV 2400

/* Pull-up of the identification line: R14 10 kohm to +3V3 on each input,
 * the sensor board's RID to GND, read through R11 1 kohm by the ADS7828
 * (internal 2.5 V reference, so an open line saturates, which is what
 * "nothing plugged in" looks like). */
#define ID_PULLUP_OHM 10000u
#define ID_VDD_MV     3300u
#define ID_ADC_REF_MV 2500u
#define ID_ABSENT_MV  2400u

static const uint32_t CODE_OHMS[] = { 0, 220, 510, 910, 1500, 2200, 3000, 4300, 6200, 8200, 12000, 18000 };

static StaticSemaphore_t s_lock_struct;
static SemaphoreHandle_t s_lock;

static adc_oneshot_unit_handle_t s_adc_unit;
static adc_channel_t s_sense_channel;
static adc_cali_handle_t s_sense_cali;

static bool s_powered;
static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_exp, s_dac1, s_dac2, s_ids;
static bool s_dac2_ok;
static spi_device_handle_t s_pga;
static bool s_spi_bus_up;

/* MCP23017 bit of each input's PGA chip select and sensor pull-up enable,
 * as wired on the V3 board (hardware repo TriggerFlow_V3/docs/BROCHAGE.md,
 * read from the EasyEDA schematic 2026-11-04): interleaved CS/PU_EN pairs,
 * inputs 1-3 on port B (GPB2..GPB7), inputs 4-6 on port A (GPA0..GPA5). */
static const uint8_t EXP_CS_BIT[TF_V3_INPUTS] = { 10, 12, 14, 0, 2, 4 };
static const uint8_t EXP_PU_BIT[TF_V3_INPUTS] = { 11, 13, 15, 1, 3, 5 };

/* Desired MCP23017 outputs, kept while unpowered and written at power-up.
 * Rest state: the six PGA chip selects high (bits 0, 2, 4, 10, 12, 14),
 * SERVO_OFF high (bit 6, servo supply off), relay off, spare off, every
 * sensor pull-up off. */
#define EXPANDER_REST 0x5455u
static uint16_t s_exp_shadow = EXPANDER_REST;

static uint16_t s_sense_mv;
static uint16_t s_id_mv[TF_V3_INPUTS];
static tf_sensor_code_t s_code[TF_V3_INPUTS];
static bool s_override_set[TF_V3_INPUTS];
static tf_input_config_t s_override[TF_V3_INPUTS];
static tf_input_config_t s_applied[TF_V3_INPUTS];
static bool s_applied_valid[TF_V3_INPUTS];

/* Input held by the level measurement / trigger test (tf_input_test.h),
 * -1 if none, and the settings the test gives it. */
static int s_test_index = -1;
static tf_input_config_t s_test_cfg;

/* Starting points per sensor, not measured values: to be tuned on the
 * first real prototype, which is exactly why every input can be
 * overridden by hand. Codes with nothing to detect (no sensor, an
 * unrecognised voltage, the IR emitter, which is an output) get the
 * threshold at the top of the DAC range so the comparator stays quiet. */
static tf_input_config_t auto_config(tf_sensor_code_t code) {
    tf_input_config_t cfg = { .gain = 1, .threshold_mv = 3300, .pullup = false };
    switch (code) {
        case TF_SENSOR_CONTACT:
        case TF_SENSOR_PIR:
        case TF_SENSOR_MODULE:
        case TF_SENSOR_MODULE2:
        case TF_SENSOR_MIC_MODULE:
        case TF_SENSOR_HALL:
        case TF_SENSOR_LASER:
        case TF_SENSOR_IR_BARRIER:
        case TF_SENSOR_LIGHT:
            cfg.threshold_mv = 1650; /* half of 3.3 V: logic-level and photo outputs */
            break;
        case TF_SENSOR_AUDIO:
        case TF_SENSOR_PIEZO:
            cfg.threshold_mv = 2700; /* envelope rests near 2.5 V on the sensor board */
            break;
        default:
            break;
    }
    return cfg;
}

static tf_input_config_t effective_config(int i) {
    if (i == s_test_index) return s_test_cfg;
    return s_override_set[i] ? s_override[i] : auto_config(s_code[i]);
}

/* Nominal identification voltage of a code, before the ADC. */
static uint32_t code_mv(int k) {
    return (ID_VDD_MV * CODE_OHMS[k]) / (CODE_OHMS[k] + ID_PULLUP_OHM);
}

static tf_sensor_code_t decode_id(uint16_t mv) {
    if (mv >= ID_ABSENT_MV) {
        return TF_SENSOR_ABSENT;
    }
    int best = -1;
    uint32_t best_err = UINT32_MAX;
    for (int k = 0; k < (int)(sizeof(CODE_OHMS) / sizeof(CODE_OHMS[0])); k++) {
        uint32_t nominal = code_mv(k);
        uint32_t err = (mv > nominal) ? mv - nominal : nominal - mv;
        if (err < best_err) {
            best_err = err;
            best = k;
        }
    }
    /* 30 mV or 8 %, whichever is larger: the neighbouring windows don't
     * overlap for the 12 codes (checked by hand on 2026-11-01). */
    uint32_t nominal = code_mv(best);
    uint32_t tol = nominal * 8u / 100u;
    if (tol < 30u) tol = 30u;
    return (best_err <= tol) ? (tf_sensor_code_t)(TF_SENSOR_CONTACT + best) : TF_SENSOR_UNKNOWN;
}

/* ---- +5V sense ---- */

static void sense_init(void) {
    adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &s_adc_unit));
    adc_unit_t unit;
    ESP_ERROR_CHECK(adc_oneshot_io_to_channel(PIN_SENSE_5V, &unit, &s_sense_channel));
    adc_oneshot_chan_cfg_t chan_cfg = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc_unit, s_sense_channel, &chan_cfg));
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = ADC_UNIT_1,
        .chan = s_sense_channel,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_sense_cali) != ESP_OK) {
        s_sense_cali = NULL; /* no eFuse calibration: fall back to the raw scale below */
    }
}

void *tf_v3_adc_unit(void) {
    return (void *)s_adc_unit;
}

static uint16_t sense_read_mv(void) {
    int raw = 0;
    if (adc_oneshot_read(s_adc_unit, s_sense_channel, &raw) != ESP_OK) {
        return 0;
    }
    int mv = 0;
    if (s_sense_cali == NULL || adc_cali_raw_to_voltage(s_sense_cali, raw, &mv) != ESP_OK) {
        mv = raw * 3100 / 4095;
    }
    return (uint16_t)mv;
}

/* ---- bus pins at rest ---- */

/* Without +3V3 the chips must not be fed through their inputs, so every
 * bus line is released to high impedance -- no internal pull either: the
 * external pull-ups go to the dead rail and LDAC has its own 10k to GND. */
static void release_bus_pins(void) {
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << PIN_SCL) | (1ULL << PIN_SDA) | (1ULL << PIN_LDAC2) |
                        (1ULL << PIN_SCK) | (1ULL << PIN_MOSI),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
}

/* ---- MCP4728 address change, bit-banged ---- */

/* The second MCP4728 leaves the factory at 0x60 like the first. Its
 * address is changed once, and stored in its EEPROM, by the "Write
 * Address" command (MCP4728 datasheet, section on the address bits): the
 * device whose LDAC falls during the low phase of the 8th clock of the
 * second byte takes the new address; the first DAC has LDAC tied to GND,
 * so it sees no transition and keeps 0x60. That timing cannot be had from
 * the I2C peripheral, hence this slow open-drain bit-bang, run with the
 * I2C driver removed. ~100 kHz. */
#define BB_HALF_US 5

static void bb_scl(int v) { gpio_set_level(PIN_SCL, v); esp_rom_delay_us(BB_HALF_US); }
static void bb_sda(int v) { gpio_set_level(PIN_SDA, v); esp_rom_delay_us(BB_HALF_US); }

static bool bb_write_byte(uint8_t b, bool ldac_after_8th) {
    for (int bit = 7; bit >= 0; bit--) {
        bb_sda((b >> bit) & 1);
        bb_scl(1);
        bb_scl(0);
    }
    if (ldac_after_8th) {
        gpio_set_level(PIN_LDAC2, 0);
    }
    bb_sda(1); /* release for ACK */
    bb_scl(1);
    bool ack = gpio_get_level(PIN_SDA) == 0;
    bb_scl(0);
    return ack;
}

static bool change_dac2_address(void) {
    gpio_config_t od = {
        .pin_bit_mask = (1ULL << PIN_SCL) | (1ULL << PIN_SDA),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&od);
    gpio_config_t ldac = {
        .pin_bit_mask = 1ULL << PIN_LDAC2,
        .mode = GPIO_MODE_OUTPUT,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&ldac);
    gpio_set_level(PIN_LDAC2, 1);
    gpio_set_level(PIN_SCL, 1);
    gpio_set_level(PIN_SDA, 1);
    esp_rom_delay_us(50);

    /* START */
    bb_sda(0);
    bb_scl(0);
    bool ok = bb_write_byte(ADDR_DAC1 << 1, false);       /* both DACs answer at 0x60 */
    ok = bb_write_byte(0x61, true) && ok;                 /* 011 000 01: current address 000, LDAC falls here */
    ok = bb_write_byte(0x66, false) && ok;                /* 011 001 10: new address 001 */
    ok = bb_write_byte(0x67, false) && ok;                /* 011 001 11: confirm */
    /* STOP */
    bb_sda(0);
    bb_scl(1);
    bb_sda(1);

    vTaskDelay(pdMS_TO_TICKS(100)); /* EEPROM write, ~50 ms max per datasheet */
    gpio_set_level(PIN_LDAC2, 0);   /* back to "outputs follow the registers" */
    return ok;
}

/* ---- I2C / SPI bring-up ---- */

static esp_err_t add_dev(uint16_t addr, i2c_master_dev_handle_t *out) {
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = I2C_HZ,
    };
    return i2c_master_bus_add_device(s_bus, &cfg, out);
}

static esp_err_t bus_create(void) {
    i2c_master_bus_config_t cfg = {
        .i2c_port = -1,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = false, /* R114/R115 4.7 kohm on the board */
    };
    return i2c_new_master_bus(&cfg, &s_bus);
}

static void bus_delete(void) {
    if (s_exp) { i2c_master_bus_rm_device(s_exp); s_exp = NULL; }
    if (s_dac1) { i2c_master_bus_rm_device(s_dac1); s_dac1 = NULL; }
    if (s_dac2) { i2c_master_bus_rm_device(s_dac2); s_dac2 = NULL; }
    if (s_ids) { i2c_master_bus_rm_device(s_ids); s_ids = NULL; }
    if (s_bus) { i2c_del_master_bus(s_bus); s_bus = NULL; }
}

static esp_err_t expander_flush(void) {
    uint8_t buf[3] = { 0x14, (uint8_t)(s_exp_shadow & 0xFF), (uint8_t)(s_exp_shadow >> 8) }; /* OLATA, OLATB */
    return i2c_master_transmit(s_exp, buf, sizeof(buf), I2C_TIMEOUT_MS);
}

static esp_err_t expander_init(void) {
    esp_err_t err = expander_flush(); /* latches first, so the pins come up at rest */
    if (err != ESP_OK) return err;
    uint8_t dir[3] = { 0x00, 0x00, 0x00 }; /* IODIRA, IODIRB: all outputs (GPB0 unused, driven low) */
    return i2c_master_transmit(s_exp, dir, sizeof(dir), I2C_TIMEOUT_MS);
}

static esp_err_t spi_create(void) {
    spi_bus_config_t bus = {
        .mosi_io_num = PIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4,
    };
    esp_err_t err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_DISABLED);
    if (err != ESP_OK) return err;
    s_spi_bus_up = true;
    spi_device_interface_config_t dev = {
        .mode = 0,
        .clock_speed_hz = 1000000,
        .spics_io_num = -1, /* chip selects are on the MCP23017 */
        .queue_size = 1,
    };
    return spi_bus_add_device(SPI2_HOST, &dev, &s_pga);
}

static void spi_delete(void) {
    if (s_pga) { spi_bus_remove_device(s_pga); s_pga = NULL; }
    if (s_spi_bus_up) { spi_bus_free(SPI2_HOST); s_spi_bus_up = false; }
}

static void power_down(void) {
    spi_delete();
    bus_delete();
    release_bus_pins();
    s_powered = false;
    s_dac2_ok = false;
    for (int i = 0; i < TF_V3_INPUTS; i++) {
        s_applied_valid[i] = false;
        s_code[i] = TF_SENSOR_ABSENT;
        s_id_mv[i] = 0;
    }
    ESP_LOGW(TAG, "+5V absent: I2C/SPI chips left unpowered, bus lines released");
}

static bool power_up(void) {
    vTaskDelay(pdMS_TO_TICKS(20)); /* let the 3V3 rail settle */
    gpio_config_t ldac = {
        .pin_bit_mask = 1ULL << PIN_LDAC2,
        .mode = GPIO_MODE_OUTPUT,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&ldac);
    gpio_set_level(PIN_LDAC2, 0); /* low: the second DAC's outputs follow its registers */
    if (bus_create() != ESP_OK) {
        ESP_LOGE(TAG, "I2C bus init failed");
        return false;
    }
    if (i2c_master_probe(s_bus, ADDR_DAC2, I2C_TIMEOUT_MS) != ESP_OK) {
        ESP_LOGW(TAG, "second MCP4728 not at 0x61, moving it there (one-time)");
        bus_delete();
        bool acked = change_dac2_address();
        if (bus_create() != ESP_OK) {
            ESP_LOGE(TAG, "I2C bus init failed");
            return false;
        }
        s_dac2_ok = i2c_master_probe(s_bus, ADDR_DAC2, I2C_TIMEOUT_MS) == ESP_OK;
        if (!s_dac2_ok) {
            ESP_LOGE(TAG, "address change failed (ack %d): thresholds 5-6 follow 1-2", acked);
        }
    } else {
        s_dac2_ok = true;
    }
    if (add_dev(ADDR_EXPANDER, &s_exp) != ESP_OK || add_dev(ADDR_DAC1, &s_dac1) != ESP_OK ||
        add_dev(ADDR_ADC, &s_ids) != ESP_OK || (s_dac2_ok && add_dev(ADDR_DAC2, &s_dac2) != ESP_OK)) {
        ESP_LOGE(TAG, "I2C device registration failed");
        bus_delete();
        return false;
    }
    if (expander_init() != ESP_OK) {
        ESP_LOGE(TAG, "MCP23017 not answering");
        bus_delete();
        return false;
    }
    if (spi_create() != ESP_OK) {
        ESP_LOGE(TAG, "SPI init failed");
        spi_delete();
    }
    /* ADS7828: one conversion with PD1:PD0 = 11 turns the internal 2.5 V
     * reference on; it needs about 1 ms before the first real reading. */
    uint8_t cmd = 0x8C, rx[2];
    i2c_master_transmit_receive(s_ids, &cmd, 1, rx, 2, I2C_TIMEOUT_MS);
    vTaskDelay(pdMS_TO_TICKS(2));
    s_powered = true;
    ESP_LOGI(TAG, "+5V present: chips up");
    return true;
}

/* ---- per-input settings ---- */

static uint8_t gain_code(uint8_t gain) {
    static const uint8_t GAINS[] = { 1, 2, 4, 5, 8, 10, 16, 32 };
    uint8_t code = 0;
    for (uint8_t k = 0; k < sizeof(GAINS); k++) {
        if (GAINS[k] <= gain) code = k;
    }
    return code;
}

static esp_err_t pga_write_gain(int i, uint8_t gain) {
    if (s_pga == NULL) return ESP_ERR_INVALID_STATE;
    s_exp_shadow &= (uint16_t)~(1u << EXP_CS_BIT[i]); /* CS low */
    esp_err_t err = expander_flush();
    if (err == ESP_OK) {
        spi_transaction_t t = {
            .flags = SPI_TRANS_USE_TXDATA,
            .length = 16,
            .tx_data = { 0x40, gain_code(gain) }, /* write gain register; CH0 stays selected */
        };
        err = spi_device_polling_transmit(s_pga, &t);
    }
    s_exp_shadow |= (uint16_t)(1u << EXP_CS_BIT[i]); /* CS high, even after an error */
    esp_err_t err2 = expander_flush();
    return (err != ESP_OK) ? err : err2;
}

static uint16_t threshold_code(uint16_t mv) {
    uint32_t code = (uint32_t)mv * 4096u / 3300u;
    return (code > 4095u) ? 4095u : (uint16_t)code;
}

/* Multi-Write of every channel of one DAC: VREF = VDD (3.3 V), gain x1,
 * normal power, UDAC = 0 (output updates on ACK). */
static esp_err_t dac_write(i2c_master_dev_handle_t dev, const uint16_t *codes, int n) {
    uint8_t buf[12];
    for (int ch = 0; ch < n; ch++) {
        buf[ch * 3 + 0] = (uint8_t)(0x40 | (ch << 1));
        buf[ch * 3 + 1] = (uint8_t)((codes[ch] >> 8) & 0x0F);
        buf[ch * 3 + 2] = (uint8_t)(codes[ch] & 0xFF);
    }
    return i2c_master_transmit(dev, buf, (size_t)n * 3, I2C_TIMEOUT_MS);
}

static esp_err_t dacs_write_all(const tf_input_config_t *cfg) {
    uint16_t a[4], b[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < 4; i++) a[i] = threshold_code(cfg[i].threshold_mv);
    b[0] = threshold_code(cfg[4].threshold_mv);
    b[1] = threshold_code(cfg[5].threshold_mv);
    esp_err_t err = dac_write(s_dac1, a, 4);
    if (s_dac2 != NULL) {
        esp_err_t err2 = dac_write(s_dac2, b, 4);
        if (err == ESP_OK) err = err2;
    }
    return err;
}

/* Brings every input to its effective settings; only touches what
 * changed. Caller holds s_lock and the chips are powered. */
static void apply_inputs_locked(void) {
    tf_input_config_t want[TF_V3_INPUTS];
    bool dac_dirty = false;
    for (int i = 0; i < TF_V3_INPUTS; i++) {
        want[i] = effective_config(i);
        if (!s_applied_valid[i] || s_applied[i].threshold_mv != want[i].threshold_mv) dac_dirty = true;
    }
    if (dac_dirty && dacs_write_all(want) != ESP_OK) {
        ESP_LOGW(TAG, "threshold write failed, retried at next poll");
        for (int i = 0; i < TF_V3_INPUTS; i++) s_applied_valid[i] = false;
        return;
    }
    bool exp_dirty = false;
    for (int i = 0; i < TF_V3_INPUTS; i++) {
        if (!s_applied_valid[i] || s_applied[i].gain != want[i].gain) {
            if (pga_write_gain(i, want[i].gain) != ESP_OK) {
                ESP_LOGW(TAG, "gain write failed on input %d", i + 1);
                s_applied_valid[i] = false;
                continue;
            }
        }
        uint16_t bit = (uint16_t)(1u << EXP_PU_BIT[i]);
        uint16_t before = s_exp_shadow;
        if (want[i].pullup) s_exp_shadow |= bit; else s_exp_shadow &= (uint16_t)~bit;
        exp_dirty |= (before != s_exp_shadow);
        s_applied[i] = want[i];
        s_applied_valid[i] = true;
    }
    if (exp_dirty) expander_flush();
}

static uint16_t ids_read_mv(int i) {
    /* Single-ended channel select of the ADS7828 is not in order:
     * CH0..CH7 = C2C1C0 000,100,001,101,010,110,011,111. */
    static const uint8_t SEL[] = { 0, 4, 1, 5, 2, 6, 3, 7 };
    uint8_t cmd = (uint8_t)(0x80 | (SEL[i] << 4) | 0x0C), rx[2] = { 0, 0 };
    if (i2c_master_transmit_receive(s_ids, &cmd, 1, rx, 2, I2C_TIMEOUT_MS) != ESP_OK) {
        return UINT16_MAX;
    }
    uint32_t raw = ((uint32_t)(rx[0] & 0x0F) << 8) | rx[1];
    return (uint16_t)(raw * ID_ADC_REF_MV / 4096u);
}

/* ---- public ---- */

void tf_v3_init(void) {
    s_lock = xSemaphoreCreateMutexStatic(&s_lock_struct);
    release_bus_pins();
    sense_init();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_sense_mv = sense_read_mv();
    if (s_sense_mv >= SENSE_PRESENT_MV) {
        if (power_up()) apply_inputs_locked();
    } else {
        ESP_LOGW(TAG, "+5V absent at boot (%u mV on IO8): USB-only mode", (unsigned)s_sense_mv);
    }
    xSemaphoreGive(s_lock);
}

/* The lock is released between chip accesses (2026-11-04): the engine task
 * writes the relay and the servo supply through tf_v3_expander_write()
 * under the same lock, and used to wait out a whole poll (+5V sense, six
 * ADC conversions, settings writes). It now waits for at most one chip
 * transaction. Only this task changes s_powered after tf_v3_init(), so
 * the state read in one step is still valid in the next. */
bool tf_v3_poll(void) {
    bool lost = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_sense_mv = sense_read_mv();
    bool present = s_sense_mv >= SENSE_PRESENT_MV;
    if (present && !s_powered) {
        power_up();
    } else if (!present && s_powered) {
        power_down();
        lost = true;
    }
    bool powered = s_powered;
    xSemaphoreGive(s_lock);
    if (!powered) return lost;

    for (int i = 0; i < TF_V3_INPUTS; i++) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        uint16_t mv = ids_read_mv(i);
        if (mv != UINT16_MAX) { /* bus error: keep the previous reading */
            s_id_mv[i] = mv;
            tf_sensor_code_t code = decode_id(mv);
            if (code != s_code[i]) {
                ESP_LOGI(TAG, "input %d: %s (%u mV)", i + 1, tf_v3_sensor_name(code), (unsigned)mv);
                s_code[i] = code;
            }
        }
        xSemaphoreGive(s_lock);
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_powered) apply_inputs_locked();
    xSemaphoreGive(s_lock);
    return lost;
}

bool tf_v3_powered(void) {
    return s_powered;
}

void tf_v3_expander_write(int bit, bool level) {
    if (bit < 0 || bit > 15) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint16_t before = s_exp_shadow;
    if (level) s_exp_shadow |= (uint16_t)(1u << bit); else s_exp_shadow &= (uint16_t)~(1u << bit);
    if (s_powered && before != s_exp_shadow && expander_flush() != ESP_OK) {
        ESP_LOGW(TAG, "MCP23017 write failed (bit %d)", bit);
    }
    xSemaphoreGive(s_lock);
}

void tf_v3_set_input_override(int index, const tf_input_config_t *cfg) {
    if (index < 0 || index >= TF_V3_INPUTS) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool changed;
    if (cfg == NULL) {
        changed = s_override_set[index];
        s_override_set[index] = false;
    } else {
        changed = !s_override_set[index] || memcmp(&s_override[index], cfg, sizeof(*cfg)) != 0;
        s_override[index] = *cfg;
        s_override_set[index] = true;
    }
    if (changed && s_powered) apply_inputs_locked();
    xSemaphoreGive(s_lock);
}

size_t tf_v3_sensors_json(char *out, size_t cap) {
    /* Called under the engine lock: never wait out a whole poll (six
     * conversions plus possible settings writes) -- report busy instead. */
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(5)) != pdTRUE) {
        int n = snprintf(out, cap, "{\"ok\":false,\"error\":\"busy, retry\"}");
        return (n > 0 && (size_t)n < cap) ? (size_t)n : 0;
    }
    size_t len = 0;
    int n = snprintf(out, cap, "{\"ok\":true,\"powered\":%s,\"supply_mv\":%u,\"sensors\":[",
                     s_powered ? "true" : "false", (unsigned)(s_sense_mv * 5u / 3u));
    if (n > 0 && (size_t)n < cap) len = (size_t)n;
    for (int i = 0; i < TF_V3_INPUTS && len < cap; i++) {
        tf_input_config_t c = effective_config(i);
        n = snprintf(out + len, cap - len,
                     "%s{\"input\":%d,\"id_mv\":%u,\"sensor\":\"%s\",\"gain\":%u,\"threshold_mv\":%u,"
                     "\"pullup\":%s,\"manual\":%s,\"applied\":%s}",
                     i ? "," : "", i + 1, (unsigned)s_id_mv[i], tf_v3_sensor_name(s_code[i]),
                     (unsigned)c.gain, (unsigned)c.threshold_mv, c.pullup ? "true" : "false",
                     s_override_set[i] ? "true" : "false",
                     (s_powered && s_applied_valid[i]) ? "true" : "false");
        if (n < 0 || (size_t)n >= cap - len) { len = 0; break; }
        len += (size_t)n;
    }
    if (len > 0) {
        n = snprintf(out + len, cap - len, "]}");
        len = (n > 0 && (size_t)n < cap - len) ? len + (size_t)n : 0;
    }
    xSemaphoreGive(s_lock);
    return len;
}

/* ---- level measurement / trigger test (2026-11-02) ---- */

/* The PCNT counter is 16-bit signed; past this limit the driver adds it
 * up in software (accum_count, with a watch point at the limit). */
#define TEST_PCNT_LIMIT 32000
/* Settling after a threshold, gain or pull-up change: the threshold
 * reaches the comparator through R13/C11 (1 kohm, 100 nF, tau 0.1 ms). */
#define TEST_SETTLE_US 2000

static pcnt_unit_handle_t s_pcnt;
static pcnt_channel_handle_t s_pcnt_chan;
static gpio_num_t s_pcnt_gpio = GPIO_NUM_NC;
static bool s_pcnt_running;
static gpio_num_t s_test_gpio = GPIO_NUM_NC;

static gpio_num_t input_gpio(int index) {
    size_t n = 0;
    const tf_board_pin_t *pins = tf_board_pins(&n);
    for (size_t k = 0; k < n; k++) {
        if (pins[k].input_index == index) return pins[k].gpio;
    }
    return GPIO_NUM_NC;
}

static void pcnt_halt(void) {
    if (!s_pcnt_running) return;
    pcnt_unit_stop(s_pcnt);
    pcnt_unit_disable(s_pcnt);
    s_pcnt_running = false;
}

/* One PCNT unit, created on first use, its single channel moved to the
 * input under test; counts rising edges unless `falling`. Only reads the
 * pin through the GPIO matrix, so a program's interrupt on the same pin
 * is not disturbed. */
static bool pcnt_watch(gpio_num_t gpio, bool falling) {
    if (s_pcnt == NULL) {
        pcnt_unit_config_t unit = { .low_limit = -1, .high_limit = TEST_PCNT_LIMIT, .flags.accum_count = 1 };
        if (pcnt_new_unit(&unit, &s_pcnt) != ESP_OK) {
            s_pcnt = NULL;
            return false;
        }
        pcnt_glitch_filter_config_t filter = { .max_glitch_ns = 100 };
        pcnt_unit_set_glitch_filter(s_pcnt, &filter);
        pcnt_unit_add_watch_point(s_pcnt, TEST_PCNT_LIMIT);
    }
    pcnt_halt(); /* a channel can only change while the unit is disabled */
    if (s_pcnt_gpio != gpio) {
        if (s_pcnt_chan != NULL) {
            pcnt_del_channel(s_pcnt_chan);
            s_pcnt_chan = NULL;
            s_pcnt_gpio = GPIO_NUM_NC;
        }
        pcnt_chan_config_t chan = { .edge_gpio_num = gpio, .level_gpio_num = -1 };
        if (pcnt_new_channel(s_pcnt, &chan, &s_pcnt_chan) != ESP_OK) {
            s_pcnt_chan = NULL;
            return false;
        }
        pcnt_channel_set_level_action(s_pcnt_chan, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_KEEP);
        s_pcnt_gpio = gpio;
    }
    pcnt_channel_set_edge_action(s_pcnt_chan,
                                 falling ? PCNT_CHANNEL_EDGE_ACTION_HOLD : PCNT_CHANNEL_EDGE_ACTION_INCREASE,
                                 falling ? PCNT_CHANNEL_EDGE_ACTION_INCREASE : PCNT_CHANNEL_EDGE_ACTION_HOLD);
    if (pcnt_unit_enable(s_pcnt) != ESP_OK) return false;
    s_pcnt_running = true;
    return pcnt_unit_clear_count(s_pcnt) == ESP_OK && pcnt_unit_start(s_pcnt) == ESP_OK;
}

static uint32_t pcnt_read(void) {
    int count = 0;
    if (!s_pcnt_running || pcnt_unit_get_count(s_pcnt, &count) != ESP_OK || count < 0) return 0;
    return (uint32_t)count;
}

static bool test_begin(int index, uint8_t gain, bool pullup) {
    gpio_num_t gpio = (index >= 0 && index < TF_V3_INPUTS) ? input_gpio(index) : GPIO_NUM_NC;
    if (gpio == GPIO_NUM_NC) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = s_powered;
    if (ok) {
        s_test_index = index;
        s_test_cfg = (tf_input_config_t){ .gain = gain, .threshold_mv = 3300, .pullup = pullup };
        apply_inputs_locked();
    }
    xSemaphoreGive(s_lock);
    if (!ok) return false;
    s_test_gpio = gpio;
    if (!pcnt_watch(gpio, false)) {
        ESP_LOGE(TAG, "PCNT unavailable for the input test");
    }
    esp_rom_delay_us(TEST_SETTLE_US);
    return true;
}

static void test_set_threshold(uint16_t mv) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_test_index >= 0) {
        s_test_cfg.threshold_mv = mv;
        if (s_powered) apply_inputs_locked();
    }
    xSemaphoreGive(s_lock);
    esp_rom_delay_us(TEST_SETTLE_US);
}

/* Level at both ends of the window plus the rising edges in between:
 * any rising edge means the signal was both below and above; otherwise it
 * stayed on the side of its start until possibly ending on the other. */
static void test_observe(uint32_t window_ms, bool *seen_above, bool *seen_below) {
    bool start_high = gpio_get_level(s_test_gpio) != 0;
    if (s_pcnt_running) pcnt_unit_clear_count(s_pcnt);
    TickType_t ticks = pdMS_TO_TICKS(window_ms);
    vTaskDelay(ticks > 0 ? ticks : 1);
    bool crossed = pcnt_read() > 0;
    bool end_high = gpio_get_level(s_test_gpio) != 0;
    *seen_above = start_high || end_high || crossed;
    *seen_below = !start_high || !end_high || crossed;
}

static bool test_count_start(bool falling) {
    return s_test_gpio != GPIO_NUM_NC && pcnt_watch(s_test_gpio, falling);
}

static void test_end(void) {
    pcnt_halt();
    s_test_gpio = GPIO_NUM_NC;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_test_index = -1;
    if (s_powered) apply_inputs_locked();
    xSemaphoreGive(s_lock);
}

/* Busy-waits on the test input rather than using its interrupt, which a
 * program may own: the latency is read on the same microsecond clock as
 * the pulse command, so a flash latency here and a delay in a program are
 * measured the same way. Interrupts on this core can add a few us. */
static int test_flash_latency(const char *name, uint16_t spare_channel, uint32_t pulse_us, uint32_t timeout_ms,
                              bool falling, uint32_t *latency_us) {
    const tf_board_pin_t *pin = tf_board_find(name);
    if (pin == NULL || pin->is_input || s_test_gpio == GPIO_NUM_NC) return TF_FLASH_TEST_NO_OUTPUT;
    int target = falling ? 0 : 1;
    if (gpio_get_level(s_test_gpio) == target) return TF_FLASH_TEST_ALREADY_ON;
    hal_esp32s3_bind_channel(spare_channel, name);
    /* hal_pulse_output() no longer creates the RMT channel (2026-12-02):
     * do it here, out of the timed section. */
    hal_pulse_prepare(spare_channel);
    uint32_t t0 = hal_now_ticks();
    hal_pulse_output(spare_channel, pulse_us);
    int rc = TF_FLASH_TEST_NO_FLASH;
    uint32_t limit = timeout_ms * 1000u;
    for (;;) {
        uint32_t now = hal_now_ticks();
        if (gpio_get_level(s_test_gpio) == target) {
            *latency_us = now - t0;
            rc = TF_FLASH_TEST_OK;
            break;
        }
        if (now - t0 >= limit) break;
    }
    hal_esp32s3_bind_channel(spare_channel, NULL);
    return rc;
}

const tf_input_test_ops_t tf_v3_input_test_ops = {
    .begin = test_begin,
    .set_threshold = test_set_threshold,
    .observe = test_observe,
    .count_start = test_count_start,
    .count_read = pcnt_read,
    .end = test_end,
    .flash_latency = test_flash_latency,
};

#else /* DevKit: no peripheral chips */

void tf_v3_init(void) {}
bool tf_v3_poll(void) { return false; }
bool tf_v3_powered(void) { return false; }
void tf_v3_expander_write(int bit, bool level) { (void)bit; (void)level; }
void tf_v3_set_input_override(int index, const tf_input_config_t *cfg) { (void)index; (void)cfg; }
size_t tf_v3_sensors_json(char *out, size_t cap) { (void)out; (void)cap; return 0; }

#endif
