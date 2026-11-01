# Resolves to firmware/, regardless of where the repo is cloned -- no
# hardcoded absolute path.
get_filename_component(TF_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)

idf_component_register(
    SRCS
        "main.c"
        "${TF_ROOT}/engine/src/scheduler.c"
        "${TF_ROOT}/engine/src/block_registry.c"
        "${TF_ROOT}/engine/src/tf_event_log.c"
        "${TF_ROOT}/protocol/src/tf_json.c"
        "${TF_ROOT}/protocol/src/tf_program_compiler.c"
        "${TF_ROOT}/protocol/src/tf_commands.c"
        "${TF_ROOT}/protocol/src/tf_input_test.c"
        "${TF_ROOT}/hal/esp32c3_poc/hal_esp32c3_poc.c"
    INCLUDE_DIRS
        "."
        "${TF_ROOT}/engine/include"
        "${TF_ROOT}/protocol/include"
        "${TF_ROOT}/hal/esp32c3_poc"
    REQUIRES
        esp_timer
        esp_driver_gpio
        esp_rom
)
