# Implementation state

2026-12-21, Codex, branch `codex/rigel-adapter`.

The private `chipset` adapter, host fixtures, experimental native
`chipset.library` and explicit native loader are implemented.
The repository name remains `aros-jst-chipset`; the code uses `chipset` as
requested. JST remains the first intended workload. Focus is integration; the
pinned Rigel revision's memory window is a fixture detail, not a separate project
milestone or blocker.

The user requires explicit per-context activation: installation, executable
names and MMIO must not activate the provider. Missing/incompatible explicit
requests return errors, without fallback. This is now recorded in AGENTS.md and
implemented in the native loader; the m68kemu launch/configuration mechanism
remains to be implemented.

See the [host experiment](../docs/adapter-experiment.md),
[native experiment](../docs/native-experiment.md),
[host record](evidence/adapter-host.md) and [native record](evidence/adapter-aros.md).
All eight host scenarios passed again with ASan/UBSan after the native changes;
35 checks passed in three fresh AROS guests. There is no m68kemu patch yet. No
related upstream repository was changed or submitted to.

The central workspace registry assigns this repository and its private `.work/`
checkout/build to Codex. Native outputs are in `.work/aros-codex`, with guest
overlays/logs in `.work/aros-runs-codex`. The qualified hosted x86_64 pair is
`2026-12-12-37ec9a91d0-image`, pinned by resolved path. No AROS source build,
reference-image change, fixed port or TAP was needed. The existing Codex AROS
base source and its `genmodule` executable were read-only inputs. The final
native run used overlayfs, automatic Xvfb displays and clean guest shutdowns;
no guest overlays or bootstrap/display processes remain active.
