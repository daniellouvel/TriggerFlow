#include "board_pins.h"
#include "board_v3.h"
#include "sdkconfig.h"
#include <string.h>

#if CONFIG_TF_BOARD_TRIGGERFLOW_V3

/*
 * TriggerFlow V3 main board, EasyEDA project TriggerFlow_V3, schematic page
 * MCU (U101, ESP32-S3-WROOM-1-N16R8), read from the netlist on 2026-11-01.
 *
 * Inputs: outputs of the six TLV3501 comparators (push-pull, 3.3 V), one
 * per RJ45 sensor jack; their gain, threshold and pull-up are set by
 * board_v3.c.
 *
 * Only the four flashes get an RMT channel: the chip has four, and the
 * flash timing is the one this project is built around. Valves and the
 * camera lines pulse through the esp_timer fallback.
 *
 * The relay and the spare output (header CN111) are MCP23017 bits, not
 * GPIOs: writing them is an I2C transaction (~0.1 ms at 400 kHz) from the
 * engine task, fine for a relay, never for anything timed.
 *
 * Owned by board_v3.c, never bound as a channel:
 *   IO8          +5V presence measurement (ADC, divider R107/R109)
 *   IO9 / IO10   I2C SCL / SDA (MCP23017, MCP4728 x2, ADS7828)
 *   IO11         LDAC of the second MCP4728
 *   IO17 / IO18  SPI SCK / MOSI to the six MCP6S91
 * Untouched: IO19/IO20 native USB; IO0, IO3, IO45, IO46 strapping;
 * IO35-37 octal PSRAM.
 */
static const tf_board_pin_t BOARD_PINS[] = {
    { "Entrée 1",       GPIO_NUM_4,  true,  false, -1, 0, false },
    { "Entrée 2",       GPIO_NUM_5,  true,  false, -1, 1, false },
    { "Entrée 3",       GPIO_NUM_6,  true,  false, -1, 2, false },
    { "Entrée 4",       GPIO_NUM_7,  true,  false, -1, 3, false },
    { "Entrée 5",       GPIO_NUM_15, true,  false, -1, 4, false },
    { "Entrée 6",       GPIO_NUM_16, true,  false, -1, 5, false },
    { "Flash 1",        GPIO_NUM_42, false, true,  -1, -1, false },
    { "Flash 2",        GPIO_NUM_41, false, true,  -1, -1, false },
    { "Flash 3",        GPIO_NUM_40, false, true,  -1, -1, false },
    { "Flash 4",        GPIO_NUM_39, false, true,  -1, -1, false },
    { "Déclencheur",    GPIO_NUM_2,  false, false, -1, -1, false },
    { "Mise au point",  GPIO_NUM_1,  false, false, -1, -1, false },
    { "Vanne 1",        GPIO_NUM_48, false, false, -1, -1, true },
    { "Vanne 2",        GPIO_NUM_47, false, false, -1, -1, true },
    { "Vanne 3",        GPIO_NUM_21, false, false, -1, -1, true },
    { "Vanne 4",        GPIO_NUM_14, false, false, -1, -1, true },
    { "Vanne 5",        GPIO_NUM_13, false, false, -1, -1, true },
    { "Vanne 6",        GPIO_NUM_12, false, false, -1, -1, true },
    { "Servo",          GPIO_NUM_38, false, false, -1, -1, false },
    { "Relais",         GPIO_NUM_NC, false, false, TF_V3_EXP_RELAY, -1, false },
    { "Sortie réserve", GPIO_NUM_NC, false, false, TF_V3_EXP_SPARE, -1, false },
};

/* Names written by older editor versions, kept so saved programs still
 * reach the right pin. "Caméra 1" was the single camera channel before
 * shutter and focus became two. */
static const struct { const char *alias; const char *name; } ALIASES[] = {
    { "Caméra 1", "Déclencheur" },
};

const tf_board_pin_t *tf_board_find(const char *name) {
    if (name == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < sizeof(ALIASES) / sizeof(ALIASES[0]); i++) {
        if (strcmp(name, ALIASES[i].alias) == 0) {
            name = ALIASES[i].name;
            break;
        }
    }
    for (size_t i = 0; i < sizeof(BOARD_PINS) / sizeof(BOARD_PINS[0]); i++) {
        if (strcmp(name, BOARD_PINS[i].name) == 0) {
            return &BOARD_PINS[i];
        }
    }
    return NULL;
}

const tf_board_pin_t *tf_board_pins(size_t *count) {
    *count = sizeof(BOARD_PINS) / sizeof(BOARD_PINS[0]);
    return BOARD_PINS;
}

gpio_num_t tf_board_devkit_gpio(unsigned channel) {
    (void)channel;
    return GPIO_NUM_NC;
}

bool tf_board_is_named(void) {
    return true;
}

#else /* ESP32-S3-DevKitC-1 */

/* GPIO4..11: none are strapping (0/3/45/46), native-USB (19/20), or
 * flash/PSRAM (26-37, the range that matters on the N16R8/octal-PSRAM
 * module) pins -- see docs/03-architecture-materielle.md. */
static const gpio_num_t DEVKIT_GPIO[] = {
    GPIO_NUM_4, GPIO_NUM_5, GPIO_NUM_6, GPIO_NUM_7,
    GPIO_NUM_8, GPIO_NUM_9, GPIO_NUM_10, GPIO_NUM_11,
};

const tf_board_pin_t *tf_board_find(const char *name) {
    (void)name;
    return NULL;
}

const tf_board_pin_t *tf_board_pins(size_t *count) {
    *count = 0;
    return NULL;
}

gpio_num_t tf_board_devkit_gpio(unsigned channel) {
    return (channel < sizeof(DEVKIT_GPIO) / sizeof(DEVKIT_GPIO[0])) ? DEVKIT_GPIO[channel] : GPIO_NUM_NC;
}

bool tf_board_is_named(void) {
    return false;
}

#endif
