#!/usr/bin/env bash
# Simule un programme .tfprog (exporté par l'éditeur) sur le moteur réel
# avec le HAL simulé. Aucun matériel nécessaire. Voir firmware/tools/simulate.c.
#   bash firmware/tools/simulate.sh "C:\chemin\programme.tfprog"
set -euo pipefail
cd "$(dirname "$0")/.."

if [ $# -ne 1 ]; then
    echo "usage: $0 <programme.tfprog>" >&2
    exit 2
fi

OUT=/tmp/triggerflow_simulate
gcc -std=c11 -Wall -Wextra -Wno-unused-parameter \
    -I engine/include -I hal/mock -I protocol/include \
    engine/src/scheduler.c \
    engine/src/block_registry.c \
    engine/src/tf_event_log.c \
    hal/mock/hal_mock.c \
    protocol/src/tf_json.c \
    protocol/src/tf_framing.c \
    protocol/src/tf_program_compiler.c \
    protocol/src/tf_commands.c \
    protocol/src/tf_input_test.c \
    protocol/src/tf_update.c \
    tools/simulate.c \
    -o "$OUT" -lm

"$OUT" "$1"
