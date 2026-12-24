# chipset.library for native programs: specification draft

Milestone L1 of the [roadmap](roadmap.md). **A draft, implemented in part and not frozen:** names and numbers may
change until version 1 is agreed (L5). `include/libraries/chipset.h` and the Autodocs in `native/api/` are the
exact description; this page explains the choices. m68kemu still uses the private interface (`include/chipset.h`).

| Implemented and tested in AROS | Not yet |
| --- | --- |
| Creation, reset, attributes, `RunChipset()`, registers, CIAs, pictures, sound, keyboard, both hooks, errors | Joystick and mouse, serial, OCS, NTSC (`CHIPSETERR_Unsupported`) |

Changed while implementing it: `error` comes before the tags and `events` before `until`, because AROS wants tags and 64-bit
numbers last; writing a register says whether it could be written; `CHIPSETEV_FAULT` reports DMA beyond Chip RAM, which
would otherwise stop time silently; Copper macros are called `CHIPCOP_...`, since `<graphics/copper.h>` has `COPPER_WAIT`;
register offsets are `CREG_...`, since the pointers in `<hardware/custom.h>` are 8 bytes wide on a 64-bit processor.

## What it offers

A program creates a *chipset*: a complete, independent Amiga chipset with its own Chip RAM and its
own clock. It writes Copper lists, bitplanes and samples there, sets registers, lets time pass, and
collects pictures and sound. No 68k code and no real Amiga hardware takes part.

The library does **not** open windows, play sound, keep real time, or know about MIDI, CAMD, AHI, JST
or m68k programs. Showing and playing are the program's business, with example code to copy.

## Rules

1. **Only on request.** Opening the library creates nothing and changes nothing.
2. **No silent substitutes.** What cannot be done fails with an error code. An unknown tag in the
   chipset's own range is an error too, so an old library never ignores a new request.
3. **One task at a time for each chipset.** Different chipsets may run in different tasks at once. The
   library starts no tasks and never waits.
4. **Time is counted in colour clocks** from creation or reset, 64 bits, and passes only inside
   `RunChipset()`. Same input at the same times, same output, on every processor.
5. **Chip RAM is big-endian**, as on an Amiga. Access it through the macros below.
6. **What a call returns by pointer** belongs to the library and stays valid until the next call for
   the same chipset.
7. **Structures grow only at the end** and start with their size, which the caller fills in.

## Functions

| Function | Purpose |
| --- | --- |
| `struct Chipset *CreateChipsetA(ULONG *error, struct TagItem *tags)` | A chipset at time 0. `NULL` and a code when it cannot be had |
| `void DeleteChipset(struct Chipset *)` | Accepts `NULL` |
| `void ResetChipset(struct Chipset *)` | As after power-on. Chip RAM and streams' settings are kept |
| `BOOL GetChipsetAttr(struct Chipset *, ULONG attribute, UQUAD *value)` | Time, interrupt level, model, clock rate, Chip RAM |
| `ULONG RunChipset(struct Chipset *, ULONG events, UQUAD until)` | Lets time pass until then, or until one of the wanted events. Returns those that happened |
| `UWORD ReadChipsetReg(struct Chipset *, ULONG offset)` | A custom register, now, by `CREG_...` |
| `BOOL WriteChipsetReg(struct Chipset *, ULONG offset, UWORD value)` | |
| `UBYTE ReadChipsetCIA(struct Chipset *, ULONG cia, ULONG reg)`, `WriteChipsetCIA()` | The two CIAs |
| `BOOL GetChipsetFrame(struct Chipset *, struct ChipsetFrame *)` | The last complete picture |
| `BOOL SetChipsetSoundRate(struct Chipset *, ULONG rate)`, `ULONG ReadChipsetSound(struct Chipset *, WORD *, ULONG frames)` | Sound, in pairs of samples |
| `BOOL ChipsetKey(struct Chipset *, UBYTE code, BOOL down)` | Keyboard. `FALSE`: full, try later |
| `void SetChipsetPort(struct Chipset *, ULONG port, ULONG state)` | Joystick or mouse (after J2) |
| `ULONG ReadChipsetSerial(struct Chipset *, struct ChipsetSerialWord *, ULONG)`, `WriteChipsetSerial()` | Serial words with their time (after S2) |

**Tags for `CreateChipsetA()`:**

| Tag | Values | If absent |
| --- | --- | --- |
| `CHIPSETA_Model` | `CHIPSET_OCS`, `CHIPSET_ECS` | ECS |
| `CHIPSETA_Video` | `CHIPSET_PAL`, `CHIPSET_NTSC` | PAL |
| `CHIPSETA_ChipRAMSize` | 512 KiB, or 1 MiB with ECS | 512 KiB |
| `CHIPSETA_ChipRAM` | The caller's own memory of that size | Allocated and cleared; ask for it with `CHIPSETA_ChipRAM` |
| `CHIPSETA_SoundRate` | 0, or 8000 to 192000 | 0, no sound |
| `CHIPSETA_InterruptHook` | Called when the interrupt level changes | None |
| `CHIPSETA_MemoryHook` | Called after DMA has written to Chip RAM. For emulators that keep translated code | None |

Hooks run inside the call that causes them and must not call the library for that chipset.

**Events:** `CHIPSETEV_FRAME`, `CHIPSETEV_INTERRUPT` (a source enabled in `INTENA` was raised) and
`CHIPSETEV_FAULT`. `RunChipset()` stops exactly at the event, so a program can change registers in
the middle of a frame without knowing about deadlines.

**Errors:** `CHIPSETERR_NoMemory`, `CHIPSETERR_BadValue`, `CHIPSETERR_Unsupported` (a tag or
combination that this version does not know), `CHIPSETERR_InUse` (Chip RAM overlaps
another chipset's).

**Chip RAM macros:** `ChipPutWord(ram, offset, value)`, `ChipPutLong()`, `ChipGetWord()`, and
`CHIPCOP_MOVE(reg, value)`, `CHIPCOP_WAIT(x, y)` for lists. Correct on both byte orders.

## Examples

[`examples/copper.c`](../examples/copper.c) is a complete small program: bars of colour, in a window. [`demo/farol`](../demo/farol) is the
beginning of a larger one, with sound.

## Versions

- The library's version number decides which functions exist. `OpenLibrary("chipset.library", n)`.
- Functions are only added at the end. A function's meaning does not change.
- Until version 1 nothing may rely on the public functions.
- **m68kemu** moves to the same functions if the measured cost allows it. It asks for the
  time after every 68k instruction, so a private fast path may have to remain beside them.

## What must change underneath

| Need | Now | Milestone |
| --- | --- | --- |
| Model, video standard | Fixed to ECS, PAL. Rigel has both choices; sizes and clock are assumed in `ChipsetRun` | J5 |
| Two chipsets at once | Rigel shares its log functions and some counters between contexts | L2 |

## Autodocs

Each function has a file of its own in `native/api/` with one Autodoc, because AROS's `gendoc.py` reads only the first in each
file. It also knows only certain titles, such as `INPUTS` and `RESULT`, alone on their line after four spaces; anything else is
taken for text of the section before. `scripts/check-autodocs.py`, part of `make test`, checks that, and that synopsis, function and `chipset.conf` agree.

## Decided by the owner

On 2026-12-24:

1. The public name is **`chipset.library`**.
2. Registers are accessed **by offset**, with the hardware's meaning and side effects.
3. Chip RAM is **512 KiB** unless the program asks for another size when it creates the chipset.
4. The interface is independent of JST and m68kemu, allows several independent chipsets, and shows nothing of
   Rigel's internals.
5. Configuration, life cycle, passing of time, registers, memory, and input and output are separate groups
   of functions.
6. Every public function has an Autodoc in the style of AmigaOS and AROS.
7. The first native demonstration uses the public interface only.
