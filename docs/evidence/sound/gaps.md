# Gaps and lost sound: findings

> **Provisional times.** This machine's clock is [not reliable](../clock/README.md). Durations and
> counts of gaps here are kept as measured, without correction, until they are repeated.

2026-12-24, same system as the [other results](README.md): hosted x86_64 under WSL2, i7-8550U.
Two different faults, with different answers. The [recovery](recovery.md) was then tried as an experiment.

| | Gap (underrun) | Lost sound (overrun) |
| --- | --- | --- |
| What happens | The queue is empty; 40 to 120 ms of silence | About 85 ms cut out, up to 1.5 s after a gap |
| Cause | Making and showing a frame takes longer than the frame lasts, for 100 ms or more | How our queue recovers from a gap |
| Belongs to | Speed of the machine, against a small reserve of ours | Our integration |
| State | Cause known on this machine; to be repeated without WSL | Cause known, reproduced, and modelled |

## A fault of this machine that affects every measurement

Linux's clock in this WSL2 machine ran at **0.90 of the hardware's** during these measurements,
and the time of day is put right by jumps of 2 to 3.5 seconds, about 100 times an hour. Later it
ran at 0.93, and a program was seen changing its speed all the time, so there is no single factor.
[What is known, and how to check it](../clock/README.md).

AROS and the test sound card both follow the slow clock, so they agree and the gaps are
real. But:

- One "millisecond" here lasted about 1.11 real ones. All times in these documents, including
  the published ones, are in the slow clock's units.
- The emulation had 11% more real time for each frame than it should. With a correct
  clock the 17.5 ms used of each 20 would become about 19.4, which leaves almost nothing.
- A real sound card keeps real time. It would play 11% faster than AROS produces, far
  beyond the 2.5% that the controller may correct, so gaps would be permanent. No
  measurement with a real output is worth making before this is put right.

It is not a reason to compensate in the program. The script now warns about it.

## Gaps

Two runs of the beacon for 540 seconds, on an otherwise idle machine:

| | First | Second, with yardstick ([output](trace-540s.log)) |
| --- | --- | --- |
| Gaps | 6 | 25, of which 20 between 406 and 458 s |
| Sound lost | 0 | 86 ms |
| Making a frame, median and 99% | 13.8 and 18.2 ms | 14.1 and 20.3 ms |
| Handing it over, median | 3.2 ms | 3.4 ms |
| Waiting for a processor, in all | 9 ms | 9 ms |
| Machine held up over 5 ms | never | never |
| Underruns of AHI's driver | 0 | 0 |

A PAL frame lasts 20.03 ms. In the quarter second before each gap, frames took 20 to 31 ms on
average, with hardly a pause for time. Then the reserve ran out.

**Why frames became slower.** After each frame the trace times a fixed calculation that
uses no memory and no AROS function, the *yardstick*:

| Yardstick, half-second medians | Half seconds | Making a frame |
| --- | --- | --- |
| Up to 1.03 times usual | 635 | 13.8 ms |
| 1.03 to 1.10 | 270 | 14.2 ms |
| 1.10 to 1.20 | 161 | 15.6 ms |
| 1.20 to 1.35 | 15 | 18.2 ms |

The correlation is 0.78. In the quarter second before 24 of the 25 gaps the yardstick was 1.07
to 1.28 times its usual value, and frames took 1.15 to 1.94 times theirs. So the processor
itself delivered less, although Linux never made AROS wait. A lower clock frequency, a
busy sibling thread, or Windows using the physical processor would all look like this; from
inside the virtual machine they cannot be told apart. In a few gaps frames slowed much
more than the yardstick, so something else, such as shared cache, also takes part.

**By layer:**

| Layer | Part in the gaps |
| --- | --- |
| Emulation | The work is regular and no gap was started by a special frame. But it uses 70% of the time, so it leaves no margin. This makes the rest possible |
| Our queue | Reserve is smaller than the 100 ms it aims at: 60 are inside AHI, and only 40 wait. Delays of 30 to 50 ms already caused some gaps, and delays of about 90 ms always did, 6 of 6 |
| Hosted AROS | AHI reports finished blocks every 20 ms, and `Delay()` has steps of 20 ms, so frames come in pairs. This uses up part of the reserve |
| WSL2, Windows, processor | The trigger, by the yardstick. Not proved: needs plain Linux on hardware |

The 240-second run of State of the Art had 5 gaps, not traced. A traced one of 100 seconds
had none.

## Lost sound

The present rule is: when more than 150 ms wait, cut to the present. After a gap this happens:

1. A frame is late, the queue empties, and the card plays silence.
2. `ChipsetRun` catches up with real time and makes the missing sound after all.
3. Now the silence *and* the sound that it replaced are in the queue. The rate can only take
   away 25 ms a second, so the picture leads the sound by the length of the silence.
4. If more than 150 ms wait, 85 ms are cut out, long after the gap. A second fault is heard.

With added delays, two cuts of 85 ms made 169 ms. The published run lost 168 ms.
Delays over 100 ms do not lead to a cut, because `ChipsetRun` gives that time up.

### Alternatives

[A model](../../../tests/host/sound_recovery_model.c) on the real queue and controller, with
one late frame. It gives a cut of 89 ms where 85 and 86 were measured.

| After a frame 120 ms late | Sound cut | Picture and sound apart | For |
| --- | --- | --- | --- |
| Today: cut what waits over 150 ms | 89 ms, once | up to 139 ms | 1.8 s |
| Cut the length of the silence, as soon as it can | 90 ms, in 7 pieces | up to 130 ms | 2.0 s |
| Never cut, catch up by the rate | 0, but sometimes a second gap | up to 139 ms | 12.9 s |
| **Give up the silent time** | **0** | **up to 11 ms** | **0** |

Judged by what must be preserved:

- **Continuity.** Only the last has a single interruption and nothing missing: the sound goes
  on where it stopped.
- **Sound with picture.** It keeps them together throughout, because both stop.
- **Time of the emulated hardware.** Inside the emulation nothing changes in any of them: its
  clock, interrupts and sound stay exact. Against the wall clock, the others hurry through
  frames to catch up. This one lets the program fall behind by the length of the silence, for
  good. `ChipsetRun` does that today for delays over 100 ms.
- **Delay.** The same as now. No buffer grows.
- **Long runs.** Delays do not add up in the queue. A card at another rate is still followed by
  the controller. On a machine that is too slow, the program runs slowly with gaps, as now.
- **A card that stops** gives no silence to measure, so the present limits must stay as a
  safeguard, and the program must still not wait for the card.

**Recommended:** give up the silent time, keep the cut as a safeguard only, and later shorten
the click at both ends of a gap with a fade of a few milliseconds. The table is from the first
version of the model, whose two faults and wider results are in [recovery.md](recovery.md).

### For the gaps themselves

In this order, each measured before the next:

1. Put the machine's clock right, and repeat on plain Linux. Otherwise the target is unknown.
2. Make frames cheaper: this adds margin without delay. Handing over a frame (3.4 ms) and
   the step after every 68k instruction are the first places to look.
3. Steadier frames: hosted AROS's 20 ms steps cost reserve without need.
4. Only then a larger reserve, with its price stated: each 10 ms delays both picture and
   sound by 10 ms, and track Q aims at less delay.

## Repeating it

```sh
python3 scripts/measure-playback.py --trace --seconds 540             # explains each gap
python3 scripts/measure-playback.py --trace --delays --seconds 90     # what the queue tolerates
cc -O2 -Inative tests/host/sound_recovery_model.c native/chipset_sound_queue.c -lm && ./a.out
```

`--demo` uses State of the Art instead of the beacon. The trace needs an x86 processor and
Linux, not WSL. It is compiled in only for such a run: without it, the machine code of
`chipset_run.c` and `chipset_sound.c` is the same, byte for byte, as before the trace existed.
Run nothing else at the same time: a build alone caused 38 gaps in 100 seconds.
**Build again without `--trace` before using `ChipsetRun` for anything else**, for example
with `make check-aros`.
