# State of the Art integration investigation

Implementation checkpoint: 2026-12-21. The demo is **not functional yet**.
This document records the prototype mechanics, evidence boundaries, diagnosed
video-preparation loop and proposed next experiments.

Use [the build guide](build.md) for requirements and compilation, and
[the example guide](../examples/state-of-the-art/README.md) for asset preparation,
installation, commands and reproduction of the blocker. Detailed outputs remain
in [the evidence records](../AI_context/evidence/README.md).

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

The [latest loader/integration evidence](../AI_context/evidence/m68kemu-jst-load/README.md)
contains 52 independent integration reports and the exact JST/slave `TEST`
report. Some reports contain several fixture assertions. The evidence record
provides the per-guest breakdown; stages overlap and their counts are not additive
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
| JST/slave loading and argument handling | Exact original inputs pass `TEST`; full takeover not reached |
| Chip RAM, MMIO, Copper, Blitter, IRQ/RTE | Passed independent real-Rigel/68k fixtures; demo-specific coverage not established |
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
- The native provider has its own CRT-owner helper process, so it does not
  retain the first CLI client's per-task runtime bases after that client exits.

## Immediate blocker: native versus guest graphics state

[The full-attempt evidence](../AI_context/evidence/state-of-the-art-video-blocker/README.md)
is run `run-1797830119768500529`, using the same built artifacts as the passing
loader run. The bounded attempt was terminated after 45 seconds. It prints the
WHDLoad loader/interface messages but never reports return or demo playback.

The last library calls are:

| Step | Trace/source observation |
| --- | --- |
| OpenScreenTagList | JST requests 320×200×2; the native bridge opens 800×600 |
| Delay | JST waits 20 native ticks during setup |
| graphics LoadView, LVO -222 | A1 is NULL; dispatched through a generated native thunk |
| graphics WaitTOF, LVO -270 | Two calls return |
| Busy loop | PCs `00bfb5aa`/`00bfb5ae`; opcodes `4aae 0022` and `66fa` |

The loop reads a longword at A6 + 0x22: the shadow graphics base's `ActiView`.
In the pinned JST source, `src/jst_deg.asm` around lines 349–360 saves the
previous view/Copper initializer, calls `LoadView(NULL)` and waits until
`gb_ActiView` becomes NULL. Thus this is a loader video-preparation loop,
before entering the demo, rather than evidence of a Copper/beam polling fault.
The watchdog's legacy `vbl 0` field alone is not a measurement of Rigel frames.

The pinned m68kemu creates a guest-side view when opening a screen. Its
generated native `LoadView` call does not bring that shadow value into agreement
with JST's request. Separately, native AROS `graphics/LoadView` writes the real
global `GfxBase->ActiView`, so forwarding takeover blindly can also affect the
host display. The immediate diagnosis is graphics-state incoherence; the
proposed selected-context virtualization has not been implemented or validated.

### Relevant source locations

Prepared sources are exported under
`.work/aros-codex/m68kemu/source/rom/m68kemu/`. They are disposable, not the
authoritative place for edits. Store every upstream hook in the tracked patch,
and provider changes in `integration/m68kemu/m68kemu_provider.{c,h}`.

- `m68kemu_moira.cpp`: library trap dispatch, manual thunks near line 1341 and
  generated thunks near line 1412. A selected-only graphics override can be
  evaluated here, preserving the original dispatch for unselected contexts.
- `m68kemu_thunks.c`: `M68K_GB_ACTIVIEW` is 34;
  `note_screen_in_bases` around line 4685 writes a synthetic guest view on
  screen open. Inspect its interaction with any provider-owned view state.
  `thunk_gfx_WaitTOF_m` near line 11131 currently uses native waits for selected
  contexts. Waiting there does not automatically synchronize the shadow base.
- `m68kemu_shadow.c` / `.h`: shadow layouts and synchronization. Do not assume
  a whole-base native-to-guest sync preserves virtualized fields.
- Pinned AROS `rom/graphics/loadview.c`: native `LoadView` updates real
  `GfxBase->ActiView` under its semaphore. It is not scoped to this 68k guest.
- JST source is optional investigation input at the pinned JST revision in
  `sources.lock.json`; the preparer only needs the original executable, not a
  JST rebuild. A local read-only checkout used during investigation was
  `.work/aros-codex/jst`.

Line numbers refer to this checkpoint and can shift. Search by symbol.

## Next experiments and completion criteria

1. Evaluate a coherent guest view state for **explicitly selected contexts**.
   One candidate is intercepting graphics `LoadView` so the emulated view and
   shadow `ActiView` agree without blanking/replacing the native AROS view.
   Handle non-NULL restoration and screen lifecycle as well as NULL takeover.
   Do not special-case the executable name or patch JST's busy loop.
2. Add a minimal original 68k fixture: save guest view, LoadView(NULL), perform
   the waits, check the guest field, restore it, and check the native view is
   unchanged. Include an unselected control to guard existing behavior.
3. Rebuild and run `--state-of-the-art`, then repeat the bounded `--playback`
   observation. Verify that execution passes the loop and reaches slave/demo
   code. Diagnose the next observed failure before changing other boundaries.
   Existing low-memory guards, ExecBase restoration and native blocking waits
   may matter during takeover; they have not yet been shown to be subsequent
   blockers and should not be disabled speculatively.
4. Complete the Rigel-to-AROS presentation bridge: frame availability and
   lifetime, colour/pixel format, native window/screen ownership, pacing and
   redraw. No completed public provider path for this exists in the current
   private table. The native screen opened during JST setup is not proof that
   Rigel frames are being displayed.
5. Complete audio production/buffering and native playback, input-to-CIA/guest
   routing (including F10), and advancement while native calls block. Then
   compare actual audiovisual output and timing with an Amiga reference.
6. Qualify F10 exit, native display/audio restoration, context/resource cleanup,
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
[build guide](build.md#qualified-inputs-and-current-path-dependencies) records
exact source/SDK inputs, path dependencies and portability follow-up.

The tracked module patch and adjacent provider files are authoritative. No
editing helper in `/tmp` is needed. Prepared sources and build products are
disposable; captured [evidence](../AI_context/evidence/README.md) is retained in
Git. External Git objects, SDK/image and `genmodule` must still be provisioned.
Workspace ownership and central AROS workflow instructions are in
[AGENTS.md](../AGENTS.md); no related upstream modification or submission is
implied by these experiments.
