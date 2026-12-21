# State of the Art — reference demo

This example uses **State of the Art (Spaceballs, 1992)** with the original
JST executable and WHDLoad slave. It is the first real workload for the optional
Rigel-backed `chipset.library` experiment on AROS m68kemu.

**Current result, 2026-12-21:** JST's loader `TEST` mode succeeds. Full execution
stops during video preparation, before entering the demo. No demo frames,
audio, F10 exit or complete restoration have been qualified. The following
procedure reproduces both the successful loader check and that blocker.

## Prerequisites

Follow [the build guide](../../docs/build.md) for the qualified hosted x86_64
SDK/image, module sources, generator, Linux host tools, storage preflight and
current workstation-path dependencies. Other architectures are unqualified;
the selected context currently requires the interpreter and rejects JIT/auto.

Asset preparation needs Python, `lhasa`, `xdms` and network access to the
original sources. The build driver can prepare the assets automatically.

## Original inputs and redistribution

| Component | Selected input |
| --- | --- |
| [JST](https://github.com/jotd666/jst) | 7.3, Git `14ef776af3eb8ae61c5c2817b6ab0b87f6f45685`; the pinned compatibility list contains this demo |
| [WHDLoad installation](https://www.whdload.de/demos/Spaceballs_StateOfTheArt.html) | `Spaceballs_StateOfTheArt.lha`; slave 1.3, 2013-10-09, 3,028 bytes, API 10 |
| [Authors' release archive](https://spaceballs.untergrund.net/releases.html) | `spb-sota.dms`, converted to raw `Disk.1` |

[`sources.lock.json`](sources.lock.json) records exact download URLs, sizes and
SHA-256 checksums for original and derived artifacts. The
[preparation record](../../AI_context/evidence/state-of-the-art-assets.json)
preserves provenance and inspected notices. The original JST executable's
version string has a placeholder date, so its Git revision/hash identifies
the selected build rather than an inferred release date.

JST's permission notice is retained with the executable. The supplied slave
source explicitly declares Public Domain; this is not a license for every
file in the installer. No blanket redistribution grant was established for
the demo or all installer contents. The preparer downloads assets locally;
none is incorporated in Git or relicensed by the project's MIT license.

The workload is OCS/ECS. The installer recommends 1 MiB Chip RAM and 512 KiB
additional memory. The slave header itself declares `0xfc000` bytes of base
memory and `0x1000` bytes of expansion memory, flags Disk/NoError/EmulTrap,
and F10 (raw `0x59`) as the exit key. These declarations differ from a
qualification of the whole demo under this integration.

## Prepare the installation

Run from the repository root:

```sh
python3 examples/state-of-the-art/prepare.py
```

The preparer checks every pinned size/hash, extracts the slave and its source
with `lhasa pq`, and unpacks the authors' DMS with xDMS. Use `lhasa` explicitly:
the workstation's Java `lha` command prepends a banner to member output.

The original DIC installer expects a **raw 901,120-byte `Disk.1`**. This disk
is not an AmigaDOS filesystem to extract. Its identification block matches
the slave's normal version: CRC-16/ARC `0x5901` over bytes `0x400..0x5ff`.
No disk patch is needed for that identification.

Default ready tree:

```text
.work/aros-codex/state-of-the-art/ready/
  C/JST
  C/JST.LICENSE.txt
  Demos/StateOfTheArt/StateOfTheArt.Slave
  Demos/StateOfTheArt/Disk.1
  Demos/StateOfTheArt/JST-compatibility.txt
  provenance.json
```

`--output /path/to/ready` changes the ready-tree destination. Download cache
and inspected `stateoftheart.asm` remain under the ignored
`.work/aros-codex/state-of-the-art/` workspace. Everything can be recreated
from the tracked preparer and lock; no required input depends on `/tmp`.

## Build and run the loader check

Using the environment prepared in [the build guide](../../docs/build.md), run:

```sh
python3 scripts/check-aros.py --state-of-the-art
```

For the recorded checkpoint, use the explicit versioned `--pair` and
`--genmodule` arguments shown in that guide. The driver builds the provider,
patched m68kemu, launcher and fixtures, prepares assets into
`.work/aros-codex/stage-demo/`, and installs them in isolated guest layers.
The standalone preparation above is optional when using this combined command.

The recorded run passed 52 independent integration report groups plus one
exact JST/slave loader report, across five fresh guests. Reports and exact
input hashes are in the
[loader qualification record](../../AI_context/evidence/m68kemu-jst-load/README.md).
This does not establish successful slave takeover or audiovisual execution.

## Installation and commands inside AROS

For interactive investigation, install the same build outputs in a disposable
copy/overlay of the matching image **before boot**. Replacing a file does not
replace an already resident emulator. The automated harness stages:

| Output below `.work/aros-codex/` | AROS destination |
| --- | --- |
| `stage-library/Libs/chipset.library` | `LIBS:chipset.library` |
| `stage-m68kemu/Libs/m68kemu.library` | `LIBS:m68kemu.library` |
| `stage-m68k-clients/C/ChipsetRun` | `C:ChipsetRun` |
| `stage-demo/C/JST` and `JST.LICENSE.txt` | `C:` |
| `stage-demo/Demos/StateOfTheArt/` | `SYS:Demos/StateOfTheArt/` |

Use writable `ENV:` and `T:` assignments. The isolated harness assigns both
to `RAM:` and sets a 1 MiB Shell stack. In an AROS Shell:

```text
CD SYS:Demos/StateOfTheArt
C:ChipsetRun C:JST StateOfTheArt.Slave TEST
```

Expected loader-only output:

```text
StateOfTheArt HD loader (WHDLoad)
JST Using WHDLoad emulation interface
Test mode, exiting
CHIPSET RUN result=0
```

`ChipsetRun` is the current **explicit opt-in**. It requests Rigel and the
interpreter through its own local variables, checks the emulator's private
capability vector and invokes the unchanged 68k executable through native DOS.
It does not change the invoking Shell's variables or select by executable name.
Installing the library, or running plain `JST ...` without explicit selection,
does not switch the default backend. Failed explicit requests report errors
without silent fallback. The launcher/interface remains experimental.

## Reproduce the full-execution blocker

After the loader build, run from the host repository root:

```sh
python3 scripts/check-aros.py --run-only --playback
```

Supply the same `--pair`/`--genmodule` arguments if the build used explicit
paths. If input hashes or build mode differ, omit `--run-only`; this also
applies to retained builds predating this example README.

Playback mode runs only a bounded full attempt, with guest-local tracing
enabled. Its effective AROS command is:

```text
C:ChipsetRun C:JST StateOfTheArt.Slave
```

**Expected at this checkpoint: nonzero harness exit after a 45-second timeout.**
The printed run directory contains `demo-full/boot.log` and
`demo-full/upper/sota-full.log`. The last calls are `LoadView(NULL)` and two
`WaitTOF` calls, followed by JST's wait for the shadow `GfxBase->ActiView` to
become NULL. See the [technical diagnosis and next experiments](../../docs/state-of-the-art-integration.md#immediate-blocker-native-versus-guest-graphics-state)
and [preserved trace/startup/manifests](../../AI_context/evidence/state-of-the-art-video-blocker/README.md).

The harness terminates its own guest/display process group and unmounts the
overlay after the timeout. That forced stop is not a successful demo exit or
a restoration test. Even a future `OBSERVED` marker only records command return;
it does not qualify frames or audio.

## Exit and remaining qualification

The slave's intended exit key is **F10**. Its input path is not validated here
and cannot be relied on to escape the current setup loop. Use the bounded
harness for the recorded failure; interactive guest execution may need to be
stopped externally.

Independent fixtures validate narrower MMIO, Chip RAM, Copper, Blitter and
IRQ boundaries. They do not establish that the demo exercises those paths
correctly. Rigel frame presentation, native audio output, CIA/input routing,
blocking-wait scheduling, full takeover, clean restoration and repeatability
remain unfinished or unqualified. The
[integration qualification matrix](../../docs/state-of-the-art-integration.md#qualification-scope)
keeps those distinctions explicit. The goal remains complete audiovisual
playback with the original JST and a clean return to the running AROS host.
