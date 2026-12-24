# Status

The goal is complete playback of State of the Art with the original JST on AROS
m68kemu, followed by a clean return to AROS. **It runs and
is visible in [an AROS window](video-window.md), with [sound](sound.md).** It does not take
keyboard input yet, so it cannot leave through the slave's exit key.

Checked on 2026-12-24 with AROS `d02e9b6ff6`, hosted x86_64:

| Part | Result |
| --- | --- |
| Adapter and sound queue on Linux | 11 tests pass |
| `chipset.library` in AROS | Loading, explicit activation, refusal of missing or incompatible libraries, and unloading pass |
| m68kemu integration | 68k programs pass for Chip RAM, registers, Copper, Blitter, interrupts and arguments |
| `LoadView()` and `ActiView` | Pass for selected programs; AROS's own display is kept; other programs behave as before |
| JST and the State of the Art slave | Load and return in `TEST` mode |
| Rigel's picture in an AROS window | Passes with synthetic frames: colours, whole frames, a blocked window, closing |
| Rigel's sound through AHI | Passes with a silent driver, a stalled card and no card. [Measured](evidence/sound/README.md): no drift in 10 minutes, a few short gaps |
| m68kemu's own Paula bridge | Unchanged for programs that did not select the chipset |
| Full demo | **Picture and sound** at full speed on one machine; not compared with an Amiga |
| Other processors, timing accuracy | Not tested |

`make demo` runs 70 checks for these parts; see the [recorded results](evidence/sound/README.md).

## Known AROS problem

A command started from a Shell can receive the C runtime base of a program that
has already ended, and crash (AROS #2100). A program that opens a library using
posixc is enough; neither m68kemu nor `chipset.library` is needed. `chipset.library`
does not use the C runtime libraries, but `m68kemu.library` does. The tests run
each command in its own process to avoid it. If AROS crashes on the *next* command
after `ChipsetRun` in an interactive Shell, suspect this first.

## Where to continue

The [investigation](state-of-the-art-integration.md) has the diagnosis, the source
locations and the next experiments in order.

Three findings are about m68kemu in general, not about the chipset, and need its
maintainers' view:

- **Low memory.** m68kemu keeps its own code at `$100`-`$1BF` and drops a program's
  writes there. WHDLoad slaves own that memory. A separate, removable patch moves
  that code to the ROM area for programs that selected the chipset.
- **Cache instructions.** `CPUSH`, `CINV` and `MOVE16` raise an exception when the
  program has its own Line-F handler. A separate, removable patch corrects the first
  two for programs that selected the chipset.
- **`View` has no native twin.** `LoadView()` never updates the program's
  `ActiView` and passes 68k memory to native code. The patch corrects this only for
  programs that selected the chipset.

### Sound: integrated, not yet qualified

The emulated Paula plays through AHI, and that integration is complete. The sound
subsystem as a whole is not qualified until these are done:

1. **Root cause of the underruns and overruns.** The [long runs](evidence/sound/README.md)
   had a few irregular gaps, and the demo lost 168 ms of sound once. Record when each
   video frame and sound block was handed over, and compare with delays of the host.
2. **A real sound device.** All measurements used a test card that records what AHI's
   driver delivers. Listen to and record a real output, under WSL and on a Linux host
   with its own card.
3. **Fidelity against a reference Amiga.** Compare recordings of the same program:
   levels, the audio filter (nominal values now), modulation and stereo.
4. **Lower audiovisual delay.** Sound and picture appear about 120 ms after they were
   made. Look at the 100 ms queue target, the block size and AHI's low-level interface.
   Item 1 comes first, because a shorter queue leaves less room for delays.

Corrections to Paula itself belong in Rigel, which must stay independent of AROS and
AHI; everything about devices, buffers and delay belongs here.

### Other self-contained tasks

1. Keyboard input to the emulated CIA, including the slave's F10 exit key.
2. Chipset time while a native call blocks the program.

Selected contexts use the m68kemu interpreter. The JIT is future work and is
refused for them before any engine library is opened.
