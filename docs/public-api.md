# chipset.library for native programs: specification draft

2026-12-24. Milestone L1 of the [roadmap](roadmap.md). **A proposal for review: nothing here is
implemented, and no name is final.** Today's interface is private (`include/chipset.h`,
`include/chipset_provider.h`) and stays so until version 1 is agreed (L5).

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
| `struct Chipset *CreateChipsetA(struct TagItem *tags, ULONG *error)` | A chipset at time 0. `NULL` and a code when it cannot be had |
| `void DeleteChipset(struct Chipset *)` | Accepts `NULL` |
| `void ResetChipset(struct Chipset *)` | As after power-on. Chip RAM and streams' settings are kept |
| `ULONG GetChipsetAttr(struct Chipset *, ULONG attribute, UQUAD *value)` | Time, next event, interrupt level, model, clock rate, losses |
| `ULONG RunChipset(struct Chipset *, UQUAD until, ULONG events)` | Lets time pass until then, or until one of the wanted events. Returns those that happened |
| `UWORD ReadChipsetReg(struct Chipset *, ULONG offset)` | A custom register, now. `offset` as in `hardware/custom.h` |
| `void WriteChipsetReg(struct Chipset *, ULONG offset, UWORD value)` | |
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
`CHIPSETEV_SERIAL`. `RunChipset()` stops exactly at the event, so a program can change registers in
the middle of a frame without knowing about deadlines.

**Errors:** `CHIPSETERR_NoMemory`, `CHIPSETERR_BadValue`, `CHIPSETERR_Unsupported` (a tag or
combination that this version does not know), `CHIPSETERR_InUse` (Chip RAM overlaps
another chipset's).

**Chip RAM macros:** `ChipPutWord(ram, offset, value)`, `ChipPutLong()`, `ChipGetWord()`, and
`COPPER_MOVE(reg, value)`, `COPPER_WAIT(x, y)` for lists. Correct on both byte orders.

## The smallest program

```c
struct Chipset *chipset = CreateChipset(&error, CHIPSETA_Video, CHIPSET_PAL, TAG_DONE);
UQUAD ram, end;

GetChipsetAttr(chipset, CHIPSETA_ChipRAM, &ram);
write_copper_list((UBYTE *)(IPTR)ram + 0x1000);       /* colour bars */
WriteChipsetReg(chipset, COP1LCH, 0);
WriteChipsetReg(chipset, COP1LCL, 0x1000);
WriteChipsetReg(chipset, COPJMP1, 0);
WriteChipsetReg(chipset, DMACON, DMAF_SETCLR | DMAF_MASTER | DMAF_COPPER);
while (window_is_open()) {
    RunChipset(chipset, CHIPSET_FOREVER, CHIPSETEV_FRAME);
    if (GetChipsetFrame(chipset, &frame))
        show(&frame);                                 /* WritePixelArray() */
    wait_for_the_next_fiftieth();
}
DeleteChipset(chipset);
```

## Versions

- The library's version number decides which functions exist. `OpenLibrary("chipset.library", n)`.
- Functions are only added at the end. A function's meaning does not change.
- Until version 1 the public functions are not in the released library, and nothing may rely on them.
- **m68kemu** moves to the same functions if the measured cost allows it. It asks for the
  time after every 68k instruction, so a private fast path may have to remain beside them.

## What must change underneath

| Need | Now | Milestone |
| --- | --- | --- |
| Model, video standard | Fixed to ECS, PAL. Rigel has both choices; sizes and clock are assumed in `ChipsetRun` | J5 |
| Reasons for failure | `NULL` only | L1 |
| `RunChipset()` that stops at events | The caller steps from deadline to deadline | L1 |
| Two chipsets at once | Rigel shares its log functions and some counters between contexts | L2 |
| Library built with public functions, headers, stubs | One private function | L1 |

## Autodocs

Each function carries a block for AROS's `gendoc.py`, written with the code and checked by the tests.
A model for all of them:

```text
/*****************************************************************************

    NAME */
        AROS_LH3(ULONG, RunChipset,
/*  SYNOPSIS */
        AROS_LHA(struct Chipset *, chipset, A0),
        AROS_LHA(UQUAD, until, D0),
        AROS_LHA(ULONG, events, D2),
/*  LOCATION */
        struct ChipsetBase *, ChipsetBase, 9, Chipset)
/*  FUNCTION
        Lets the chipset's time pass. Copper, Blitter, display, sound, timers and
        interrupts happen in their proper order. Real time plays no part.
    INPUTS
        chipset - from CreateChipsetA().
        until   - time in colour clocks since the last reset, or CHIPSET_FOREVER,
                  which needs at least one event.
        events  - CHIPSETEV_... flags to stop at, or 0.
    RESULT
        The wanted events that happened at the time now reached; 0 when "until" was
        reached without any. A time in the past does nothing.
    NOTES
        One task at a time for each chipset. Pictures from GetChipsetFrame() become
        invalid. Read sound once for each frame, or the oldest is lost.
    EXAMPLE
        A program that waits for each picture: examples/copper.c
    SEE ALSO
        CreateChipsetA(), GetChipsetAttr(), GetChipsetFrame()
*****************************************************************************/
```

A separate block, `chipset.library/--background--`, holds the rules above. **Accepted when**
`gendoc.py` reads all blocks without errors, every function has one, and the tests compile
every example.

## Questions for the owner

Nothing is made public before these are answered. The recommendation is ours, the decision is not.

| | Question | Recommended | The alternative, and its price |
| --- | --- | --- | --- |
| 1 | Is `chipset.library` the public name? | **Yes**, with "emulated Amiga chipset" in its version string and in the first line of its Autodocs. It is in use, short, and names what a program gets | A name such as `vchipset.library` cannot be taken for the real hardware, but changes the m68kemu patch, paths and tests. It is cheap now and impossible after version 1 |
| 2 | Registers by offset, or a `struct Custom` in memory? | **By offset.** A write takes effect at once, in order and at a known time, on every processor. The names of `hardware/custom.h` still serve, through `offsetof()` | A structure would look like Amiga code, but plain memory notices no writes. It would need a call after each change, or memory protection, which AROS does not offer everywhere |
| 3 | 512 KiB of Chip RAM when none is requested? | **Yes, for native programs**: valid for OCS and ECS, and small | 1 MiB is what `ChipsetRun` uses for JST, and it would go on asking for it explicitly. As a default it would make OCS without a size an error |
