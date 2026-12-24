# A 68k program's MIDI, heard through a SoundFont

> **Provisional times.** This machine's clock is [not reliable](../clock/README.md): 7% slow when
> checked after these runs.

2026-12-24, AROS `d02e9b6ff6`, hosted x86_64 under WSL2. MIDIHub Synth at the revision in
[`deps/midihub.rev`](../../../deps/midihub.rev), with GeneralUser GS.

```sh
make check-synth      # records on a virtual display and a test sound card, and checks
make listen           # the same in a window and on your own sound output, for half a minute
```

Our 68k program writes General MIDI to the emulated serial port and plays Paula at the same time. First come
a flute, a trumpet and a bass alone, then 24 wood blocks, each together with a beep on
Paula's left channel and a yellow screen, then a short tune. Everything is made by us.

```text
68k program -+-> serial port -> ChipsetRun -> CAMD -> MIDIHub Synth -+-> AHI -> sound card
             +-> Paula ------------------------> ChipsetRun ---------+
```

## Five separate questions

| | Question | Answer |
| --- | --- | --- |
| 1 | MIDI transport and message integrity | **Passes.** All 196 messages and the SysEx sent, none lost, 4 ms late at most. Contents are compared byte by byte in [other tests](../../midi.md#tested) |
| 2 | Sound through MIDIHub Synth | **Passes.** The three notes have the pitch that TinySoundFont gives them on Linux (the bank's bass is itself 25 cents flat). Timbre is not judged by a test |
| 3 | Paula and MIDIHub Synth together | **They play at once, mixed by AHI. Not yet in time:** the synthesizer comes about 80 ms after Paula, varying from 38 to 109 ms |
| 4 | Real Amiga applications | **Not reached.** [What was tried](../../midi.md#real-programs) |
| 5 | MT-32 to General MIDI | **Does not exist.** Planned in aros-midihub; the stream is passed on unchanged |

## The delay between the two

ChipsetRun holds MIDI back by 120 ms, as long as Paula's sound takes to reach AHI. MIDIHub Synth then adds its own:
it applies messages only when it computes a block, and has two blocks of 2048 samples (46 ms each).
That explains a delay between one and two blocks, and most of its variation. The remedies belong
in MIDIHub Synth: smaller blocks, or messages placed at their time inside a block. ChipsetRun could
send earlier by a fixed amount, but this would hide the average only, not the variation.

Runs: [first](run1.log), [second](run2.log), one after the other on an idle machine. The recording is written to
`.work/synth/synth.wav` and is not stored here.

## Not covered

A real sound card, long pieces, many voices, programs that change instruments often, other
SoundFonts, and other processors. With loud notes, the sum of Paula and synthesizer went past 16 bits
somewhere on the way
to the card and came out with the wrong sign for single samples. AHI's mixer is suspected, not proven, and this stays
open. The check looks for it; the program now plays softer, which avoids it and does not solve it.
