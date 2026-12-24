#!/usr/bin/env python3
"""Compare the ways ChipsetRun can feed AHI, with the same reserve (docs/sound-buffering.md).

Each run plays the beacon for some seconds on the test sound card and appends a line of
JSON. One after another: they would disturb each other. About 20 s a run, so choose a part:
  compare-sound.py --step 1024                  the four ways, undisturbed
  compare-sound.py --delays --strategy ring     frames held up by 10 to 100 ms
Build once without --run-only (and once with --delays, which needs a build of its own).
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
STRATEGIES = ("blocks", "blocks40", "ring", "hook")


def number(pattern, text):
    found = re.search(pattern, text)
    return float(found[1]) if found else None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--strategy", choices=STRATEGIES, action="append")
    parser.add_argument("--step", type=int, default=1, help="samples the card takes at once")
    parser.add_argument("--seconds", type=int, default=8)
    parser.add_argument("--delays", action="store_true")
    parser.add_argument("--run-only", action="store_true")
    parser.add_argument("--output", type=Path, default=ROOT / ".work/measure/strategies.jsonl")
    args = parser.parse_args()
    for index, strategy in enumerate(args.strategy or STRATEGIES):
        environment = dict(os.environ, CHIPSETRUN_SOUND=strategy, ALSA_CLOCK_STEP=str(args.step), ALSA_CLOCK_EXCLUSIVE="1")
        command = [sys.executable, ROOT / "scripts/measure-playback.py", "--seconds", str(args.seconds)]
        command += ["--trace", "--delays"] if args.delays else []
        command += ["--run-only"] if args.run_only or index else []
        done = subprocess.run(command, env=environment, capture_output=True, text=True)
        text = done.stdout + done.stderr
        result = {
            "strategy": strategy, "step": args.step, "delays": args.delays, "seconds": args.seconds,
            "gaps": number(r"seconds, (\d+) gaps, \d+ ms in all", text),
            "silence, ms": number(r"gaps, (\d+) ms in all", text),
            "lost, ms": number(r"gaps, (\d+) ms lost", text),
            "sound after picture, ms": number(r"sound after picture: median (-?\d+)", text),
            "deviation, ms": number(r"deviation ([\d.]+)", text),
            "AROS's processor time, %": number(r"processor time of all of AROS: ([\d.]+)", text),
            "idle, %": number(r"(\d+)% of them idle", text),
            "rates, Hz": [number(r"lost, (\d+) to", text), number(r"to (\d+) Hz", text)],
        }
        if done.returncode != 0 or result["gaps"] is None:
            print(text[-1500:], file=sys.stderr)
            raise SystemExit(f"FAIL: {strategy}")
        print(json.dumps(result), flush=True)
        with args.output.open("a") as output:
            output.write(json.dumps(result) + "\n")


if __name__ == "__main__":
    main()
