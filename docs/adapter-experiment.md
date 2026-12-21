# Private chipset adapter experiment

This is the first executable experiment in the repository. Its purpose is to
validate a small host-to-Rigel integration boundary before deciding the resident
library ABI or proposing changes to m68kemu. All code identifiers use `chipset`;
JST is the intended first consumer, not an ownership assumption in the adapter.

## Run

```sh
./scripts/check.sh
```

Requirements: Git, CMake >= 3.20, a C11 compiler, and the central AROS storage
preflight in `~/aros-sdk`. `AROS_SDK_ROOT` can select its location. Register the
workspace according to that SDK's workflow before building. The current run is
host-only; it uses the Linux compiler, not an AROS SDK or guest image.

The dependency is pinned to Rigel
[`fba04250f5e9659709111aed3f2ae5eae6305971`](https://github.com/JJDSNT/rigel/tree/fba04250f5e9659709111aed3f2ae5eae6305971).
The first invocation needs network access; later invocations reuse the checkout.
CMake rejects a different revision or tracked local changes. Dependency sources,
objects and executables stay in ignored `.work/`; no Rigel sources or artifacts
are included in the tracked project. Rigel's CPU harness and submodules are not
built. This experiment does not establish redistribution permissions.

The build is `.work/build-codex/`. It produces `libchipset.a`, `librigel.a` and
`test_adapter`. A single scenario can be run through CTest after the same storage
preflight, for example:

```sh
~/aros-sdk/tools/disk-check.sh .work/build-codex
ctest --test-dir .work/build-codex -R adapter_copper --output-on-failure
```

For memory instrumentation, reconfigure the same build:

```sh
./scripts/check.sh -DCHIPSET_SANITIZERS=ON
```

Use `-DCHIPSET_SANITIZERS=OFF` to return to the ordinary build. Both the adapter
and Rigel are instrumented when enabled. None of these outputs is an AROS
resident library. LeakSanitizer needs an environment without ptrace; the recorded
instrumented run was performed outside the managed sandbox with permission.
See [the validation record](../AI_context/evidence/adapter-host.md).

## Exercised contract

The private API is [`include/chipset.h`](../include/chipset.h), implemented in
[`src/chipset.c`](../src/chipset.c). Its types and reuse of Rigel event flags are
experimental and carry no public ABI promise.

| Boundary | Experiment |
| --- | --- |
| Selection | A zeroed configuration creates a pass-through instance without a Rigel context. Only explicit `CHIPSET_PROFILE_RIGEL` enables the new path. Invalid explicit configuration fails, without selecting another backend. |
| Lifetime | One Rigel context per active adapter. The caller owns RAM and callback state until close. Reset preserves RAM; reset and close deassert an outstanding IPL. Calls are serialized on one host thread; callbacks cannot reenter. |
| Memory | The host lends a byte array mapped at guest address zero. DMA callbacks assemble/store logical big-endian words without assuming host alignment or endianness. Stores notify the host after the bytes are visible. |
| MMIO | CPU-visible addresses and access widths go through Rigel's existing MMIO decoder. `UNMAPPED` permits host routing; `UNSUPPORTED` and `ERROR` do not permit fallback into a second chipset. Ordinary RAM remains host-owned. |
| Time | MMIO first synchronizes to a host-supplied absolute CCK timestamp. The adapter exposes Rigel's next deadline and event flags. It rejects backward timestamps and deltas above `UINT32_MAX`, matching the core's current internal step width. |
| Interrupts | Sample IPL after stepping and after MMIO, including writes that change IRQ state without advancing time. Notify the host on both assertion and deassertion. No CPU interrupt handler is invoked here. |
| DMA/code coherence | The required `dma_changed` hook receives mapped guest address and byte count after each store. A future host integration must invalidate code translations before the CPU resumes. This experiment observes notifications; it has no JIT cache. |

The fixture uses ECS/PAL with 512 KiB or 1 MiB. The pinned revision's DMA
callback path wraps ECS at 1 MiB, introduced in
[`7cb7d33`](https://github.com/JJDSNT/rigel/commit/7cb7d33c1060b27939694f241161569623149731).
This is a configuration detail for these fixtures, not a reason to block the
integration or a permanent limit for the project. The adapter can evolve with
the selected Rigel revision and memory configuration.

## Evidence provided by the tests

[`tests/test_adapter.c`](../tests/test_adapter.c) contains original fixtures
using the real core and only public Rigel headers. No mock chipset, private
Rigel structure, ROM or proprietary asset is used.

| Scenario | Observation checked |
| --- | --- |
| `default` | Register/CIA accesses remain unhandled and read outputs remain untouched when Rigel is not selected. |
| `selection` | Explicit selection, rejection of missing hooks, independent context state and ECS/PAL identity. |
| `mmio` | Byte/word/long logical values, CIA byte access, unsupported widths/alignment, unowned addresses and timestamp synchronization. |
| `irq` | Masked request, enable, immediate level 3 assertion, acknowledgement, deassertion and close while asserted. |
| `blitter` | DMA disabled versus enabled; CPU-written source bytes copied into the same host RAM; busy/completion, BLIT IRQ, exact post-store notifications, and a transfer ending at the RAM boundary. |
| `copper` | A host-written MOVE/MOVE/WAIT list fetched by Copper changes COLOR00 and raises a software IRQ through INTREQ. |
| `timing` | Deadline advancement, scanline event, same-time accesses, rejection of backward/oversized steps and preservation of read output on errors. |
| `lifecycle` | Repeated create/reset/close, IRQ deassertion, reset of chipset time/registers and preservation of caller RAM. |

The backing RAM is deliberately unaligned and has guard bytes. DMA callbacks
check mapped addresses, lengths and completed store values. These tests validate
adapter behavior against this revision, not every hardware access semantic or
the fidelity of the emulated chips.

## Next integration boundary

The existing m68kemu sources were inspected read-only at AROS
`24ae2bc768f9c9217ef56775b20a3ef91158e532`. Useful host entry points include
`m68k_chipset_read8/write8/read16/write16`, the context's chipset lifetime,
`m68k_chipset_poll_irq`, and `m68k_engine_invalidate_range`. Native interrupt
servers and graphics/audio bridges also refer to existing chipset state, so
redirecting MMIO alone is not a complete integration.

The [native follow-up](native-experiment.md) now validates an AROS build and a
private resident library. The next boundary is an isolated m68kemu integration
proposal. That proposal needs to choose an explicitly opted-in context
selection/lifetime boundary, connect DMA notifications to the execution engine,
and provide a host scheduling policy for CCK time and IRQ delivery. The engine's
retired-instruction budget must not be treated as measured CPU cycles. Supplying
timestamps here deliberately leaves that question visible.

Activation must be explicit; installing the library or recognizing a JST
executable name must not activate it. The
pass-through scenario verifies the adapter's default only; it is not a regression
test of existing AROS programs. Video/audio presentation, input, bus contention,
native API coherence, takeover/restore, unmodified JST execution and actual slave
compatibility remain unqualified. Packaging as `chipset.library` remains the
preferred hypothesis, subject to what the native integration demonstrates.
