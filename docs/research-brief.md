# Initial research brief

This note preserves the context of the preliminary architectural discussion. It is a starting point for investigation, not a specification, implementation plan, or acceptance contract. The upstream sources may have changed since the initial review.

Subsequent user direction requires explicit activation of `chipset.library`
for an opted-in m68kemu context. Installing it or recognizing an executable name
must not activate it, and an unsuccessful explicit request must not silently
fall back. The launch/configuration mechanism remains open. The
[native experiment](native-experiment.md) tests that rule at the library
client boundary. The later [integration investigation](state-of-the-art-integration.md)
describes the explicit launcher and current JST/video checkpoint; the historical
observations below do not override those findings or selection requirements.

## Desired result

The central scenario is **AROS m68kemu**, with expanded classic Amiga chipset emulation made possible by Rigel, and **JST/WHDLoad compatibility as the reference use case**. Ideally, a suitable original 68k JST binary and its slave can use the expected classic hardware while AROS continues providing native services. What is feasible without JST modifications or additional runtime machinery is itself a research question.

The distinction matters: this is not a proposal to extend Bellatrix, replace Emu68, or import Saiph. Those are separate projects with different original execution environments. Nor is this automatically a proposal to reproduce a full UAE-style machine.

## Initial architectural preference (not a decision)

The preferred hypothesis at the outset is a loadable AROS library around Rigel's portable core, optionally consumed by m68kemu. The names `rigel.library` and `chipset.library` express different levels of generality. The first is implementation-specific; the latter could imply a stable, generic system service. Neither name nor a generic provider contract has been committed to.

The subsequent discussion clarified the author's preference: an installable `chipset.library` with Rigel as its implementation and an original JST executable launched through m68kemu in the ordinary way. The initially selected use case is JST and its slave only. Installation of the library is not intended to switch other 68k applications to Rigel globally. This narrows first-phase scope without determining an ABI or preventing future expansion.

Potential selection approaches include a per-executable or per-launch configuration, an application profile, an explicit opt-in, or another mechanism the investigation identifies. A process name alone may not reliably identify the intended executable; the appropriate identification/selection boundary, context lifetime, error handling, and fallback policy remain open. In particular, silent fallback for a launch that needs the fuller chipset may be misleading. A chipset provider would ideally be selected for the guest context rather than changed on individual register accesses, but this too is an architectural hypothesis.

The existing m68kjit engine interface is a useful precedent for version/capability negotiation and library lifecycle. It does **not** establish that the CPU-engine ABI can be reused as a chipset ABI, that a public library is necessary, or that the same synchronization strategy will be adequate. A static library, private adapter, shared library with a narrow interface, or a different arrangement may be more compelling once investigated.

Rigel's C core is intentionally host-neutral. A runtime wrapper need not change that property, and a shared AROS build could coexist with a static build for other consumers. No dependency of Rigel on m68kemu is assumed.

## Observations from the preliminary source review

The AROS references below pin the tree examined during the discussion at `15cc4529906d955dbd21aac104a8225653f62d4a`. Rigel and JST links refer to their relevant source files, which can evolve. These observations are based on source inspection rather than a new build, performance measurement, or execution of JST.

| Topic | Initial observation and question |
| --- | --- |
| CPU integration | [m68kemu_engine.h](https://github.com/aros-development-team/AROS/blob/15cc4529906d955dbd21aac104a8225653f62d4a/rom/m68kemu/m68kemu_engine.h) and [m68kemu_engine.c](https://github.com/aros-development-team/AROS/blob/15cc4529906d955dbd21aac104a8225653f62d4a/rom/m68kemu/m68kemu_engine.c) describe an optional shared execution engine, guest domains, mapped host-access ranges and callbacks. The chipset is currently host-side, not a separate provider under that contract. |
| Existing hardware behavior | [m68kemu_chipset.c](https://github.com/aros-development-team/AROS/blob/15cc4529906d955dbd21aac104a8225653f62d4a/rom/m68kemu/m68kemu_chipset.c) provides existing register, interrupt, CIA, blitter and audio behaviors, some closely tied to AROS services and native bridges. [The m68kemu documentation](https://github.com/aros-development-team/AROS/blob/15cc4529906d955dbd21aac104a8225653f62d4a/rom/m68kemu/README.md) describes gaps in Copper, bitplanes, sprites and other hardware. How could overlap be handled while preserving existing application behavior? |
| Rigel integration surfaces | [Rigel's public headers](https://github.com/JJDSNT/rigel/tree/main/include/rigel), [integration notes](https://github.com/JJDSNT/rigel/blob/main/docs/integration.md), and [core configuration](https://github.com/JJDSNT/rigel/blob/main/include/rigel/rigel_config.h) show an opaque context, hardware access callbacks, explicit stepping, events and audio/video interfaces. The CPU and global memory ownership lie outside Rigel. What is the smallest useful boundary for AROS? |
| Temporal semantics | [The engine contract](https://github.com/aros-development-team/AROS/blob/15cc4529906d955dbd21aac104a8225653f62d4a/rom/m68kemu/ENGINE.md) budgets retired instructions, while [Rigel's timing API](https://github.com/JJDSNT/rigel/blob/main/docs/timing_model.md) steps in colour clocks (CCK). Accurate event ordering may require changes in scheduling, MMIO synchronization, interrupt delivery, and/or the engine interface. How much timing fidelity does the first useful workload actually need? |
| Chip RAM and DMA | [m68kemu's memory setup](https://github.com/aros-development-team/AROS/blob/15cc4529906d955dbd21aac104a8225653f62d4a/rom/m68kemu/m68kemu_memory.c) describes a 2 MiB Chip RAM region; [Rigel's context memory mapping](https://github.com/JJDSNT/rigel/blob/main/src/core/rigel_context.c) in the initial review limited visible DMA memory by chipset model (512 KiB OCS, 1 MiB ECS). A common guest memory model, bounded access, logical big-endian values and JIT invalidation for externally modified code are relevant considerations. |
| Hardware completeness | Rigel contains [Copper](https://github.com/JJDSNT/rigel/tree/main/src/chipset/agnus/copper), [sprite DMA](https://github.com/JJDSNT/rigel/blob/main/src/chipset/agnus/dma/sprite_dma.c), [audio DMA](https://github.com/JJDSNT/rigel/blob/main/src/domains/audio/audio_domain.c), bitplane, blitter and peripheral implementations. Presence of these paths does not imply complete hardware fidelity. Initial configuration exposed OCS and ECS, not AGA. What is sufficient for a meaningful JST scenario, and what remains missing? |
| JST takeover | [JST's relocated runtime](https://github.com/jotd666/jst/blob/master/src/jst_rel.asm) and [WHDLoad support](https://github.com/jotd666/jst/blob/master/src/jst_whd.asm) demonstrate manipulation of custom registers, memory, VBR/exception vectors and restoration of software state. m68kemu already has its own guest context, low-memory safeguards and native-call machinery; their interaction is an open compatibility question, distinct from chipset emulation itself. |
| Native services | AROS remains the host; guest chipset semantics and native presentation/audio/input are distinct concerns. The initial source review did not establish whether existing bridges can be reused unchanged, how software using native API thunks and direct MMIO can share state, or how teardown works under exceptional conditions. |
| Portability | m68kemu currently targets selected 64-bit architectures; Rigel's portability and current supported targets deserve verification in the chosen AROS build configuration. Endianness independence, native pointer widths, callback ABI, concurrency and optional SIMD are design considerations, not assumed qualifications. |
| Licensing | No explicit Rigel license file was located in the initial inspection of conventional root paths. The actual licensing status, provenance, redistribution permissions and compatibility with AROS need clarification before selecting an upstream integration path. |

## Follow-up findings: ordinary JST installation and backend selection

The [AROS RunCommand implementation](https://github.com/aros-development-team/AROS/blob/15cc4529906d955dbd21aac104a8225653f62d4a/rom/dos/runcommand.c) and [CreateNewProc implementation](https://github.com/aros-development-team/AROS/blob/15cc4529906d955dbd21aac104a8225653f62d4a/rom/dos/createnewproc.c) already recognize 68k HUNK executables and dispatch them to m68kemu. The [JST documentation](https://github.com/jotd666/jst/blob/14ef776af3eb8ae61c5c2817b6ab0b87f6f45685/readme.txt) describes installation in the command directory and ordinary invocation with a slave. The intended end-user flow can therefore build on the existing loader machinery rather than assume a custom launcher.

The [JST slave initialization code](https://github.com/jotd666/jst/blob/14ef776af3eb8ae61c5c2817b6ab0b87f6f45685/src/jst_whdinit.asm) checks processor and chipset requirements, `ExecBase->MaxLocMem`, and available Chip/Fast RAM before the takeover; some slaves also require ROM files. [m68kemu's ExecBase projection](https://github.com/aros-development-team/AROS/blob/15cc4529906d955dbd21aac104a8225653f62d4a/rom/m68kemu/m68kemu_shadow.c#L1342) initializes from the native structure and overrides certain values. Whether its reported memory size and hardware identity match the selected Rigel configuration is a concrete compatibility question. Native graphics and audio calls also need to coexist coherently with the selected emulated chipset. None of these findings establishes that JST already runs on the proposed integration.

The initial backend selection restriction is especially useful for regression isolation: existing m68kemu behavior remains the baseline for applications other than JST. More precise timing between CPU and Rigel is still a separate issue from whether the provider is called synchronously; a blocking/synchronous library interface can simulate hardware operations that complete over multiple emulated colour clocks.

## What evidence might establish viability?

Possible outcomes worth exploring include a build of Rigel in an AROS environment, a small guest exercising custom registers and DMA, an experiment with a native runtime library, an unchanged JST executable, and a selected redistributable or otherwise lawfully available slave. The order, implementation form, performance target and compatibility scope remain open.

A useful result may be a feasibility report and a proposed collaboration boundary even before a working integration exists. It may also identify reasons to prefer a different approach than the current shared-library hypothesis.

The desirable longer-term result is broader compatibility for classic hardware-dependent 68k software without compromising the existing AROS m68kemu application path. Agreement with the relevant upstream maintainers, reproducible technical evidence and actual workload behavior would guide any subsequent implementation decisions.
