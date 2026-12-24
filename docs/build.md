# Building and testing

There are three ways to use this repository. `make doctor` shows which of the
first two your machine is ready for, and `make help` lists every command.

| You want to | You need | Start with |
| --- | --- | --- |
| Work on the chipset adapter | Linux, Git, CMake 3.20+, a C/C++ compiler | `make test` |
| Test `chipset.library` and m68kemu inside AROS | The above and your own hosted linux-x86_64 AROS build | `make setup AROS_BUILD=dir`, `make check-aros` |
| Build inside an AROS source tree | An AROS source tree | [In an AROS source tree](#in-an-aros-source-tree) |

Everything is downloaded and built below `.work/`, which Git ignores.

## Adapter tests on Linux

```sh
make test
```

This downloads the pinned Rigel, builds the adapter and runs eight scenarios.
No AROS, ROM or demo is involved. For memory checks:

```sh
make test ARGS=-DCHIPSET_SANITIZERS=ON    # =OFF returns to the ordinary build
```

## Tests inside your AROS

On Debian or Ubuntu, the additional host tools are:

```sh
sudo apt install patch python3 xvfb xauth      # Python 3.11 or newer
sudo apt install lhasa xdms                    # only for "make demo"
```

Select your AROS build once, then run the tests:

```sh
make setup AROS_BUILD=/path/to/aros-build
make check-aros
```

`AROS_BUILD` is the directory where you ran AROS's `configure` for
`linux-x86_64`, after a complete `make`. The toolchain location is read from its
`config/make.cfg`. If that is not how your files are arranged, name them:

```sh
make setup AROS_CC=/path/to/x86_64-aros-gcc AROS_SDK=/path/to/AROS/Developer
```

`AROS_SDK` must be inside a bootable hosted image, because the tests boot it.
Your build is only read: every test starts AROS in a temporary overlay, on a
private Xvfb display. This needs unprivileged user namespaces. Ubuntu 24.04
restricts them; `make doctor` reports it as missing, and
`sudo sysctl kernel.apparmor_restrict_unprivileged_userns=0` allows them until
the next boot.

| Command | Does |
| --- | --- |
| `make library` | Builds `chipset.library`, `m68kemu.library` and `ChipsetRun`, and prints where they are |
| `make check-aros` | The above, then tests them in four AROS guests |
| `make demo` | The above, then prepares State of the Art and lets JST load it in `TEST` mode |
| `make playback` | Runs the full demo on a virtual display, traced, until the time limit |
| `make check-synth` | Sends a 68k program's MIDI through MIDIHub Synth, records it beside Paula, and [checks both](evidence/synth/README.md) |
| `make listen` | The same in a window and on your own sound output |
| `make watch` | Shows the full demo in [an AROS window](video-window.md) on your own X display, with [sound](sound.md), until you close it. `ARGS=--no-sound` leaves the sound out |

The first build takes a few minutes, most of it in m68kemu's CPU core. Later
builds compile only what changed. `make check-aros ARGS=--run-only` repeats the
tests without building. Loading `m68kemu.library` in a guest takes seconds, and
much longer on a busy machine: `GUEST_TIMEOUT=300 make check-aros` raises the
limit of 120 seconds per guest.

Logs of each run stay in the printed `.work/runs/run-*` directory. Build output is
in `.work/native/build.log`.

## AROS version

The patches in [`integration/m68kemu`](../integration/m68kemu) were made for one
AROS revision, recorded in their headers and in [`deps/aros.rev`](../deps/aros.rev):
`d02e9b6ff6` (upstream master, 2026-12-22).

`make check-aros` does not need your AROS to be at that revision. It fetches
m68kemu at the recorded revision and builds that one module against your SDK.
Any reasonably recent AROS should do; only `d02e9b6ff6` itself has been tested.

To move them to another revision, change all records together. The build stops if
they differ. `0001` adds the chipset provider. `0002` is an independent correction
to m68kemu for cache instructions, and `0003` another for low memory; delete each
when AROS no longer needs it, as its header explains.

## In an AROS source tree

`mmakefile.src` builds `chipset.library` and `C:ChipsetRun` with AROS's own build
system, in the way contrib software is built:

```sh
cd /path/to/AROS                                  # the source tree
mkdir -p contrib/emu
git clone https://github.com/JJDSNT/aros-jst-chipset contrib/emu/chipset
cd contrib/emu/chipset && make patch-aros AROS_SOURCE=/path/to/AROS

cd /path/to/aros-build
make contrib-emu-chipset                          # chipset.library and ChipsetRun
make kernel-m68kemu                               # the patched m68kemu.library
```

In a build directory where AROS has not been built completely, `kernel-m68kemu` stops with
`cannot find -latomic`: AROS does not state that dependency. Run `make linklibs-libatomic` first.
In a new worktree, initialise AROS's submodules, including the `translations` inside AHI.

The Rigel sources are fetched into AROS's ports directory, and its static library
stays in the private build directory. The targets exist for the processors m68kemu
supports (x86_64, aarch64 and riscv64); only x86_64 has been tested.

`make patch-aros` changes only `rom/m68kemu`. It tests the whole patch first and
leaves the tree untouched if any part does not apply, and it says when your
revision is not the recorded one. m68kemu belongs to AROS itself, so this part
cannot live in contrib.

## Pinned inputs

| Input | Pinned in |
| --- | --- |
| Rigel | [`deps/rigel.rev`](../deps/rigel.rev); its source list for mmake is [`deps/rigel-sources.mk`](../deps/rigel-sources.mk) |
| AROS m68kemu and `genmodule` | [`deps/aros.rev`](../deps/aros.rev) |
| Moira | The submodule revision of that AROS |
| JST and demo files | [`sources.lock.json`](../examples/state-of-the-art/sources.lock.json), with checksums |

`--aros-source`, `--genmodule` and `--pair` in `ARGS` replace the fetched AROS
source, the built `genmodule` and the selected AROS for one run.

On a workstation with an [aros-sdk](https://github.com/JJDSNT/aros-sdk) clone in
`~/aros-sdk` or `AROS_SDK_ROOT`, its `current` pair is used when nothing else is
selected, and its disk-space check runs before builds.
