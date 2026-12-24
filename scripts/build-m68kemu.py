#!/usr/bin/env python3
"""Incrementally build only a private m68kemu module against the qualified SDK."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work/native/m68kemu"


def run(*command, **options):
    return subprocess.run([str(arg) for arg in command], check=True, **options)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def compile_object(compiler, flags, source, output):
    metadata = output.with_suffix(".json")
    dependencies = output.with_suffix(".d")
    command = [str(compiler), *map(str, flags), "-MMD", "-MF", str(dependencies),
               "-c", str(source), "-o", str(output)]
    if output.exists() and metadata.exists():
        previous = json.loads(metadata.read_text())
        if previous["command"] == command and all(
                Path(path).is_file() and digest(Path(path)) == value
                for path, value in previous["inputs"].items()):
            return
    print(f"Compile {source.name}", flush=True)
    log_path = output.with_suffix(".log")
    with log_path.open("w") as log:
        result = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT)
    if result.returncode != 0:
        print("\n".join(log_path.read_text(errors="replace").splitlines()[-60:]), file=sys.stderr)
        result.check_returncode()
    names = dependencies.read_text().replace("\\\n", " ").split(":", 1)[1].split()
    metadata.write_text(json.dumps({"command": command,
        "inputs": {name: digest(Path(name)) for name in names}}, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pair", type=Path)
    parser.add_argument("generator", type=Path)
    parser.add_argument("--aros-source", type=Path,
                        default=ROOT / ".work/aros-source")
    args = parser.parse_args()
    pair, generator = args.pair.resolve(strict=True), args.generator.resolve(strict=True)
    run("sh", ROOT / "scripts/disk-check.sh", ROOT / ".work/native")
    run(sys.executable, ROOT / "scripts/prepare-m68kemu.py", "--aros-source", args.aros_source)
    source = WORK / "source/rom/m68kemu"
    if os.environ.get("CHIPSET_COUNT"):     # scripts/profile-aros.py --count
        run("patch", "--batch", "--forward", "-p1", "-d", WORK / "source", "-i", ROOT / "tests/host/m68kemu-count.patch")
    generated, includes, objects = (WORK / name for name in ("generated", "include", "objects"))
    for path in (generated, objects, *(includes / name for name in ("proto", "clib", "defines", "inline"))):
        path.mkdir(parents=True, exist_ok=True)
    config = source / "m68kemu.conf"
    for action, dest in (("writefiles", generated), ("writelibdefs", generated), ("writeincludes", includes)):
        run(generator, "-c", config, "-d", dest, action, "m68kemu", "library")
    table = (generated / "m68kemu_start.c").read_text()
    for name, index in (("RunHunk", 5), ("RunFile", 6), ("ChipsetExperimentABI", 7), ("ChipsetExperimentFrames", 8)):
        if f"AROS_SLIB_ENTRY({name},M68kemu,{index})" not in table:
            raise RuntimeError(f"Generated library lost the expected vector: {name}/{index}")
    flags = ["-O2", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no", "-DNO_INLINE_STDARG",
             "-I", source, "-I", source / "Moira", "-I", generated, "-I", includes,
             "-I", ROOT / "include", "-I", ROOT / "native", "-I", ROOT / ".work/rigel/include",
             "-I", ROOT / ".work/native/native/include", "-Wall", "-Wextra"]
    c_compiler = pair / "bin/x86_64-aros-gcc"
    cxx_compiler = pair / "bin/x86_64-aros-g++"
    module = (source / "mmakefile.src").read_text()
    c_names = re.search(r"M68KEMU_FILES := \\\n(.*?)\n\n", module, re.S)[1].replace("\\", "").split()
    cpp_names = re.search(r"M68KEMU_CXXFILES := \\\n(.*?)\n\n", module, re.S)[1].replace("\\", "").split()
    object_files = []
    for name, compiler, extra in (
        *((name, c_compiler, ["-std=gnu11"]) for name in c_names),
        *((name, cxx_compiler, ["-std=gnu++20", "-Wno-narrowing"]) for name in cpp_names),
    ):
        suffix = ".cpp" if compiler == cxx_compiler else ".c"
        output = objects / (name.replace("/", "_") + ".o")
        local_flags = flags + extra + (["-Werror"] if name in ("m68kemu_provider", "m68kemu_chipset_client") else [])
        compile_object(compiler, local_flags, source / (name + suffix), output)
        object_files.append(output)
    for part in ("start", "end"):
        compile_object(c_compiler, flags + ["-include", "m68kemu_libdefs.h"],
                       generated / f"m68kemu_{part}.c", objects / f"{part}.o")
    stage = ROOT / ".work/native/stage-m68kemu/Libs"
    stage.mkdir(parents=True, exist_ok=True)
    output = stage / "m68kemu.library"
    run(cxx_compiler, "-nostartfiles", "-static", objects / "start.o", *object_files,
        objects / "end.o", "-Wl,--start-group", "-lstdc++", "-lposixc",
        "-lstdcio", "-lstdc", "-lautoinit", "-larossupport", "-Wl,--end-group",
        f"-Wl,-Map,{WORK / 'm68kemu.map'}", "-o", output)
    clients = ROOT / ".work/native/stage-m68k-clients"
    # AROS's own build system has the one list of ChipsetRun's files.
    run_files = re.search(r"native/,(chipset_run[^)]*)\)", (ROOT / "mmakefile.src").read_text())[1].split()
    # Set by scripts/measure-playback.py: "on", or the counts in a millisecond to add delays.
    trace = os.environ.get("CHIPSET_TRACE", "")
    trace = [] if not trace else ["-DCHIPSET_TRACE"] + ([f"-DCHIPSET_TRACE_DELAYS={int(trace)}"] if trace != "on" else [])
    if os.environ.get("CHIPSET_DIGEST"):    # scripts/check-sync.py
        trace.append("-DCHIPSET_DIGEST")
    (clients / "C").mkdir(parents=True, exist_ok=True)
    run(c_compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
        "-Wall", "-Wextra", "-Werror", "-I", ROOT / "include", "-I", ROOT / "native",
        "-I", ROOT / ".work/rigel/include", ROOT / "tests/m68kemu/client.c",
        "-o", clients / "C/chipset-m68kemu-tests")
    run(c_compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
        "-Wall", "-Wextra", "-Werror", "-I", ROOT / "include", "-I", ROOT / ".work/rigel/include",
        *trace, *(ROOT / f"native/{name}.c" for name in run_files),
        "-o", clients / "C/ChipsetRun")
    run(c_compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
        "-Wall", "-Wextra", "-Werror", "-I", ROOT / "include", "-I", ROOT / "native",
        "-I", ROOT / ".work/rigel/include", ROOT / "tests/native/test_window.c",
        ROOT / "native/chipset_window.c", "-o", clients / "C/chipset-window-tests")
    run(c_compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
        "-Wall", "-Wextra", "-Werror", "-I", ROOT / "native", ROOT / "tests/native/test_sound.c",
        ROOT / "native/chipset_sound.c", ROOT / "native/chipset_sound_queue.c", ROOT / "native/chipset_sound_ring.c",
        "-o", clients / "C/chipset-sound-tests")
    run(c_compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
        "-Wall", "-Wextra", "-Werror", ROOT / "tests/native/test_ahi_position.c", "-o", clients / "C/chipset-ahi-position")
    run(c_compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
        "-Wall", "-Wextra", "-Werror", "-I", ROOT / "include", "-I", ROOT / "native",
        "-I", ROOT / ".work/rigel/include", ROOT / "tests/native/test_midi.c", ROOT / "native/chipset_midi.c",
        ROOT / "native/chipset_midi_stream.c", "-o", clients / "C/chipset-midi-tests")
    run(c_compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
        "-Wall", "-Wextra", "-Werror", ROOT / "tests/native/press_key.c", "-o", clients / "C/chipset-press-key")
    run(c_compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
        "-Wall", "-Wextra", "-Werror", ROOT / "tests/native/synth_play.c", "-o", clients / "C/chipset-synth-play")
    run(c_compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
        "-Wall", "-Wextra", "-Werror", "-I", ROOT / "include", "-I", ROOT / "native",
        "-I", ROOT / ".work/rigel/include", "-I", ROOT / ".work/native/native/include",
        ROOT / "tests/host/replay_chipset.c", ROOT / "native/client.c", "-o", clients / "C/chipset-replay")
    run(sys.executable, ROOT / "tests/m68kemu/fixtures.py", clients / "Fixtures")
    print(f"Private module: {output}", flush=True)


if __name__ == "__main__":
    main()
