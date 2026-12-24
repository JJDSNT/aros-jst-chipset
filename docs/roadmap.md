# Roadmap

Updated 2026-12-24, after the owner's review. Tracks, not a fixed architecture.
[Status](status.md) says what works today. **State** in the tables: *experiment* means built
and switched off by default; *done* means that the condition in the last column was met, with
the limits stated in its evidence. Milestones without a state are not started.

JST is the first consumer of the chipset, not the only one intended: native AROS
programs should be able to use it too, on any processor AROS runs on.

## Rules for all tracks

- Rigel knows nothing of AROS, AHI, CAMD, MIDI or SoundFonts. It offers hardware
  behaviour and generic streams on the emulated clock.
- The chipset is used only on explicit request, and a request that cannot be met is
  refused with a reason.
- m68kemu's own chipset and Paula bridge stay as they are for all other programs.
- What works stays working: `make test`, `make check-aros` and the demo run before each
  merge, and the private interface changes only together with its users.
- Results from WSL2 are not blamed on, or credited to, Rigel or AROS without evidence.
  Tools use plain Linux interfaces, so that they can be repeated without WSL.

## Track Q: qualify the picture and sound that exist

This track does not block the others.

| | Milestone | Done when |
| --- | --- | --- |
| Q1 | Causes of gaps and of lost sound, two separate faults. [Findings](evidence/sound/gaps.md): known on this machine | The same tools give an explained cause for each gap with a correct system clock, and on Linux running directly on hardware |
| Q2a | Recovery after a gap: give up the silent time instead of cutting sound later. **Experiment**: [`GIVETIME`](evidence/sound/recovery.md) | No sound is cut after a gap, picture and sound stay within 25 ms, the delay does not grow, and ten minutes with added delays, another card rate and a stopped card stay stable |
| Q2b | Fewer gaps: cheaper frames first, then steadier ones, a larger reserve last. **Cheaper frames: [done](evidence/performance/README.md)** by synchronizing by events; the gaps that remain had [another cause](sound-buffering.md); blocks of 40 ms are the answer chosen | The tolerated delay is stated and shown with added delays; no rule exists only for WSL |
| Q3 | A real sound device, and the queue on SMP. [Nothing of the decision](sound-buffering.md#still-open) has been measured there | Recorded from a real output, with its delay measured, on WSL and on plain Linux; no gaps on a **native** AROS with a real card, beside another program with sound |
| Q4 | Compare with a reference Amiga | Levels, filter, modulation and stereo compared on recordings of the same programs. Needs a real Amiga or trusted recordings |
| Q5 | Less delay between creation and presentation, now about 120 ms | A lower figure without more gaps than before. After Q2b |
| Q7 | Streaming from a ring that **AHI's public contract** supports. Later; needs AHI's maintainers | AHI documents the position and late changes of the data, or offers another way that shares the card |
| Q8 | **Three gaps in ChipsetRun's sound** while a game's MIDI songs played through MIDIHub Synth on the owner's screen, and 240 ms given up. **Cause unknown.** [What is known](evidence/sound/README.md#three-gaps-beside-midihub-synth) | The cause is shown by a measurement: with and without the synthesizer, with and without a window, on an otherwise idle machine |
| Q6 | Checks left from the clean clone of 2026-12-24 | **Done on 2026-12-24.** The full demo ran for a minute from a fresh clone of the published revision. `mmakefile.src` built in a new AROS tree after one correction, and its files passed 15 checks in a guest |

### Rules for making it faster

- No loss of precision in time. Each step is shown to give the same output before its speed counts, and is
  measured and committed by itself.
- Nothing only for WSL, JST or one demo. A larger buffer is no answer to a lasting lack of time.
- Times are provisional until measured with a correct clock. A frame in 14 ms, all included, was the first goal.
- The earlier way of synchronizing stays selectable until the new one has proved itself in use.
- Not now: a JIT. **Several processors** come after the single-processor work: the chipset in a thread of its
  own would meet the CPU at the points in [synchronization](synchronization.md), and its gain is limited by how often they meet.

## Track J: compatibility with JST

| | Milestone | Depends on | Done when |
| --- | --- | --- | --- |
| J1 | Keyboard to the emulated CIA, with the slave's F10 exit. **Works**; AROS's own screen and sound after the exit, and a real keyboard, are still to be checked | Rigel: a key queue that waits for the program's acknowledge | F10 ends State of the Art through its slave, AROS's display and sound return, and it can be run again three times |
| J2 | Joystick and mouse | J1's path for events | A 68k fixture and one game read both ports |
| J3 | Chipset time while a native call blocks the program | - | A fixture that waits in AROS still gets its interrupts on time |
| J4 | Requirements declared by slaves, below | - | The declared requirements are shown, compared with what is available, and can be overridden |
| J5 | Selectable OCS or ECS, PAL or NTSC, and Chip RAM size | L1 | Fixtures see the selected machine; the clocks and window follow NTSC |

### J4: what a slave says about the machine it needs

WHDLoad slaves start with a header
([autodoc](http://www.whdload.de/docs/autodoc.html)). JST reads the same header.

| Declared by the slave | Field | JST today | Selectable here |
| --- | --- | --- | --- |
| 68020 or better | `WHDLF_Req68020` | Refuses to run without it | No: m68kemu always emulates a 68LC040 |
| AGA | `WHDLF_ReqAGA` | Refuses to run without it | No: Rigel has OCS and ECS only |
| Memory at address 0 (Chip RAM) | `ws_BaseMemSize` | Allocates it | Rigel up to 512 KiB (OCS) or 1 MiB (ECS); fixed at 1 MiB in the integration |
| Other memory | `ws_ExpMem`; negative means optional | Allocates it, but leaves an optional one unmet | m68kemu's memory |
| Kickstart image, size and checksum | `ws_kickname`, `ws_kicksize`, `ws_kickcrc` | Loads it from `DEVS:Kickstarts` | Supplied by the user |
| Memory configurations | `ws_MemConfig` (structure version 20) | Not checked | - |

**Not declared anywhere in the header:** OCS or ECS, PAL or NTSC, an FPU, an MMU, a
maximum processor speed, or the ports a program uses. A slave may ask for the chip
revision or monitor while it runs, which tells what it looks at, not what it needs.
The absence of `WHDLF_ReqAGA` does not mean that OCS is enough. JST's own older slave
format has no hardware requirements in its header.

As an example, State of the Art declares structure version 10, flags `$0007` (none is a
hardware requirement), `$FC000` bytes of Chip RAM and `$1000` of other memory.

So the possible use is narrow and still worthwhile:

1. **Declared**: choose or refuse by it. AGA is refused before the program starts, with
   the reason. Memory is compared with what is configured.
2. **Inferred**, for example from file names or known titles: shown as a hint at most,
   never applied silently.
3. **Unknown**: the documented default, now ECS, PAL and 1 MiB.
4. **The user's own choice** wins over all of these, except where the emulation cannot do
   it, which is reported.

**Who reads the header.** An unmodified JST reads it but has no way to pass it on, and
`ChipsetRun` should not have to understand JST's arguments. So the proposal is that the user
names the slave, for example `ChipsetRun SLAVE StateOfTheArt.Slave C:JST StateOfTheArt.Slave`:

- `ChipsetRun` reads that file, prints what it declares, and refuses AGA or more than 1 MiB of
  Chip RAM, with the reason, unless told to go on.
- Without `SLAVE` nothing is read. The option configures a chipset that `ChipsetRun` was already
  asked for, so it does not become a way to activate one.
- It is useful to *choose* something only after J5. Until then it can only warn.

`scripts/slave-info.py` shows the same facts on Linux. PAL or NTSC can only be a user's option in
WHDLoad too. Six flag bits are confirmed, by State of the Art's source beside its header and by the
tests in JST: `Disk` 0, `NoError` 1, `EmulTrap` 2, `Req68020` 4, `ReqAGA` 5, `ClearMem` 12. The rest
follow the documentation's order and need `whdload.i`.

**Accepted when** the six headers of a test set (none, 68020, AGA, large Chip RAM, optional memory,
Kickstart), made by us, are read as declared, a damaged one is refused, and the user's choice wins.

### J6: a proposal for more metadata in slaves

Requested by the owner on 2026-12-24. **Not started. Investigation and a written specification only:** the
format is not changed and nothing is implemented before the design has been discussed.

Instead of accepting the gaps listed in J4, study a backward-compatible extension of the WHDLoad/JST slave
format, written as **a possible contribution to the WHDLoad/JST ecosystem**, not as a peculiarity of this project.

- **It could declare:** least and preferred processor; FPU; OCS, ECS or AGA; PAL or NTSC; a preferred
  processor speed where it matters; optional peripherals, MIDI devices such as Roland MT-32 and General MIDI
  included.
- **Three different statements:** required, preferred, and not declared. The last must never read as "not needed".
- **To investigate first:** the present binary format, how it is versioned, its reserved fields, and what existing
  loaders (WHDLoad and JST) do when they meet additional data.
- **Compatible both ways:** old slaves work in new loaders, and extended slaves go on working in old loaders
  when the hardware they need is there.
- **Alternatives to compare:** a versioned extension structure, an optional block of metadata, or
  another way that does not touch the slave's executable code.

**Done when** the owner has a specification to discuss, with the evidence for each compatibility claim.

## Track L: the chipset for native programs

| | Milestone | Depends on | Done when |
| --- | --- | --- | --- |
| L1 | Interface: configuration, errors, streams, versioning. **[Implemented in part](public-api.md)**: no ports, serial, OCS or NTSC yet | - | Reviewed by the owner. The m68kemu provider works on it without losing speed |
| L1b | The rest of the public interface: **joystick and mouse, serial, OCS and NTSC**, each on its own | L1 | A native test for each; what is not there still answers `CHIPSETERR_Unsupported` |
| R1 | **Rigel's PAL timing**: 312 or 313 lines, the LOF bit in `VPOSW`, `rigel_get_frame_cycles()`. The reference is the original hardware: the Hardware Reference Manual, and a measurement on an Amiga | - | Each claim has a source or a measurement, and a test in Rigel; the pictures of the sample programs are compared before and after |
| R2 | **Sprites and playfields in Rigel.** `BPLCON2` was read the other way round, and a single playfield obeyed the bits of playfield 1. The owner saw the ship of Battle Squadron pass under the scenery; Farol's rain showed the cause. **Corrected** after the [Hardware Reference Manual](https://amigadev.grimore.org/Hardware_Manual_guide/node0159.html), table 7-2, in Rigel's `main` (`5e90ec1`), which this project uses: 120 cases in finished pictures, 49 of them wrong before | - | Battle Squadron looked at again by the owner |
| L2 | Two or more chipsets at once | L1 | Two contexts in different tasks give the same picture and sound as each alone, next to a JST program |
| L3 | Chipset Playground, a native demonstration | L1 draft, L2 for its last scene | It runs without m68kemu, uses only public headers, closes cleanly and reports what is missing |
| L4 | Autodocs for every public function | L1, corrected by L3 | AROS's `gendoc.py` produces them without errors, and every example is compiled by the tests |
| L5 | First public version | L3, L4, a licence for Rigel | The interface is frozen for version 1 and tested on a second processor |

**What exists.** `chipset_open()` already creates a context with its own Chip RAM, clock,
picture and sound, and needs no 68k processor. Rigel never touches real hardware, so it
does not compete with a physical chipset.

**What is missing for native programs.**

- Pictures without interlace always have 312 lines (50.08 Hz): Rigel ignores the LOF bit that a program
  writes to `VPOSW`. An Amiga started by Kickstart is believed to make 313 (49.92 Hz). To be confirmed
  before any change in Rigel: item R1.
- ECS and PAL are fixed. Chip RAM must be exactly 512 KiB or 1 MiB.
- There is no joystick, mouse or serial access.
- Chip RAM is big-endian. A native program on x86 must store Copper lists, bitplanes and
  samples in that order, so the interface needs helpers and the examples must use them.
- Windows, AHI output and timing belong to `ChipsetRun`. They should become example code
  or a link library, not part of `chipset.library`.
- Rigel's log functions and some diagnostic counters are shared by all contexts.

**Chipset Playground**, in order of cost. Each scene shows one thing, and keys change it:

1. Copper bars and a colour gradient: a Copper list only, and the first complete example. **Done:** `examples/copper.c`.
2. A scrolling field of stars and a logo: bitplanes and hardware scrolling.
3. Sprites on a sine path, over the playfield.
4. Objects moved by the Blitter with a mask, and a filled vector shape.
5. A short tune on Paula's four channels, with volume and period modulation, and the
   colour bars following it.
6. Two chipsets in two windows, with different scenes.
7. Later: MIDI notes from the tune through the serial port (S3).

All graphics and sound are made for it, so it can be distributed.

**A demoscene production**, separate from the Playground: **[Farol](../demo/farol)**, five scenes, complete for the owner to see. The
owner's direction of 2026-12-24, for when this track is taken up:

- A real artistic work, not a set of tests: visual identity, music, movement and
  transitions. Concept, script, effects, music and name are left to its author.
- The idea to explore: a modern processor commanding a classic Amiga chipset, without a 68k.
  Effects that a 68000 could hardly compute are welcome, within what the emulated chipset
  can do.
- It programs the chipset through the public interface of `chipset.library` only: no JST, no
  m68kemu, and no modern graphics that go around the emulated hardware.
- The virtual chipset is the coprocessor for picture and sound. The native processor may do
  geometry, 3D transformations, procedural generation, textures and any other heavy
  calculation; a 68000's limits need not be imitated. The question is what the classic
  chipset can do once it is freed from them.
- Optional technical references, each under its own licence, checked before any use:
  [cahirwpz/demoscene](https://github.com/cahirwpz/demoscene),
  [Demo Effects Lab](https://geekychris.github.io/tools/demo-effects/) (said to be MIT),
  [ordo](https://github.com/steffest/ordo),
  [amiga-bootcamp, demoscene chapter](https://github.com/alfishe/amiga-bootcamp/tree/main/17_demoscene).
- Inspiration, not to be reproduced: [One Megahertz](https://youtu.be/2BfkwCH64P8), for the
  Commodore 64.

**Autodocs.** AROS's convention is a comment block with `NAME`, `SYNOPSIS`, `FUNCTION`,
`INPUTS`, `RESULT`, `NOTES`, `EXAMPLE`, `BUGS` and `SEE ALSO` at each function, from which
`workbench/locale/help/gendoc.py` makes the documents. Besides the functions, one block
must state the common contracts: one task at a time for each context, who owns Chip RAM,
how long a picture stays valid, and the clock.

## Track S: the serial port and MIDI

Four separate layers. Each works without the ones after it:

| | Layer | Where | Knows about |
| --- | --- | --- | --- |
| 1 | **Transport**: words sent by the emulated port, with their time | Rigel, `chipset.library` | Baud rates and bits. Not MIDI |
| 2 | **Forwarding**: the same bytes as complete MIDI messages, unchanged | A process in `ChipsetRun`, to CAMD | MIDI's message format. Not instruments |
| 3 | **Playing** with a SoundFont | MIDIHub Synth, or any other CAMD receiver | General MIDI |
| 4 | **MT-32**, optional: conversion to General MIDI, or a real emulation | aros-midihub, or a program of its own | The MT-32 |

The first delivery is layers 1 and 2, heard through 3. It must be complete, unchanged
and on time; sounding like an MT-32 is not a requirement for it. Layer 2 never filters or
translates, so a real MT-32 behind a MIDI interface receives exactly what the program
sent, SysEx included.

```text
program -> Paula serial port (Rigel) -> chipset.library -> MIDI process -> CAMD -+-> MIDIHub Synth
                                                                                +-> MT-32 converter -> MIDIHub Synth
                                                                                +-> a MIDI interface
```

| | Milestone | Depends on | Done when |
| --- | --- | --- | --- |
| S1 | Rigel: a correct serial port, with a stream of timed words. **Done** | - | Tests from the Hardware Reference Manual pass; 60 seconds at 31250 baud lose nothing when read once a frame |
| S2 | `chipset.library`: read and write the serial stream. **Done** | S1, L1's rules | The adapter, native and 68k fixtures pass; MIDI is not mentioned in the interface |
| S3 | [`ChipsetRun MIDI`](midi.md): a process that sends to CAMD. **Done**, with the spacing measured by an unreliable clock | S2 | Notes, running status, interleaved clock and SysEx arrive complete, in order, byte for byte, and with the measured spacing; all notes off at the end; refused without CAMD |
| S4 | Heard through MIDIHub Synth. **[Done](evidence/synth/README.md)**: about 80 ms after Paula | S3, the synth verified inside AROS | A 68k fixture plays General MIDI through a SoundFont, with its delay against Paula's sound measured |
| S4b | Paula and synthesizer in time | S4; a change in MIDIHub Synth | The delay between them stays under 25 ms, with no more gaps |
| S5 | A real program. [Tried](midi.md#real-programs): m68kemu's limits stop them first | S4 | One title below plays its music. With an MT-32 title, wrong instruments are accepted and stated |
| S6 | MIDI input | S3 | Bytes arrive at the baud rate, never faster, with overruns as on hardware |
| S7 | Optional: MT-32 to General MIDI converter | S3 for real data; its core needs neither Rigel nor JST | See below. Belongs to aros-midihub |
| S8 | Optional, not planned: MT-32 emulation | S3 | Munt is the known engine. It needs the owner's own MT-32 ROM images and is LGPL |

**Rigel's serial port today** sends and receives bytes, raises its interrupts and carries
the output of a timing test. These gaps were measured or read in the source at `144faf3`:

- The output holds 16 bytes and then loses the rest in silence. MIDI makes about 63 in a
  video frame: of 300 bytes sent, 80 arrived when read once a frame.
- Bytes carry no time, so a host cannot reproduce their rhythm.
- Reading `SERDATR` clears the received byte. On hardware the flags mirror `INTREQ`, and
  the program clears them there ([manual](https://amigadev.grimore.org/Hardware_Manual_guide/node01a3.html)).
- A long step loses the time left over: 23% too slow at steps of 700 colour clocks. The
  end of a byte is not among the deadlines.
- Nine-bit words and breaks are not modelled, and a received byte appears at once.

**CAMD and MIDIHub.** `MIDIHub Synth` is an ordinary CAMD receiver, so a sender linked to
that name reaches it, and no new interface is needed there. Points to respect:

- `PutMidi()` may wait, so it belongs in a process of its own, never in the task that
  runs the emulation.
- `ParseMidi()` starts afresh on each call, so messages divided between two calls would
  break. The bridge has to assemble complete messages itself.
- The synth is mono, plays messages when they arrive, and buffers two blocks of 46 ms. Its
  documentation says that playback inside AROS is unverified. Sending must be delayed to
  match Paula's sound, not hurried.
- TinySoundFont ignores SysEx.

**Two routes that do not work today**, seen in m68kemu's source and in [programs tried](midi.md#real-programs): 68k programs cannot open
`serial.device`, and `camd.library` is not offered to them. Only programs that use the
hardware, or carry their own operating system, reach the emulated port.

### Programs to try

| Program | Music for | Evidence | Obstacles |
| --- | --- | --- | --- |
| Our own 68k player | General MIDI | - | None. Always the first, and can be distributed |
| Conquests of the Longbow | MT-32 | [WHDLoad](http://www.whdload.de/games/ConquestsOfTheLongbow.html): MT-32 support since version 1.1, with an extra `serial.device` | Commercial; probably reaches the port through that 68k `serial.device`, to be verified |
| Space Quest III, German version | MT-32 | [WHDLoad](http://www.whdload.de/games/SpaceQuest3.html) has an MT-32 option, and says the English version has no MT-32 sound | Commercial; needs a Kickstart 1.3 image |
| Other Sierra titles | MT-32 | A [community list](https://vogonswiki.com/index.php/List_of_MT-32-compatible_computer_games) without details | To be verified one by one |
| OctaMED | Whatever the song uses | Reported to play MIDI through [FS-UAE's](https://github.com/FrodeSolheim/fs-uae/pull/209) serial port | Uses the operating system; first see which access it needs |

**No Amiga game with documented General MIDI output was found**, in WHDLoad's pages that
could be read or in searches on 2026-12-24. Two forums that discuss the subject refused
automated reading, so this is not proof that there is none. Until one is found, the
General MIDI demonstration is our own player.

### S7: MT-32 to General MIDI

Accepted by the owner for **aros-midihub's own roadmap**, as an optional CAMD program: it receives,
converts, and sends to a destination that the user chooses. Rigel, `chipset.library`,
`ChipsetRun` and JST do not know that it exists. Its plan, limits and licence rules are in
`docs/mt32-gm-converter.md` there. ScummVM, the functional reference, is GPL version 3 or later, so
neither code nor tables are taken from it.

## Order and parallel work

```text
Q2a, Q2b -> Q5          Q3, Q4 when equipment is available; Q6 at any time
J1 -> J2                J3, J4 at any time
L1 -> L2 -> L3 -> L4 -> L5
 \-> J5
S1 -> S2 -> S3 -> S4 -> S5      S2 follows L1's rules; S6 and S7 after S3
```

- **At the same time, safely:** Q1, Q2a and Q2b (`native/chipset_sound*`), J1 (Rigel's keyboard,
  the window's events) and S1 (Rigel's serial port) touch different files.
- **Track L does not wait for track Q.** The interface, Autodocs and Chipset Playground need
  the sound stream that already works, not its final qualification.
- **One after the other:** L1, J5 and S2 all change `include/chipset.h` and the provider.
- **Next:** S4b in MIDIHub Synth; L1 and then J5 once the interface is agreed.

## Risks

| Risk | Effect | Response |
| --- | --- | --- |
| Emulating and presenting takes about [11 of the 20 ms](evidence/performance/README.md) of a frame on the development machine, and more on its real display and output | Every addition can cause gaps | Measure the demo before and after each milestone |
| The interface is frozen too early | Native programs break, or the JST integration is held back | Keep it private until L5 |
| Rigel has no licence file | Others may not be allowed to distribute it or programs containing it | MIT after the audit's open points; before L5 |
| Music for the MT-32 on a General MIDI SoundFont | It works, but sounds wrong | Say so; our own General MIDI player is the public demonstration; S7 improves it later |
| Results from WSL2 only, with a clock that is not reliable | Wrong conclusions about cause, wrong times | `scripts/check-clock.py` before each measurement; repeat on plain Linux |

## Decisions

| | Decided on 2026-12-24 |
| --- | --- |
| Rigel's licence | MIT is preferred. Not granted yet: first an audit of authorship, origin and embedded parts, written in Rigel's repository. Third-party code keeps its own terms |
| Recovery after a gap | Giving up the silent time is a candidate, as an experiment. Accepted only after measuring with a reliable clock |
| MT-32 converter | In aros-midihub's roadmap only, optional, own implementation |
| Public interface | [Seven points](public-api.md#decided-by-the-owner). Work on L1 and the first scene of L3 follows the owner's listening test |
| Slaves' metadata (J4) | Automatic configuration approved where the slave declares enough. The user's choice wins |
| Delay of MIDIHub Synth (S4b) | To be investigated there, for the benefit of all MIDI programs. Under 25 ms is a first aim, not at the cost of stability, sound quality or processor time |
| Overflow when sounds are mixed | Stays open until its origin is demonstrated |
| This machine's clock | Not to be changed. Recorded, with [a procedure](evidence/clock/README.md). Earlier times stay, marked provisional, without a correction factor |
| Work that goes on meanwhile | J1, S1, S2 to S4, L1, planning of L3 and L4, J4. Audio does not hold them back |

Still open:

1. The steps before Rigel's licence that its audit lists.
2. A plain Linux machine, and an Amiga or recordings, for Q1, Q3 and Q4.
3. Which commercial titles are available for S5.
