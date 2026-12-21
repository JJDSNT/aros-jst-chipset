# Native chipset.library experiment

This document records the native-only qualification stage. The later
[m68kemu/JST checkpoint](state-of-the-art-integration.md) implements the explicit
launcher and CPU/MMIO integration, passes the exact demo loader test, and
records the current video-preparation blocker. Statements below about remaining
m68kemu work describe the earlier native-only boundary.

The adapter now also builds as an experimental native AROS `chipset.library`.
Native clients exercise it through an AROS library vector and a private C
function table. The complete path has run in hosted x86_64 AROS with the
qualified SDK pair, without changes to AROS or Rigel source.

This validates library loading, calls, callbacks, context isolation and lifetime
on AROS. It is not yet a connection to m68kemu or execution of JST.

## Explicit activation

The user requires explicit activation in the eventual m68kemu integration.
Installation, executable names and register accesses must not select the
provider. The experimental client already implements that rule:

```c
struct ChipsetConnection connection = {0};
enum ChipsetConnectResult result =
    chipset_native_connect(&connection, requested_profile);
```

`requested_profile` must come from an explicit host choice for that guest
context. Its eventual launch/configuration source has not been implemented.

| Request or outcome | Client behavior |
| --- | --- |
| `CHIPSET_PROFILE_EXISTING` (zero/default) | Return `CHIPSET_CONNECT_DISABLED` without calling `OpenLibrary`. Leave the existing host chipset responsible. |
| `CHIPSET_PROFILE_RIGEL` | Explicitly open `chipset.library` version 1 and request its private interface. |
| Library absent or unable to initialize | Return `CHIPSET_CONNECT_UNAVAILABLE`; do not select the existing backend as a substitute for the requested provider. |
| Interface refused, wrong layout/version, or missing function | Close the acquired library reference and return `CHIPSET_CONNECT_INCOMPATIBLE`. |
| Unknown profile or an already connected object | Return `CHIPSET_CONNECT_INVALID`. |

No global library base or automatic library initialization is linked into the
client. The acquired library reference and interface belong to the connection.
The caller must close every context before disconnecting, and must handle a
failed explicit request as an error. No process name or JST-specific code is
used to activate the library.

These are native client rules tested here. They do not imply that m68kemu
already accepts a corresponding option.

## Private interface and implementation

- [`native/chipset.conf`](../native/chipset.conf) defines the AROS library and its
  single experimental `ChipsetGetInterface(abi, size)` vector.
- [`include/chipset_provider.h`](../include/chipset_provider.h) describes the
  function table. It reuses the adapter's context operations; the ABI and layout
  must match exactly. This is not a proposed stable public chipset ABI.
- [`native/provider.c`](../native/provider.c) exposes those operations from the
  resident library.
- [`native/client.c`](../native/client.c) and
  [`native/chipset_native.h`](../native/chipset_native.h) implement explicit
  connection and release.
- [`native/runtime.c`](../native/runtime.c) gives the resident provider its own
  AROS C runtime bases. AROS's C runtime is per task; borrowing the first CLI
  command's bases would be unsafe after that command exits. A small native
  helper process owns the CRT until library expunge. It does not execute a 68k
  CPU or emulate guest hardware. This follows the owner-held CRT approach
  already exercised in the local inference project.

The adapter and unmodified Rigel core are linked into the library. The clients
link the loader, not a second copy of the chipset. After an explicit connection,
the same fixtures used by the static experiment call the library's function
pointers. Chip RAM stays in the caller; DMA and IRQ hooks cross back into that
caller. Calls remain serialized, as required by the private adapter contract;
concurrent provider use has not been qualified.

## Reproduce

```sh
python3 scripts/check-aros.py
```

Requirements: the registered workspace, Python >= 3.11, CMake >= 3.20, Git,
the qualified hosted x86_64 SDK pair, Linux user/mount namespaces with overlayfs,
Xvfb (`xvfb-run`), and a host `genmodule` from the registered Codex AROS base
build. The default generator is read-only input; this experiment does not run
`make` in the AROS tree or build a new OS image/toolchain.

`--pair /absolute/versioned/pair` and `--genmodule /absolute/path` can select
those inputs. By default the driver resolves `~/aros-sdk/hosted-x86_64/current`
once and pins the resolved path throughout the build and runs. The paired
compiler wrappers supply their own SDK sysroot. `AROS_SDK_ROOT` selects the
central storage-preflight location if needed.

The build stays in `.work/aros-codex/`. It produces the native static test,
`chipset.library`, the explicit-activation client and the provider test client.
The incompatible library is a separate negative-control artifact, not the
provider. No binary is installed outside the private stages/guests.

The driver checks storage before building and before each guest. It creates
content-keyed stages, keeps the current stage and its predecessor, and runs
three fresh overlay guests over the read-only reference image. Each gets its
own upper layer, 192 MiB guest RAM and an automatic Xvfb display. All use the
reference kernel and bootstrap. The overlays are unmounted on success or
failure; logs, upper layers and a manifest of lower layers remain under
`.work/aros-runs-codex/`. No image is copied per run, and no TAP or fixed host
port is used. Hosts whose sandbox prevents display/guest execution need to run
the driver outside that sandbox; the successful recorded run did so with
permission.

`--run-only` reuses the retained artifacts after checking SDK and build-input
identity. Run without this option after changing native build inputs. The
driver uses timeouts, checks every expected guest result, checks for crash
messages, and requires a clean guest shutdown.

## Recorded results

The [native validation record](../AI_context/evidence/adapter-aros.md) and
[captured results](../AI_context/evidence/native-aros/manifest.json) preserve the
inputs and outputs outside disposable build directories.

| Fresh guest | Checks | Result |
| --- | ---: | --- |
| Library absent | 4 activation checks and the 8 static adapter scenarios | 12 passed |
| Incompatible library installed | Default/invalid requests, explicit rejection and disabled behavior afterwards | 4 passed |
| Functional library installed | Activation and interface negotiation, mixed selected/unselected contexts, 8 provider scenarios, expunge/reload and repeated Copper/blitter execution | 19 passed |

In particular, a default connection left the library unloaded even when its
file was installed. Once an opted-in client loaded it, a disabled connection
did not acquire a library reference or change the active connection. The mixed
case routed selected accesses into Rigel while unselected accesses remained
unhandled. Missing and incompatible explicit requests returned distinct errors.

The first client command ended before later commands created contexts and ran
DMA/IRQ tests. Expunge removed the library, a disabled request left it unloaded,
and subsequent explicit use reloaded it successfully. The fixtures still use
explicit CCK timestamps and the same modest memory configuration as the host
experiment; neither is a CPU timing or hardware-fidelity qualification.

## Remaining m68kemu work

The next boundary is a separately evaluated m68kemu integration proposal:
an explicit per-context configuration, provider lifetime tied to that context,
MMIO routing, DMA/JIT coherence, IRQ delivery, and a CPU/chipset scheduling
policy. The launch mechanism must carry the explicit choice without modifying
JST's command line interface or selecting by its executable name. Native
graphics/audio service state, takeover/restore and unmodified JST/slave execution
still require their own evidence. No upstream source or repository was modified.
