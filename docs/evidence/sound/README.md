# Sound through AHI

> **Provisional times.** This machine's clock is [not reliable](../clock/README.md). Durations and
> counts of gaps here are kept as measured, without correction, until they are repeated.

2026-12-24, AROS `d02e9b6ff6`, hosted x86_64 under WSL2 on an i7-8550U, Rigel at the
revision in [manifest.json](manifest.json). `scripts/measure-playback.py` ran the
programs on a virtual display and a test sound card that records what AHI's driver
delivers. No real sound output was measured.

## Long runs

| | State of the Art, 240 s | Beacon, 600 s, card 300 ppm fast |
| --- | --- | --- |
| Time taken | 240.58 s | 600.12 s |
| Gaps (the queue was empty) | 5 | 21, of which 12 were found in the recorded tone, 19 to 89 ms |
| Sound lost (the queue was full) | 168 ms | 0 |
| Underruns of AHI's own driver | 0 | 0 |
| Stream rate | 42998 to 44803 Hz | 42998 to 44928 Hz |

The beacon flashes and beeps at the same moment, once a second. Over 600 pairs, the
sound left AHI's driver 3 ms after the picture reached the display (median), from -47
to +69 ms, with a deviation of 12.5 ms. The first and the last minute both averaged
4 ms: there is no drift. Pictures are sampled every 10 ms.

The delay from the emulated Paula to AHI's driver is about 120 ms. It was not timed
directly: it is the 6 frames by which the picture is held for the two to meet. A real
sound card and the host's sound server add to it.

The gaps and the lost sound were traced afterwards: see [the findings](gaps.md). They also
show that this machine's clock was about 10% slow, very probably during these runs too, so
the times here are in its units and the idle time is too favourable.

## Cost

State of the Art, one run each of the same 60 emulated seconds:

| | Without sound | With sound |
| --- | --- | --- |
| Time taken | 60.48 s | 60.48 s |
| Time spent waiting for the clock | 35% | 29% |
| Time given up as too late | 480 ms | 480 ms |
| Gaps | - | 0 |

Idle time varies between runs (23% in the 240 seconds), so the difference is approximate.
Before interrupt state was passed along with the chipset's state, instead of read from
two registers after every instruction, there was 1% idle time without sound and 31 gaps
in 30 seconds with it.

## Tests

`make demo`: 70 checks passed, and `make test`: 11. Among them:

- [ahi-tests.log](ahi-tests.log): steady play, a card that stops for 4 seconds without
  delaying the sender, and closing while it is stopped.
- No sound card, and no AHI mode at all: `SOUND` is refused with the reason.
- m68kemu's own Paula bridge gives the same result with the
  [original](native-paula-reference.log) and the [patched](native-paula-installed.log)
  `m68kemu.library`, for a program that did not select the chipset.

[demo-240s.log](demo-240s.log), [beacon-600s.log](beacon-600s.log) and
[measurements.txt](measurements.txt) are the original output.

## Three gaps beside MIDIHub Synth

2026-12-24, [log](three-gaps.log): two songs, 97 seconds, in a window and on the owner's sound output. ChipsetRun
counted 3 gaps in its own sound, which was silent, and gave up 240 ms; 0 ms of sound were cut and no MIDI byte was lost.

**The cause is not known.** The synthesizer, the window, the sound output and other work on the machine
are all possible, and nothing tells them apart yet. For comparison only: 30 seconds of the same songs without a
screen, on the test card, had no gap, and neither had Farol (192 seconds, same screen and output, no
synthesizer). One run of each proves nothing. Milestone Q8.
