#!/usr/bin/env python3
"""Demand that a 68k program cannot tell the two ways of synchronizing apart.

Runs it in AROS on a virtual display with the test sound card, once with each way, and
compares the emulated time, picture, sound and serial output of every video frame. The
beacon by default; --demo for State of the Art. --build is needed first.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import residue

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work/measure"
FIELDS = "emulated time", "picture", "sound", "serial output"


def start(way, args, card):
    raw = WORK / f"sync-{way}.raw"
    for old in (raw, Path(f"{raw}.txt")):
        old.unlink(missing_ok=True)
    return subprocess.Popen([*residue.CONTAINED[:3], "xvfb-run", "-a", "-s", "-screen 0 1280x1024x24", sys.executable, ROOT / "scripts/check-aros.py",
                             "--watch" if args.demo else "--beacon", "--limit", str(args.seconds), "--run-only", "--sync", way],
                            text=True, stdout=(WORK / f"sync-{way}.log").open("w"), stderr=subprocess.STDOUT,
                            env=dict(os.environ, ALSA_CONFIG_PATH=str(card), ALSA_CLOCK_FILE=str(raw), CHIPSET_DIGEST="on"))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--demo", action="store_true")
    parser.add_argument("--seconds", type=int, default=15)
    parser.add_argument("--build", action="store_true")
    args = parser.parse_args()
    if args.build:
        subprocess.run([sys.executable, ROOT / "scripts/check-aros.py", "--state-of-the-art" if args.demo else "--m68kemu", "--build-only"],
                       env=dict(os.environ, CHIPSET_DIGEST="on"), check=True, stdout=subprocess.DEVNULL)
        return
    sys.path.insert(0, str(ROOT / "scripts"))
    import importlib
    card = importlib.import_module("measure-playback").test_card()
    before = residue.running()
    runs = {}
    for way in ("instructions", "events"):      # check-aros holds a lock: one after the other
        process = start(way, args, card)
        try:
            process.wait(timeout=args.seconds * 2 + 40)
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
        residue.settled(before)
        text = (WORK / f"sync-{way}.log").read_text()
        if process.returncode:
            raise RuntimeError(f"The guest failed; see {WORK / f'sync-{way}.log'}")
        runs[way] = [line.split()[2:] for line in re.findall(r"^DIGEST .*", text, re.M)]
    old, new = runs["instructions"], runs["events"]
    print(f"{len(old)} and {len(new)} frames, {len({frame[1] for frame in old})} different pictures")
    if not old or len(old) != len(new):
        raise RuntimeError("The runs have different lengths")
    for index, name in enumerate(FIELDS):
        different = [i for i, (a, b) in enumerate(zip(old, new)) if a[index] != b[index]]
        print(f"{name}: " + (f"{len(different)} frames differ, first {different[0]}" if different else "all equal"))
    if old != new:
        raise RuntimeError("The program ran differently")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        raise SystemExit(f"check-sync: {error}")
