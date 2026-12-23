# Status

The goal is complete playback of State of the Art with the original JST on AROS
m68kemu, followed by a clean return to AROS. **It does not play yet.** JST and the
slave load and return in `TEST` mode. Full execution takes over the display and then
stops at a cache instruction, before the demo starts, and returns to AROS.

Checked on 2026-12-22 with AROS `d02e9b6ff6`, hosted x86_64:

| Part | Result |
| --- | --- |
| Adapter on Linux | 8 scenarios pass |
| `chipset.library` in AROS | Loading, explicit activation, refusal of missing or incompatible libraries, and unloading pass |
| m68kemu integration | 68k programs pass for Chip RAM, registers, Copper, Blitter, interrupts and arguments |
| `LoadView()` and `ActiView` | Pass for selected programs; AROS's own display is kept; other programs behave as before |
| JST and the State of the Art slave | Load and return in `TEST` mode |
| Full demo | **Does not play** |
| Other processors, timing accuracy, speed | Not tested |

`make demo` runs 58 checks for these parts; see the [recorded results](evidence/m68kemu-aros-d02e9b6/README.md).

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

Two findings are about m68kemu in general, not about the chipset, and need its
maintainers' view:

- **Cache instructions.** `CPUSHA`, `CINV` and `MOVE16` raise an exception when the
  program has its own Line-F handler. This is what stops the demo now.
- **`View` has no native twin.** `LoadView()` never updates the program's
  `ActiView` and passes 68k memory to native code. The patch corrects this only for
  programs that selected the chipset.

Self-contained tasks:

1. Cache instructions with a program's own Line-F handler, with a 68k fixture.
2. Presentation of Rigel frames in an AROS window or screen.
3. Paula audio output through AROS.
4. Keyboard input to the emulated CIA, including the slave's F10 exit key.
5. Chipset time while a native call blocks the program.

Selected contexts use the m68kemu interpreter. The JIT is future work and is
refused for them before any engine library is opened.
