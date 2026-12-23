#!/bin/sh
# Storage preflight. Workstations with an aros-sdk clone must pass its policy
# check; elsewhere there is no such policy and the check is skipped.
set -eu
sdk="${AROS_SDK_ROOT:-$HOME/aros-sdk}"
check="$sdk/tools/disk-check.sh"
if [ -x "$check" ]; then
    exec "$check" "$@"
fi
if [ -n "${AROS_SDK_ROOT:-}" ] || [ -d "$sdk" ]; then
    echo "Missing AROS storage preflight: $check" >&2
    exit 1
fi
