#!/usr/bin/env bash
# Builds tf_validate with a plain host gcc -- no ESP-IDF/CMake needed, same
# approach as tests/run.sh. See firmware/README.md and tools/tf_validate.c.
set -euo pipefail
cd "$(dirname "$0")"

OUT=/tmp/tf_validate
gcc -std=c11 -Wall -Wextra -Wno-unused-parameter \
    -I ../engine/include -I ../hal/mock -I ../protocol/include \
    ../engine/src/scheduler.c \
    ../engine/src/block_registry.c \
    ../engine/src/tf_event_log.c \
    ../hal/mock/hal_mock.c \
    ../protocol/src/tf_json.c \
    ../protocol/src/tf_program_compiler.c \
    tf_validate.c \
    -o "$OUT"

exec "$OUT" "$@"
