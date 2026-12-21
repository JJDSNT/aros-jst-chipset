# Durable checkpoint — 2026-12-21

Active branch: **main**, per user instruction. `codex/rigel-adapter` was merged
and deleted locally/remotely. Original project code and docs are MIT.

The user requested a durable checkpoint followed by a documentation
reorganization. Public documentation remains in English: README for the overview,
`docs/build.md` for environment/builds, the example README for demo execution,
and the integration investigation for diagnosis/decisions. No implementation
or qualification changed during the reorganization. Do not claim the full demo
works; resume from the video boundary below.

## Authoritative continuation material

- [Main README](../README.md): purpose, component diagram, status and quick start.
- [Build guide](../docs/build.md): prerequisites, qualified inputs and compilation.
- [Demo guide](../examples/state-of-the-art/README.md): assets, guest installation,
  commands, expected loader result and bounded blocker reproduction.
- [Technical handoff](../docs/state-of-the-art-integration.md): implementation,
  source entry points, diagnosed loop, next experiments and pending subsystems.
- [53 passing integration/loader reports](evidence/m68kemu-jst-load/README.md).
- [Failed full-attempt trace and manifests](evidence/state-of-the-art-video-blocker/README.md).
- [Pinned asset provenance](evidence/state-of-the-art-assets.json).

## State to preserve

The original JST 7.3 and State of the Art slave 1.3/API 10 pass `TEST` through
the explicit native `ChipsetRun` launcher and patched m68kemu. The loader now
uses native DOS `RunCommand` for proper argument injection. A generic ReadArgs
65-field fixture protects the thunk-array fix required by JST's template.
The private emulator capability vector is verified and vector numbering guarded.

The real Rigel core is already connected to selected m68kemu interpreter
contexts: shared 1 MiB ECS Chip RAM, MMIO, CPU-cycle/CCK advancement, DMA
notifications, interrupt delivery/acknowledgement. Default contexts retain the
existing backend/2 MiB layout. Selection is explicit; installation/name/MMIO
does not activate the provider, and explicit errors do not silently fall back.
Selected JIT/auto is refused. Timing fidelity is not qualified.

Full execution opens a native screen and stops before entering the demo:
generated `LoadView(NULL)`, two `WaitTOF` calls, then JST's wait for shadow
`GfxBase->ActiView` to become NULL. Recorded PCs are `00bfb5aa`/`00bfb5ae`.
The immediate diagnosis is native/guest graphics-state incoherence. Next:
evaluate selected-context LoadView/ActiView virtualization with native-view
preservation and a separate 68k regression fixture, then retry takeover.
Rigel frame presentation, audio output, input/F10, blocking-wait scheduling,
full restoration and repeatability remain unfinished/unqualified.

## Isolation and reproduction

Only tracked project files and a module patch are authoritative. The exporter
reads the pinned AROS/Moira Git objects and applies that patch into
`.work/aros-codex/m68kemu`; no external upstream worktree/build was changed.
The SDK/reference guest and host genmodule are read-only inputs. The qualified
pair is `2026-12-12-37ec9a91d0-image`; full identities are in the evidence.

Commands (full paths/options and requirements in the build/demo guides):

```sh
python3 scripts/check-aros.py --state-of-the-art
python3 scripts/check-aros.py --run-only --playback
```

First command builds and checks the 53 report groups. Second currently exits
with failure after a 45-second timeout, leaving traces under the printed run
directory. Omit `--run-only` if cached input hashes/mode differ. Adding the
example README invalidates earlier input snapshots because the driver scans
all example files; rebuild once without that flag. Restrictive
sandbox display/namespace execution requires normal host permissions.

The central registry owns this repository/builds/guest overlays for Codex on
main. Follow `~/aros-sdk/{POLICY,WORKFLOW,WORKSPACES}.md` before new builds/runs.
No fixed display/TAP/port is used. Downloaded JST/demo inputs stay ignored;
the preparer recreates them from pinned original URLs and validates hashes.
No essential build/reproduction input or generator depends on `/tmp`.
