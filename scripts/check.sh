#!/bin/sh
# Host adapter tests. Run from any directory; extra arguments go to CMake.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build="$root/.work/host-build"
sh "$root/scripts/disk-check.sh" "$build"
sh "$root/scripts/fetch-sources.sh" rigel
# mmakefile.src needs its own list of Rigel's sources.
expected=$(sed -n '/^add_library(rigel$/,/^)/s/^ *\(src\/.*\)\.c$/\1/p' "$root/.work/rigel/CMakeLists.txt")
listed=$(sed -n 's/^ *\(src\/[^ ]*\).*/\1/p' "$root/deps/rigel-sources.mk")
if [ "$expected" != "$listed" ]; then
    echo "deps/rigel-sources.mk does not match the pinned Rigel" >&2
    exit 1
fi
python3 "$root/scripts/check-autodocs.py"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Debug "$@"
cmake --build "$build" --parallel 2
ctest --test-dir "$build" --output-on-failure
