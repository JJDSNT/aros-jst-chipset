#!/bin/sh
# Fetch pinned public sources into .work/. Usage: fetch-sources.sh rigel|aros|midihub
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
work="$root/.work"

# checkout URL REVISION DIRECTORY [SPARSE_PATH...]
checkout() {
    url=$1; revision=$2; directory=$3
    shift 3
    if [ -e "$directory/.git" ] &&
       [ "$(git -C "$directory" rev-parse --verify -q HEAD || true)" = "$revision" ]; then
        return
    fi
    echo "Fetching $url at $revision"
    [ -e "$directory/.git" ] || git init -q "$directory"
    git -C "$directory" remote get-url origin >/dev/null 2>&1 ||
        git -C "$directory" remote add origin "$url"
    if [ "$#" -gt 0 ]; then
        # AROS is large: download only the listed directories.
        git -C "$directory" sparse-checkout set "$@"
        git -C "$directory" fetch -q --depth 1 --filter=blob:none origin "$revision"
    else
        git -C "$directory" fetch -q --depth 1 origin "$revision"
    fi
    git -C "$directory" -c advice.detachedHead=false checkout -q --detach "$revision"
}

mkdir -p "$work"
case "${1:-}" in
    rigel)
        checkout https://github.com/JJDSNT/rigel.git "$(cat "$root/deps/rigel.rev")" "$work/rigel"
        ;;
    aros)
        source="$work/aros-source"
        revision=$(cat "$root/deps/aros.rev")
        checkout https://github.com/aros-development-team/AROS.git "$revision" "$source" \
            rom/m68kemu tools/genmodule
        moira=$(git -C "$source" rev-parse "$revision:rom/m68kemu/Moira")
        checkout https://github.com/dirkwhoffmann/Moira.git "$moira" "$source/rom/m68kemu/Moira" Moira
        # genmodule is AROS's host tool that generates library glue code.
        mkdir -p "$work/tools"
        if [ "$(cat "$work/tools/genmodule.rev" 2>/dev/null || true)" != "$revision" ]; then
            make -s -B -C "$source/tools/genmodule" TOP="$source" SRCDIR="$source" GENMODULE="$work/tools/genmodule" \
                HOST_CC="${CC:-cc}" HOST_CFLAGS=-O2
            echo "$revision" > "$work/tools/genmodule.rev"
        fi
        ;;
    midihub)
        # Only for scripts/check-synth.py: the synthesizer, its engine and a General MIDI bank.
        source="$work/midihub"
        checkout https://github.com/JJDSNT/aros-midihub.git "$(cat "$root/deps/midihub.rev")" "$source" \
            src include ports/aros
        checkout https://github.com/schellingb/TinySoundFont.git \
            "$(git -C "$source" rev-parse HEAD:third_party/TinySoundFont)" "$source/third_party/TinySoundFont"
        checkout https://github.com/mrbumpy409/GeneralUser-GS.git \
            "$(git -C "$source" rev-parse HEAD:soundfonts/GeneralUser-GS)" "$source/soundfonts/GeneralUser-GS" documentation
        ;;
    *)
        echo "Usage: $0 rigel|aros|midihub" >&2
        exit 2
        ;;
esac
