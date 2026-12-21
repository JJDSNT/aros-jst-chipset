# AROS JST Chipset

**Research initiative exploring richer classic Amiga chipset emulation within AROS's existing m68kemu environment, with JST and WHDLoad slaves as the reference use case.**

## Intent

AROS already provides a native environment for executing classic 68k applications on supported non-m68k architectures through `m68kemu.library`, with optional acceleration through `m68kjit.library`. Applications that access classic Amiga hardware directly may need more complete chipset behavior than this environment currently provides.

[Rigel](https://github.com/JJDSNT/rigel) is an independently developed, portable chipset emulation core. [JST](https://github.com/jotd666/jst) offers a concrete way to explore the gap: it loads JST/WHDLoad slaves and supports software that interacts directly with the classic machine.

The desired outcome is to understand whether, and how, these projects can converge so that JST and suitable classic games or demos can execute inside AROS while the native operating system remains operational. Broader classic hardware compatibility is the underlying motivation; JST is the reference consumer, not the exclusive beneficiary or necessarily a component to be migrated.

## Intended user experience and initial scope

The intended deployment is a native AROS `LIBS:chipset.library` backed by Rigel, together with the original 68k JST executable installed in `C:`. The user should ideally be able to launch JST normally through m68kemu (for example, `JST SLAVE=Game.slave DATA=Data`) without the legacy application needing to know about or open the native chipset library.

For the initial investigation, JST (including the slave executing in its guest context) is the only intended consumer of Rigel's chipset backend. Other 68k applications retain m68kemu's existing chipset behavior, even when the new library is installed. Broad hardware compatibility remains a longer-term motivation, not a reason to switch the default for all programs now.

Activation of `chipset.library` must be explicit for the selected m68kemu guest context. Installing the library or recognizing an executable name must not activate it. Contexts without opt-in retain the existing chipset backend, and a failed explicit request must report an error without silently falling back. The prototype supplies this choice through the native `ChipsetRun` launcher described below. The final public launch/configuration interface remains open.

## Research hypothesis

One promising possibility is to package the portable Rigel core as an optional native AROS runtime library:

- `chipset.library` is now the author's preferred outward-facing AROS library name, with Rigel as the implementation candidate.
- `rigel.library` remains an alternative if a generic chipset library is not justified.

A shared library appears consistent with m68kemu's existing optional execution-engine architecture. Static integration, an alternative abstraction, and incremental reuse of Rigel components remain legitimate alternatives. The form, name, ABI, ownership model and integration point have not been decided.

The central environment under investigation is AROS **m68kemu/m68kjit**, rather than Bellatrix or an Emu68-hosted system. No separate guest operating system, new CPU emulator, new VM runtime, or native port of JST is assumed to be necessary.

## Research scope

The question is how best to obtain the intended behavior with the existing projects, including:

- The boundaries of m68kemu's current chipset implementation and its interaction with native AROS services.
- Rigel's suitability as a reusable chipset provider, including memory, MMIO, DMA, timing, interrupts, video, audio and input.
- JST's expectations during ordinary OS interaction and machine takeover, including returning to AROS cleanly.
- The trade-offs of shared and static integration, and the shapes of any contracts needed between components.
- Compatibility, performance, portability and the evidence needed to evaluate candidate approaches.

A successful early demonstration might be an original JST executable running through m68kemu, followed by a deliberately modest, lawfully available slave that exercises meaningful chipset behavior. More direct chipset fixtures or a different intermediate proof may provide a better first experiment. Full OCS/ECS/AGA fidelity and broad WHDLoad compatibility are longer-term aspirations, not claimed capabilities.

## Related projects

| Project | Relevance |
| --- | --- |
| [AROS — m68kemu](https://github.com/aros-development-team/AROS/tree/master/rom/m68kemu) | Existing 68k execution environment, native API bridging and guest memory/context management. |
| [AROS — m68kjit](https://github.com/aros-development-team/AROS/tree/master/workbench/libs/m68kjit) | Optional execution engine and an existing example of modular library integration. |
| [Rigel](https://github.com/JJDSNT/rigel) | Portable classic Amiga chipset emulation core and candidate provider. |
| [JST](https://github.com/jotd666/jst) | Reference workload for JST/WHDLoad slave execution and takeover behavior. |

## Repository status

The implementation includes a private C adapter around Rigel, an experimental native AROS `chipset.library`, and a patch connecting it to the existing m68kemu interpreter. The original JST and State of the Art slave now load and return successfully in JST's `TEST` mode. **Full demo playback is blocked during video preparation, before entering the demo; no demo frames or audio have been qualified.**

Run the host integration tests with CMake, a C11 compiler and Git installed:

```sh
./scripts/check.sh
```

The script checks storage using `~/aros-sdk/tools/disk-check.sh`, fetches the revision in [`deps/rigel.rev`](deps/rigel.rev) into an ignored private checkout, builds the core and adapter, and runs eight scenarios, including Copper and blitter DMA. No ROM, game, JST binary or additional CPU emulator is needed. See [the experiment and its limits](docs/adapter-experiment.md) for the contract, reproducibility and next integration boundary.

The native follow-up compiles and runs the adapter and the resident library in isolated hosted x86_64 AROS guests:

```sh
python3 scripts/check-aros.py
```

It passed 35 checks covering explicit activation, an absent/incompatible provider, selected and unselected contexts, the eight adapter scenarios through the library, and expunge/reload. See [the native experiment](docs/native-experiment.md) for requirements and [the validation record](AI_context/evidence/adapter-aros.md) for evidence.

The subsequent m68kemu experiment passed **52 integration report groups**, plus the exact JST/slave `TEST` run, for **53 passing reports** in five fresh AROS guests. They cover real 68k RunFile/RunHunk execution, shared Chip RAM blitter DMA, Copper, guest interrupt handling/RTE, argument bridging, explicit selection and rejection paths. [Captured results and source hashes](AI_context/evidence/m68kemu-jst-load/manifest.json) distinguish this from a playback qualification.

All m68kemu changes are kept in [a pinned module patch](integration/m68kemu/0001-explicit-chipset-provider.patch) and adjacent provider files. No related upstream repository was modified or submitted to. Rigel and demo binaries are downloaded/build inputs, not vendored files. The [research brief](docs/research-brief.md) records the initial questions; [the continuation notes](docs/state-of-the-art-integration.md) describe the current implementation and remaining work.

## Running the First Demo — State of the Art

**Checkpoint: 2026-12-21.** This procedure reproduces the successful loader test and the current full-execution blocker. It does not yet produce a working audiovisual demonstration. The qualified target is hosted **x86_64 AROS** with the interpreter; other architectures and selected-context JIT execution are unqualified.

### Prerequisites and pinned inputs

Use Linux with Python 3.11+ (including `tarfile` extraction filters), CMake 3.20+, Git, `patch`, a host C/C++ toolchain, `lhasa`, `xdms`, `xvfb-run`/Xauth and user/mount namespaces supporting overlayfs. Downloads require network access. The scripts also require the central `~/aros-sdk` policy, storage-preflight tool and a qualified hosted x86_64 SDK/image pair. On this workstation, follow its `POLICY.md`, `WORKFLOW.md` and `WORKSPACES.md` before builds or guest runs.

The recorded environment uses:

| Input | Pinned identity |
| --- | --- |
| SDK, reference kernel and guest | `~/aros-sdk/hosted-x86_64/2026-12-12-37ec9a91d0-image` (GCC 10.5, binutils 2.32) |
| AROS m68kemu module | `37ec9a91d0019d6b86d0e383377b3b87d8c6763e` — [`deps/aros.rev`](deps/aros.rev) |
| Moira submodule | `1efd69467ca13b27b2fb40febd5cb31dbecdea5f` |
| Rigel | `fba04250f5e9659709111aed3f2ae5eae6305971` — [`deps/rigel.rev`](deps/rigel.rev) |
| JST | 7.3, Git `14ef776af3eb8ae61c5c2817b6ab0b87f6f45685` |
| WHDLoad slave | 1.3, 2013-10-09; API 10; 3,028 bytes; F10 exit key |

The driver currently expects the read-only AROS Git objects at `~/AROS-base-linux-x86_64-codex`, with Moira checked out at the pinned submodule revision, and host `genmodule` at `~/aros-build-base-linux-x86_64-codex/bin/linux-x86_64/tools/genmodule`. It exports only the module into this project's ignored workspace and builds against the paired SDK; it does not build another OS or change those external trees. `--pair` and `--genmodule` override the SDK and generator paths. The standalone module builder also accepts `--aros-source`; the combined test driver currently uses the default source path. These workstation dependencies must be provisioned before reproducing elsewhere: an arbitrary clean AROS installation alone is insufficient today.

### Prepare and build

From the repository root, obtain the original assets without adding them to Git:

```sh
python3 examples/state-of-the-art/prepare.py
```

The preparer verifies sizes and SHA-256 values from [`sources.lock.json`](examples/state-of-the-art/sources.lock.json), extracts the slave with `lhasa pq`, and unpacks the authors' DMS with xDMS. The original installer expects a raw **901,120-byte `Disk.1`**, not files extracted from an AmigaDOS filesystem. Its identification block matches the slave's normal-version CRC. The default ready tree is:

```text
.work/aros-codex/state-of-the-art/ready/
  C/JST
  C/JST.LICENSE.txt
  Demos/StateOfTheArt/StateOfTheArt.Slave
  Demos/StateOfTheArt/Disk.1
  provenance.json
```

The pinned sources are [JST](https://github.com/jotd666/jst), the [WHDLoad installer](https://www.whdload.de/demos/Spaceballs_StateOfTheArt.html), and the [authors' release archive](https://spaceballs.untergrund.net/releases.html). JST's permission notice is retained; the supplied slave source declares Public Domain. No blanket redistribution grant was established for the demo or all installer contents, so downloaded assets stay outside Git. [The preparation record](AI_context/evidence/state-of-the-art-assets.json) preserves the inspected provenance and checksums. Project MIT licensing does not relicense these inputs.

Build the native provider, launcher and private m68kemu module, prepare the demo stage, and run the regression and loader checks:

```sh
python3 scripts/check-aros.py \
  --pair "$HOME/aros-sdk/hosted-x86_64/2026-12-12-37ec9a91d0-image" \
  --genmodule "$HOME/aros-build-base-linux-x86_64-codex/bin/linux-x86_64/tools/genmodule" \
  --state-of-the-art
```

This incrementally builds under `.work/aros-codex/` and runs isolated overlay guests over the read-only reference image, using automatic Xvfb displays and 192 MiB guest RAM. Run with host permissions that permit namespaces and the hosted display; a restrictive execution sandbox may prevent this. Storage preflight runs before builds/tests. Logs and manifests go to the printed `.work/aros-runs-codex/run-*` directory. No required source, preparation step or patch generator lives in `/tmp`.

### AROS setup and effective commands

The harness installs the following files into private guest layers. To investigate interactively, place the same outputs in a disposable copy/overlay of the matching AROS image **before boot**, rather than replacing a live resident emulator:

| Build output | AROS destination |
| --- | --- |
| `.work/aros-codex/stage-library/Libs/chipset.library` | `LIBS:chipset.library` |
| `.work/aros-codex/stage-m68kemu/Libs/m68kemu.library` | `LIBS:m68kemu.library` |
| `.work/aros-codex/stage-m68k-clients/C/ChipsetRun` | `C:ChipsetRun` |
| `.work/aros-codex/stage-demo/C/JST` and `JST.LICENSE.txt` | `C:` |
| `.work/aros-codex/stage-demo/Demos/StateOfTheArt/` | `SYS:Demos/StateOfTheArt/` |

Use the normal writable `ENV:` and `T:` assignments. The isolated harness assigns both to `RAM:` and sets a 1 MiB Shell stack. In an AROS Shell:

```text
CD SYS:Demos/StateOfTheArt
C:ChipsetRun C:JST StateOfTheArt.Slave TEST
```

Expected loader-only result:

```text
StateOfTheArt HD loader (WHDLoad)
JST Using WHDLoad emulation interface
Test mode, exiting
CHIPSET RUN result=0
```

`ChipsetRun` explicitly requests Rigel and the interpreter through its own local variables, checks the patched emulator's capability vector, and uses native DOS `LoadSeg`/`RunCommand` to preserve 68k argument handling. It does not alter the invoking Shell's variables or select by executable name. A plain `JST ...` command does not itself request this backend. Missing/incompatible explicit providers produce errors without fallback.

### Reproduce the current video blocker

After the preceding build, run:

```sh
python3 scripts/check-aros.py \
  --pair "$HOME/aros-sdk/hosted-x86_64/2026-12-12-37ec9a91d0-image" \
  --genmodule "$HOME/aros-build-base-linux-x86_64-codex/bin/linux-x86_64/tools/genmodule" \
  --run-only --playback
```

If cached input hashes or build mode differ, omit `--run-only`. Playback mode runs only a bounded full attempt. It sets `M68KEMU_TRACE=1` locally in the guest and executes:

```text
C:ChipsetRun C:JST StateOfTheArt.Slave
```

**Current expected outcome: nonzero harness exit after its 45-second timeout.** Inspect `demo-full/boot.log` and `demo-full/upper/sota-full.log` under the printed run directory. The harness terminates its own guest/display process group and unmounts the overlay. This forced stop is not a successful demo exit or restoration test.

The trace reaches `graphics.library` `LoadView(NULL)` (LVO -222), followed by two `WaitTOF` calls (-270), then repeatedly executes the loop at PCs `00bfb5aa`/`00bfb5ae` in the recorded layout. Those instructions test the guest shadow `GfxBase->ActiView` at offset 34 and branch while it is nonzero. The JST source identifies this as its video-preparation wait. The native graphics call and the emulated library-base state are incoherent here; this is the immediate diagnosis, with a correction still to be implemented and tested. Relocated addresses may differ; match the call sequence and instructions rather than hard-coding PCs. [Preserved trace, startup sequence, manifests and outcome](AI_context/evidence/state-of-the-art-video-blocker/README.md) survive deletion of `.work/` or `/tmp`.

### What remains to complete the integration

The next experiment should virtualize `LoadView`/`ActiView` coherently **inside the explicitly selected guest context**, preserving the native AROS view. Simply zeroing a field to bypass JST's wait would not establish a correct graphics boundary. Add a small independent 68k view/restore fixture, verify the native view remains intact, then retry the full command. The relevant dispatcher, shadow-base helper and continuation steps are in [the technical handoff](docs/state-of-the-art-integration.md).

Rigel is already connected for shared Chip RAM, MMIO, interpreter-driven clock advancement, DMA notifications and IRQ delivery. The current ECS experiment uses 1 MiB Chip RAM; unselected contexts retain the existing 2 MiB layout. That choice supports this integration trial and is not a claim about Rigel's overall capacity. The provider interface still lacks a completed frame-presentation/audio-output/input path into native AROS. Native blocking waits and chipset timing also need further investigation.

| Area | Evidence at this checkpoint |
| --- | --- |
| JST/slave loading and argument handling | Exact original inputs pass `TEST`; full takeover not reached |
| Chip RAM, MMIO, Copper, Blitter, IRQ/RTE | Passed independent real-Rigel/68k fixtures; demo-specific coverage not established |
| Bitplanes, sprites and visible frames | No demo playback qualification; native presentation bridge pending |
| Paula audio DMA/output, CIA/input and F10 | No end-to-end demo qualification; native routing and specific tests pending |
| CPU/chipset synchronization | Interpreter cycle accounting implemented; fidelity, blocking waits and performance unqualified; selected JIT/auto refused |
| Exit, restoration and repeatability | Loader return and library lifecycle fixtures pass; full demo F10, native view/audio restoration and repeated resource checks pending |

The slave declares **F10** as the intended exit key. It has not been validated in this integration, and should not be relied on to escape the current wait. Completing the demo requires clearing the video boundary, observing and resolving subsequent takeover issues, presenting Rigel frames and audio, routing input, and proving clean repeated exits alongside ordinary AROS applications.

## License

Original project code and documentation are licensed under the [MIT License](LICENSE).
Third-party components, downloaded demo assets and upstream code shown in patch
context retain their respective copyrights and licenses. The project license
does not grant redistribution rights to those materials; the State of the Art
preparer records their provenance and applicable notices separately.
