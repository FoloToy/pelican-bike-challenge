#!/usr/bin/env bash
# Render the actual panel bytes to a 50 fps movie, including gear changes and pause.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
"${CC:-cc}" -O2 -std=c11 -Wall -Wextra -Werror -Imain -Icomponents/bsp/src \
    tools/preview_ride.c main/ride.c main/scene.c components/bsp/src/bsp_display_rounding.c \
    -o build/preview_ride
build/preview_ride 500 controls | ffmpeg -v error -y -f rawvideo -pix_fmt rgb565be -s 240x320 \
    -r 50 -i - -vf 'scale=720:960:flags=lanczos,format=yuv420p' -c:v libx264 -crf 15 \
    -movflags +faststart build/pelican-ride.mp4
