On the maintainer's workstation, AROS toolchains, SDKs and working rules live in `~/aros-sdk` (own git repository).
Follow `~/aros-sdk/POLICY.md` and `~/aros-sdk/WORKFLOW.md`; read and update
`~/aros-sdk/WORKSPACES.md` before creating, switching, building in, testing with
or deleting any AROS worktree, build, image or shared host resource. Work only
in directories your agent owns.

Elsewhere, these do not apply: use `make setup` with your own AROS build.

For commands and the map of the code, read [CONTRIBUTING.md](CONTRIBUTING.md); for
the current state, [docs/status.md](docs/status.md).

# Research context for agents

This repository is a research initiative. Its intended destination is described in [README.md](README.md), and the preliminary observations and questions are in [docs/research-brief.md](docs/research-brief.md).

The objective is to discover how AROS's existing m68kemu environment might gain richer classic Amiga chipset support through Rigel, using JST/WHDLoad compatibility as a representative workload. The research is centered on m68kemu, not on Bellatrix, Emu68 or Saiph.

The author's current preference is for an optional AROS `chipset.library` backed by Rigel, usable by an unmodified JST executable through m68kemu. The initially intended selection scope is JST and its slave only; all other 68k programs retain the current m68kemu chipset backend. The way that preference is realized remains a hypothesis, not an architecture mandate. The investigating agent has latitude to challenge it, explore alternatives, select relevant experiments, examine current branches and upstream discussions, and recommend the most appropriate path based on what it finds. There is no prescribed milestone sequence, required implementation language beyond the constraints inherited from the relevant projects, or predetermined API, ownership model or execution strategy.

Useful research tends to distinguish:

- What the current source demonstrates from what documentation describes or an experiment has qualified.
- The responsibilities of m68kemu, m68kjit, Rigel, JST and native AROS services.
- Architectural feasibility from proven compatibility, fidelity and performance.
- Existing capabilities from integration work and genuine new hardware-emulation work.
- The author's initial preference from decisions supported by evidence and agreement with upstream maintainers.

The desired result takes precedence over the first proposed mechanism. Findings, trade-offs, unexpected blockers and reasons for changing direction are useful research outcomes. Small, reversible experiments in this repository may help answer the open questions; the nature and sequencing of those experiments are left to the researcher.

## Explicit activation

The user requires explicit activation of `chipset.library` in any m68kemu
integration. Installing the library must not activate it. An executable's name
must not trigger activation. Selection belongs to an explicitly opted-in guest
context; contexts without that selection retain the existing chipset path.
Failure to satisfy an explicit request must be reported, without silently
falling back. The exact launch/configuration mechanism remains to be chosen.
Use `chipset` in code identifiers; keep the repository name `aros-jst-chipset`.

## Repository development

The user requests development directly on `main`, with suitable commits and
pushes as work progresses. Keep reproducible sources, patches, preparation
scripts and necessary evidence in the repository; never depend on `/tmp` for
anything required to resume or reproduce the work. The project's original code
and documentation use the MIT license in `LICENSE`; third-party materials keep
their own licenses and redistribution conditions.

This repository does not authorize modifications or submissions to the related upstream repositories, establish a license for their code, or imply permission to redistribute proprietary ROMs, games or other assets. Any external integration proposal can be evaluated separately when the evidence supports it.
