#!/bin/sh
# Print the AROS pair to use: AROS_PAIR, the one from make setup, or aros-sdk's.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
if [ -n "${AROS_PAIR:-}" ]; then
    echo "$AROS_PAIR"
elif [ -d "$root/.work/pair" ]; then
    echo "$root/.work/pair"
else
    echo "${AROS_SDK_ROOT:-$HOME/aros-sdk}/hosted-x86_64/current"
fi
