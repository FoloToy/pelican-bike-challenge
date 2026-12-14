#!/usr/bin/env bash
# Render both language variants directly from the host-tested RGB565 bands.
set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:-build/settings}"
mkdir -p "$out"
tmp="$(mktemp -d)"
cleanup() {
    for file in "$tmp/check" "$tmp/screens"; do
        if [[ -f $file ]]; then unlink "$file"; fi
    done
    rmdir "$tmp"
}
trap cleanup EXIT
for language in zh en; do
    english=0
    if [[ $language == en ]]; then english=1; fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Imain -DSETTINGS_EN="$english" \
        tests/test_settings_view.c main/settings_view.c -o "$tmp/check"
    "$tmp/check" --preview >"$tmp/screens"
    ffmpeg -hide_banner -loglevel error -y -f rawvideo -pix_fmt rgb565be -s 240x320 \
        -i "$tmp/screens" -vf 'tile=4x1:padding=6:color=0x26314a' -frames:v 1 "$out/$language.png"
done
