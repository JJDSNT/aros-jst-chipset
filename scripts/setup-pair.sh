#!/bin/sh
# Select an existing hosted linux-x86_64 AROS build. That build is only read.
#   AROS_BUILD         AROS build directory, or both of:
#   AROS_CC, AROS_SDK  its x86_64-aros-gcc, and the matching .../AROS/Developer
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
fail() { echo "setup: $1" >&2; exit 1; }

[ -n "${AROS_BUILD:-}${AROS_CC:-}${AROS_SDK:-}" ] || {
    echo "Usage: make setup AROS_BUILD=dir" >&2
    echo "       make setup AROS_CC=.../x86_64-aros-gcc AROS_SDK=.../AROS/Developer" >&2
    exit 2
}
if [ -n "${AROS_BUILD:-}" ]; then
    AROS_SDK=${AROS_SDK:-$AROS_BUILD/bin/linux-x86_64/AROS/Developer}
    # AROS's configure records where the cross toolchain is installed.
    AROS_CC=${AROS_CC:-$(sed -n 's/^CROSSTOOLSDIR[[:space:]]*:=[[:space:]]*//p' \
        "$AROS_BUILD/config/make.cfg" 2>/dev/null | head -n 1)/x86_64-aros-gcc}
fi
[ -d "${AROS_SDK:-}" ] || fail "AROS_SDK '${AROS_SDK:-}' is not a directory"
[ -n "${AROS_CC:-}" ] || fail "AROS_CC is not set"
guest=$(CDPATH= cd -- "$AROS_SDK/.." && pwd)
found=$(command -v "$AROS_CC") || fail "compiler '$AROS_CC' not found; pass AROS_CC"
tools=$(CDPATH= cd -- "$(dirname -- "$found")" && pwd)

for file in boot/linux/AROSBootstrap boot/linux/AROSBootstrap.conf boot/linux/kernel Developer/lib/libautoinit.a; do
    [ -f "$guest/$file" ] || fail "$guest/$file is missing; is this a complete hosted linux-x86_64 build?"
done
for tool in gcc g++ ar ranlib; do
    [ -x "$tools/x86_64-aros-$tool" ] || fail "$tools/x86_64-aros-$tool is missing"
done

pair="$root/.work/pair"
rm -rf "$pair" "$root/.work/native"   # both are generated; objects belong to the old pair
mkdir -p "$pair/bin"
ln -s "$guest" "$pair/guest"
for tool in ar ranlib; do
    ln -s "$tools/x86_64-aros-$tool" "$pair/bin/x86_64-aros-$tool"
done
for tool in gcc g++; do
    printf '#!/bin/sh\nexec "%s" --sysroot="%s" "$@"\n' \
        "$tools/x86_64-aros-$tool" "$guest/Developer" > "$pair/bin/x86_64-aros-$tool"
    chmod +x "$pair/bin/x86_64-aros-$tool"
done
echo "Image:     $guest"
echo "Toolchain: $tools"
echo "Ready. Next: make check-aros"
