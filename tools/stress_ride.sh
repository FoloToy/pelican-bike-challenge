#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O2 -g -fsanitize=address,undefined \
    -fno-sanitize-recover=all -Imain -Icomponents/bsp/src \
    tests/test_scene.c main/scene.c main/ride.c components/bsp/src/bsp_display_rounding.c \
    -o build/test_scene
build/test_scene --stress
