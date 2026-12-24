# Can Paula's sound be left out when nobody needs it?

2026-12-24, Rigel `5e90ec1`, Linux x86-64, chipset alone without a CPU.

**Yes, and it already can.** Paula has two parts in Rigel:

| Part | What it does | Can it be left out? |
| --- | --- | --- |
| Channels (`audio.c`) | Periods, lengths, DMA requests, interrupts, modulation | **Never.** Programs time themselves by them, and DMA takes its slots, heard or not |
| Samples (`audio_stream.c`) | Averages the output, filters it, makes 44100 samples a second | Yes: rate 0. It only reads the channels and gives nothing back |

`ChipsetRun` without `SOUND` asks for rate 0 and does not open AHI. `MIDI` does not need `SOUND`. Without
it MIDI is held back 40 ms instead of 120, as there is no sound to keep in step with. This is the way to run a program whose music
is all MIDI. A program that also uses Paula, for effects for example, is then not heard in full: that is
for the user to choose, and ChipsetRun does not guess it.

## Nothing else changes

[`tests/host/paula_cost.c`](../../../tests/host/paula_cost.c) runs 300 frames with a picture of four planes. It
makes one number from every pixel, the clock, `INTREQ` and interrupt level at every stop, and
the places in Chip RAM that the chipset reports as written. [It is the same](digests.txt) with samples and without:

| Paula | Interrupts | With samples | Without |
| --- | --- | --- | --- |
| Never started | 0 | `03565f1526407cc0` | the same |
| Four channels, stopped after ten frames | 43 | `362181427725b3b5` | the same |
| Four channels with interrupts | 1205 | `029a5b064853035f` | the same |

In AROS, 24 seconds of a [game's MIDI songs](../../midi.md#real-programs) without `SOUND`: 1240 messages, none lost,
4 ms late at most.

## What it saves

Processor time a frame, least of three runs ([all](times.txt), the lines with `before`). A PAL frame lasts 20 ms.

| Paula | With samples | Without | Difference |
| --- | --- | --- | --- |
| Never started | 4.25 ms | 4.11 | 0.15 |
| Stopped | 4.36 | 4.22 | 0.14 |
| Playing | 4.64 | 4.53 | 0.11 |

Runs of the same case differ by up to 1 ms on this machine, so the figures only say that the saving is
small, below 1% of a frame's time. AHI's work is not included and was not measured.

## A shortcut for a silent Paula: not adopted

With `SOUND` on and no channel playing, the filter's input is constant and its output known. A
[trial](constant-level.patch) skips the filter then. The samples were equal bit by bit in the three cases, but no
gain could be told from the variation between runs. Rigel stays as it is.
