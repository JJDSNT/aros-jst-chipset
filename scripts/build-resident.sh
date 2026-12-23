#!/bin/sh
# Build private resident/provider clients against an already pinned native core.
set -eu
pair=$1
generator=$2
build=$3
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
compiler="$pair/bin/x86_64-aros-gcc"
generated="$build/native/generated"
includes="$build/native/include"
objects="$build/native/objects"
clients="$build/stage-clients/C"
libraries="$build/stage-library/Libs"
incompatible="$build/stage-incompatible/Libs"
flags="-O2 -std=gnu11 -fno-pic -fno-pie -Wa,-mrelax-relocations=no"

mkdir -p "$generated" "$objects" "$clients" "$libraries" "$incompatible" \
    "$includes/proto" "$includes/clib" "$includes/defines" "$includes/inline"
"$generator" -c "$root/native/chipset.conf" -d "$generated" writefiles chipset library
"$generator" -c "$root/native/chipset.conf" -d "$generated" writelibdefs chipset library
"$generator" -c "$root/native/chipset.conf" -d "$includes" writeincludes chipset library
for part in start end; do
    "$compiler" $flags -I"$includes" -I"$generated" -include chipset_libdefs.h \
        -c "$generated/chipset_$part.c" -o "$objects/$part.o"
done
for part in provider runtime; do
    "$compiler" $flags -Wall -Wextra -Werror -I"$root/include" -I"$root/.work/rigel/include" \
        -c "$root/native/$part.c" -o "$objects/$part.o"
done
"$compiler" -nostartfiles "$objects/start.o" "$objects/provider.o" "$objects/runtime.o" \
    "$objects/end.o" "$build/libchipset.a" "$build/rigel/librigel.a" \
    "$pair/guest/Developer/lib/libstdc.static.a" "$pair/guest/Developer/lib/libautoinit.a" \
    -Wl,-Map,"$build/native/chipset.map" -o "$libraries/chipset.library"
# Only the static archive may provide C functions; see native/runtime.c.
if grep -Eo 'lib(posixc|stdcio|stdc)(_rel)?\.a\([^)]*\)' "$build/native/chipset.map" | sort -u | grep .; then
    echo "chipset.library must not depend on a C runtime library" >&2
    exit 1
fi

"$compiler" $flags -Wall -Wextra -Werror -c "$root/tests/native/test_incompatible.c" \
    -o "$objects/incompatible.o"
"$compiler" -nostartfiles "$objects/start.o" "$objects/incompatible.o" "$objects/end.o" \
    "$pair/guest/Developer/lib/libautoinit.a" -o "$incompatible/chipset.library"

for part in activation adapter; do
    case "$part" in
        activation) source="$root/tests/native/test_activation.c" ;;
        adapter) source="$root/tests/test_adapter.c" ;;
    esac
    "$compiler" $flags -Wall -Wextra -Wpedantic -Werror -DCHIPSET_TEST_PROVIDER \
        -I"$root/include" -I"$root/.work/rigel/include" -I"$root/native" -I"$includes" \
        "$source" "$root/native/client.c" -o "$clients/chipset-$part-tests"
done
"$compiler" $flags -Wall -Wextra -Werror "$root/tests/native/run_tests.c" -o "$clients/chipset-run-tests"
cp "$build/test_adapter" "$clients/chipset-static-tests"
