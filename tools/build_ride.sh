#!/usr/bin/env bash
# Use a subshell-scoped ESP-IDF activation and the shared project gate.
set -e
cd "$(dirname "$0")/.."
if ! command -v idf.py >/dev/null || [[ "$(idf.py --version)" != "ESP-IDF v5.5.3" ]]; then
    root="${AI_PASSPORT_IDF_ROOT:-$HOME/esp/esp-idf-v5.5.3}"
    if [[ ! -f "$root/export.sh" ]]; then
        echo "Set AI_PASSPORT_IDF_ROOT to an ESP-IDF v5.5.3 checkout." >&2
        exit 1
    fi
    source "$root/export.sh"
fi
if [[ "$(idf.py --version)" != "ESP-IDF v5.5.3" ]]; then
    echo "Pelican Ride requires ESP-IDF v5.5.3." >&2
    exit 1
fi
exec ./tools/validate.sh "$@"
