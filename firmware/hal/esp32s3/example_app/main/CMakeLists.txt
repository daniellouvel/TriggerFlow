# Resolves to firmware/, regardless of where the repo is cloned.
get_filename_component(TF_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)

# Générateur de signaux de test (CONFIG_TF_TEST_GENERATOR, désactivé par
# défaut). Remplace l'application : le bloc de production ci-dessous n'est
# pas compilé dans ce cas. Voir docs/test_generator.md.
if(CONFIG_TF_TEST_GENERATOR)
    idf_component_register(
        SRCS
            "${TF_ROOT}/hal/esp32s3/test_generator/tg_app.c"
            "${TF_ROOT}/hal/esp32s3/test_generator/tg_core.c"
        INCLUDE_DIRS
            "${TF_ROOT}/hal/esp32s3/test_generator"
        REQUIRES
            esp_driver_gpio
            esp_driver_rmt
            freertos
    )
    return()
endif()

idf_component_register(
    SRCS
        "main.c"
        "${TF_ROOT}/engine/src/scheduler.c"
        "${TF_ROOT}/engine/src/block_registry.c"
        "${TF_ROOT}/engine/src/tf_event_log.c"
        "${TF_ROOT}/engine/src/tf_status_led.c"
        "${TF_ROOT}/protocol/src/tf_json.c"
        "${TF_ROOT}/protocol/src/tf_framing.c"
        "${TF_ROOT}/protocol/src/tf_program_compiler.c"
        "${TF_ROOT}/protocol/src/tf_commands.c"
        "${TF_ROOT}/protocol/src/tf_input_test.c"
        "${TF_ROOT}/protocol/src/tf_update.c"
        "${TF_ROOT}/protocol/src/tf_http_guard.c"
        "${TF_ROOT}/hal/esp32s3/hal_esp32s3.c"
        "${TF_ROOT}/hal/esp32s3/http_server.c"
        "${TF_ROOT}/hal/esp32s3/board_pins.c"
        "${TF_ROOT}/hal/esp32s3/board_v3.c"
        "${TF_ROOT}/hal/esp32s3/usb_transport.c"
        "${TF_ROOT}/hal/esp32s3/fw_update.c"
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
        esp_driver_tsens
        esp_adc
        esp_rom
        esp_tinyusb
        app_update
        nvs_flash
        esp_wifi
        esp_netif
        esp_event
        esp_http_client
        esp_http_server
    EMBED_TXTFILES
        "${TF_ROOT}/hal/esp32s3/web/index.html"
    # Engine path in IRAM, see tf_iram.lf.
    LDFRAGMENTS "tf_iram.lf"
)
