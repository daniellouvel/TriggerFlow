# Resolves to firmware/, regardless of where the repo is cloned.
get_filename_component(TF_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)

idf_component_register(
    SRCS
        "main.c"
        "${TF_ROOT}/engine/src/scheduler.c"
        "${TF_ROOT}/engine/src/block_registry.c"
        "${TF_ROOT}/engine/src/tf_event_log.c"
        "${TF_ROOT}/protocol/src/tf_json.c"
        "${TF_ROOT}/protocol/src/tf_framing.c"
        "${TF_ROOT}/protocol/src/tf_program_compiler.c"
        "${TF_ROOT}/protocol/src/tf_commands.c"
        "${TF_ROOT}/protocol/src/tf_input_test.c"
        "${TF_ROOT}/hal/esp32s3/hal_esp32s3.c"
        "${TF_ROOT}/hal/esp32s3/board_pins.c"
        "${TF_ROOT}/hal/esp32s3/board_v3.c"
        "${TF_ROOT}/hal/esp32s3/usb_transport.c"
    INCLUDE_DIRS
        "."
        "${TF_ROOT}/engine/include"
        "${TF_ROOT}/protocol/include"
        "${TF_ROOT}/hal/esp32s3"
    REQUIRES
        esp_timer
        esp_driver_gpio
        esp_driver_gptimer
        esp_driver_rmt
        esp_driver_mcpwm
        esp_driver_i2c
        esp_driver_spi
        esp_driver_pcnt
        esp_adc
        esp_rom
        esp_tinyusb
)
