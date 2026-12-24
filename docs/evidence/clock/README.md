# The development machine's clock

**Open.** Linux's clock on this WSL2 machine is not reliable. The cause is not known, and nothing
was changed to correct it. Until it is explained, times measured here are
**provisional**: [see which](#measurements-affected).

## What is known

| Fact | Source |
| --- | --- |
| `CLOCK_MONOTONIC` runs at 0.90 to 0.93 of `CLOCK_MONOTONIC_RAW` | [First output](2026-12-24-before.txt), and traces of the same day |
| The time of day jumps forward by 2 to 3.5 seconds about every 35 seconds | Same |
| **Something changes the kernel's `tick` all the time**: 9167 microseconds for most of the time, 10000 for a few seconds after a jump, 9772 in between; 9000 earlier the same day | Same |
| The kernel said "Adjusting hyperv_clocksource_tsc_page more than 11%" 88 minutes after the start | Kernel log |
| `systemd-timesyncd` is active. The Hyper-V clock device (`/dev/ptp_hyperv`) is present | Same output, `/dev` |

So this is not a constant that was set once. A slower tick followed by a jump forward looks like
**two corrections working against each other**: one slows the clock because it seems to be ahead,
the other puts it forward. That is a hypothesis. A program outside this distribution, in WSL's
own part of the virtual machine, could do this and would not be visible from inside.
Which one is right, and whether the raw clock itself is, needs an independent clock.

## Procedure

`scripts/check-clock.py` only reads, needs no privileges, takes a minute, and works on any Linux.
It ends with `RELIABLE` or `NOT RELIABLE` and the reasons.

1. **Before a restart**, with the machine idle:
   `python3 scripts/check-clock.py --seconds 80 | tee before.txt`
2. **Restart WSL when it suits you.** From Windows, `wsl --shutdown` ends *every* distribution and
   everything that runs in them, including containers and agents. Save all work first.
3. **Right after the start**: the same command, to `after.txt`. The boot number must differ.
4. **Again after two hours of use**, and after Windows has slept, if it does. The kernel's message
   came 88 minutes after the last start, so a good result at step 3 proves little.
5. **Against an independent clock**, once: `python3 -c 'import time; r=time.CLOCK_MONOTONIC_RAW;
   a=time.clock_gettime(r); input("Enter after 10 minutes by a phone: "); print(time.clock_gettime(r)-a)'`.
   About 600 means that the raw clock is right.

| Result | Meaning | Next |
| --- | --- | --- |
| Good at 3 and 4 | The state did not survive the restart | Run the check before each measurement |
| Good at 3, bad at 4 | It comes back while in use | Note when, and what `journalctl -k` says at that time |
| Bad at 3 | It is in the configuration, or in this version of WSL | Compare `wsl --version` and WSL's reported faults; decide then about a time service |
| Raw clock wrong at 5 | The processor's counter is not what the kernel believes | Do not use this machine for times at all |

Changing a time service, WSL's settings or the kernel's tick is the owner's decision, and only
after the result is known.

## Measurements affected

All were taken on this machine. **No factor is applied to them**: the speed was not constant,
and nobody recorded it at the time. They stay as they are, marked provisional, until repeated
after a check that says `RELIABLE`.

| Provisional | Still valid |
| --- | --- |
| Durations, frame costs, idle time and speed in [sound](../sound/README.md), [gaps](../sound/gaps.md), [recovery](../sound/recovery.md) and [the window](../state-of-the-art-window/README.md) | That the programs run, look and sound as described |
| Number and length of gaps, and the sound lost | How gaps and lost sound come about, shown by order of events and by the model |
| `PICTURE_DELAY`, 6 frames, and the 3 ms between sound and picture | That sound and picture do not drift apart: AROS and the test card use the same clock |
| | Everything in emulated time: tests on Linux, Rigel's tests, and fixtures inside AROS |
