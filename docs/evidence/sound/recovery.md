# Recovery after a gap: experiment

2026-12-24. **Experimental and off by default**: `ChipsetRun WINDOW SOUND GIVETIME ...`, or
`--give-time` for the scripts. Final acceptance waits for a [reliable clock](../clock/README.md);
all times below are provisional.

## The rule

After a gap the queue fills to its normal level before the card plays again. At that moment:

1. Real time is taken to have stood still for as long as the card was silent, less what
   `ChipsetRun` had given up already during the gap.
2. If the program is still late, that is given up too: the queue is full, so there is nothing to
   catch up.

**The emulation is not touched.** The rule changes one number, `start` in
`native/chipset_run.c`: the real time that corresponds to emulated time zero. The CPU,
chipset, DMA, timers and interrupts go on at the same emulated times, and every sample and
picture is still made. `ChipsetRun` has always moved this number for delays over 100 ms.
The cut of old sound stays, for a card that stands still.

## The model

[Real queue and controller](../../../tests/host/sound_recovery_model.c), simulated frames and card
([output](recovery-model.txt)). Worst distance between picture and sound, and sound lost:

| Situation | Today | With the rule |
| --- | --- | --- |
| 60 ms late every 5 s | 91 ms apart, 144 ms lost, more gaps (29 for 20 delays) | 13 ms, none lost, 20 gaps |
| 120 ms late every second | 47 ms | 25 ms |
| 120 ms late every 0.3 s, for 30 s | 47 ms | 23 ms, and 4 ms at the end |
| Frames of 24 ms for 30 s (overload) | 125 ms | 27 ms, and 2 ms at the end |
| Frames of 21 ms for 60 s (slight overload) | 140 ms | 67 ms, and 3 ms at the end |
| Card 1% fast, or 1% slow, 90 ms late every 5 s | 144 and 108 ms, 1.7 s lost | 34 and 20 ms, none lost |
| Card stands still for 4 s | 3.9 s lost, in step again afterwards | The same |

- **Repeated delays** do not add up: nothing is cut and the waiting sound does not grow.
- **Prolonged overload** runs slowly with gaps, as it must. Afterwards the program is in step.
- The milestone asked for 25 ms. Slight overload exceeds it, while it lasts.
- **The price**: the program falls behind real time by the length of the silences.

**Two faults of the first model were corrected.** It counted the time for a frame differently from
the program, and took sound that a full queue had dropped for played. Its first table in
[gaps.md](gaps.md) is from before that.

## A fault found on the way, corrected for everybody

While a card stood still, the controller learned that it was slow, up to its limit of 2.5%, and
never forgot it. Afterwards sound was made too slowly and ran out again and again: 3 gaps in the rest
of the minute after a stop of 4 seconds, and 112 with an early version of this rule. It now
learns nothing from a queue that is over twice as full as it should be: 0 gaps in both cases.
`tests/test_sound_queue.c` fails without the correction.

## In AROS

The beacon with delays of 10 to 100 ms added every 100 frames, the same program for both
([output](recovery-runs.txt)):

| | Today | With the rule | |
| --- | --- | --- | --- |
| First pair, processor slowed by other work | 71 gaps, sound -73 to +73 ms from the picture, deviation 34 | 65 gaps, -67 to +52, deviation 27 | 75 s each |
| Second pair, other order, idle | 11 gaps, -60 to +60, deviation 28 | 17 gaps, -38 to +25, deviation 15 | 60 s each |

- Sound and picture stayed closer together in both pairs.
- The number of gaps shows no difference that two pairs could prove.
- **Neither rule lost sound here**, so the advantage in lost sound is shown by the model only.
- Gaps are more frequent than in the morning's runs. The clock was then at 0.90 and is now
  at 0.93, which leaves less time for each frame.
- A card that stops was tested in AROS with the player alone (`make check-aros`), not with
  `ChipsetRun`.

## Before it can become the normal rule

1. A clock that `scripts/check-clock.py` calls reliable, before and after the runs.
2. Ten minutes for each rule without added delays, and three pairs of runs with them.
3. State of the Art, and a stopped card, with `ChipsetRun`.
4. A real sound output, heard: whether a single longer pause is better than a pause and a cut.
