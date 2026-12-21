# Native adapter/provider validation — 2026-12-21

## Inputs and commands

- Qualified hosted x86_64 pair:
  `2026-12-12-37ec9a91d0-image`, AROS
  `37ec9a91d0019d6b86d0e383377b3b87d8c6763e`.
- Paired compiler: GCC 10.5.0, binutils 2.32. The compiler wrapper supplied the
  pair's own `guest/Developer` sysroot. No toolchain or AROS image was rebuilt.
- Rigel: `fba04250f5e9659709111aed3f2ae5eae6305971`, unchanged private checkout,
  core only; ECS/PAL fixture configuration as in the host experiment.
- Native library generated with the read-only `genmodule` from the registered
  Codex base build. Its hash, SDK manifest hash, kernel/bootstrap hashes, source
  input hashes and all test artifact hashes are preserved in
  [manifest.json](native-aros/manifest.json).

Final command, from the repository root, outside the managed sandbox with
permission:

```sh
python3 scripts/check-aros.py
```

The native core and adapter were built incrementally by CMake in Debug mode.
Native wrappers/clients were compiled with the SDK, with warnings treated as
errors. The resulting `chipset.library` contains the same adapter and Rigel core;
the provider clients call its private function table, without linking a second
copy of the core. Build output: [build.log](native-aros/build.log).

The central storage preflight passed before builds and guests. Each fresh guest
used overlayfs with the unchanged reference guest as the lowest read-only layer,
192 MiB RAM and an automatically allocated Xvfb display. No full guest copy,
TAP, fixed port or upstream change was needed. Each guest shut down with exit
status zero; its overlay was then unmounted. No bootstrap/display process
remained after the run.

## Native results

```text
absent: 12 checks passed
incompatible: 4 checks passed
installed: 19 checks passed
PASS native AROS chipset integration boundary
```

The captured outputs are:

| Guest | Results | Boot |
| --- | --- | --- |
| Absent library | [12 reports](native-aros/absent/results.json) | [boot.log](native-aros/absent/boot.log) |
| Incompatible library | [4 reports](native-aros/incompatible/results.json) | [boot.log](native-aros/incompatible/boot.log) |
| Functional library | [19 reports](native-aros/installed/results.json) | [boot.log](native-aros/installed/boot.log) |

The absent case ran all eight original adapter scenarios as native AROS code.
The installed case ran them again through the resident library, then expunged
and reloaded the library and repeated Copper/blitter execution.

Key activation observations, captured from the installed case:

```text
ACTIVATION disabled PASS loaded_before=0 loaded_after=0
ACTIVATION active PASS loaded_before=0 loaded_after=1
ACTIVATION disabled PASS loaded_before=1 loaded_after=1
ACTIVATION negotiation PASS loaded_before=1 loaded_after=1
ACTIVATION mixed PASS loaded_before=1 loaded_after=1
ACTIVATION expunge PASS loaded_before=1 loaded_after=0
ACTIVATION disabled PASS loaded_before=0 loaded_after=0
```

The mixed case checked that a disabled connection did not acquire a library
reference, a selected context handled MMIO through Rigel, and an unselected
context left that access unhandled and preserved the read-output sentinel. The
missing/incompatible controls checked distinct error returns and empty
connections, rather than fallback. Invalid profiles did not load a provider.
Negotiation rejected a different ABI and a different interface size.

The first client CLI command exited before the later provider scenarios ran.
This exercises the library-owned C runtime lifetime across successive commands.
Explicit expunge removed the library and stopped its CRT helper; subsequent
explicit requests loaded a fresh provider successfully.

## Harness corrections before the final run

The first managed-sandbox guest reached its test commands, but its display
driver failed and the guest did not terminate. That attempt is not counted as a
successful run. Execution outside the sandbox restored the expected reference
boot. A separate cleanup failure showed that Xvfb could retain the guest mount
as its working directory. The launcher now starts Xvfb outside that mount and
changes directory only for the bootstrap process. The final three-guest run
passed with clean shutdowns and successful unmounts.

## Host regression after native changes

`./scripts/check.sh` was rerun outside the sandbox with the retained
`CHIPSET_SANITIZERS=ON` build. All eight host scenarios passed in 0.25 seconds,
with no ASan/UBSan/LeakSanitizer diagnostic. Native AROS itself was not built or
tested with those sanitizers. Shell syntax, Python syntax and whitespace checks
also passed.

## Qualified boundary and remaining work

This establishes native AROS loading/calling of the experimental library,
explicit selection, rejection of unsuitable providers, context separation,
shared-memory DMA/callbacks, IRQ callbacks, and the tested reset/expunge/reload
paths. It does not establish m68kemu integration, an implemented m68kemu opt-in
setting, JIT invalidation, CPU/chipset timing, native graphics/audio coherence,
unmodified JST execution or slave compatibility. The interface remains private
and experimental; concurrency has not been qualified.
