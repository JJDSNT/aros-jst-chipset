# AROS JST Chipset

**Research initiative exploring richer classic Amiga chipset emulation within AROS's existing m68kemu environment, with JST and WHDLoad slaves as the reference use case.**

## Intent

AROS already provides a native environment for executing classic 68k applications on supported non-m68k architectures through `m68kemu.library`, with optional acceleration through `m68kjit.library`. Applications that access classic Amiga hardware directly may need more complete chipset behavior than this environment currently provides.

[Rigel](https://github.com/JJDSNT/rigel) is an independently developed, portable chipset emulation core. [JST](https://github.com/jotd666/jst) offers a concrete way to explore the gap: it loads JST/WHDLoad slaves and supports software that interacts directly with the classic machine.

The desired outcome is to understand whether, and how, these projects can converge so that JST and suitable classic games or demos can execute inside AROS while the native operating system remains operational. Broader classic hardware compatibility is the underlying motivation; JST is the reference consumer, not the exclusive beneficiary or necessarily a component to be migrated.

## Intended user experience and initial scope

The intended deployment is a native AROS `LIBS:chipset.library` backed by Rigel, together with the original 68k JST executable installed in `C:`. The user should ideally be able to launch JST normally through m68kemu (for example, `JST SLAVE=Game.slave DATA=Data`) without the legacy application needing to know about or open the native chipset library.

For the initial investigation, JST (including the slave executing in its guest context) is the only intended consumer of Rigel's chipset backend. Other 68k applications retain m68kemu's existing chipset behavior, even when the new library is installed. Broad hardware compatibility remains a longer-term motivation, not a reason to switch the default for all programs now.

How m68kemu identifies or selects the JST context is deliberately open: a per-program configuration, launch profile, explicit opt-in, or another suitable mechanism could achieve the same result. Automatic detection from a register access alone is not assumed to be sufficient. The exact mechanism, behavior when the optional library cannot be loaded, and integration details are research questions. This describes the target experience, not functionality already available in AROS.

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

This repository begins as a research and experimentation space, not a replacement for the upstream projects. It contains no selected implementation or fixed roadmap. The initial technical context is recorded in [the research brief](docs/research-brief.md), and [AGENTS.md](AGENTS.md) describes the intended research posture.

Decisions can evolve as current upstream code, experiments, measurements and discussions with maintainers provide evidence. Integration and licensing remain open questions.
