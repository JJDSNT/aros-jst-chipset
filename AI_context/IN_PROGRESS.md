# Durable checkpoint — 2026-12-21

Active task: implement the integration and make State of the Art the first
complete reproducible JST workload. The user explicitly requested commits and
pushes of suitable checkpoints. Keep the repository name; use `chipset` in code.
Explicit activation per m68kemu context remains mandatory.

## Qualified so far

- Host adapter: eight real-Rigel scenarios; ASan/UBSan/LSan passed.
- Native provider: 35 checks in fresh AROS guests; captured under
  `AI_context/evidence/native-aros`.
- First real m68kemu integration: 49 report groups passed, including original
  68k HUNK fixtures through RunFile/RunHunk, shared Chip RAM blitter DMA, Copper,
  guest autovector handler/RTE, a child-process run, absent/incompatible/invalid
  selection and JIT rejection. Captured under
  `AI_context/evidence/m68kemu-first-pass`. This is the preceding tested
  checkpoint, before the latest MaxLocMem projection and capability-vector
  additions; those changes require a fresh run.

## Architecture and source isolation

`integration/m68kemu/0001-explicit-chipset-provider.patch` holds every hook into
the pinned AROS module. The implementation is in the two adjacent
`m68kemu_provider` files. `scripts/prepare-m68kemu.py` exports ONLY the module at
`deps/aros.rev` (`37ec9a91d0`, the qualified pair revision), plus its exact Moira
gitlink (`1efd69467ca13b27b2fb40febd5cb31dbecdea5f`), and applies the patch to an
ignored private overlay. No external AROS/Moira worktree or base build was
modified. `scripts/build-m68kemu.py` incrementally compiles that module with the
paired SDK, keeping objects/dep hashes under `.work/aros-codex/m68kemu`.

The prototype captures local `M68KEMU_CHIPSET=rigel` once per context before
loading hunks. Absent/`existing` does not open the provider. Explicit errors
refuse execution. Only the interpreter is supported: Moira's accounted CPU
cycles advance CCK at /2, with sub-cycle phase and stepping at provider
deadlines. JIT/auto are explicitly rejected for selected contexts; unselected
contexts keep normal engine selection. This is not a timing-fidelity claim.

A real integration test found that m68kemu allocates MEMF_CHIP from the TOP of
its 2 MiB region, whereas the pinned Rigel ECS DMA window mirrors at 1 MiB.
The selected context now limits that region and its free-list header to 1 MiB
before loading; this fixed blitter DMA and all 49 groups passed. A subsequent
patch also projects selected MaxLocMem consistently. Others retain 2 MiB.

IRQ pending/enabled state is mirrored for the existing dispatcher and its
acknowledgements reach the provider. Legacy wall-clock CIA/Paula/VBL stepping
is skipped for selected contexts. Native interrupt waits do not advance the
provider yet. Native graphics/audio bridge coherence and presentation remain
unimplemented/unqualified.

`native/chipset_run.c` is the explicit launcher being added: it sets local
variables in its own native CLI process and invokes an unmodified 68k RunFile.
It checks a private capability vector before use, so an old m68kemu cannot
silently ignore selection. This last addition needs build/run verification.

## State of the Art inputs and preparation

`examples/state-of-the-art/prepare.py` and `sources.lock.json` are implemented
and the preparer ran successfully against the original URLs. Output:
`.work/aros-codex/state-of-the-art/ready`, with `C/JST`, its license, and
`Demos/StateOfTheArt/{StateOfTheArt.Slave,Disk.1}`. Source/asset hashes and
redistribution findings are preserved in
`AI_context/evidence/state-of-the-art-assets.json`.

- JST Git `14ef776af3eb8ae61c5c2817b6ab0b87f6f45685`, executable identifies as
  7.3. License permissive, include its notice. Compatibility list has the demo.
- Installer: original WHDLoad LHA, slave 1.3/API 10, 3028 bytes, flags 7,
  base memory 0xfc000, expansion 0x1000, F10/raw 0x59. Source explicitly says
  Public Domain. Do not infer a license for every other archive asset.
- Original author DMS `spb-sota.dms` unpacks with xDMS to raw `Disk.1`, 901120
  bytes, as required by the original DIC installer. It is NOT an AmigaDOS
  filesystem to extract. CRC-16/ARC of bytes 0x400..0x5ff is 0x5901, matching
  the slave's normal-version identification and JST's CRC implementation.
- The demo itself has no blanket redistribution permission established.
  Download locally; do not add its data to Git. The same conservative approach
  is used for all downloaded assets. `.work/` is ignored.
- Installed host tools: `xdms` 1.3.2-7 and `unadf` 0.7.11a-6 via apt. Use
  `lhasa pq` (NOT this machine's Java `lha pq`, which inserts a text banner).

The demo has NOT yet been executed. Do not label it functional. Next: finish
the explicit launcher and bounded guest trial, diagnose JST/slave compatibility,
then implement/qualify actual presentation, audio, exit and restoration.
The main README still needs the exact requested
`Running the First Demo — State of the Art` section with truthful status.

## Reproduction and transient files

Native tests: `python3 scripts/check-aros.py --m68kemu`. Managed sandbox display
execution does not work; run with the normal host permissions already used.
Run directories are `.work/aros-runs-codex`; stages are content-keyed and
overlays are unmounted. `--run-only --m68kemu` requires matching input hashes.

All essential sources, the patch, asset lock and captured evidence are in this
repository. `/tmp/make-chipset-hooks.py` was an editing aid used to generate
the already saved patch; builds do not use it. Temporary registry-edit scripts
are also unnecessary: the central registry was committed under its lock for
each resource change. Nothing required to reproduce depends on `/tmp`.
