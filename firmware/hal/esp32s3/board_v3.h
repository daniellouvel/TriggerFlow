#ifndef TF_BOARD_V3_H
#define TF_BOARD_V3_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "tf_input_test.h"

/*
 * Peripheral chips of the TriggerFlow V3 main board (2026-11-01), all on
 * the +3V3 rail that only exists when the +5V (12 V input) is present:
 *
 *   MCP23017  I2C 0x20  per input, an interleaved pair "MCP6S91 chip
 *                       select, sensor pull-up enable": inputs 1-3 on
 *                       GPB2/3, GPB4/5, GPB6/7, inputs 4-6 on GPA0/1,
 *                       GPA2/3, GPA4/5 (EXP_CS_BIT/EXP_PU_BIT in
 *                       board_v3.c); GPA6 SERVO_OFF (high = servo
 *                       supply off), GPA7 relay, GPB1 spare output
 *                       (header CN111), GPB0 unused. Reference: hardware
 *                       repo TriggerFlow_V3/docs/BROCHAGE.md
 *   MCP4728   I2C 0x60  comparator thresholds of inputs 1-4 (LDAC to GND)
 *   MCP4728   I2C 0x61  thresholds of inputs 5-6 -- leaves the factory at
 *                       0x60 too; moved once with the LDAC pin on IO11,
 *                       see change_dac2_address()
 *   ADS7828   I2C 0x48  identification voltage of inputs 1-6, internal
 *                       2.5 V reference
 *   MCP6S91 x6 SPI      gain of each input (IO17 SCK, IO18 MOSI, CS via
 *                       the MCP23017)
 *   IO8                 +5V presence, through a 10k/15k divider
 *
 * None of this sits on a timing-critical path: the inputs reach the CPU
 * through the comparators on plain GPIOs, and flashes/valves/camera are
 * GPIOs too. Every chip access takes the module's own mutex, so the
 * engine task, the USB task and the 1 s poll task can all call in.
 *
 * Built on every board; on the DevKit build every function is a no-op
 * that reports "not present".
 */

#define TF_V3_INPUTS 6

/* MCP23017 bits, port A = 0..7, port B = 8..15. */
#define TF_V3_EXP_SERVO_OFF 6
#define TF_V3_EXP_RELAY     7
#define TF_V3_EXP_SPARE     9

/* Sensor identification codes, in order of their RID value, as fitted on
 * the universal sensor board (TriggerFlow-hard,
 * TriggerFlow_V3/docs/CARTE_CAPTEUR_UNIVERSELLE.md). */
typedef enum {
    TF_SENSOR_ABSENT = 0, /* line open: nothing plugged in */
    TF_SENSOR_CONTACT,    /* 0 ohm */
    TF_SENSOR_LASER,      /* 220 ohm */
    TF_SENSOR_IR_BARRIER, /* 510 ohm */
    TF_SENSOR_LIGHT,      /* 910 ohm */
    TF_SENSOR_AUDIO,      /* 1.5 kohm */
    TF_SENSOR_PIEZO,      /* 2.2 kohm */
    TF_SENSOR_PIR,        /* 3 kohm */
    TF_SENSOR_IR_EMITTER, /* 4.3 kohm */
    TF_SENSOR_MODULE,     /* 6.2 kohm */
    TF_SENSOR_MODULE2,    /* 8.2 kohm */
    TF_SENSOR_MIC_MODULE, /* 12 kohm */
    TF_SENSOR_HALL,       /* 18 kohm */
    TF_SENSOR_UNKNOWN,    /* a voltage matching none of the codes */
    TF_SENSOR_COUNT
} tf_sensor_code_t;

const char *tf_v3_sensor_name(tf_sensor_code_t code);

/* Analog settings of one input. gain is the MCP6S91 gain itself (1, 2, 4,
 * 5, 8, 10, 16 or 32; anything else rounds down to the nearest one). */
typedef struct {
    uint8_t gain;
    uint16_t threshold_mv; /* comparator threshold, 0..3300 mV */
    bool pullup;           /* 4.7 kohm sensor pull-up through D12 */
} tf_input_config_t;

/* Call once at boot, after hal_esp32s3_init(). Starts the chips if the
 * +5V is already there. */
void tf_v3_init(void);

/* Call about once a second from a low-priority task: follows the +5V
 * coming and going, re-reads the six identification voltages, and
 * re-applies each input's settings when its sensor changes. Returns true
 * on the call that saw the +5V disappear, so the caller can stop a
 * running program (main.c): without it the loads have no supply and the
 * input front ends are dead, so the sequence can't do what it shows. */
bool tf_v3_poll(void);

bool tf_v3_powered(void);

/* The ADC1 oneshot unit that tf_v3_init() claims for the +5V sense, as an
 * adc_oneshot_unit_handle_t, or NULL when it hasn't been created. The
 * driver gives one handle per unit: hal_esp32s3.c must reuse this one
 * instead of calling adc_oneshot_new_unit(ADC_UNIT_1) a second time, which
 * fails and used to abort() through ESP_ERROR_CHECK. */
void *tf_v3_adc_unit(void);

/* MCP23017 output bit. Ignored (and remembered for when the chips come
 * up) while the +5V is absent. */
void tf_v3_expander_write(int bit, bool level);

/* Manual settings for input `index` (0-based), overriding the automatic
 * ones chosen from the sensor code; NULL returns the input to automatic.
 * Takes effect immediately when powered, otherwise at power-up. */
void tf_v3_set_input_override(int index, const tf_input_config_t *cfg);

/* JSON body for GET_SENSORS, from the values cached by the last poll --
 * never touches the bus, so it is safe to call under the engine lock.
 * Same contract as tf_device_t.sensors_json. */
size_t tf_v3_sensors_json(char *out, size_t cap);

/* Level measurement and trigger test of one input (tf_input_test.h, for
 * tf_device_t.input_test, 2026-11-02). While a test holds an input, its
 * gain, pull-up and threshold are the test's, ahead of manual and
 * automatic settings; the comparator output is watched by the PCNT
 * pulse counter, which leaves the pin's GPIO interrupt alone. */
extern const tf_input_test_ops_t tf_v3_input_test_ops;

#endif /* TF_BOARD_V3_H */
