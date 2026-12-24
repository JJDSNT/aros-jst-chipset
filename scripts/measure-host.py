#!/usr/bin/env python3
"""Tell whether the display or the sound output of this Linux host holds hosted AROS up.

Runs the same program (the beacon) with a virtual or your own display, and with a test
sound card or your own output: four combinations, several rounds, in changing order.
Your own display and output are really used: a window flashes and beeps.

For each run it reports the time for a frame, what ChipsetRun and AROS spent in calls to
X11 and ALSA (tests/host/host_calls.c), how full the queues were, gaps and lost sound,
the processor's load and the state of the clock. x86 only. Needs Xvfb, a C compiler, and
the ALSA headers. Run nothing else meanwhile.
"""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import re
import signal
import statistics
import struct
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work/measure"
CALLS = ("XShmPutImage", "XPutImage", "XSync", "XFlush", "XEventsQueued", "XNextEvent", "XCopyArea", "XFillRectangle",
         "snd_pcm_avail_update", "snd_pcm_writei", "snd_pcm_prepare", "snd_pcm_hw_params", "buffer")
XRUN = -32
DISPLAY = ":96"


def load_measure():
    spec = importlib.util.spec_from_file_location("measure", ROOT / "scripts/measure-playback.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def middle(values):
    """Median, 99% and most."""
    ordered = sorted(values) or [0]
    return [round(value, 2) for value in (statistics.median(ordered), ordered[int(.99 * len(ordered))], ordered[-1])]


def machine():
    """Busy and total processor time of the whole (virtual) machine."""
    fields = list(map(int, Path("/proc/stat").read_text().split("\n")[0].split()[1:9]))
    return sum(fields) - fields[3] - fields[4], sum(fields), fields[7]


def united(spans):
    """Spans without overlaps: AROS may switch tasks inside a call."""
    result = []
    for start, end in sorted(spans):
        if result and start <= result[-1][1]:
            result[-1][1] = max(result[-1][1], end)
        else:
            result.append([start, end])
    return result


def shared_time(spans, start, end, first):
    """Time of the united spans inside start..end, searching from index first."""
    total = 0
    while first < len(spans) and spans[first][1] <= start:
        first += 1
    index = first
    while index < len(spans) and spans[index][0] < end:
        total += min(end, spans[index][1]) - max(start, spans[index][0])
        index += 1
    return total, first


def analyse(report, probe, calls_file):
    host = [line.split() for line in probe.read_text().splitlines()]
    clock = [tuple(map(float, line[1:])) for line in host if line[0] == "C"]
    per_ms = (clock[-1][0] - clock[0][0]) / (clock[-1][2] - clock[0][2])     # the hardware's milliseconds
    records = sorted((int(when) / per_ms, kind, int(a), int(b)) for when, kind, a, b in
                     re.findall(r"^TRACE (\d+) (\w) (\d+) (\d+)", report, re.M))
    made, shown, woken = ([record[0] for record in records if record[1] == kind] for kind in "FWK")
    count = min(map(len, (made, shown, woken)))
    begin, finish = made[0], made[count - 1]
    seconds = (finish - begin) / 1000

    data = calls_file.read_bytes()
    number = min(struct.unpack_from("<Q", data)[0], (len(data) - 40) // 32)
    calls = {name: [] for name in CALLS}
    buffer = None
    for start, end, processor, kind, result in struct.iter_unpack("<QQIIq", data[40:40 + 32 * number]):
        if CALLS[kind] == "buffer":
            buffer = (result, processor)
        elif begin <= start / per_ms <= finish:
            calls[CALLS[kind]].append((start / per_ms, end / per_ms, processor / 1e6, result))

    yardstick = [record[2] / per_ms for record in records if record[1] == "Y"]
    outcome = {"seconds": round(seconds, 2), "clock": round((clock[-1][1] - clock[0][1]) / (clock[-1][2] - clock[0][2]), 4)}
    x11 = united([call[:2] for name, entries in calls.items() if name[0] == "X" for call in entries])
    alsa = united([call[:2] for name, entries in calls.items() if name[0] == "s" for call in entries])
    parts = {"emulating": [], "x11 meanwhile": [], "alsa meanwhile": [], "without both": []}
    at_x = at_s = 0
    for i in range(count - 1):
        start, end = woken[i], made[i + 1]
        in_x, at_x = shared_time(x11, start, end, at_x)
        in_s, at_s = shared_time(alsa, start, end, at_s)
        for name, value in zip(parts, (end - start, in_x, in_s, end - start - in_x - in_s)):
            parts[name].append(value)
    outcome["processor yardstick"] = [round(value, 4) for value in (statistics.median(yardstick), statistics.quantiles(yardstick, n=10)[-1])]
    outcome["frame, from start to start"] = middle([made[i + 1] - made[i] for i in range(count - 1)])
    outcome["emulating a frame"] = middle(parts["emulating"])
    outcome["  of it inside X11 calls"] = middle(parts["x11 meanwhile"])
    outcome["  of it inside ALSA calls"] = middle(parts["alsa meanwhile"])
    outcome["  of it neither"] = middle(parts["without both"])
    outcome["handing the frame over"] = middle([shown[i] - made[i] for i in range(count)])
    outcome["waiting for time"] = middle([woken[i] - shown[i] for i in range(count)])
    steps = [[record[0] for record in records if record[1] == kind] for kind in "PQR"]
    pictures = min(map(len, steps))
    outcome["composing a picture"] = middle([steps[1][i] - steps[0][i] for i in range(pictures)])
    outcome["presenting a picture"] = middle([steps[2][i] - steps[1][i] for i in range(pictures)])
    for name, entries in calls.items():
        if entries:
            lengths = [end - start for start, end, _, _ in entries]
            outcome[name] = {"calls a second": round(len(entries) / seconds, 1), "ms a second": round(sum(lengths) / seconds, 1),
                             "of it waiting": round(sum(max(length - entry[2], 0) for length, entry in zip(lengths, entries)) / seconds, 1),
                             "median, 99%, most ms": middle(lengths)}
    outcome["queue, ms waiting at a block's end"] = [round(value / 44.1) for value in
                                                       (lambda v: (v[0], statistics.median(v), v[-1]))(sorted([r[3] for r in records if r[1] == "D"] or [0]))]
    if buffer:
        outcome["ALSA's buffer and period, samples"] = list(buffer)
        room = sorted(entry[3] for entry in calls["snd_pcm_avail_update"] if entry[3] >= 0)
        full = [buffer[0] - value for value in reversed(room)] or [0]
        outcome["ALSA's buffer, samples in it: least, median, most"] = [full[0], round(statistics.median(full)), full[-1]]
    outcome["ALSA underruns"] = sum(entry[3] == XRUN for name in ("snd_pcm_avail_update", "snd_pcm_writei") for entry in calls[name])
    outcome["Linux kept AROS waiting for a processor, ms"] = round(sum(float(line[2]) for line in host if line[0] == "P"))
    outcome["machine held up over 5 ms"] = sum(line[0] == "H" for line in host)
    match = re.search(r"sound (\d+) ms, (\d+) gaps, (\d+) ms lost", report)
    outcome["gaps"], outcome["sound lost, ms"] = int(match[2]), int(match[3])
    match = re.search(r"(\d+)% of them idle, (\d+) ms behind", report)
    outcome["idle, %"], outcome["behind, ms"] = int(match[1]), int(match[2])
    return outcome


def run(measure, name, own_display, own_sound, seconds, beside, sync):
    base = WORK / f"host-{name}"
    paths = {kind: base.with_suffix(f".{kind}") for kind in ("raw", "raw.txt", "calls", "probe", "log")}
    for path in paths.values():
        path.unlink(missing_ok=True)
    environment = dict(os.environ, CHIPSET_TRACE="on", LD_PRELOAD=str(WORK / "host_calls.so"), CHIPSET_HOST_CALLS=str(paths["calls"]))
    if not own_sound:
        environment.update(ALSA_CONFIG_PATH=str(measure.test_card()), ALSA_CLOCK_FILE=str(paths["raw"]))
    if not own_display:
        environment["DISPLAY"] = DISPLAY
    with paths["probe"].open("w") as stream:
        watcher = subprocess.Popen([str(WORK / "cpu_probe")], stdout=stream)
        others = [subprocess.Popen(command, shell=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
                  for command in beside]
        before = machine()
        guest = subprocess.run([sys.executable, str(ROOT / "scripts/check-aros.py"), "--beacon", "--limit", str(seconds), "--run-only", "--sync", sync], env=environment, capture_output=True, text=True)
        after = machine()
        ended = [other.poll() is not None for other in others]
        for other in others:
            if other.poll() is None:
                os.killpg(other.pid, signal.SIGTERM)
            other.wait(timeout=10)
        if any(ended):
            raise SystemExit("A command given with --beside ended before AROS did")
        watcher.terminate()
        watcher.wait(timeout=10)
    paths["log"].write_text(guest.stdout + guest.stderr)
    if guest.returncode:
        raise SystemExit(f"The guest failed; see {paths['log']}")
    outcome = analyse(guest.stdout, paths["probe"], paths["calls"])
    paths["calls"].unlink()
    outcome["machine busy, % of all processors, start of AROS included"] = round(100 * (after[0] - before[0]) / max(after[1] - before[1], 1), 1)
    outcome["taken by the hypervisor, % of all processors"] = round(100 * (after[2] - before[2]) / max(after[1] - before[1], 1), 2)
    return outcome


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--seconds", type=int, default=15)
    parser.add_argument("--rounds", type=int, default=1)
    parser.add_argument("--first", type=int, default=0, help="which combination begins; changes with each round")
    parser.add_argument("--only", choices=("virtual-test", "own-test", "virtual-own", "own-own"), action="append")
    parser.add_argument("--beside", action="append", default=[], metavar="COMMAND",
                        help="run this meanwhile, to see what other activity costs AROS; may be repeated")
    parser.add_argument("--sync", choices=("events", "instructions"), action="append", help="may be repeated, to compare")
    parser.add_argument("--label", help="name for the results, instead of the combination's")
    parser.add_argument("--build", action="store_true", help="build with the trace first; needed once")
    parser.add_argument("--output", type=Path, default=WORK / "host.jsonl", help="results are added here")
    args = parser.parse_args()
    measure = load_measure()
    WORK.mkdir(parents=True, exist_ok=True)
    subprocess.run(["cc", "-O2", "-Wall", "-Wextra", "-Werror", ROOT / "tests/host/cpu_probe.c", "-o", WORK / "cpu_probe"], check=True)
    subprocess.run(["cc", "-shared", "-fPIC", "-O2", "-Wall", "-Wextra", "-Werror", ROOT / "tests/host/host_calls.c",
                    "-ldl", "-o", WORK / "host_calls.so"], check=True)
    subprocess.run(["cc", "-O2", "-Wall", "-Wextra", "-Werror", ROOT / "tests/host/busy.c", "-o", WORK / "busy"], check=True)
    if args.build:
        subprocess.run([sys.executable, ROOT / "scripts/check-aros.py", "--m68kemu", "--build-only"],
                       env=dict(os.environ, CHIPSET_TRACE="on"), check=True, stdout=subprocess.DEVNULL)
    server = subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", "1280x1024x24", "-nolisten", "tcp"], stderr=subprocess.DEVNULL)
    try:
        time.sleep(1)
        cases = [("virtual-test", False, False), ("own-test", True, False), ("virtual-own", False, True), ("own-own", True, True)]
        for round_number in range(args.rounds):
            turn = (args.first + round_number) % 4
            for name, own_display, own_sound in cases[turn:] + cases[:turn]:
                if args.only and name not in args.only:
                    continue
                for sync in args.sync or ["events"]:
                    outcome = {"case": args.label or name, "sync": sync, "beside": args.beside,
                               **run(measure, name, own_display, own_sound, args.seconds, args.beside, sync)}
                    with args.output.open("a") as stream:
                        stream.write(json.dumps(outcome) + "\n")
                    print(f"\n== {name}", *(f"{key}: {value}" for key, value in outcome.items() if key != "case"), sep="\n", flush=True)
                    time.sleep(2)
    finally:
        server.terminate()
        server.wait(timeout=10)


if __name__ == "__main__":
    main()
