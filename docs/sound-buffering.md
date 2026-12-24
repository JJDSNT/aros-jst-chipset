# Handing sound to AHI: what others do, and what suits us

2026-12-24. **Decided by the owner:** ChipsetRun sends two linked blocks of **40 ms** (`blocks40` below), and the shared ring
stays an experiment, `CHIPSETRUN_SOUND=ring`. [The results](#the-experiment) and [what is still open](#still-open) are below.
The first sections describe the blocks of 30 ms used until then.

## The problem

`ChipsetRun` had gaps while 57 to 105 ms of finished sound waited in its own queue. The cause is exact:

1. `ahi.device` accepts one request playing and one linked to it (`ahir_Link`). ChipsetRun uses this as AHI documents it.
2. AHI mixes in **passes** of 20 ms (`MixFreq / PlayerFreq`, 50 Hz by default). A request comes back when it has been
   *mixed*, not heard, and only after the pass is over.
3. The driver for hosted AROS (`Drivers/Alsa/alsa-playslave.c`) mixes pass after pass until ALSA's buffer is full. If the
   output has made room for more than one, they follow each other at once, and no other task gets to run in between.
4. With blocks of 30 ms, half of the returns leave exactly 20 ms in the other request. One more pass uses that up.
   Both come back together, and 60 ms or more in ChipsetRun's queue arrive too late.

**Whose fault?**

| Part | Verdict |
| --- | --- |
| ChipsetRun's use of the API | Correct in order, links and reuse. Wrong in an assumption: that there is always time to answer between the end of one block and that of the next |
| AHI's device | Works as documented. It cannot take more than two in a useful way: a third, linked to the second, is accepted without error but is not attached to the voice in `RethinkPlayers()`. Read in the source, not tested; worth a report of its own |
| AHI's ALSA driver | Legitimate, but unkind: passes in a row, without letting tasks run. Pacing it would help every program |
| The output (WSLg here) | Normal. Sound servers take samples in pieces. Reproduced with the test card, without WSLg |

It is not lack of speed, and a larger reserve in the wrong place does not help: only what AHI already has counts.

## What others do

Read in the source at the revisions below. **No code, tables or constants were taken**; only the ideas are described here.

| Project | Revision, licence | How sound gets to the device |
| --- | --- | --- |
| WinUAE, `od-win32/sounddep/sound.cpp` | `04da7b2338`, GPL 2+ | Push: waits until the device has room, writes a block, measures how full it is. Pull: an event from the device copies from a buffer |
| Amiberry, `src/sounddep/sound.cpp`, `src/osdep/ahi_v1.cpp` | `29cc042737`, GPL 3 | Both, through SDL 3 streams. Its target moves between two sizes after repeated low levels. Its AHI driver for 68k programs **asks for a block only while the queue is below its target**, expressly to avoid mixing in bursts |
| FS-UAE, `fs/emu/audioring`, `audiorate` | `5812fc1f51`, GPL 2+ | Pull: a lock-free ring with one writer and one reader. The callback takes exactly what is asked for, and silence only for the missing part |
| PortAudio, `pa_process.c`, `pa_ringbuffer.c` | `628552cae0`, MIT | An adapter between the program's block size and the device's. Computes the smallest extra delay that two fixed sizes need; one whole block when the device's is unknown |
| PipeWire, `alsa-pcm.c`, `dll.h`, `stream.c` | `3181412573`, MIT | Pull in cycles. Keeps a small reserve ahead of the hardware pointer (*headroom*), larger where the pointer moves in steps |
| SDL 1.2 for AmigaOS, `SDL_ahiaudio.c` | `324f6bc150`, LGPL 2.1 | Two linked requests, as we do |
| AMP2 in AROS contrib, `audio/ahi.c` | `3ad0e5cb12`, no licence seen | Fragments in a ring, then two linked requests |
| MPlayer for AROS and MorphOS, `ao_ahi_dev.c` | `5f89d78a6b`, GPL 2+ | Two linked requests of 64 KB. Hides the problem behind a third of a second |
| The same, `ao_ahi.c` | | Low-level AHI, two `AHIST_DYNAMICSAMPLE` sounds changed in the `SoundFunc` |
| The same, `ao_ahi_experimental.c` | | **One dynamic sample played in a loop as a ring**; the position comes from the `AHIET_CHANNELINFO` effect. Its `play()` has the copying disabled: a sketch |

FFmpeg itself has no AHI output; its players bring their own. SDL 3 for MorphOS was not found with an AHI file, and
the MorphOS and AROS ports of SDL 2 were not read.

## The ideas, one by one

| Idea | Advantage | Limit | Here |
| --- | --- | --- | --- |
| **Ring between producer and consumer** | Neither waits for the other; block sizes need not match | Says nothing about how the device is fed | We have one (`chipset_sound_queue.c`), also with one writer and one reader |
| **Double buffering** | Simple; all that `ahi.device` offers | Each block must outlast the longest burst of passes and the answer | In use, with blocks that are too short for that |
| **Triple buffering** | Same reserve in smaller pieces | `ahi.device` does not play the third | Not possible without changing AHI. With the low-level API there is no need |
| **Adapting block sizes** (PortAudio) | Smallest delay for two fixed sizes | Assumes regular calls; bursts need more | Explains why 30 against 20 ms is awkward and 40 is not |
| **Push** | Any API can do it | The producer must answer in time | What we do |
| **Pull** | The consumer takes what it needs when it needs it. A burst is no special case: all of the reserve counts | Runs in the driver's context: no waiting, no locks, little time | `AHIA_PlayerFunc` is called **before each pass**, but only in the interface that takes the card for itself |
| **Headroom** (PipeWire) | Reserve sized by how coarsely the device moves | Must be known or learned | `AHIDB_MaxPlaySamples` gives AHI's part, not the output's |
| **Adaptive reserve** (Amiberry) | Small delay on good machines | Learns only from faults, and changes the delay while playing | Possible later; picture and MIDI delays would have to follow |
| **Following the clock** | Keeps the reserve level when clocks differ | Too strong is heard as pitch | We have it, up to 2.5%. FS-UAE allows 0.1% and changes slowly; PipeWire narrows its loop as it settles. Ours could be gentler |
| **Recovery** | FS-UAE: silence for the missing part only, then the surplus is dropped with a short crossfade | | We stop until 100 ms are there again: one lost pass costs up to 100 ms of silence. The clearest thing to learn |
| **Pacing the driver** (Amiberry) | Repairs it for all programs | Upstream's decision; AROS only | Worth proposing, does not replace a sound program |

## The experiment

All four keep the same reserve, 100 ms, and the same control of the rate.

| `CHIPSETRUN_SOUND` | How |
| --- | --- |
| `blocks` | Two linked requests of 30 ms: as before the decision |
| `blocks40` | The same with 40 ms, two of AHI's passes. **The ordinary way now** |
| `ring` | Two linked requests of 186 ms over **one circular memory**. The program writes each sample 100 ms ahead of the mixer's position, which it reads from `io_Actual`. Uses unit 0, shared |
| `hook` | Low-level AHI. The `PlayerFunc` takes each pass from the same circular memory |

Measured in AROS by `scripts/compare-sound.py` (`raw/sound-strategies.jsonl`) with the test card and a steady tone, 8 s
each, or 20 s with delays. Gaps and silence are counted in the recording, not by the program.

| | `blocks` | `blocks40` | `ring` | `hook` |
| --- | --- | --- | --- | --- |
| Smooth output: gaps | 0 | 0 | 0 | 0 |
| 1,024 samples at once: gaps, silence | 4, 76 ms | 0 | 0 | 0 |
| 1,400 samples at once: gaps, silence | 26, 448 ms | 0 | 0 | 0 |
| Frames held up by 30 to 100 ms: gaps, silence | 4, 227 ms | 4, 177 ms | 3, **49 ms** | 2, **12 ms** |
| Sound after picture, smooth output | 9 ms | 8 ms | -4 ms | 1 ms |
| Processor time of all of AROS, smooth output | 54.0% | 54.1% | 52.3% | 54.0% |
| 4 minutes, card 300 ppm fast, 1,024 at once | not run | 0 gaps | 0 gaps | not run |
| Beside MIDIHub Synth, on a card that refuses a second user | not run | both heard | both heard | **no sound: refused** |

One run each: small differences in time and processor use are within the scatter. Earlier runs of `blocks40` at 1,400 samples
had 15 gaps, so the 0 here is not a guarantee.

### `hook` is out

It fails the owner's condition that ChipsetRun must not take the sound card for itself. The low-level interface allocates the hardware:
`HDAudio` refuses a second user in its source (`in_use`), and with a test card that does the same, ChipsetRun ends with an error while MIDIHub Synth plays.
On hosted AROS alone it would have seemed to work, because each user gets an ALSA stream of its own.

### What `ring` relies on

| It needs | Promised by AHI? | In AROS's AHI |
| --- | --- | --- |
| Two linked requests that play without a break | Yes, documented | Yes |
| A request's memory may change after it is sent, until the mixer arrives | **No.** Documented for `AHIST_DYNAMICSAMPLE` in the low-level interface only | `CMD_WRITE` loads requests as `AHIST_DYNAMICSAMPLE` (`NewWriter()`) |
| `io_Actual` grows while a request plays | **No.** Documented only for when it has ended | Written after each pass by `ChannelInfoFunc()`, in samples; only at the end in bytes |

So it **depends on how AROS's `ahi.device` works today**, not on AHI's contract. It does not depend on the hosted driver: both are in the common code of the device, and every
driver in the source tree that was checked mixes through it. `tests/native/test_ahi_position.c` shows it with AHI's silent driver, which shares nothing with ALSA. It
runs in `make check-aros`, so a change in AHI would be noticed. It has **not** been run on real hardware or another AHI, such as AmigaOS's or MorphOS's.

| Question | Finding |
| --- | --- |
| Granularity of `io_Actual` | One pass: always 882 samples (20 ms), 18 updates in 372 ms. Never backwards |
| End of the circle, and of the counters | Tested on Linux: `tests/test_sound_ring.c`, with counters that wrap as well |
| Overwriting what was not played | The program never writes more than 150 ms ahead in a circle of 372 ms. What was played becomes silence, so nothing is heard twice |
| Mixer and program at the same time | They touch parts 100 ms apart. A position that is known late errs on the safe side. In a test with random bursts and late positions, over 300 million samples: none wrong |
| ChipsetRun's own two tasks | `Forbid()` for some microseconds. Drivers for real cards mix in an interrupt, which `Forbid()` does not stop and which the ring tolerates. **On an SMP AROS this needs a real lock** |
| Program too late | Silence for the missing time only. If it does not catch up, its place moves after 100 ms |
| Card stands still | Above 150 ms the surplus is dropped, back to 100 ms |
| More programs than channels | AHI mutes the request with the least priority and counts on in `io_Actual`: read in the source, not tested |

## Comparison and decision

| | For | Against |
| --- | --- | --- |
| `blocks40` | Only AHI's documented contract. One number changed. Shares the card | Bursts of more than 40 ms can still break it. After a gap it is silent for longer than necessary |
| `ring` | The most even in every test, and shares the card | Relies on two undocumented properties of `ahi.device` |
| `hook` | Best recovery | Takes the card for itself |

**Decision (owner, 2026-12-24):** `blocks40` is the ordinary way, since it keeps to the contract on any AHI. `ring` stays an experiment.
The reserve is still 100 ms; a larger one remains not recommended.

### Still open

| Pending | Why |
| --- | --- |
| Listening and measuring on **real sound hardware** | Everything here ran on hosted AROS, with a test card, WSLg or AHI's silent driver. Real cards mix in interrupts, and their steps are different |
| **SMP** | The ring's `Forbid()` does not protect it there. The blocks' queue has one writer and one reader, but was not tested on SMP either |
| Streaming from a ring with a **public contract of AHI** | Needs AHI to promise `io_Actual` during playback and late changes of the data, or to offer the position and a way to share the card with a `PlayerFunc`. A subject for AHI's maintainers; the ring is not to become the ordinary way before |

## For other AROS programs

It can be separated: the queue, the ring and the control of the rate (`chipset_sound_queue.c`, `chipset_sound_ring.c`) contain neither AROS nor chipset
code, and `chipset_sound.c` knows of a chipset only by name. A link library would need four functions: open, write (returns the rate to go on with), state, close. The program would say how much reserve it wants, not
how it is reached, so the library could change from blocks to a ring without the program noticing. A link library is better than a shared one at first: no
interface to freeze. MIDIHub Synth and the native demo would be its first users. Nothing of this has been built.

## Sources

Besides the code: [Amiberry's sound settings](https://github.com/BlitterStudio/amiberry/wiki/GUI-Sound),
[PortAudio on buffering and latency](https://github.com/PortAudio/portaudio/wiki/BufferingLatencyAndTimingImplementationGuidelines),
[PipeWire streams](https://pipewire.pages.freedesktop.org/pipewire/devel/page_streams.html),
[AHI in the AmigaOS wiki](https://wiki.amigaos.net/wiki/AHI_Device), and AHI's own manual and source in AROS `d02e9b6ff6`.
