# Rigel's picture in an AROS window

`ChipsetRun WINDOW FILE ARGS` shows the picture of the emulated chipset in a window
on the default public screen. Without `WINDOW`, `ChipsetRun` behaves as before and
nothing below is active. To see it, use `make watch`, which adds [sound](sound.md).

This is a private experiment, like the rest of the interface. The names, structures
and vectors here may change or disappear, and it is not a proposal for a graphics
driver or a public API.

## Who does what

| Part | Responsibility |
| --- | --- |
| Rigel | Completes a frame and keeps it until the next one is ready |
| `chipset.library` | `chipset_frame()` describes the last completed frame; no graphics code |
| m68kemu provider | After each step that reports `RIGEL_EVENT_FRAME_READY`, calls the receiver registered for this program, with the picture and the sound made since |
| `ChipsetRun` | Registers the receiver, holds the program to 50 frames a second, ends it on request |
| `ChipsetRun window` process | Owns the window and its Intuition events, and draws |

m68kemu still runs the program synchronously inside `ChipsetRun`'s own process. Only
that task touches Rigel's context. A second process is needed because the first is
busy until the program ends.

## Contracts

**Frame** ([`include/chipset.h`](../include/chipset.h)). `struct ChipsetFrame` gives the
pixels, format, size, bytes per row, field, resolution and number. The only format is
`CHIPSET_PIXEL_XRGB32`: `0x00RRGGBB` values in the host's byte order. (Rigel's
documentation says `0xRRGGBBAA`, but its palette code produces the former; a test
checks this.) A receiver must refuse a format it does not know. The size may change
from one frame to the next, with the program's display window. The pixels belong to
Rigel and are valid only until the next chipset operation.

**Receiver** ([`native/chipset_frames.h`](../native/chipset_frames.h)). `output()` gets the
emulated time, the picture (`NULL` if nothing was displayed) and any sound. It runs on
the task that executes 68k code, between two instructions. It must copy what it wants to
keep and must not call the chipset. Returning `FALSE` ends the program. m68kemu's
private vector 8 registers a receiver for the programs started by one task; other
programs never see it. The caller removes it after its program has returned.

**Handover** ([`native/chipset_window.c`](../native/chipset_window.c)). There are three
pictures, each with one owner at a time:

- the program's task fills `incoming`;
- `newest` waits to be collected;
- the window's process reads `shown`.

Each side only exchanges its own picture with `newest`, which takes a few instructions
under `Forbid()`. The program therefore never waits for the window, and the window never
reads a picture being written. There is no queue: a frame that was not collected in
time is overwritten by the next. An Exec signal tells the window's process to look.

**Pace.** `ChipsetRun` delays a program whose emulated clock is ahead of real time (PAL,
49.92 frames a second). This never depends on the window. A program that is behind
catches up a short delay; after more than 100 ms, the lost time is given up.

**Ending.** The close gadget sets a flag. At its next frame, the program's task sees it
and ends the program, so nothing is interrupted halfway. `ChipsetRun` then removes the
receiver, asks the window's process to finish, waits until it is gone and frees the
pictures. The result is 0, because the user asked for it. If the window cannot be
opened, the program is not started and the reason is printed.

## Tests

- `adapter_frame` (`make test`): size, number, format and colour of a real Rigel frame.
- `chipset-window-tests` (`make check-aros`): synthetic frames, without m68kemu or
  Rigel. It checks the colours read back from the window, both resolutions, a sender
  that interrupts the window anywhere in its work to look for mixed frames, 200 frames
  sent while drawing is blocked, the close gadget, and that nothing is left open.
- `make playback`: State of the Art, with the [recorded result](evidence/state-of-the-art-window/README.md).

## Limits

- Tested on hosted x86_64 only. The code does not assume a byte order, but no
  big-endian machine has run it.
- The public screen needs 15 bits a pixel or more. On a screen too small for 720x568,
  the picture has half the size.
- The two fields of an interlaced picture are shown one after the other.
- Rigel does not report the resolution. `hires` is derived from the width, and is
  wrong for a high resolution display window narrower than 512 pixels.
- Closing the window ends the program at once, without the slave's own exit. A
  screen or memory it still holds from AROS is not returned; m68kemu treats a
  program stopped by an error in the same way.
- If the program is waiting inside a native AROS call, it ends when that call returns.
- Keys reach the program while the window is active: see [below](#keyboard). There is no
  joystick or mouse yet.

## Keyboard

While the window is active, its raw keys go to the emulated keyboard. They travel as on an
Amiga: over CIA-A's serial line, one at a time, each after the program has acknowledged the
one before. The slave's exit key, F10 for State of the Art, therefore works without any
special treatment here.

- AROS's key repetition is not passed on, since an Amiga keyboard does not repeat.
- Keys held when the window stops being active are released.
- `m68kemu` takes keys once for each video frame, so they arrive up to 20 ms later.
- Without `WINDOW` there is no keyboard. The power-up codes and the reset by
  Ctrl-Amiga-Amiga are not emulated.

[Evidence](evidence/keyboard/README.md).
