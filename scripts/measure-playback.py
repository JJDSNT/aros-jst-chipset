#!/usr/bin/env python3
"""Measure sound against picture as they leave AROS, on Linux.

Runs a program in ChipsetRun with a display of its own (Xvfb) and a test sound card
(tests/host/alsa_clock.c), which keeps time, records what it plays and disturbs no
real sound output. The beacon flashes and beeps together, so both can be compared.
--trace also records when each frame and sound block was handed over, and when Linux
kept AROS waiting, to tell the causes of a gap apart.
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


def quantiles(values):
    ordered = sorted(values)
    return (f"median {statistics.median(ordered):.1f}, 95% {ordered[int(.95 * len(ordered))]:.1f}, "
            f"99% {ordered[int(.99 * len(ordered))]:.1f}, most {ordered[-1]:.1f} ms")


def counts_per_ms():
    return int(subprocess.run([str(WORK / "cpu_probe"), "rate"], check=True, capture_output=True, text=True).stdout)


def report_trace(report, probe):
    """Explain gaps and lost sound by what happened in the time before them."""
    host = [line.split() for line in probe.read_text().splitlines()]
    clock = [tuple(map(float, line[1:])) for line in host if line[0] == "C"]
    host = [line for line in host if line[0] != "C"]
    per_ms = (clock[-1][0] - clock[0][0]) / (clock[-1][1] - clock[0][1])
    records = sorted((int(time) / per_ms, kind, int(a), int(b)) for time, kind, a, b in
                     re.findall(r"^TRACE (\d+) (\w) (\d+) (\d+)", report, re.M))
    if not records:
        raise SystemExit("No trace: build with --trace and without --run-only")
    zero = records[0][0]
    speed = (clock[-1][1] - clock[0][1]) / (clock[-1][2] - clock[0][2])
    print(f"Linux's clock runs at {speed:.4f} of the hardware's")
    if abs(speed - 1) > 0.002:
        print("  WARNING: the system clock is being corrected. AROS and the test card follow it, so they agree\n"
              "  with each other, but every time here is wrong by that factor and a real sound card would not agree")
    held = [(int(time) / per_ms, float(value)) for kind, time, value in host if kind == "H"]
    waits = [(int(time) / per_ms, float(value)) for kind, time, value in host if kind == "P"]
    frames, shown, woken = ([record for record in records if record[1] == kind] for kind in "FWK")
    yardstick = [record[2] / per_ms for record in records if record[1] == "Y"]
    count = min(len(frames), len(shown), len(woken), len(yardstick))
    usual = statistics.median(yardstick)
    emulating = [frames[i + 1][0] - woken[i][0] for i in range(count - 1)]
    print("emulating a frame:  " + quantiles(emulating))
    print("handing it over:    " + quantiles([shown[i][0] - frames[i][0] for i in range(count)]))
    print("waiting for time:   " + quantiles([woken[i][0] - shown[i][0] for i in range(count)]))
    print("between two frames: " + quantiles([frames[i + 1][0] - frames[i][0] for i in range(count - 1)]))
    run = [(time, value) for time, value in waits if time >= zero], [(time, value) for time, value in held if time >= zero]
    limit = 1.25 * statistics.median(emulating)
    slow = {i for i in range(count - 1) if emulating[i] > limit}
    print(f"processor yardstick: usually {usual:.3f} ms; beside {len(slow)} frames emulated over 25% slower than usual, "
          f"{statistics.mean([yardstick[i + 1] / usual for i in slow] or [0]):.2f} times that, "
          f"beside the others {statistics.mean([yardstick[i + 1] / usual for i in range(count - 1) if i not in slow]):.2f}")
    print(f"AROS waited for a processor: {sum(v for _, v in run[0]):.0f} ms in all; "
          f"machine held up over 5 ms: {len(run[1])} times, at most {max([v for _, v in run[1]] or [0]):.0f} ms")

    def during(events, start, end):
        return sum(value for time, value in events if start <= time <= end + 4)

    delays = [(record[0], record[2]) for record in records if record[1] == "I"]
    for length in sorted({length for _, length in delays}):
        times = [time for time, value in delays if value == length]
        after = sum(any(0 < record[0] - time < 400 for record in records if record[1] == "G") for time in times)
        print(f"delay of {length:3} ms added {len(times)} times: a gap after {after}")
    for gap in (record for record in records if record[1] == "G" and not delays):
        print(f"gap at {(gap[0] - zero) / 1000:.2f} s, {gap[3]} samples waiting. Frames before it, in ms:")
        for i in range(1, count):
            if gap[0] - 130 < frames[i][0] < gap[0] + 15:
                start, end = woken[i - 1][0], frames[i][0]
                print(f"  {end - gap[0]:+5.0f}: emulated in {emulating[i - 1]:.1f} (waited {during(waits, start, end):.1f}, "
                      f"held up {during(held, start, end):.1f}), handed over in {shown[i][0] - end:.1f}, "
                      f"then slept {woken[i][0] - shown[i][0]:.1f}; yardstick {yardstick[i] / usual:.2f}")
    skipped, gap = 0, None
    for time, kind, _, value in records:
        if kind == "G":
            gap = time
        elif kind == "S" and value != skipped:
            since = "no gap before it" if gap is None else f"{time - gap:.0f} ms after a gap"
            print(f"lost {(value - skipped) / RATE * 1000:.0f} ms of sound at {(time - zero) / 1000:.2f} s, {since}")
            skipped = value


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
    parser.add_argument("--farol", action="store_true", help="demo/farol instead of the beacon: speed, gaps and its sound")
    parser.add_argument("--trace", action="store_true", help="x86 only: explain each gap; the first run must build")
    parser.add_argument("--delays", action="store_true", help="with --trace: hold frames up by 10 to 100 ms, to see what the queue tolerates")
    parser.add_argument("--give-time", action="store_true", help="with the experimental recovery after a gap")
    parser.add_argument("--run-only", action="store_true", help="reuse the existing build")
    args = parser.parse_args()
    args.demo = args.demo or args.farol
    sound = WORK / f"sound-{args.display.strip(':')}.raw"
    events = Path(f"{sound}.txt")
    log = sound.with_suffix(".log")
    configuration = test_card()
    for path in (sound, events):
        path.unlink(missing_ok=True)
    probe = sound.with_suffix(".probe")
    if args.trace:
        subprocess.run(["cc", "-O2", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/host/cpu_probe.c"),
                        "-o", str(WORK / "cpu_probe")], check=True)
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
            command = [sys.executable, str(ROOT / "scripts/check-aros.py"), "--watch" if args.demo and not args.farol else "--beacon",
                       "--limit", str(args.seconds)] + (["--run-only"] if args.run_only else [])
            command += ["--give-time"] if args.give_time else []
            if args.farol:
                environment["FAROL"] = str(args.seconds)
            if args.trace:
                environment["CHIPSET_TRACE"] = str(counts_per_ms()) if args.delays else "on"
                with probe.open("w") as output:
                    processes.insert(1, subprocess.Popen([str(WORK / "cpu_probe")], stdout=output))
            guest = subprocess.run(command, env=environment, stdout=subprocess.PIPE, text=True)
            report = guest.stdout
            print("\n".join(line for line in report.splitlines() if not line.startswith("TRACE ")))
            if guest.returncode != 0:
                raise SystemExit("The guest failed")
            if args.trace:
                processes[1].terminate()
                processes[1].wait(timeout=10)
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
    starts = [(int(first), float(when)) for kind, first, when, *_ in marks if kind == "start"]
    print(f"test card: {len(samples) / 2 / RATE:.1f} seconds, {sum(line[0] == "underrun" for line in marks)} underruns of AHI's driver")
    ends = {line[0]: [float(value) for value in line[2:]] for line in marks if line[0] in ("heard", "closed")}
    if len(ends) == 2 and len(ends["closed"]) == 2:
        (began, used), (ended, total) = ends["heard"], ends["closed"]
        print(f"processor time of all of AROS: {100 * (total - used) / (ended - began):.1f}% while it played")
    if args.trace:
        report_trace(report, probe)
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
    print(f"steady tone: {(heard[-1] - heard[0]) * WINDOW / RATE:.1f} seconds, {len(silent)} gaps, {sum(silent)} ms in all {silent[:20]} ms")


if __name__ == "__main__":
    main()
