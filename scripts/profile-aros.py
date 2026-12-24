#!/usr/bin/env python3
"""Show in which modules and functions hosted AROS spends its time, on Linux x86-64.

Runs a program in ChipsetRun with a virtual display and the test sound card. From the
first sound on, when all is loaded, tests/host/sampler.c notes many times a second where
AROS is; it needs no changes to AROS or to our modules, only their symbols. Several
--rate, with 0 among them, show what the sampling itself costs. Run nothing else meanwhile.
"""
import argparse
import bisect
from collections import Counter, defaultdict
import importlib.util
import json
import os
from pathlib import Path
import re
import signal
import struct
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import residue

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work/measure"
DISPLAY = ":95"
CODE = 48


# What each function is for; the first match counts.
GROUPS = [(name, re.compile(pattern)) for name, pattern in (
    ("asking for the next event", r"deadline|next_event|cycles_to|cycles_until|chipset_state"),
    ("entering and leaving a step", r"^(chipset_sync|chipset_read|chipset_write|rigel_step|rigel_step_until|rigel_get_|rigel_chipset_step|m68k_provider|rigel_mmio|beam_in_vblank|rigel_paula_interrupts|rigel_timing)"),
    ("Denise: picture", r"denise|compos|sprite|palette|video|framebuffer"),
    ("Paula: sound", r"audio|output_sample|led_filter|audx|blep|fir"),
    ("Blitter", r"blit"), ("Copper", r"copper"),
    ("CIAs, keyboard, serial, disk", r"cia|keyboard|serial|disk|floppy|paula"),
    ("Agnus: slots, beam, DMA", r"."))]


class Module:
    """An ELF file, whose sections AROS puts wherever it likes."""
    def __init__(self, path, name):
        self.name, self.data = name, path.read_bytes()
        self.sections, self.symbols = [], defaultdict(list)
        base = struct.unpack_from("<Q", self.data, 40)[0]
        size, count = struct.unpack_from("<HH", self.data, 58)
        headers = [struct.unpack_from("<IIQQQQIIQQ", self.data, base + i * size) for i in range(count)]
        for index, header in enumerate(headers):
            if header[1] == 1 and header[2] & 4:            # PROGBITS, executable
                self.sections.append((index, self.data[header[4]:header[4] + header[5]]))
        for header in headers:
            if header[1] != 2:
                continue
            names = headers[header[6]][4]
            for at in range(header[4], header[4] + header[5], 24):
                label, info, _, section, value, length = struct.unpack_from("<IBBHQQ", self.data, at)
                if info & 15 == 2:
                    end = self.data.index(0, names + label)
                    self.symbols[section].append((value, length, self.data[names + label:end].decode()))
        for entries in self.symbols.values():
            entries.sort()
        self.bases = {}

    def find(self, code):
        """The one place that has these bytes, or None."""
        found = None
        for index, text in self.sections:
            at = text.find(code)
            if at >= 0:
                if found is not None or text.find(code, at + 1) >= 0:
                    return None
                found = index, at
        return found

    def function(self, section, offset):
        entries = self.symbols[section]
        i = bisect.bisect_right(entries, (offset, 1 << 62, "")) - 1
        return entries[i][2] if i >= 0 else "?"


def locate(modules, samples):
    """Where each section was loaded, from the code bytes of the samples."""
    votes, found = defaultdict(Counter), []
    for address, code in {address: code for _, address, code in samples}.items():
        for module in modules:
            place = module.find(code)
            if place is not None:
                votes[module.name, place[0]][address - place[1]] += 1
    for module in modules:
        for index, text in module.sections:
            if votes[module.name, index]:
                base, count = votes[module.name, index].most_common(1)[0]
                found.append((count, base, base + len(text), module, index))
    # Code that several modules share votes for the wrong ones too: the most votes win.
    taken = []
    for count, start, end, module, index in sorted(found, key=lambda entry: -entry[0]):
        if all(end <= other_start or start >= other_end for other_start, other_end in taken):
            taken.append((start, end))
            module.bases[index] = start, end - start


def frame_times(report, card_events):
    """What ChipsetRun's trace says of the time from the first sound to the end."""
    clock = {words[0]: (int(words[1]), float(words[2])) for words in map(str.split, card_events.read_text().splitlines())
             if words[0] in ("heard", "closed")}
    if len(clock) != 2:
        raise RuntimeError("The program was never heard: no moment to measure from")
    per_ms = (clock["closed"][0] - clock["heard"][0]) / (clock["closed"][1] - clock["heard"][1]) / 1000
    records = [(int(when), kind) for when, kind in re.findall(r"^TRACE (\d+) (\w)", report, re.M) if int(when) > clock["heard"][0]]
    made, shown, woken = ([when / per_ms for when, kind in records if kind == wanted] for wanted in "FWK")
    while woken and woken[0] < made[0]:
        woken.pop(0)
    while shown and shown[0] < made[0]:
        shown.pop(0)
    count = min(map(len, (made, shown, woken)))
    emulating = sorted(made[i + 1] - woken[i] for i in range(count - 1))
    handing = sorted(shown[i] - made[i] for i in range(count - 1))
    return {"frames": count, "emulating, mean": round(sum(emulating) / len(emulating), 2),
            "emulating, median": round(emulating[len(emulating) // 2], 2), "emulating, 95%": round(emulating[int(.95 * len(emulating))], 2),
            "handing over, mean": round(sum(handing) / len(handing), 2),
            "ms a frame in all": round((made[count - 1] - made[0]) / (count - 1), 2),
            "seconds": round((made[count - 1] - made[0]) / 1000, 1)}


def play(args, measure, rate, path, sync="events"):
    """One run on the virtual display and the test card. Nothing of it stays behind."""
    before = residue.running()
    residue.require_none("Before the run")
    card, raw, mark = measure.test_card(), WORK / "profile.raw", Path(f"{path}.go")
    for old in (path, Path(f"{path}.maps"), mark, raw, Path(f"{raw}.txt")):
        old.unlink(missing_ok=True)
    # The card makes the mark at the first sound that is not silence, when everything is
    # loaded. The sampler waits for it.
    environment = dict(os.environ, DISPLAY=DISPLAY, ALSA_CONFIG_PATH=str(card), ALSA_CLOCK_FILE=str(raw), ALSA_CLOCK_HEARD=str(mark),
                       CHIPSET_TRACE="on")
    if rate:
        environment.update(LD_PRELOAD=str(WORK / "sampler.so"), CHIPSET_SAMPLES=str(path), CHIPSET_SAMPLES_HZ=str(rate))
    server = subprocess.Popen([*residue.CONTAINED[:3], "Xvfb", DISPLAY, "-screen", "0", "1280x1024x24", "-nolisten", "tcp"],
                              stderr=subprocess.DEVNULL)
    guest = None
    try:
        time.sleep(1)
        guest = subprocess.Popen([*residue.CONTAINED[:3], sys.executable, ROOT / "scripts/check-aros.py", "--watch" if args.demo else "--beacon",
                                  "--limit", str(args.seconds), "--run-only", "--sync", sync], text=True, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, env=environment)
        printed, _ = guest.communicate(timeout=args.seconds * 2 + 40)
    finally:
        for process in (guest, server):
            if process is not None and process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()          # the kernel then ends all below it
                    process.wait(timeout=10)
        residue.settled(before)
    (WORK / "profile.log").write_text(printed)
    if guest.returncode:
        raise RuntimeError(f"The guest failed; see {WORK / 'profile.log'}")
    outcome = {"program": "State of the Art" if args.demo else "beacon", "sync": sync, "samples a second": rate, **frame_times(printed, Path(f"{raw}.txt"))}
    outcome["underruns of the card"] = Path(f"{raw}.txt").read_text().count("underrun")
    match = re.search(r"(\d+) gaps, (\d+) ms lost", printed)
    outcome["gaps"], outcome["sound lost, ms"] = int(match[1]), int(match[2])
    match = re.search(r"(\d+)% of them idle, (\d+) ms behind", printed)
    outcome["idle, %"], outcome["behind, ms"] = int(match[1]), int(match[2])
    return outcome


def ended(*_):
    raise SystemExit("Ended from outside")


def main():
    signal.signal(signal.SIGTERM, ended)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--seconds", type=int, default=20)
    parser.add_argument("--demo", action="store_true", help="State of the Art instead of the beacon")
    parser.add_argument("--rate", type=int, action="append", help="samples a second, 0 for none; may be repeated (default 500)")
    parser.add_argument("--sync", choices=("events", "instructions"), action="append", help="may be repeated, to compare")
    parser.add_argument("--rows", type=int, default=45)
    parser.add_argument("--analyse", action="store_true", help="only read the last samples again")
    parser.add_argument("--build", action="store_true", help="build first; needed once")
    parser.add_argument("--quiet", action="store_true", help="only the times, not where they were spent")
    parser.add_argument("--output", type=Path, help="add each run's result to this file, one JSON object a line")
    args = parser.parse_args()
    path = WORK / "samples"
    if args.analyse:
        show(args, path)
        return
    WORK.mkdir(parents=True, exist_ok=True)
    spec = importlib.util.spec_from_file_location("measure", ROOT / "scripts/measure-playback.py")
    measure = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(measure)
    subprocess.run(["cc", "-shared", "-fPIC", "-O2", "-Wall", "-Wextra", "-Werror", ROOT / "tests/host/sampler.c",
                    "-o", WORK / "sampler.so"], check=True)
    if args.build:
        subprocess.run([sys.executable, ROOT / "scripts/check-aros.py", "--state-of-the-art" if args.demo else "--m68kemu", "--build-only"],
                       env=dict(os.environ, CHIPSET_TRACE="on"), check=True, stdout=subprocess.DEVNULL)
    for rate, sync in [(rate, sync) for rate in args.rate or [500] for sync in args.sync or ["events"]]:
        outcome = play(args, measure, rate, path, sync)
        print("; ".join(f"{key}: {value}" for key, value in outcome.items()), flush=True)
        if rate and not args.quiet:
            outcome["functions"] = show(args, path)
        if args.output:
            with args.output.open("a") as stream:
                stream.write(json.dumps(outcome) + "\n")


def show(args, path):
    data = path.read_bytes()
    count = min(struct.unpack_from("<Q", data)[0], (len(data) - 64) // (16 + CODE))
    samples = [(when, address, code) for when, address, code in struct.iter_unpack(f"<QQ{CODE}s", data[64:64 + count * (16 + CODE)])]

    pair = Path(subprocess.check_output(["sh", ROOT / "scripts/pair.sh"], text=True).strip()).resolve() / "guest"
    ours = [ROOT / ".work/native/stage-library/Libs/chipset.library", ROOT / ".work/native/stage-m68kemu/Libs/m68kemu.library",
            ROOT / ".work/native/stage-m68k-clients/C/ChipsetRun"]
    modules = [Module(file, file.name) for file in ours]
    names = {file.name for file in ours}
    for folder in ("Libs", "Devs", "boot", "C", "Classes"):
        for file in sorted((pair / folder).rglob("*")):
            if file.is_file() and file.name not in names and file.stat().st_size < 40e6 and file.open("rb").read(5) == b"\x7fELF\x02" \
                    and struct.unpack_from("<H", file.read_bytes()[:18], 16)[0] == 1:
                modules.append(Module(file, file.name))
    locate(modules, samples)
    placed = sorted((base, base + size, module, index) for module in modules for index, (base, size) in module.bases.items())
    libraries = []
    for line in Path(f"{path}.maps").read_text().splitlines():
        fields = line.split()
        if len(fields) >= 6 and "x" in fields[1]:
            start, end = (int(value, 16) for value in fields[0].split("-"))
            libraries.append((start, end, "host: " + Path(fields[5]).name))

    def place(address):
        for start, end, module, index in placed:
            if start <= address < end:
                return module.name, module.function(index, address - start)
        for start, end, name in libraries:
            if start <= address < end:
                return name, "-"
        return "unknown", hex(address & ~0xfff)

    # A thread that waits in the kernel stands on its system call. AROS has a second
    # process, which only waits.
    # Or just after it, where the C library compares the result with an error.
    calls = b"\x0f\x05", b"\x48\x3d\x00\xf0\xff\xff"
    waiting = sum(code.startswith(calls) for _, _, code in samples)
    samples = [entry for entry in samples if not entry[2].startswith(calls)]
    # From the first to the last sample inside the emulated chipset.
    named = [(when, *place(address)) for when, address, _ in samples]
    inside = [i for i, (_, module, _) in enumerate(named) if module == "chipset.library"]
    if not inside:
        raise RuntimeError("The emulation was not found in the samples")
    named = named[inside[0]:inside[-1] + 1]
    total = len(named)
    by_module, by_function = Counter(m for _, m, _ in named), Counter((m, f) for _, m, f in named)
    print(f"{total} samples while the program ran; {waiting} more were waiting in the kernel")
    groups = Counter()
    for (module, function), number in by_function.items():
        if module == "chipset.library":
            module = "chipset, " + next(name for name, pattern in GROUPS if pattern.search(function))
        elif module == "m68kemu.library":
            module = "m68kemu, provider" if "provider" in function.lower() else "m68kemu, Moira and its bus"
        groups[module] += number
    for name, number in groups.most_common(16):
        print(f"{100 * number / total:6.1f}%  {name}")
    print()
    for module, number in by_module.most_common(20):
        print(f"{100 * number / total:6.1f}%  {module}")
    print()
    shown = by_function.most_common(args.rows)
    demangled = subprocess.run(["c++filt"], input="\n".join(function for (_, function), _ in shown), capture_output=True, text=True).stdout.splitlines()
    for ((module, _), number), function in zip(shown, demangled):
        print(f"{100 * number / total:6.1f}%  {module:18.18} {re.sub(r'^non-virtual thunk to ', '', function)[:110]}")
    return {"samples": total, "modules": dict(by_module.most_common()), "groups": dict(groups.most_common()),
            "functions": [[module, function, number] for (module, function), number in by_function.most_common(args.rows)]}


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        raise SystemExit(f"profile-aros: {error}")
