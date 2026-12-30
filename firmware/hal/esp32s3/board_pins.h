#ifndef TF_BOARD_PINS_H
#define TF_BOARD_PINS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "driver/gpio.h"

/*
 * Physical pin map of the board the firmware is built for (2026-11-01).
 *
 * Until now the HAL mapped a channel *index* to GPIO4..11, and a channel's
 * index is just the order in which the compiler first met its name in the
 * uploaded program -- fine on the bare DevKitC-1, where any pin is as good
 * as any other, but wrong on the real TriggerFlow V3 main board, where
 * "Vanne 1" is wired to one specific MOSFET driver and nothing else. On
 * that board a channel is resolved by its NAME, the same string the
 * editor's channel pools offer (pc-editor/src/model/channelPools.ts) --
 * the two lists must stay in sync.
 *
 * Board selection is a build-time choice (CONFIG_TF_BOARD_TRIGGERFLOW_V3,
 * example_app/main/Kconfig.projbuild). The DevKit mapping stays the
 * default because it is the only board that physically exists today, and
 * hardware_smoke_test.py / measure_input_latency.py rely on it.
 */

typedef struct {
    const char *name;   /* channel name as written in the program JSON */
    gpio_num_t gpio;
    bool is_input;
    /* May claim one of the 4 RMT TX channels the ESP32-S3 has (RMT_LL_TX_
     * CANDIDATES_PER_INST). Every other pulse-capable output falls back to
     * a GPIO set + esp_timer clear, see hal_pulse_output(). */
    bool precise_pulse;
    /* MCP23017 output bit (board_v3.h) for channels that are not on a
     * GPIO -- gpio is then GPIO_NUM_NC. -1 for ordinary GPIO channels. */
    int8_t expander_bit;
    /* 0-based sensor input (gain/threshold/pull-up, board_v3.h) for the
     * "Entrée N" channels, -1 otherwise. */
    int8_t input_index;
    /* Electrovalve on the 12 V supply: counted by the valve limit
     * (tf_valve_limit.h, 2026-12-30). */
    bool is_valve;
} tf_board_pin_t;

/* Pin for `name`, or NULL if this board has no such channel. Always NULL
 * on the DevKit build, which maps by index instead (tf_board_devkit_gpio). */
const tf_board_pin_t *tf_board_find(const char *name);

/* Every named pin of the board, for safe-state initialisation at boot.
 * Empty on the DevKit build. */
const tf_board_pin_t *tf_board_pins(size_t *count);

/* DevKit build only: index -> GPIO, GPIO_NUM_NC past the 8 channels. */
gpio_num_t tf_board_devkit_gpio(unsigned channel);

bool tf_board_is_named(void);

#endif /* TF_BOARD_PINS_H */
