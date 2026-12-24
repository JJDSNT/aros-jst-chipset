# What a frame costs, and where

2026-12-24, i7-8550U, WSL2, AROS `d02e9b6ff6`, Rigel `9259d08`.

> **Provisional times.** The machine's clock ran at 0.90 to 0.93 of the hardware's
> ([clock](../clock/README.md)). Times here are the hardware's. Compare them with each other,
> not with other machines. A PAL frame lasts 20.03 ms.

**Finding:** the chipset was not too heavy. It was called far too often. m68kemu synchronized it after every
instruction and at every DMA slot, and 99.9% of the calls changed nothing a program could see.
[Synchronizing by events](../../synchronization.md) gives the same result, bit for bit, for about half the
chipset's time.

## Before and after

State of the Art through JST and m68kemu, virtual display and test sound card,
`profile-aros.py --demo --seconds 15 --rate 0 --sync events --sync instructions`:

| For each frame | Every instruction | By events |
| --- | --- | --- |
| Emulating: mean, median, 95% | 13.4, 13.2, 16.0 ms | **7.8, 7.6, 11.5 ms** |
| Handing over picture and sound | 3.3 ms | 3.0 ms |
| Frames in which the program waited for time | 28% | 57% |
| Calls that bring the chipset forward | 37,074 | 7,536 |
| Instructions; register accesses | 22,847; 661 | 22,870; 617 |
| Reads and writes of Chip RAM, instruction fetches included | 72,993; 272 | 73,642; 253 |

The [first goal](../../roadmap.md) of 14 ms in all is met here with 10.8 ms, on virtual devices.
The counts are from separate, instrumented runs (`CHIPSET_COUNT=on`), 200 or more frames of each.

Same output: `check-sync.py --demo` compared 601 frames, 404 different pictures: time, picture, sound and
serial output of all were equal.

## Three environments

`scripts/compare-layers.py`, frames 300 to 900 of the same disk:

| Environment | Every instruction | By events | Once a line |
| --- | --- | --- | --- |
| 1. Rigel's harness, Musashi included | - | 5.9 ms, with its own rules | - |
| 2a. The chipset alone on Linux, from a record of 1 | 10.3 | 6.2 | 5.4 |
| 2b. The same record in AROS, a native program through `chipset.library` | 10.2 | 5.9 | 5.2 |
| 3. AROS, m68kemu, JST | 13.4 | 7.8 | - |

- **2a and 2b compare directly**: same record, same work, same output. AROS and the library add nothing
  that can be measured.
- **1 and 2 compare in part**: 2 does the work that 1 recorded, without the CPU, but does more to
  synchronize, and hands each frame's sound and picture out.
- **3 does not compare directly with the others**: the same demo, but another CPU (68040 model, no wait states,
  so 22,900 instructions a frame instead of 9,600), loader, memory layout and part of the demo.
- "Once a line" is no way to run a program. It shows that at most 0.7 ms are left to gain from
  synchronizing less. What remains is the chipset's work itself.

### What the harness does differently

It was reported to run smoothly with sound, and two features explain it:

1. **It synchronizes by events.** The CPU runs up to the next event that Rigel announces, and accesses to
   registers catch up first. This is the saving above. It does not catch up before the CPU writes Chip RAM, and
   delivers interrupts at other instructions than a step by step run (of 7,025 changes only about
   530 at the same one), so its rules were completed, not copied.
2. **A ring of 16,384 samples between emulation and sound card**, a third of a second, which repeats the last
   sample when empty. It hides irregular delivery, at the price of delay. It cannot help when the
   emulation is too slow, and we do not use it.

As a reference without AROS, the harness tells whether a fault is Rigel's: run the disk there first
(`compare-layers.py`, or `rigel-harness ROM --headless --ecs --chip 1024 --adf DISK --frames N`).

## Where the time goes now

Share of the samples taken while the program was busy, 250 a second. The shares are of
different totals: the second is much smaller.

| Part | Every instruction | By events |
| --- | --- | --- |
| Agnus: slots, beam, DMA | 17.5% | 19.3% |
| Denise: picture | 11.0 | 18.9 |
| ChipsetRun | 9.5 | 13.7 |
| Moira and its bus | 10.0 | 12.0 |
| Asking for the next event | 13.2 | 5.1 |
| Entering and leaving a step | 7.9 | 2.3 |
| Copying memory (`memmove`) | 4.1 | 5.1 |
| Paula: sound | 8.6 | 4.5 |
| CIAs, keyboard, serial, disk | 6.3 | 2.1 |
| Provider in m68kemu | 2.4 | 3.0 |
| Blitter; Copper | 2.0; 1.3 | 3.0; 2.4 |

Next candidates: Agnus's work for each slot, Denise's composition, and the picture's way through ChipsetRun.

## The sampler

`tests/host/sampler.c` is loaded into AROS and starts when a marker file appears, which the test card
writes at the first sound. Emulating a frame, in the earlier way:

| Samples a second | Mean | Gaps |
| --- | --- | --- |
| None, three runs | 12.96, 13.14, 13.46 ms | 0 |
| 100 | 13.45 | 0 |
| 250 | 13.44 | 0 |
| 1000 | 13.77 | 0 |

It costs no more than runs differ by, except perhaps 0.5 ms at 1000. 500 was not measured. Default is
none for times, and 250 for shares.

**A limit of the test environment.** Sampling from the start of AROS made it hang: a signal interrupts the
opening of a large file on Linux's overlay file system, which copies it first, and AROS repeats the
call for ever. This belongs to the sampler and the overlay, not to Rigel or m68kemu. For the same reason large
files are copied into the guest's own layer.

## Real display and sound output

`measure-host.py --only own-own`, the beacon, 12 to 15 s:

| | Emulating a frame | Idle | Gaps |
| --- | --- | --- | --- |
| Every instruction | 21.9 ms | 0% | 71 |
| By events | 11.2, 10.9 | 31, 32% | 0, **37** |

There is now time to spare, but gaps remain in some runs. They have **another cause**: see
[below](#gaps-with-sound-at-hand).

State of the Art, 40 s: 114 gaps and 2,520 ms behind before; 83 gaps and 460 ms behind after.

### Gaps with sound at hand

In the run with 37 gaps, 57 to 105 ms of finished sound waited in ChipsetRun's queue at every gap. Both blocks
given to AHI had come back at the same moment. AHI's ALSA driver mixes about 22 ms at a time, and several
times in a row when the output makes room at once, as this machine's own output does. Two blocks of 30 ms are
then used up before ChipsetRun can send the next. The test card makes room evenly: blocks came back 22 or 44 ms
apart, and there was no gap. So this is about how the reserve is divided between ChipsetRun and AHI, not
about speed or the size of the reserve.

Reproduced without the real output: the test card with `ALSA_CLOCK_STEP=1024`, which takes 1,024 samples at once, gives 22
gaps in 8 s, and none without it. [Sound buffering](../../sound-buffering.md) has the exact cause and the alternatives.

**Compromised run.** The owner's 60 s of the demo on the same day (188 gaps, 14,060 ms behind) ran beside a
forgotten AROS of an interrupted profile, which used a whole processor. It counts for nothing. The 40 s
above are its repetition on a quiet machine.

## How to measure

1. Run nothing else. `scripts/residue.py` lists guests that are still there; the measuring scripts refuse to
   start beside them, and fail if they leave any behind. What they find they do not end.
2. Guests run in their own process namespace, tied to the script. The kernel ends them with it, also after
   a failure, an interruption, a time limit or `SIGKILL`; the last was tested.
3. Change one thing at a time. Run both variants in one session, the unchanged one too.
4. Output first, time second: `make test`, `check-sync.py`, `make demo`, and only then a comparison.
5. Say which devices were real. Virtual ones do not show how a machine plays for its user.
