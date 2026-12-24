# Why the sound breaks up on the real display and output

> **Provisional times.** The machine's clock ran at 0.92 to 0.93 of the hardware's in every run
> ([clock](../clock/README.md)). Times below are the hardware's.

2026-12-24, i7-8550U (4 cores, 8 threads), WSL2 with WSLg 1.0.79. The beacon had no gap on the virtual display with
the test card, but 22 gaps and 3 s of lost sound in 20 s on the owner's own display and sound output.

**Finding:** neither the display nor the sound output blocks AROS. The emulation itself gets slower
whenever anything else is active on this machine, and it has almost no time to spare. An unrelated
window and an unrelated silent sound, with AROS on its virtual devices, do the same damage.

## Four combinations

`scripts/measure-host.py --rounds 3`, 15 emulated seconds each, order changed each round. Medians of the
three runs, from least to most. A PAL frame lasts 20 ms.

| Display, sound | Emulating a frame | Of it in X11 calls | Of it in ALSA calls | Handing it over | Idle | Gaps in the three runs |
| --- | --- | --- | --- | --- | --- | --- |
| Virtual, test | 14.3 to 15.7 ms | 0.2 ms | 0.03 ms | 3.3 to 3.5 ms | 10 to 20% | 0, 0, 0 |
| **Own**, test | 17.0 to 17.3 | 0.2 | 0.04 | 2.9 to 3.0 | 6 to 9% | 1, 0, 0 |
| Virtual, **own** | 18.0 to 18.1 | 0.25 | 0.1 | 3.8 to 3.9 | 0 | 5, 1, 0 |
| **Own, own** | 19.9 to 20.1 | 0.3 | 0.15 | 3.5 to 3.6 | 0 | 61, 24, 16 |

| Asked for | Seen |
| --- | --- |
| Presenting a picture | 0.8 to 1.2 ms in all four. `XSync` waits 0.4 ms (median) and 2.7 ms at most |
| Sound calls | `snd_pcm_writei` 0.07 ms (median) at most, 1.0 ms at worst; it never waited |
| ALSA's buffer | 2048 samples in all; never below 706 with the own output |
| ChipsetRun's queue | About 57 to 61 ms at a block's end with virtual devices, 32 to 56 ms with both own, and down to 0 |
| Underruns of the card, lost sound | 0 in all twelve. The gaps are in ChipsetRun's own queue |
| Processor | Busy: 12% of all eight, up to 18 to 20%. Linux made AROS wait 8 ms at most in a run, and the hypervisor reported nothing taken |

## The control

AROS always on the virtual display and test card, 13 emulated seconds, two rounds. Beside it ran:

| Beside AROS | Emulating a frame | Idle | Gaps |
| --- | --- | --- | --- |
| Nothing | 14.9, 15.5 ms | 14, 12% | 2, 0 |
| `pacat` playing silence on the own output | 17.5, 17.5 | 2, 2% | 0, 0 |
| `ffplay` with a yellow window on the own display | 17.4, 17.9 | 3, 0% | 0, 1 |
| **Both** | **20.2, 19.9** | 0, 0% | **19, 18** |
| One thread calculating in registers | 17.2, 18.3 | 4, 0% | 0, 1 |
| One thread reading memory | 17.4, 17.7 | 0, 1% | 2, 2 |

Two unrelated programs give the times and the gaps of the fourth combination. A single busy thread, with
six of eight threads still free, costs 2 to 3 ms too.

## By layer

| Layer | Part |
| --- | --- |
| Rigel and m68kemu | They use 15 of the 20 ms on a quiet machine. This leaves no margin, and is why a slower machine is heard at once. No fault in their results |
| ChipsetRun | Another 3.4 ms for each frame, and a reserve of about 40 ms that cannot bridge a lasting shortage |
| AROS's X11 driver and AHI | Not a cause: their calls are short in all cases |
| WSLg | Its interfaces do not block. Its display and sound services cost processor capacity, as any other program does |
| The machine | Delivers less when several things are active. **How is not known**: the fixed calculation became only 4 to 20% slower, the emulation up to 35%. Shared cores, caches and Windows's own work are candidates that cannot be told apart from inside the virtual machine |

## What follows

- Buffers would not help: with both own devices a frame needs 23.5 ms in every 20, which no reserve can bridge.
- The remedy is cheaper frames, on any system ([Q2b](../../roadmap.md)). To play here with some margin,
  a frame should cost about 14 ms in all instead of 18.5 on the quiet machine.
- The earlier results, all with virtual devices, are valid for what they measured, but
  **do not show how this machine plays for its user**.
- To be repeated on Linux without WSL.

Raw results: [matrix](host/matrix.jsonl), [control](host/controls.jsonl).

```sh
python3 scripts/measure-host.py --build --rounds 3
python3 scripts/measure-host.py --only virtual-test --beside 'exec .work/measure/busy work' --label work
```

`tests/host/host_calls.c` times AROS's calls from outside, and AROS is not changed. As with the trace, build again
afterwards, for example with `make check-aros`.
