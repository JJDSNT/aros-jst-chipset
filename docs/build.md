# Building and testing

This guide covers environment preparation and builds. For asset preparation,
AROS installation and the effective demo commands, use the
[State of the Art example](../examples/state-of-the-art/README.md).
The [integration investigation](state-of-the-art-integration.md) explains the
prototype's behavior and current blocker.

## Requirements

All commands below run from the repository root on Linux. The host adapter uses
a C11 compiler, CMake 3.20+ and Git. Native builds and guest runs additionally
need:

- Python 3.11+ with `tarfile` extraction-filter support, `patch`, and a host
  C/C++ toolchain.
- A coherent hosted x86_64 AROS SDK/image pair, including compiler wrappers,
  `pair.json`, the reference guest, kernel and bootstrap; and a host `genmodule`.
- Linux user/mount namespaces and overlayfs, `xvfb-run` and Xauth for isolated
  hosted guests. A restrictive sandbox can prevent guest/display execution;
  run with host permissions that permit these facilities.
- Network access for the first pinned Rigel checkout. The demo additionally
  needs `lhasa`, `xdms` and network access to its original download sources.

The scripts currently require the central `~/aros-sdk` storage-preflight tool.
On the development workstation, follow its `POLICY.md`, `WORKFLOW.md` and
`WORKSPACES.md`, registering owned build/guest resources before using them.
Preflight runs before builds and guest tests; failed storage checks stop work.

## Qualified inputs and current path dependencies

The recorded hosted x86_64 environment is:

| Input | Identity or location |
| --- | --- |
| SDK/reference image | `~/aros-sdk/hosted-x86_64/2026-12-12-37ec9a91d0-image`; GCC 10.5, binutils 2.32 |
| AROS module | `37ec9a91d0019d6b86d0e383377b3b87d8c6763e`, pinned in [`deps/aros.rev`](../deps/aros.rev) |
| Moira submodule | `1efd69467ca13b27b2fb40febd5cb31dbecdea5f` |
| Rigel | `fba04250f5e9659709111aed3f2ae5eae6305971`, pinned in [`deps/rigel.rev`](../deps/rigel.rev) |
| Read-only AROS Git objects | `~/AROS-base-linux-x86_64-codex`, with Moira checked out at the pinned gitlink |
| Host generator | `~/aros-build-base-linux-x86_64-codex/bin/linux-x86_64/tools/genmodule` |

The exporter reads the pinned Git objects, irrespective of the AROS worktree's
current branch, and checks the Moira checkout revision. It exports only the
m68kemu module, applies the tracked patch inside this repository's ignored
workspace, and builds against the paired SDK. It does not run `make` in the
external tree, rebuild the OS/toolchain, or modify the reference image.

`--pair` and `--genmodule` select alternative paths for the combined native
driver. By default it resolves `~/aros-sdk/hosted-x86_64/current` once, retaining
that resolved version for the build/run. The paired compiler wrappers supply
their own SDK sysroot. Use the explicit versioned pair below to reproduce the
recorded checkpoint rather than assuming a later `current` is equivalent.

The standalone `scripts/build-m68kemu.py` and `scripts/prepare-m68kemu.py` accept
`--aros-source`; **the combined `check-aros.py` driver still uses the default
source path**. `AROS_SDK_ROOT` selects the storage-preflight root in the host
checker, combined driver and asset preparer; the standalone module builder
currently retains the default `~/aros-sdk` preflight path. Provision these
inputs before running elsewhere. An arbitrary clean AROS installation alone
is insufficient, and there is no automated clean-machine SDK bootstrap here.

Exact SDK, generator, kernel, bootstrap, source and artifact hashes are retained
in the [qualification manifests](../AI_context/evidence/README.md).

## Host adapter

```sh
./scripts/check.sh
```

This fetches the pinned, unmodified Rigel core into `.work/rigel`, builds under
`.work/build-codex/`, and runs eight adapter scenarios with the Linux compiler.
It needs no AROS SDK/image, ROM, JST binary, demo asset or additional CPU
emulator. Outputs are `libchipset.a`, `librigel.a` and `test_adapter`, rather
than an AROS resident library. CMake rejects the wrong Rigel revision or tracked
local changes. Rigel's CPU harness and submodules are not built.

To run a single retained scenario after storage preflight:

```sh
~/aros-sdk/tools/disk-check.sh .work/build-codex
ctest --test-dir .work/build-codex -R adapter_copper --output-on-failure
```

For memory instrumentation, reuse the same build:

```sh
./scripts/check.sh -DCHIPSET_SANITIZERS=ON
```

Both the adapter and Rigel are instrumented. LeakSanitizer requires an
environment without ptrace; the recorded ASan/UBSan/LSan run used normal host
permissions outside the managed sandbox. Pass `-DCHIPSET_SANITIZERS=OFF` to
return to an ordinary build. See the [adapter contract](adapter-experiment.md)
and [host validation record](../AI_context/evidence/adapter-host.md).

## Native provider and m68kemu

Build the provider and native tests, then run the native-only qualification:

```sh
python3 scripts/check-aros.py \
  --pair "$HOME/aros-sdk/hosted-x86_64/2026-12-12-37ec9a91d0-image" \
  --genmodule "$HOME/aros-build-base-linux-x86_64-codex/bin/linux-x86_64/tools/genmodule"
```

Add `--m68kemu` to compile the private module overlay, native launcher and
original 68k fixtures and include their integration checks. To build those
components **and** prepare the demo stage and run JST's loader-only check:

```sh
python3 scripts/check-aros.py \
  --pair "$HOME/aros-sdk/hosted-x86_64/2026-12-12-37ec9a91d0-image" \
  --genmodule "$HOME/aros-build-base-linux-x86_64-codex/bin/linux-x86_64/tools/genmodule" \
  --state-of-the-art
```

`--state-of-the-art` implies `--m68kemu`. This is the build used by the
[demo execution guide](../examples/state-of-the-art/README.md); it does not
attempt full audiovisual playback. The existing checkpoint passed 35 reports
in the native-only stage and, later, 52 integration reports plus the exact
JST/slave loader report. These stages overlap; see the
[evidence index](../AI_context/evidence/README.md) for scope and results.

### Outputs and guest isolation

Native build products stay in `.work/aros-codex/`. Useful locations are:

| Location below that directory | Contents |
| --- | --- |
| `build.log` | Combined build output |
| `stage-library/Libs/chipset.library` | Functional native provider |
| `stage-incompatible/Libs/chipset.library` | Negative-control library; do not install as the provider |
| `stage-clients/` | Native/static test clients |
| `m68kemu/` | Exported sources, generated includes, incremental objects, dependency hashes and compiler logs |
| `stage-m68kemu/Libs/m68kemu.library` | Patched emulator module |
| `stage-m68k-clients/` | `C/ChipsetRun`, integration client and generated 68k fixtures |
| `stage-demo/` | Downloaded/prepared demo installation when requested |

The driver publishes small immutable content-keyed stages, retaining the
current stage and its predecessor. Each test guest is an overlay over the
read-only reference image and selected stages, with its own writable upper
layer, 192 MiB RAM and an automatic Xvfb display. No full image is copied per
run, and no TAP or fixed host port/display is used. Native-only checks use
three guests; the m68kemu suite adds a reference control and the demo option
adds a loader guest. Overlays are unmounted on success or failure.

The printed `.work/aros-runs-codex/run-*` directory retains logs, upper layers
and manifests naming the layers. The driver checks expected reports, crash
messages and clean shutdown, with bounded execution. Build directories are
disposable; preserve evidence worth sharing under `AI_context/evidence/`.
No required source or patch-generation step depends on `/tmp`.

`--run-only` reuses artifacts only when SDK identity, input hashes and build
mode match. If it refuses, rerun without that option. The current input scan
also includes documentation under `examples/`, so adding/editing the example
README can invalidate a previously retained build even without a code change.

## Portability follow-up

Future improvements should expose the source/preflight paths consistently,
document or automate SDK/generator provisioning, and separate compilation
inputs from documentation in cache keys. These are reproducibility tasks, not
new architectural requirements. The immediate functional priority remains the
first complete State of the Art playback and clean return to AROS; this
documentation change does not implement those tooling improvements.
