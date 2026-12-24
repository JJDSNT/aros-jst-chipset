# Status

The goal is complete playback of State of the Art with the original JST on AROS
m68kemu, followed by a clean return to AROS. **It runs and
is visible in [an AROS window](video-window.md), with [sound](sound.md), and F10, the slave's
exit key, [ends it](evidence/keyboard/README.md).** There is no joystick or mouse yet.

Checked on 2026-12-24 with AROS `d02e9b6ff6`, hosted x86_64:

| Part | Result |
| --- | --- |
| Adapter and sound queue on Linux | 15 tests pass |
| [Synchronization by events](synchronization.md) | Same picture, sound, serial output and interrupts as step by step, for [about half the time](evidence/performance/README.md) |
| `chipset.library` in AROS | Loading, explicit activation, refusal of missing or incompatible libraries, and unloading pass |
| m68kemu integration | 68k programs pass for Chip RAM, registers, Copper, Blitter, interrupts and arguments |
| `LoadView()` and `ActiView` | Pass for selected programs; AROS's own display is kept; other programs behave as before |
| JST and the State of the Art slave | Load and return in `TEST` mode |
| Rigel's picture in an AROS window | Passes with synthetic frames: colours, whole frames, a blocked window, closing |
| Rigel's sound through AHI | Passes with a silent driver, a stalled card and no card. [Measured](evidence/sound/README.md): no drift in 10 minutes, a few short gaps |
| MIDI from the emulated serial port | Reaches CAMD complete, in order and in time, from a 68k test program |
| That MIDI through a SoundFont | [Heard](evidence/synth/README.md) together with Paula, about 80 ms after it. No real program plays yet |
| m68kemu's own Paula bridge | Unchanged for programs that did not select the chipset |
| Full demo | **Picture and sound** at full speed on one machine with virtual devices; not compared with an Amiga |
| Sound on a real display and output | [Breaks up](evidence/sound/host.md) on the development machine: a frame takes longer than it lasts |
| Other processors, timing accuracy | Not tested |

`make demo` runs 81 checks for these parts; see the [recorded results](evidence/sound/README.md).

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
subsystem as a whole is not qualified: the causes of gaps and lost sound, a real sound
device, fidelity against an Amiga and a lower delay are open.

### Next

The [roadmap](roadmap.md) has these items (track Q), compatibility with JST including the
keyboard (track J), the chipset for native programs (track L), and MIDI through the
serial port (track S), with their dependencies and completion criteria.

Selected contexts use the m68kemu interpreter. The JIT is future work and is
refused for them before any engine library is opened.
