#!/bin/sh
# Report which parts of the project this machine can run. Changes nothing.
set -u
pair=$(sh "$(dirname -- "$0")/pair.sh")
missing=0

have() {  # have LABEL COMMAND...
    label=$1; shift
    if "$@" >/dev/null 2>&1; then
        echo "  ok       $label"
    else
        echo "  MISSING  $label"
        missing=1
    fi
}
tool() { have "$1" command -v "$1"; }
level() { echo; echo "$1"; missing=0; }
result() { if [ "$missing" -eq 0 ]; then echo "  => ready"; else echo "  => not ready"; fi; }

echo "What this machine can run:"
level "make test - chipset adapter tests on Linux"
tool git; tool cmake; tool make
have "C compiler" sh -c 'command -v cc'
have "C++ compiler" sh -c 'command -v c++'
result
host=$missing

level "make check-aros - chipset.library and m68kemu inside hosted AROS"
have "Linux x86_64" sh -c '[ "$(uname -sm)" = "Linux x86_64" ]'
have "Python 3.11+" python3 -c 'import sys; sys.exit(sys.version_info < (3, 11))'
tool patch; tool xvfb-run; tool xauth
have "unprivileged user and mount namespaces" unshare -Urm true
have "AROS toolchain ($pair/bin)" test -x "$pair/bin/x86_64-aros-gcc"
have "AROS image ($pair/guest)" test -f "$pair/guest/boot/linux/AROSBootstrap"
[ "$missing" -eq 0 ] || echo "  hint: make setup AROS_BUILD=dir uses your own hosted x86_64 AROS build"
result
native=$missing

level "make demo - JST loads the State of the Art slave (also needs all of the above)"
tool lhasa; tool xdms
[ "$native" -eq 0 ] || missing=1
result

echo
echo "Installation help: docs/build.md"
exit "$host"
