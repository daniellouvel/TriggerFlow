#!/usr/bin/env bash
# Builds and runs the headless engine tests with a plain host gcc -- no
# ESP-IDF/CMake needed. See firmware/README.md.
set -euo pipefail
cd "$(dirname "$0")"

OUT=/tmp/triggerflow_engine_tests
gcc -std=c11 -Wall -Wextra -Wno-unused-parameter \
    -I ../engine/include -I ../hal/mock -I ../hal/esp32s3/test_generator -I ../protocol/include -I . \
    ../engine/src/scheduler.c \
    ../engine/src/block_registry.c \
    ../engine/src/tf_event_log.c \
    ../engine/src/tf_status_led.c \
    ../hal/mock/hal_mock.c \
    ../hal/esp32s3/test_generator/tg_core.c \
    ../protocol/src/tf_json.c \
    ../protocol/src/tf_framing.c \
    ../protocol/src/tf_program_compiler.c \
    ../protocol/src/tf_commands.c \
    ../protocol/src/tf_input_test.c \
    ../protocol/src/tf_http_guard.c \
    test_linear_sequence.c \
    test_parallel_branches.c \
    test_json.c \
    test_framing.c \
    test_program_compiler.c \
    test_commands.c \
    test_conditionals.c \
    test_safe_state.c \
    test_pause_resume.c \
    test_plan.c \
    test_resume_rearm.c \
    test_join_fold.c \
    test_io_and_log.c \
    test_pwm.c \
    test_variable.c \
    test_merge_join.c \
    test_valve_pulse.c \
    test_smart_plug.c \
    test_wait_fanout.c \
    test_pulse_wait.c \
    test_update.c \
    ../protocol/src/tf_update.c \
    test_logic_shortcircuit.c \
    test_timing_reference.c \
    test_input_test.c \
    test_chrono.c \
    test_loop_reentry.c \
    test_hardening.c \
    test_self_stop.c \
    test_http_guard.c \
    test_peek_log.c \
    test_status_led.c \
    test_test_generator.c \
    test_isr_shots.c \
    test_valve_limit.c \
    main.c \
    -o "$OUT" -lm

"$OUT"
