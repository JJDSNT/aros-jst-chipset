# Host adapter validation — 2026-12-21

## Inputs

- Project: `aros-jst-chipset`, branch `codex/rigel-adapter`.
- Rigel: `fba04250f5e9659709111aed3f2ae5eae6305971`, private checkout in
  `.work/rigel`, unchanged tracked source, no submodules initialized.
- Host compiler: GNU C 13.3.0, Linux x86_64; C11 with extensions disabled.
- Adapter and fixture compilation: `-Wall -Wextra -Wpedantic -Werror`.
- Rigel configuration: core only, ECS/PAL; stdio logging, environment trace
  knobs, hosted RTC and SIMD disabled. Standard library allocation enabled.
- Fixtures: host-owned unaligned byte arrays with guards; 512 KiB or 1 MiB;
  original Copper list and blitter source data, no ROM/game/JST binary.

## Ordinary build and tests

Command from repository root:

```sh
./scripts/check.sh
```

The central storage preflight passed before building and before running tests.
The build produced the Rigel core, adapter and executable without diagnostics.

```text
adapter_default    Passed
adapter_selection  Passed
adapter_mmio       Passed
adapter_irq        Passed
adapter_blitter    Passed
adapter_copper     Passed
adapter_timing     Passed
adapter_lifecycle  Passed
100% tests passed, 0 tests failed out of 8
Total Test time (real) = 0.07 sec
```

## Instrumented build and tests

Command, reusing the same build:

```sh
./scripts/check.sh -DCHIPSET_SANITIZERS=ON
```

Rigel, adapter and fixtures compiled with
`-fsanitize=address,undefined -fno-omit-frame-pointer`. The managed sandbox's
ptrace prevented LeakSanitizer from running: all processes exited with
`LeakSanitizer does not work under ptrace`. This was an instrumentation environment
failure, not a functional result. With permission, the storage preflight and
CTest were rerun outside that sandbox against the same instrumented binaries:

```sh
~/aros-sdk/tools/disk-check.sh .work/build-codex
ctest --test-dir .work/build-codex --output-on-failure
```

All eight tests passed in 0.20 seconds, with no AddressSanitizer,
UndefinedBehaviorSanitizer or LeakSanitizer diagnostic. Leak detection remained
enabled. The retained build has `CHIPSET_SANITIZERS=ON`; use
`./scripts/check.sh -DCHIPSET_SANITIZERS=OFF` for an ordinary build.

## Other checks

- `sh -n scripts/check.sh`: passed.
- `git diff --check`: passed.
- No `JST_`, `Jst` or `jst_` identifiers in adapter headers/source/tests or CMake.

## What this establishes

The real Rigel core can consume host-owned memory through this adapter, perform
Copper reads and blitter writes, and report IRQ state changes and DMA write
notifications to the host fixtures. Explicit selection and independent context
state work at this private adapter boundary.

This is host validation only. It establishes neither an AROS build/run nor
m68kemu integration, JIT invalidation correctness, CPU/chipset scheduling fidelity,
native graphics/audio coherence, an unmodified JST launch or slave compatibility.
