# Handing sound to AHI: what others do, and what suits us

2026-12-24. **An investigation for a decision; nothing here has been adopted.** ChipsetRun still sends two blocks of 30 ms.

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
| **Pull** | The consumer takes what it needs when it needs it. A burst is no special case: all of the reserve counts | Runs in the driver's context: no waiting, no locks, little time | AHI offers it: `AHIA_PlayerFunc` is called **before each pass** |
| **Headroom** (PipeWire) | Reserve sized by how coarsely the device moves | Must be known or learned | `AHIDB_MaxPlaySamples` gives AHI's part, not the output's |
| **Adaptive reserve** (Amiberry) | Small delay on good machines | Learns only from faults, and changes the delay while playing | Possible later; picture and MIDI delays would have to follow |
| **Following the clock** | Keeps the reserve level when clocks differ | Too strong is heard as pitch | We have it, up to 2.5%. FS-UAE allows 0.1% and changes slowly; PipeWire narrows its loop as it settles. Ours could be gentler |
| **Recovery** | FS-UAE: silence for the missing part only, then the surplus is dropped with a short crossfade | | We stop until 100 ms are there again: one lost pass costs up to 100 ms of silence. The clearest thing to learn |
| **Pacing the driver** (Amiberry) | Repairs it for all programs | Upstream's decision; AROS only | Worth proposing, does not replace a sound program |

## Low-level AHI in detail

`AHI_AllocAudio()` with one channel and an `AHIST_DYNAMICSAMPLE`; before each pass the `PlayerFunc` copies exactly that
pass from the ring into the sample.

- **For:** no requests, no answers, no blocks. All of the reserve can be used. Silence lasts only as long as sound is missing.
- **`AHIST_DYNAMICSAMPLE`** alone solves nothing: it only says that memory may change while it is played. AHI
  states a least size: `AHIDB_MaxPlaySamples × Fs / Fm`.
- **The hook may run in an interrupt**, so it may only copy memory and set a `Signal()`.
- **Exclusive use.** `ahi.device` mixes several programs in one unit. A low-level program claims the hardware for itself.
  Hosted AROS opens one more ALSA stream each time, but on a real sound card MIDIHub Synth beside ChipsetRun would
  probably be refused one of them. This is the main argument against it, and has not been tried.

## Comparison

Two blocks measured in AROS with the test card, 8 s each; own display and output twice, 8 s each. The total reserve is 100 ms in all cases:

| The output takes at once | 2 × 30 ms | 2 × 40 ms | 2 × 45 ms |
| --- | --- | --- | --- |
| 1 sample | 0 gaps | 0 | 0 |
| 1,024 samples | 22 | 0 | 0 |
| 1,400 samples of a buffer of 2,048 | 72 | 15 | 6 |
| This machine's own output | 0 and 37 (12 to 15 s) | 0, 0 | - |

`tests/host/sound_strategies.py`, a **model**, compares them with pull, in one minute:

| Samples at once | 2 × 30 ms | 2 × 40 ms | 2 × 45 ms | Pull, 100 ms | Pull, 60 ms |
| --- | --- | --- | --- | --- | --- |
| 1 | 0 gaps | 0 | 0 | 0 | 0 |
| 1,024 | 139 | 0 | 0 | 0 | 0 |
| 1,400 | 368 | 0 | 0 | 0 | 0 |

It reproduces the fault of 30 ms, but not the gaps measured with 40 and 45 ms at 1,400: it knows no delays of the operating system. Its
zeros for pull are therefore a promise, not a result.

## Alternatives

| | Change | Delay | Risk |
| --- | --- | --- | --- |
| **A** | Two blocks of 40 ms, a whole number of passes, taken from the same 100 ms | Same | One number. Still a push: longer bursts break it |
| **B** | Pull through low-level AHI | Same, perhaps 60 ms later | Exclusive hardware. Needs the comparison with MIDIHub Synth |
| **C** | B where the hardware can be shared or is free, else A, chosen openly and reported | As B or A | Two paths to test |
| **D** | Pacing in AHI's ALSA driver, and a third request in `ahi.device` | Same | Upstream; needs agreement there |
| **E** | Larger reserve | More | Treats the symptom. **Not recommended** |

**Recommendation.** First a small experiment with B, measured with the same steps and beside MIDIHub Synth: it is the design all
the others arrive at. Independently of the path: silence only for what is missing, instead of
waiting for 100 ms. If B cannot share the hardware, A for programs that must share it. D as a separate report.

**For other AROS programs.** The ring, the clock control and either way out know nothing of chipsets. They could become a
small link library, "write samples at my own pace, tell me how full it is", for native programs, the Playground and
the demo. Its interface would hide the choice between A and B, so the native demo need not wait for this decision.

## Sources

Besides the code: [Amiberry's sound settings](https://github.com/BlitterStudio/amiberry/wiki/GUI-Sound),
[PortAudio on buffering and latency](https://github.com/PortAudio/portaudio/wiki/BufferingLatencyAndTimingImplementationGuidelines),
[PipeWire streams](https://pipewire.pages.freedesktop.org/pipewire/devel/page_streams.html),
[AHI in the AmigaOS wiki](https://wiki.amigaos.net/wiki/AHI_Device), and AHI's own manual and source in AROS `d02e9b6ff6`.
