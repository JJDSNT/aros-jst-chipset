#!/bin/sh
# Run from any directory. External source and build products stay private.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build="$root/.work/build-codex"
disk_check="${AROS_SDK_ROOT:-$HOME/aros-sdk}/tools/disk-check.sh"
if [ ! -x "$disk_check" ]; then
    echo "Missing AROS storage preflight: $disk_check" >&2
    exit 1
fi
"$disk_check" "$build"
sh "$root/scripts/prepare-rigel.sh"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug "$@"
cmake --build "$build" --parallel 2
"$disk_check" "$build"
ctest --test-dir "$build" --output-on-failure
