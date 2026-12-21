# AROS JST Chipset

**Research initiative exploring richer classic Amiga chipset emulation within AROS's existing m68kemu environment, with JST and WHDLoad slaves as the reference use case.**

## Intent

AROS already provides a native environment for executing classic 68k applications on supported non-m68k architectures through `m68kemu.library`, with optional acceleration through `m68kjit.library`. Applications that access classic Amiga hardware directly may need more complete chipset behavior than this environment currently provides.

[Rigel](https://github.com/JJDSNT/rigel) is an independently developed, portable chipset emulation core. [JST](https://github.com/jotd666/jst) offers a concrete way to explore the gap: it loads JST/WHDLoad slaves and supports software that interacts directly with the classic machine.

The desired outcome is to understand whether, and how, these projects can converge so that JST and suitable classic games or demos can execute inside AROS while the native operating system remains operational. Broader classic hardware compatibility is the underlying motivation; JST is the reference consumer, not the exclusive beneficiary or necessarily a component to be migrated.

## Intended user experience and initial scope

The intended deployment is a native AROS `LIBS:chipset.library` backed by Rigel, together with the original 68k JST executable installed in `C:`. The user should ideally be able to launch JST normally through m68kemu (for example, `JST SLAVE=Game.slave DATA=Data`) without the legacy application needing to know about or open the native chipset library.

For the initial investigation, JST (including the slave executing in its guest context) is the only intended consumer of Rigel's chipset backend. Other 68k applications retain m68kemu's existing chipset behavior, even when the new library is installed. Broad hardware compatibility remains a longer-term motivation, not a reason to switch the default for all programs now.

Activation of `chipset.library` must be explicit for the selected m68kemu guest context. Installing the library or recognizing an executable name must not activate it. Contexts without opt-in retain the existing chipset backend, and a failed explicit request must report an error without silently falling back. The launch/configuration mechanism that supplies this choice remains open. This describes the target experience, not functionality already available in m68kemu.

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

The first implementation is a private C adapter around Rigel, named `chipset` in code, plus an experimental native AROS `chipset.library`. They exercise host-owned Chip RAM, MMIO, explicit colour-clock advancement, DMA write notifications and interrupt-level changes against the actual Rigel core. Selection is explicit per context; the default leaves accesses for an existing backend. JST remains the intended first workload.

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

This validates native library loading and the host-to-Rigel boundary. It does not yet connect to m68kemu/m68kjit, execute a 68k workload, or prove JST compatibility. No upstream repository is modified, and Rigel source or binaries are not vendored or published here. The initial technical context remains in [the research brief](docs/research-brief.md), and [AGENTS.md](AGENTS.md) describes the intended research posture.

Decisions can evolve as current upstream code, experiments, measurements and discussions with maintainers provide evidence. Integration and third-party licensing remain open questions.

## License

Original project code and documentation are licensed under the [MIT License](LICENSE).
Third-party components, downloaded demo assets and upstream code shown in patch
context retain their respective copyrights and licenses. The project license
does not grant redistribution rights to those materials; the State of the Art
preparer records their provenance and applicable notices separately.
