# Rigel's sound through AHI

`ChipsetRun SOUND FILE ARGS` plays the emulated Paula through AROS's `ahi.device`.
It can be combined with `WINDOW`; `make watch` uses both. Without `SOUND` nothing
below is active, and m68kemu's own Paula bridge serves all other programs as before.

Like [the window](video-window.md), this is a private experiment, not a proposed API.

## Who does what

| Part | Responsibility |
| --- | --- |
| Rigel | Emulates Paula, mixes its four channels to left and right, and produces samples on the emulated clock. Knows nothing of AROS |
| `chipset.library` | `chipset_sound_rate()` and `chipset_sound_read()`: a stream of 16-bit stereo samples. No AHI code |
| m68kemu provider | Reads the stream once per video frame and hands it to the registered receiver with the picture |
| `ChipsetRun` | Registers the receiver, keeps time, and delays the picture to meet the sound |
| `ChipsetRun sound` process | Owns `ahi.device` and plays blocks from a queue |

The channels are mixed in Rigel, not in AHI. Volume and period modulation, the
audio filter and register writes in the middle of a sample all happen on the emulated
clock, and separate AHI voices would lose them. AHI then mixes the finished stereo
stream with the sound of other AROS programs (unit 0).

## Keeping time

The emulated clock is the reference. `ChipsetRun` holds it to real time, 49.92 frames
a second for PAL. A sound card has its own clock, which never agrees exactly, so the
stream's rate follows the card: a controller changes it by at most 2.5% to keep 100 ms
of sound waiting ([`chipset_sound_queue.c`](../native/chipset_sound_queue.c)). Neither the
emulation nor the picture is ever slowed down or hurried for the sound.

- Blocks are 40 ms, two of AHI's passes, and AHI holds two ([why](sound-buffering.md)). `ahi.device` follows only one linked request,
  so more than two would not help.
- If the queue is empty, silence is played and counted as a gap. Afterwards the program catches
  up; with the experimental option `GIVETIME` it goes on
  [from where the sound stopped](evidence/sound/recovery.md) instead.
- If the card stops, the program goes on; what no longer fits is dropped and counted.
- With `SOUND`, the picture waits `PICTURE_DELAY` (6) frames, the measured time from a
  sample's creation until AHI's driver plays it. Measured with an
  [unreliable clock](evidence/clock/README.md), so provisional.

`ChipsetRun` prints the gaps, the sound lost and the range of rates when it ends.

## Without a sound card

`SOUND` is an explicit request, so it is refused when it cannot be met, and the program
is not started. AHI itself does not report this: without a usable driver it silently
uses its `VOID` mode. `ChipsetRun` therefore looks at the available modes and plays a
short silent block first. The messages are:

- `AHI has no sound card, only its silent mode`
- `ahi.device has no usable sound output; see the AHI preferences`
- `AHI's sound output does not play`

`make watch ARGS=--no-sound` runs without it.

On hosted Linux, AHI plays through ALSA's default device. Where the host has neither a
sound card nor an ALSA configuration, as in WSL, `scripts/check-aros.py` uses
[`scripts/alsa-pulse.conf`](../scripts/alsa-pulse.conf) for that run and says so. It
needs ALSA's PulseAudio plugin.

## Tests

- `sound_queue` (`make test`): the queue and controller, simulated with clocks that
  disagree, late frames and a card that stands still.
- `adapter_sound` (`make test`): the stream from a real Rigel.
- `chipset-sound-tests` (`make check-aros`): AHI with its silent driver, a stalled card,
  and closing while stalled. Two further checks have no usable driver.
- 68k programs `sound` and `paula` (`make check-aros`): the first plays a tone through
  the emulated Paula. The second uses m68kemu's own bridge, with the original and the
  patched `m68kemu.library`, without Rigel.
- `scripts/measure-playback.py`: records picture and sound as they leave AROS, using a
  test sound card of its own. With `--trace` it explains each gap, and `--delays` tests the
  queue. See the [recorded results](evidence/sound/README.md) and the
  [findings about gaps](evidence/sound/gaps.md).

## Limits

The integration is complete, but the sound subsystem is not finally qualified. The
open items are track Q of the [roadmap](roadmap.md).

- The measured delay ends at AHI's driver. A real card, PulseAudio or WSL adds its own,
  which is not compensated.
- Tested on hosted x86_64 only, and not compared with an Amiga. The audio filter uses
  nominal values, not measured ones.
- Emulation must keep up with real time. A slower machine will hear gaps.
