#!/usr/bin/env python3
"""The cost of the same work in Rigel's harness, in the chipset alone, and in AROS.

1. Rigel's own harness (Musashi, no AROS) runs a disk, and its time for a frame is taken.
2. The same run is recorded: each instruction's length, register access and write to Chip
   RAM. The record is replayed through chipset.c, without a CPU, on Linux.
3. The record is replayed by a native AROS program through chipset.library.

2 and 3 do the same work and can be compared directly; the pictures, sound and interrupts
of both ways of synchronizing must be equal. 1 includes a CPU. For the whole path with
m68kemu, see profile-aros.py: another CPU model, loader and memory layout run the program
there, so that compares only roughly.

Needs a Kickstart ROM and an ADF of your own, and Rigel's Musashi submodule. Run
"check-aros.py --m68kemu --build-only" first, and nothing else meanwhile. x86 only.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import residue

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work/layers"
RIGEL = ROOT / ".work/rigel"
WRAPPED = [f"m68k_{way}_memory_{bits}" for way in ("read", "write") for bits in (8, 16, 32)] + ["rigel_disk_domain_step_slot", "rigel_create"]
HOSTLESS = [f"-DRIGEL_ENABLE_{name}=OFF" for name in ("STDIO_LOG", "STDLIB_ENV", "HOSTED_RTC", "SIMD")]


def run(*command, **options):
    return subprocess.run([*map(str, command)], check=True, text=True, stdout=subprocess.PIPE, **options).stdout


def build(musashi):
    source = WORK / "source"
    shutil.rmtree(source, ignore_errors=True)
    source.mkdir(parents=True)
    archive = subprocess.run(["git", "-C", RIGEL, "archive", "HEAD"], check=True, stdout=subprocess.PIPE).stdout
    subprocess.run(["tar", "-x", "-C", source], input=archive, check=True)
    shutil.copytree(musashi, source / "external/musashi", dirs_exist_ok=True, ignore=shutil.ignore_patterns(".git"))
    for name, options in (("harness", ["-DRIGEL_BUILD_HARNESS=ON"]), ("library", ["-DRIGEL_BUILD_HARNESS=OFF", *HOSTLESS])):
        run("cmake", "-S", source, "-B", WORK / name, "-DCMAKE_BUILD_TYPE=Release", "-DRIGEL_BUILD_TESTS=OFF", *options, stderr=subprocess.DEVNULL)
        run("cmake", "--build", WORK / name, "-j", str(min(8, os.cpu_count() or 1)), stderr=subprocess.DEVNULL)
    harness = WORK / "harness"
    run("cc", "-O2", "-std=gnu11", "-I", source / "include", "-I", source / "harness", "-I", ROOT / "tests/host", ROOT / "tests/host/record_harness.c",
        harness / "librigel_harness.a", harness / "libmusashi.a", harness / "librigel.a", harness / "librigel_harness.a", "-lm",
        *(f"-Wl,--wrap={name}" for name in WRAPPED), "-o", WORK / "record_harness")
    run("cc", "-O2", "-std=gnu11", "-I", ROOT / "include", "-I", source / "include", ROOT / "tests/host/replay_chipset.c", ROOT / "src/chipset.c",
        WORK / "library/librigel.a", "-lm", "-o", WORK / "AROSreplay")


def contained(*command):
    return run(*residue.CONTAINED, *command)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("kickstart", type=Path)
    parser.add_argument("adf", type=Path)
    parser.add_argument("--musashi", type=Path, required=True, help="Rigel's external/musashi, checked out; it is copied")
    parser.add_argument("--first", type=int, default=300, help="measure from this frame on")
    parser.add_argument("--frames", type=int, default=900)
    parser.add_argument("--rounds", type=int, default=1)
    parser.add_argument("--run-only", action="store_true", help="reuse what was built")
    args = parser.parse_args()
    WORK.mkdir(parents=True, exist_ok=True)
    if not args.run_only:
        build(args.musashi)
    residue.require_none("Before measuring")
    trace, frames = WORK / "record.trace", args.frames - args.first

    contained(WORK / "record_harness", args.kickstart, args.adf, args.frames, trace)
    checks = []
    for way in ("instructions", "events"):
        checks.append(WORK / f"{way}.check")
        contained(WORK / "AROSreplay", trace, way, args.first, checks[-1])
    if checks[0].read_bytes() != checks[1].read_bytes():
        raise RuntimeError(f"The two ways of synchronizing differ: {checks[0]}, {checks[1]}")
    lines = checks[0].read_text().splitlines()
    print(f"same pictures and sound in {sum(line[0] == 'F' for line in lines)} frames, "
          f"and the same {sum(line[0] == 'I' for line in lines)} changes of the interrupt level", flush=True)

    def harness(count):
        begin = time.clock_gettime(time.CLOCK_MONOTONIC_RAW)
        contained(WORK / "harness/rigel-harness", args.kickstart, "--headless", "--ecs", "--chip", 1024, "--adf", args.adf, "--frames", count)
        return (time.clock_gettime(time.CLOCK_MONOTONIC_RAW) - begin) * 1000

    for _ in range(args.rounds):
        print(f"harness, with its CPU: {(harness(args.frames) - harness(args.first)) / frames:.2f} ms a frame", flush=True)
    for _ in range(args.rounds):
        for way in ("instructions", "events", "lines"):
            report = contained(WORK / "AROSreplay", trace, way, args.first)
            per_ms = float(re.search(r"CLOCK (\S+)", report)[1])
            ticks, rest = re.search(r": (\d+) ticks a frame; (.*)", report).groups()
            print(f"chipset alone on Linux, {way}: {int(ticks) / per_ms:.2f} ms a frame; {rest}", flush=True)
    report = run(sys.executable, ROOT / "scripts/check-aros.py", "--replay", trace, "--run-only")
    for way, ticks in re.findall(r"REPLAY (\w+): (\d+) ticks", report):
        print(f"chipset.library in AROS, {way}: {int(ticks) / per_ms:.2f} ms a frame", flush=True)
    residue.settled([])


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        raise SystemExit(f"compare-layers: {error}")
