# Status

The goal is complete playback of State of the Art with the original JST on AROS
m68kemu, followed by a clean return to AROS. **It does not play yet.** JST and the
slave load and return in `TEST` mode; full execution stops during video
preparation, before the demo starts.

Checked on 2026-12-22 with AROS `d02e9b6ff6`, hosted x86_64:

| Part | Result |
| --- | --- |
| Adapter on Linux | 8 scenarios pass |
| `chipset.library` in AROS | Loading, explicit activation, refusal of missing or incompatible libraries, and unloading pass |
| m68kemu integration | 68k programs pass for Chip RAM, registers, Copper, Blitter, interrupts and arguments |
| JST and the State of the Art slave | Load and return in `TEST` mode |
| Full demo | **Does not play** |
| Other processors, timing accuracy, speed | Not tested |

`make demo` runs 53 checks for these parts. They passed in three consecutive
runs, and once with the libraries built inside an AROS source tree instead; see
the [recorded results](evidence/m68kemu-aros-d02e9b6/README.md).

## Known AROS problem

A command started from a Shell can receive the C runtime base of a program that
has already ended, and crash (AROS #2100). A program that opens a library using
posixc is enough; neither m68kemu nor `chipset.library` is needed. `chipset.library`
does not use the C runtime libraries, but `m68kemu.library` does. The tests run
each command in its own process to avoid it. If AROS crashes on the *next* command
after `ChipsetRun` in an interactive Shell, suspect this first.

## Where to continue

The immediate problem is the guest's view of `GfxBase->ActiView` after
`LoadView(NULL)`. The [investigation](state-of-the-art-integration.md) has the
diagnosis, the relevant source locations and the next experiments in order.
Self-contained tasks from it:

1. Coherent `LoadView`/`ActiView` state for explicitly selected contexts, with a
   small 68k fixture that covers it. This unblocks everything below.
2. Presentation of Rigel frames in an AROS window or screen.
3. Paula audio output through AROS.
4. Keyboard input to the emulated CIA, including the slave's F10 exit key.
5. Chipset time while a native call blocks the program.

Selected contexts use the m68kemu interpreter. The JIT is future work and is
refused for them before any engine library is opened.
