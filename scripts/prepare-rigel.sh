#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
revision=$(cat "$root/deps/rigel.rev")
source="$root/.work/rigel"
if [ ! -e "$source" ]; then
    mkdir -p "$root/.work"
    git init -q "$source"
    git -C "$source" remote add origin https://github.com/JJDSNT/rigel.git
fi
if ! git -C "$source" rev-parse --verify HEAD >/dev/null 2>&1; then
    git -C "$source" fetch --depth 1 origin "$revision"
    git -C "$source" checkout --detach "$revision"
fi
