#!/usr/bin/env python3
"""Measure sound against picture as they leave AROS, on Linux.

Runs a program in ChipsetRun with a display of its own (Xvfb) and a test sound card
(tests/host/alsa_clock.c), which keeps time, records what it plays and disturbs no
real sound output. The beacon flashes and beeps together, so both can be compared.
Needs Xvfb, ffmpeg, a C compiler and the ALSA headers.
"""
import argparse
import array
from pathlib import Path
import os
import re
import signal
import statistics
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work/measure"
RATE = 44100
WINDOW = 44     # samples, 1 ms


def test_card():
    """Build the card and an ALSA configuration that uses it."""
    WORK.mkdir(parents=True, exist_ok=True)
    library = WORK / "libasound_module_pcm_clockcard.so"
    subprocess.run(["cc", "-shared", "-fPIC", "-DPIC", "-O2", "-Wall", "-Wextra", "-Werror",
                    str(ROOT / "tests/host/alsa_clock.c"), "-lasound", "-o", str(library)], check=True)
    configuration = WORK / "asound.conf"
    configuration.write_text(f'''</usr/share/alsa/alsa.conf>
pcm_type.clockcard {{ lib "{library}" }}
pcm.!default {{ type clockcard }}
''')
    return configuration


class Clocks(threading.Thread):
    """ffmpeg stamps pictures with the wall clock, which WSL moves now and then."""
    def __init__(self):
        super().__init__(daemon=True)
        self.samples = []

    def run(self):
        while True:
            self.samples.append((time.time(), time.monotonic()))
            time.sleep(0.02)

    def monotonic(self, wall):
        near = min(self.samples, key=lambda sample: abs(sample[0] - wall))
        return near[1] + wall - near[0]


def video_edges(log):
    """Times at which the picture turned white."""
    edges, bright = [], None
    for when, mean in re.findall(r"\bpts:\s*(\d+) .*?mean:\[(\d+)", log):
        now = int(mean) > 128
        if now and bright is False:
            edges.append(int(when) / 1e6)
        bright = now
    return edges


def loud(samples, side):
    """For each millisecond, whether that side is heard."""
    data = samples[side::2]
    return [max(data[i:i + WINDOW]) - min(data[i:i + WINDOW]) > 1000
            for i in range(0, len(data) - WINDOW, WINDOW)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seconds", type=int, default=30)
    parser.add_argument("--display", default=":97")
    parser.add_argument("--ppm", type=int, default=0, help="how much too fast the sound card runs")
    parser.add_argument("--demo", action="store_true", help="State of the Art instead of the beacon: gaps only")
    parser.add_argument("--run-only", action="store_true", help="reuse the existing build")
    args = parser.parse_args()
    sound = WORK / f"sound-{args.display.strip(':')}.raw"
    events = Path(f"{sound}.txt")
    log = sound.with_suffix(".log")
    configuration = test_card()
    for path in (sound, events):
        path.unlink(missing_ok=True)
    clocks = Clocks()
    clocks.start()
    processes = []
    try:
        processes.append(subprocess.Popen(["Xvfb", args.display, "-screen", "0", "1280x1024x24", "-nolisten", "tcp"],
                                          stderr=subprocess.DEVNULL))
        time.sleep(1)
        with log.open("w") as stream:
            if not args.demo:
                processes.append(subprocess.Popen([
                    "ffmpeg", "-hide_banner", "-nostats", "-copyts", "-f", "x11grab", "-framerate", "100",
                    "-video_size", "32x32", "-i", f"{args.display}+360,300",
                    "-vf", "format=yuv420p,showinfo", "-f", "null", "-"], stdin=subprocess.DEVNULL, stderr=stream))
            environment = dict(os.environ, DISPLAY=args.display, ALSA_CONFIG_PATH=str(configuration),
                               ALSA_CLOCK_FILE=str(sound), ALSA_CLOCK_PPM=str(args.ppm))
            command = [sys.executable, str(ROOT / "scripts/check-aros.py"), "--watch" if args.demo else "--beacon",
                       "--limit", str(args.seconds)] + (["--run-only"] if args.run_only else [])
            if subprocess.run(command, env=environment).returncode != 0:
                raise SystemExit("The guest failed")
            if not args.demo:
                processes[-1].send_signal(signal.SIGINT)
                processes[-1].wait(timeout=20)
    finally:
        for process in reversed(processes):
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
    samples = array.array("h", sound.read_bytes())
    marks = [line.split() for line in events.read_text().splitlines()]
    starts = [(int(first), float(when)) for kind, first, when in marks if kind == "start"]
    print(f"test card: {len(samples) / 2 / RATE:.1f} seconds, {len(marks) - len(starts)} underruns of AHI's driver")
    if args.demo:
        return
    # The first is the window itself appearing.
    flashes = [clocks.monotonic(edge) for edge in video_edges(log.read_text(errors="replace"))[1:]]
    left, right = loud(samples, 0), loud(samples, 1)

    def when(millisecond):
        sample = millisecond * WINDOW
        first, start = [mark for mark in starts if mark[0] <= sample][-1]
        return start + (sample - first) / (RATE * (1 + args.ppm / 1e6))

    beeps = [when(i) for i in range(20, len(left) - 20) if left[i] and not any(left[i - 20:i])]
    heard = [i for i, on in enumerate(right) if on]
    silent, i = [], heard[0]
    while i < heard[-1]:
        start = i
        while not right[i]:
            i += 1
        if i > start:
            silent.append(i - start)
        i += 1
    pairs = []
    for flash in flashes:
        near = min(beeps, key=lambda beep: abs(beep - flash))
        if abs(near - flash) < 0.45:
            pairs.append((flash, 1000 * (near - flash)))
    if len(pairs) < 5:
        raise SystemExit(f"Too little was recorded: {len(flashes)} flashes, {len(beeps)} beeps")
    offsets = [offset for _, offset in pairs]
    tenth = max(3, len(offsets) // 10)
    print(f"{len(flashes)} flashes, {len(beeps)} beeps, {len(pairs)} pairs over {pairs[-1][0] - pairs[0][0]:.0f} seconds")
    print(f"sound after picture: median {statistics.median(offsets):.0f} ms, from {min(offsets):.0f} to {max(offsets):.0f}, "
          f"deviation {statistics.pstdev(offsets):.1f}")
    print("first pairs: " + " ".join(f"{offset:.0f}" for offset in offsets[:8]) + " ms")
    print(f"first tenth {statistics.mean(offsets[:tenth]):.0f} ms, last tenth {statistics.mean(offsets[-tenth:]):.0f} ms")
    print(f"steady tone: {(heard[-1] - heard[0]) * WINDOW / RATE:.1f} seconds, {len(silent)} gaps {silent[:20]} ms")


if __name__ == "__main__":
    main()
