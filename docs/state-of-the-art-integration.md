# State of the Art integration investigation

Updated 2026-12-22. The demo is **not functional yet**. This document records how
the prototype works, what limits it, and the next experiments. For a short
overview, start with [the status](status.md).

Use [the build guide](build.md) for requirements and compilation, and
[the example guide](../examples/state-of-the-art/README.md) for asset preparation,
installation, commands and reproduction of the blocker. Detailed outputs remain
in [the evidence records](evidence/README.md).

## Architectural status

The optional native `chipset.library` backed by Rigel is the current experimental
path, with JST/slave as the first explicitly selected consumer. The current
launcher, private function table, ownership and scheduling arrangements are
working hypotheses, not a stable public architecture. The existing m68kjit
library is a modularity precedent, not proof that its CPU-engine ABI can serve
as a chipset ABI.

Static integration, a narrower shared boundary or reuse of individual Rigel
components remain alternatives if evidence supports them. `rigel.library` was
an implementation-specific naming alternative; `chipset.library` is the current
preferred name, without a claim of an established generic chipset service.
The [initial research brief](research-brief.md) retains the original trade-offs.

## Qualified boundary

The [latest integration evidence](evidence/m68kemu-aros-d02e9b6/README.md)
gives the checks per guest. Stages overlap, so their counts are not additive
coverage claims.

The selected execution path is:

1. Native `ChipsetRun` owns local `M68KEMU_CHIPSET=rigel` and
   `M68KEMU_CPU=interpreter`, checks a private capability vector, then calls
   native DOS `LoadSeg`/`RunCommand` for the unchanged 68k executable.
2. Patched m68kemu captures the request before hunk loading. No request, empty
   request or `existing` leaves its original backend active without opening
   `chipset.library`. Invalid/failed explicit requests refuse execution.
3. The context opens the resident provider and lends its Chip RAM to Rigel.
   The provider owns chipset state, not a second CPU or guest OS. Its lifetime
   ends with the m68kemu context, after CPU/engine shutdown.
4. Moira instruction cycles advance colour clocks at CPU cycles / 2, retaining
   fractional phase, synchronizing before MMIO and after instructions, and
   respecting provider deadlines. This is scheduling scaffolding, not a
   qualified model of Amiga bus contention or timing fidelity.
5. DMA write notifications invalidate engine ranges; interrupt state is
   mirrored for the existing m68kemu dispatcher and its acknowledgements reach
   Rigel. Legacy chipset wall-clock stepping is skipped for selected contexts.
   A real guest autovector handler and RTE are exercised by a fixture.

Selected contexts use a 1 MiB ECS Chip RAM window, set before allocation, with
consistent `MaxLocMem`. The pinned setup otherwise allocated Chip RAM from the
top of m68kemu's 2 MiB region while DMA aliased at 1 MiB. Restricting this
experimental context fixed the actual blitter test. Unselected contexts retain
2 MiB. Broader Rigel memory capability is outside this immediate issue.

## Qualification scope

| Area | Evidence at this checkpoint |
| --- | --- |
| JST/slave loading and argument handling | Exact original inputs pass `TEST`; full takeover runs the demo's own code until the time limit |
| Chip RAM, MMIO, Copper, Blitter, IRQ/RTE | Passed independent real-Rigel/68k fixtures; demo-specific coverage not established |
| Display ownership (`LoadView`, `ActiView`) | Passed a 68k fixture, with a native check that AROS's own display is kept |
| Bitplanes, sprites and visible frames | No demo playback qualification; native presentation bridge pending |
| Paula audio DMA/output, CIA/input and F10 | No end-to-end demo qualification; native routing and specific tests pending |
| CPU/chipset synchronization | Interpreter cycle accounting implemented; fidelity, blocking waits and performance unqualified; selected JIT/auto refused |
| Exit, restoration and repeatability | Loader return and library lifecycle fixtures pass; full demo F10, native view/audio restoration and repeated resource checks pending |

Full OCS/ECS/AGA fidelity and broad WHDLoad compatibility remain longer-term
questions, not established capabilities. Native library fixtures also do not
qualify concurrent provider use or non-x86_64 targets.

## Loader fixes already present

- `ChipsetRun` must use DOS `RunCommand`, rather than just `RunFile` or
  `SetArgStr`: native `ReadArgs` also consumes the injected DOS input stream.
- The exact JST template has 65 fields. The pinned thunk had a 64-entry kind
  array; the patch raises it to 128. An original independent 68k fixture checks
  a 65-field template, its string pointer and final switch in selected and
  unselected contexts. No JST binary is patched.
- The private capability vector is appended to the original m68kemu
  `functionlist`. A separate `cfunctionlist` caused generated vector numbering
  to replace `RunFile`. The builder now asserts RunHunk/5, RunFile/6 and
  ChipsetExperimentABI/7, and default tests check real RunFile execution too.
- The native provider uses no C runtime library, so it does not retain the first
  CLI client's per-task runtime bases after that client exits. (Until 2026-12-22
  a helper process held a runtime for it.)

## Display ownership: LoadView and ActiView

### What was wrong

JST calls `LoadView(NULL)` and waits until `GfxBase->ActiView` is NULL
(`src/jst_deg.asm`, label `.wav`). It never became NULL. This is **a general limit
of m68kemu, not of the emulated chipset**: an unmodified m68kemu gives the same
result in our reference guest.

m68kemu gives a program its own 68k copy of `GfxBase` and invents a `View` for it
when it opens a screen. A `View`, unlike a `Screen` or `ViewPort`, has no native
twin, and `LoadView()` is a generated thunk. As a result:

- the call changes the native `GfxBase->ActiView`, and never the program's copy;
- `LoadView(NULL)` blanks the display of all of AROS;
- `LoadView(view)` hands 18 big-endian 68k bytes to native code as a native
  `struct View`. AROS then keeps a pointer into the program's memory, also after
  the program has ended. This follows from the source; we did not run it.

`InitView()`, `MakeVPort()` and `MrgCop()` pass the same raw pointer. `InitView()`
even writes a native-sized structure over the 68k one.

### What the patch does

Programs that selected the emulated chipset have a display of their own, so their
`View` belongs to it. For them only:

- `LoadView()` sets the program's `ActiView`, for NULL, the saved View or another
  View in its memory. The native display is not touched.
- `RethinkDisplay()`, `RemakeDisplay()` and opening a screen make the View of the
  program's screens active again. That View keeps one address, so a saved pointer
  stays valid. Closing a screen clears its ViewPort there, even while NULL is active.

Nothing is cleared in Rigel for NULL: AROS screens are not shown on it, and AROS's
own m68k version also keeps Copper and DMA as a takeover program set them. That
version additionally re-enables the vertical blank interrupt, because its
`WaitTOF()` needs it; ours waits on native AROS, so the patch does not.

All other programs make the same native call as before. The `view` and `takeover`
[fixtures](../tests/m68kemu/fixtures.py) check both sides, and the `view-default`
check records today's behaviour on the unmodified m68kemu.

### Open question for the m68kemu maintainers

m68kemu's purpose is to use native AROS services, and the patch departs from that
for the display of selected programs. Whether the boundary belongs there is their
decision. The alternative at the root is to give `View` a native twin for every
program: update the program's `ActiView` after each `LoadView()`, translate the
View of its screens to Intuition's own, and refuse Views that cannot be
translated. That also removes the unsafe pointer, but changes programs that did
not ask for the chipset, so it is not done here.

## Cache instructions

JST flushes the caches in supervisor mode with `CPUSHA BC`, which a 68040 executes.
Moira's 68LC040 core traps on CINV, CPUSH and MOVE16. m68kemu carries them out in
`willExecute()`, but only while the Line-F vector is unset or its own. JST installs
a handler in every exception vector, so it got an exception a 68040 never raises.
This is general to m68kemu; the master branch of 2026-12-22 has the same condition.

[`0002-supervisor-cache-instructions.patch`](../integration/m68kemu/0002-supervisor-cache-instructions.patch)
makes CINV and CPUSH work in supervisor mode. It is experimental and independent
of the chipset patch: a private option of the running context, off by default,
which the provider switches on. Its header says when and how to remove it.
MOVE16 is not covered. The `cacheflush` fixture checks both settings, and that
other Line-F instructions still reach the program's handler.

## Low memory

A WHDLoad slave owns memory from address 0, and this one keeps a pointer at `$100`.
m68kemu keeps its own `RTE`, interrupt and exception stubs at `$100`-`$1BF` and drops
a program's writes there, so the slave read an `RTE` back and
[jumped to a wrong address](evidence/state-of-the-art-low-memory/README.md).

The emulated CPU needs those stubs as 68k code, but not at that address. On an Amiga
such code is in the Kickstart ROM.
[`0003-stubs-outside-low-memory.patch`](../integration/m68kemu/0003-stubs-outside-low-memory.patch)
makes their position a private field of the running context: `$100` by default, and
`$F81000`, in the ROM area m68kemu already reserves, for programs that selected the
chipset. It is experimental and independent of the other patches; its header says
when and how to remove it. The `lowmemory` fixture fills `$100`-`$1BF`, then makes a
library call, a `TRAP` and takes an interrupt, and checks that its data is intact.
Without the chipset it still finds its writes dropped, as before.

Limits and open points:

- Moving the stubs for every program would solve the cause, with one layout. That is
  for the m68kemu maintainers. In the pinned revision m68kjit's sources do not
  mention these addresses, but the change has not been tested with the JIT.
- Writes to addresses 0-7 are still dropped, because m68kemu relies on ExecBase at 4.
  JST and the slave write there; no failure has been traced to it.

## Current state: the demo runs unseen

[The current attempt](evidence/state-of-the-art-running/README.md) runs the demo's
code until the time limit. The next obstacle is on our side: `chipset.library` has no
interface through which Rigel's frames and sound could leave it.

### Where to look

Edit the tracked patch or the files beside it. The prepared sources below
`.work/native/m68kemu/source/rom/m68kemu/` are regenerated on every build.

- `m68kemu_thunks.c`: `thunk_gfx_LoadView_m`, `note_screen_in_bases`.
- `m68kemu_thunks_gen.c`: `InitView`, `MakeVPort` and `MrgCop` as generated.
- `m68kemu_moira.cpp`: `willExecute()` and `emulate040()`.
- `m68kemu_shadow.c`: 68k copies of native structures.

## Next experiments and completion criteria

1. Read one completed Rigel frame during `make playback` and save it, to learn
   whether the demo draws correctly before designing any presentation.
2. Decide the display boundary with the maintainers (see the question above).
3. Complete the Rigel-to-AROS presentation bridge: frame availability and
   lifetime, colour/pixel format, native window/screen ownership, pacing and
   redraw. No completed public provider path for this exists in the current
   private table. The native screen opened during JST setup is not proof that
   Rigel frames are being displayed.
4. Complete audio production/buffering and native playback, input-to-CIA/guest
   routing (including F10), and advancement while native calls block. Then
   compare actual audiovisual output and timing with an Amiga reference.
5. Qualify F10 exit, native display/audio restoration, context/resource cleanup,
   repeat runs and ordinary unselected 68k/native applications alongside them.
   Add subsystem-specific tests for anything the demo does not exercise.

Bitplanes, sprites, Paula audio DMA, CIA/input and presentation have no
end-to-end qualification from this demo yet. Independent Copper/blitter/IRQ
fixtures establish narrower boundaries; they must not be relabeled as demo
coverage. Selected JIT/auto is deliberately refused until a separate coherent
scheduling strategy is implemented and tested.

## Reproduction and durable inputs

The [example guide](../examples/state-of-the-art/README.md#reproduce-the-full-execution-blocker)
provides the bounded reproduction procedure and expected timeout. The
[build guide](build.md#pinned-inputs) records
the pinned inputs and the supported ways to build.

The tracked module patch and adjacent provider files are authoritative. No
editing helper in `/tmp` is needed. Prepared sources and build products are
disposable; captured [evidence](evidence/README.md) is retained in
Git. You supply the hosted AROS build; everything else is fetched. Workspace ownership and central AROS workflow instructions are in
[AGENTS.md](../AGENTS.md); no related upstream modification or submission is
implied by these experiments.
