# Implementation state

2026-12-21, Codex, branch **main**. The previous experiment branch was merged
and deleted as requested. Project originals are MIT; third-party inputs retain
their notices and are not relicensed.

The adapter, native `chipset.library`, private m68kemu integration patch and
explicit `ChipsetRun` launcher are implemented. The original JST and State of
the Art slave pass loader `TEST` mode. Full execution is blocked during video
preparation at the guest `GfxBase->ActiView` wait; demo frames/audio and F10
exit remain unqualified.

See [IN_PROGRESS.md](IN_PROGRESS.md), the
[build guide](../docs/build.md), [demo guide](../examples/state-of-the-art/README.md)
and [technical handoff](../docs/state-of-the-art-integration.md) for reproducible
commands, source entry points and pending work. The main README now presents
the project, component diagram, status and quick start; detailed procedures have
moved to those guides. This editorial update changes no implementation or
qualification result.

Durable evidence includes eight host adapter scenarios, 35 native checks and
the later [53 m68kemu/loader reports](evidence/m68kemu-jst-load/README.md), plus
the separate [failed full-attempt trace](evidence/state-of-the-art-video-blocker/README.md).
These stages overlap; none establishes audiovisual demo compatibility.

The central registry assigns this repository and private `.work/` sources,
builds and overlay guests to Codex. External AROS/Moira/Rigel inputs and the
qualified SDK/reference image were not modified. No upstream submission,
new OS image, shared TAP or fixed display/port was required. Essential sources,
locks, patches, procedures and captured evidence are in Git, independent of
`/tmp` and disposable build directories.
