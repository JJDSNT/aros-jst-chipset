# How the chipset is kept in step with the CPU

The CPU runs ahead of the chipset for as long as the program cannot notice. The chipset
still processes every colour clock (CCK), in the same order and with the same result. Only
the moment at which the host makes it do so changes: this saves work around the emulation,
not emulation.

Before, m68kemu brought the chipset forward after every instruction, and once more at every
DMA slot inside it. In State of the Art that was 37,100 calls for each video frame, of
which 99.9% changed nothing that a program could see. See
[the measurements](evidence/performance/README.md).

## The algorithm

Two clocks: the CPU's, which grows with each instruction, and the chipset's, which is never
ahead of it. After each operation the chipset states two things (`struct ChipsetState`):

- `next_deadline_cck`: nothing the CPU can notice by itself happens before this time.
- `follow`: what comes next cannot be told in advance. Do not let the CPU run ahead.

| Event on the CPU's side | What the host does |
| --- | --- |
| An instruction has ended | If `chipset_must_sync()`, bring the chipset to the CPU's time, in steps that end at `chipset_next_stop()` |
| A register is about to be read or written | The same, always; then ask for the state again |
| Chip RAM is about to be written, by the CPU, a library call or interrupt code | The same, always |
| Chip RAM is read | Nothing |
| A key, a serial word or another input arrives | Bring the chipset to the CPU's time, pass it on, ask for the state again |

In m68kemu these are `m68k_provider_cycles()`, `_read()`, `_write()`, `_catch_up()` and
`_refresh()`, with `chipset_behind` as the quick test before a write to memory.

`follow` is set while the Copper executes instructions, the Blitter is busy, disk DMA is
active, or a sound channel waits for a word that raises an interrupt. All of them depend on
who gets each DMA slot, and the Copper can write almost any register.

Deadlines are the end of each raster line, the vertical blank, a Copper WAIT, the end of a
sound period, the timers of both CIAs, the keyboard's and the serial port's next word, and
the Blitter's and the disk's end.

## Invariants

1. The chipset's time is never greater than the CPU's.
2. At each access to a register, both are equal.
3. No byte of Chip RAM is changed from the CPU's side while the chipset is behind: DMA reads
   the old value up to that moment and the new one from there on.
4. When DMA may write Chip RAM, the chipset is at the end of the last instruction before
   the CPU reads. That is where it was before this change too.
5. At the end of each instruction, the interrupt level the CPU knows is the one that the
   chipset has at that time.
6. A frame is handed over at the clock at which it ends, not at the end of an instruction.
7. What was announced never outlives its reason: each register access, input and step asks
   again. An access can cancel an event (stop a timer), delay it or bring it forward.

3 and 4 cover memory; 2, registers; 5, interrupts. There is no other way for a 68k program
to learn anything from the chipset.

## What it means to be equal

The earlier way remains as `CHIPSET_SYNC_INSTRUCTIONS`, for comparison: the same host code,
with a chipset that always answers `follow` and gives every DMA slot as a deadline. Set
`M68KEMU_CHIPSET_SYNC` to `instructions` before the program starts (`--sync instructions` in
the scripts). It is temporary: it goes when the new way has been in use for some time.

Both ways must give the same, exactly and without tolerances:

- each value read from a register or from Chip RAM, and all of Chip RAM at the end;
- the interrupt level at the end of each instruction;
- each pixel, each sound sample, and each serial word with its time;
- the emulated time at which each frame ends.

| Test | What runs | Compared |
| --- | --- | --- |
| Rigel's `test_event_stepping` | random programs on OCS and ECS, PAL and NTSC, 512 KB and 1 MB, cycle exact or not, with instructions of 0 to 79 CCK: Copper lists, blits, sound, CIA timers and alarms, disk, keyboard, serial | the above, among one clock at a time, the earlier way and the new one |
| `tests/test_sync.c` in `make test` | random programs through `chipset.h`, with the helpers m68kemu uses | the above, both ways |
| `scripts/check-sync.py` | JST with State of the Art, or the beacon, in AROS | time, picture, sound and serial output of each frame |

Random programs branch on what they read and on their interrupts, so one difference spreads
at once. Each rule was also removed on purpose, and the test failed each time.

## Limits

- **Below an instruction** nothing changes. A 68000 can see an interrupt or lose the bus
  between two accesses of one instruction; m68kemu's interpreter could not show that before
  and cannot now. Wait states of the chip bus are still not given to the CPU.
- **A timer's pulse on port B** of a CIA lasts until the CIA is stepped next, so its length
  has always depended on the size of the steps. The random tests leave it out.
- **Native code that writes a program's memory from another task**, without a call by the
  program, has no defined order with DMA. It had none before.
- This is about one processor. Running the chipset in a thread of its own is
  [a separate question](roadmap.md), which these rules would also help with: they say when
  the two sides must meet.
