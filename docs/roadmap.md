# Roadmap

Updated 2026-12-24. This is a proposal in three tracks, not a fixed architecture. The
milestones of tracks J, L and S are **not started**, nor are the corrections in Q2, and
wait for the owner's review. [Status](status.md) says what works today.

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
| Q2a | Recovery after a gap: give up the silent time instead of cutting sound later | No sound is cut after a gap, picture and sound stay within 25 ms, the delay does not grow, and ten minutes with added delays, another card rate and a stopped card stay stable |
| Q2b | Fewer gaps: cheaper frames first, then steadier ones, a larger reserve last | The tolerated delay is stated and shown with added delays; no rule exists only for WSL |
| Q3 | A real sound device | Recorded from a real output, with its delay measured, on WSL and on plain Linux |
| Q4 | Compare with a reference Amiga | Levels, filter, modulation and stereo compared on recordings of the same programs. Needs a real Amiga or trusted recordings |
| Q5 | Less delay between creation and presentation, now about 120 ms | A lower figure without more gaps than before. After Q2b |
| Q6 | Checks left from the clean clone of 2026-12-24 | The full demo runs from a fresh clone, and `mmakefile.src` builds in an AROS source tree at the published revision |

## Track J: compatibility with JST

| | Milestone | Depends on | Done when |
| --- | --- | --- | --- |
| J1 | Keyboard to the emulated CIA, with the slave's F10 exit | Rigel: a key queue that waits for the program's acknowledge | F10 ends State of the Art through its slave, AROS's display and sound return, and it can be run again three times |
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

Open questions: who reads the header (JST already does, and an unmodified JST has no way
to pass it on; `ChipsetRun` could read the file itself, but would have to understand
JST's arguments), and the exact flag bits, which must come from `whdload.i`. Reading a
slave must not become a way to activate the chipset.

## Track L: the chipset for native programs

| | Milestone | Depends on | Done when |
| --- | --- | --- | --- |
| L1 | Interface draft: configuration, errors, streams, versioning | - | Reviewed by the owner. The m68kemu provider works on it without losing speed |
| L2 | Two or more chipsets at once | L1 | Two contexts in different tasks give the same picture and sound as each alone, next to a JST program |
| L3 | Chipset Playground, a native demonstration | L1 draft, L2 for its last scene | It runs without m68kemu, uses only public headers, closes cleanly and reports what is missing |
| L4 | Autodocs for every public function | L1, corrected by L3 | AROS's `gendoc.py` produces them without errors, and every example is compiled by the tests |
| L5 | First public version | L3, L4, a licence for Rigel | The interface is frozen for version 1 and tested on a second processor |

**What exists.** `chipset_open()` already creates a context with its own Chip RAM, clock,
picture and sound, and needs no 68k processor. Rigel never touches real hardware, so it
does not compete with a physical chipset.

**What is missing for native programs.**

- `chipset.library` has one private function that returns a table of functions, and
  accepts only the exact same version. It has no public functions.
- ECS and PAL are fixed. Chip RAM must be exactly 512 KiB or 1 MiB.
- Opening fails without saying why. `CHIPSET_PROFILE_EXISTING` has no meaning here.
- There is no keyboard, joystick, mouse or serial access.
- The program must step the clock and honour deadlines itself. A helper that runs until
  the next frame or interrupt is needed.
- Chip RAM is big-endian. A native program on x86 must store Copper lists, bitplanes and
  samples in that order, so the interface needs helpers and the examples must use them.
- Windows, AHI output and timing belong to `ChipsetRun`. They should become example code
  or a link library, not part of `chipset.library`.
- Rigel's log functions and some diagnostic counters are shared by all contexts.

**Chipset Playground**, in order of cost. Each scene shows one thing, and keys change it:

1. Copper bars and a colour gradient: a Copper list only, and the first complete example.
2. A scrolling field of stars and a logo: bitplanes and hardware scrolling.
3. Sprites on a sine path, over the playfield.
4. Objects moved by the Blitter with a mask, and a filled vector shape.
5. A short tune on Paula's four channels, with volume and period modulation, and the
   colour bars following it.
6. Two chipsets in two windows, with different scenes.
7. Later: MIDI notes from the tune through the serial port (S3).

All graphics and sound are made for it, so it can be distributed.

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
| S1 | Rigel: a correct serial port, with a stream of timed words | - | Tests from the Hardware Reference Manual pass; 60 seconds at 31250 baud lose nothing when read once a frame |
| S2 | `chipset.library`: read and write the serial stream | S1, L1's rules | The adapter, native and 68k fixtures pass; MIDI is not mentioned in the interface |
| S3 | `ChipsetRun MIDI`: a process that sends to CAMD | S2 | Notes, running status, interleaved clock and SysEx arrive complete, in order, byte for byte, and with the measured spacing; all notes off at the end; refused without CAMD |
| S4 | Heard through MIDIHub Synth | S3, the synth verified inside AROS | A 68k fixture plays General MIDI through a SoundFont, with its delay against Paula's sound measured |
| S5 | A real program | S4 | One title below plays its music. With an MT-32 title, wrong instruments are accepted and stated |
| S6 | MIDI input | S3 | Bytes arrive at the baud rate, never faster, with overruns as on hardware |
| S7 | Optional: MT-32 to General MIDI converter | S3 for real data; its core needs neither Rigel nor JST | See below |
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

**Two routes that do not work today**, seen in m68kemu's source: 68k programs cannot open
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

ScummVM shows that this works well enough to be useful. What it does was read in its
source as a functional reference
([generic driver](https://doxygen.scummvm.org/d6/d1d/class_midi_driver___m_t32_g_m.html),
[Sierra's driver](https://github.com/scummvm/scummvm/blob/master/engines/sci/sound/drivers/midi.cpp)).
There are two different methods:

1. **Generic.** A fixed table from the 128 factory instruments to General MIDI programs.
   Right for programs that use the factory instruments, wrong once they are replaced.
2. **By the game's own instruments.** Sierra's games load their own patches, timbres and
   rhythm set into the MT-32. ScummVM reads these from the game's files, and looks up the
   ten-letter name of each custom timbre in a table made by hand.

**What a converter can learn from the stream alone.** The same data goes to the MT-32 as
SysEx, so a converter that listens from the start can keep a copy of its memory:

| In the SysEx stream | Address | Gives |
| --- | --- | --- |
| Patch memory | `05 00 00` | Which timbre each program number uses, key shift, bender range |
| Timbre memory | `08 00 00` | Custom timbres: name and synthesis parameters |
| Rhythm setup | `03 01 10` | Which sound each drum key plays |
| System area | `10 00 00` | Reverb, channels, master volume |

So the main limit is not the missing game file. These are:

- It must have seen all SysEx since the program started. Started late, only the generic
  table is left.
- A custom timbre needs an entry for its name. An unknown one can only be guessed from its
  parameters, or left as a stated default. Sound effects often have no equivalent at all.
- What ScummVM knows from the engine is not in the stream: which game it is, the game's
  own General MIDI data where it has any, and the balance between instruments. Titles
  may need small profiles, chosen by the user.
- Programs other than Sierra's may change timbres during the music.
- Even a perfect mapping is an approximation: other instruments, not the MT-32's.

Other differences to convert: panning is reversed, the bender range is 12 semitones and
not 2, the MT-32 uses channels 2 to 10 by default, and drum keys differ in part.

**Assessment: feasible, and independent.** A CAMD receiver that keeps the MT-32's memory
and sends to another CAMD destination, chosen by the user in MIDIHub's routing. Rigel,
`chipset.library`, `ChipsetRun` and JST do not know that it exists, and it serves any other
source as well. Its core is plain C that tests can feed with recorded streams.

| | Step | Done when |
| --- | --- | --- |
| a | Copy of the MT-32's memory, from SysEx with checked checksums | Recorded and artificial streams give the expected memory; damaged ones change nothing |
| b | Generic table, panning, bender range, drum keys | A tune with factory instruments plays with the chosen programs |
| c | Custom timbres by name, unknown ones reported | One Sierra title plays, with a list of what was not mapped |
| d | Optional profiles in a text file | A user can correct a mapping without compiling |

**Licences.** ScummVM is GPL version 3 or later and MIDIHub is MIT. No code or table may
be taken from it, nor translated line by line: its choice of an instrument for each name
is its authors' work. The MT-32's addresses and formats are facts, to be taken from
Roland's manual. The tables must be made by listening and from the manual, by someone not
working from ScummVM's, with their origin recorded. Loading ScummVM's tables at run time
does not solve this for distribution.

This belongs to aros-midihub. Nothing was changed there; it needs an entry in its own
roadmap once the owner agrees.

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
- **Suggested first step:** Q2a, J1 and S1, while L1 is written as a document.

## Risks

| Risk | Effect | Response |
| --- | --- | --- |
| Emulating and presenting takes about 17 of the 20 ms of a frame on the development machine, and nearly all of it once its slow clock is put right | Every addition can cause gaps | Measure the demo before and after each milestone |
| The interface is frozen too early | Native programs break, or the JST integration is held back | Keep it private until L5 |
| Rigel has no licence file | Others may not be allowed to distribute it or programs containing it | The owner decides before L5 |
| Music for the MT-32 on a General MIDI SoundFont | It works, but sounds wrong | Say so; our own General MIDI player is the public demonstration; S7 improves it later |
| MIDIHub's synth is unverified inside AROS | S4 is delayed | S3 is tested with a CAMD receiver of our own |
| Results from WSL2 only | Wrong conclusions about cause | Repeat on plain Linux |

## Needs a decision by the owner

1. The licence for Rigel.
2. Whether `chipset.library` stays the name of the public interface for native programs.
3. Correcting the clock of the WSL2 machine, and a plain Linux machine, and an Amiga or recordings, for Q1, Q3 and Q4.
4. Which commercial titles are available for S5.
5. Whether S7 enters aros-midihub's roadmap.
