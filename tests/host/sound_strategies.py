#!/usr/bin/env python3
"""Compare ways to hand sound to a mixer that works in passes, with the same reserve.

A model, not a measurement. The producer writes 20 ms at a time, somewhat irregularly. The
mixer (AHI) takes passes of 20 ms, several in a row when the output has made room at once.
Two blocks: only what is in the two requests can be mixed, and a request that has come back is
sent again only after the passes in a row are over. Pull: each pass takes what it needs from
the producer's queue itself. See docs/sound-buffering.md.
"""
import random

RATE, PASS, OUTPUT, FRAME = 44100, 882, 2048, 882


def run(block, step, target=4410, seconds=60, jitter=6.0, seed=1):
    """block 0 is pull. Returns gaps and mean ms between writing and leaving the mixer."""
    rng = random.Random(seed)
    queue, sent, playing = 0, [], False
    buffered, mixed, played_total, played_step = 0, 0, 0, 0
    gaps = 0
    waits = []
    next_frame, number = 0.0, 0
    for tick in range(seconds * 1000):                          # milliseconds
        while next_frame <= tick:
            queue += FRAME
            number += 1
            next_frame = number * 20 + rng.uniform(0, jitter)
        # The player, awake now that the passes of the last tick are over.
        if not playing and queue >= target:
            playing = True
        while block and playing and len(sent) < 2 and queue >= block:
            queue -= block
            sent.append(block)
        # The output: takes its samples in steps.
        played_total = tick * RATE // 1000
        took = played_total // step * step - played_step
        played_step += took
        buffered = max(0, buffered - took)
        while buffered < OUTPUT - 64:                            # AHI's driver fills what is free
            if buffered + PASS > OUTPUT + PASS - 64:
                break
            need = PASS
            if playing:
                waits.append(queue + sum(sent))
                if block:
                    while need and sent:
                        part = min(need, sent[0])
                        sent[0] -= part
                        need -= part
                        if sent[0] == 0:
                            sent.pop(0)
                    if not sent:
                        playing = False
                        gaps += 1
                else:
                    part = min(need, queue)
                    queue -= part
                    need -= part
                    gaps += need > 0
            buffered += PASS
    return gaps, sum(waits) / max(len(waits), 1) * 1000 / RATE


if __name__ == "__main__":
    print("one minute; gaps, mean reserve in ms")
    print(f"{'output takes at once':24}" + "".join(f"{name:>15}" for name in ("2 x 30 ms", "2 x 40 ms", "2 x 45 ms", "pull", "pull, 60 ms")))
    for step in (1, 1024, 1400):
        cells = [run(block, step) for block in (1323, 1764, 1985, 0)] + [run(0, step, target=2646)]
        print(f"{step:<24}" + "".join(f"{gaps:>8} {reserve:>6.0f}" for gaps, reserve in cells))
