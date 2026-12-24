#!/usr/bin/env python3
"""Build chipset.library and validate explicit activation in isolated AROS guests."""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import residue

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work"
BUILD = ROOT / ".work/native"
RUNS = ROOT / ".work/runs"
SCENARIOS = ("default", "selection", "mmio", "irq", "blitter", "copper", "timing", "frame", "sound", "keyboard", "serial", "lifecycle")
# What the build and guests use from a pair; any AROS revision providing it may be tried.
PAIR_FILES = ("bin/x86_64-aros-gcc", "bin/x86_64-aros-g++", "bin/x86_64-aros-ar", "bin/x86_64-aros-ranlib",
              "guest/Developer/lib/libautoinit.a", "guest/boot/linux/AROSBootstrap",
              "guest/boot/linux/AROSBootstrap.conf", "guest/boot/linux/kernel")
# m68kemu.library is large and loads slowly in a guest; a busy host needs longer.
GUEST_TIMEOUT = int(os.environ.get("GUEST_TIMEOUT", "120"))
CRASH = re.compile(r"Guru Meditation|Software Failure|Segmentation fault|stack overflow|\*\*\*.*ALERT", re.I)


def run(*command, **options):
    return subprocess.run([str(arg) for arg in command], check=True, **options)


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def disk_check():
    run("sh", ROOT / "scripts/disk-check.sh", BUILD)


def built_pair():
    """SDK pair of the retained native build, or None when nothing was built."""
    cache = BUILD / "CMakeCache.txt"
    if not cache.exists():
        return None
    match = re.search(r"^CHIPSET_AROS_PAIR:[^=]*=(.*)$", cache.read_text(), re.M)
    return match[1] if match else ""


def build_inputs():
    paths = [ROOT / "CMakeLists.txt", ROOT / "deps/rigel.rev",
             ROOT / "scripts/fetch-sources.sh", ROOT / "scripts/build-resident.sh"]
    paths.extend(ROOT / "scripts" / name for name in ("prepare-m68kemu.py", "build-m68kemu.py"))
    paths.append(ROOT / "deps/aros.rev")
    for directory in ("include", "src", "native", "cmake", "tests", "integration", "examples", "demo"):
        paths.extend(path for path in (ROOT / directory).rglob("*")
                     if path.is_file() and path.suffix != ".md" and "__pycache__" not in path.parts)
    return {str(path.relative_to(ROOT)): sha256(path) for path in sorted(paths)}


def build(pair, generator, aros_source, m68kemu=False, state_of_the_art=False):
    disk_check()
    with (BUILD / "build.log").open("w") as log:
        commands = (
            ("sh", ROOT / "scripts/fetch-sources.sh", "rigel"),
            ("cmake", "-S", ROOT, "-B", BUILD,
             f"-DCMAKE_TOOLCHAIN_FILE={ROOT / 'cmake/aros-x86_64.cmake'}",
             f"-DCHIPSET_AROS_PAIR={pair}", "-DCMAKE_BUILD_TYPE=Release", "-DCHIPSET_SANITIZERS=OFF"),
            ("cmake", "--build", BUILD, "--parallel", "2"),
            ("sh", ROOT / "scripts/build-resident.sh", pair, generator, BUILD),
        )
        try:
            for command in commands:
                run(*command, stdout=log, stderr=subprocess.STDOUT)
            if m68kemu:
                run(sys.executable, ROOT / "scripts/build-m68kemu.py", pair, generator,
                    "--aros-source", aros_source,
                    stdout=log, stderr=subprocess.STDOUT)
            if state_of_the_art:
                run(sys.executable, ROOT / "examples/state-of-the-art/prepare.py",
                    "--output", BUILD / "stage-demo", stdout=log, stderr=subprocess.STDOUT)
        except subprocess.CalledProcessError:
            print((BUILD / "build.log").read_text(errors="replace"), file=sys.stderr)
            raise
    (BUILD / "build-inputs.json").write_text(json.dumps(build_inputs(), indent=2) + "\n")
    (BUILD / "build-mode.json").write_text(json.dumps({"m68kemu": m68kemu, "state_of_the_art": state_of_the_art}) + "\n")
    print(f"Native build: {BUILD / 'build.log'}", flush=True)


def publish_stage(m68kemu=False, state_of_the_art=False):
    """Small, immutable lower layers. Keep the published stage and predecessor."""
    files = {}
    names = ["stage-clients", "stage-library", "stage-incompatible"]
    if m68kemu:
        names.extend(("stage-m68kemu", "stage-m68k-clients"))
    if state_of_the_art:
        names.append("stage-demo")
    for name in names:
        for path in sorted((BUILD / name).rglob("*")):
            if path.is_file():
                files[str(path.relative_to(BUILD))] = sha256(path)
    key = hashlib.sha256(json.dumps(files, sort_keys=True).encode()).hexdigest()
    stages = BUILD / "stages"
    stage = stages / key
    if not stage.exists():
        stage.mkdir(parents=True)
        try:
            for name in names:
                shutil.copytree(BUILD / name, stage / name)
            (stage / "manifest.json").write_text(json.dumps(files, indent=2) + "\n")
        except BaseException:
            shutil.rmtree(stage)
            raise
    # Never modify a published stage, including when reproducing an old key.
    for relative, digest in files.items():
        if sha256(stage / relative) != digest:
            raise RuntimeError(f"Stage content changed: {stage / relative}")
    previous = [path for path in stages.iterdir() if path.is_dir() and path != stage]
    previous.sort(key=lambda path: path.stat().st_ctime_ns, reverse=True)
    for stale in previous[1:]:
        shutil.rmtree(stale)
    return stage, key, files


# Seconds of demo/farol of which a picture is kept beside the logs.
FAROL = (8, 30, 60, 86, 126, 173, 188)


def cases(variant, m68kemu=False, options="WINDOW"):
    def activation(mode, label=None):
        return (f"C:chipset-activation-tests {mode}", f"activation-{label or mode}", f"ACTIVATION {mode} PASS")
    def emulated(mode, label=None):
        return (f"C:chipset-m68kemu-tests {mode}", f"m68k-{label or mode}", f"M68K INTEGRATION {mode} PASS")
    if variant == "synth":
        def played(to, program, before=""):
            return (f'C:chipset-synth-play SYS:Fixtures/bank.sf2 {before}C:ChipsetRun {options} MIDI "{to}" SYS:Fixtures/{program}',
                    "synth-play", "SYNTH PASS")
        if os.environ.get("SONG_CONVERTER"):        # scripts/play-sci.py --convert
            # The converter sends its first state when the router comes, before there is a synthesizer
            return [("Execute S:Converter", "converter-start", ""),
                    played("MIDIHub MT-32 In", "song", '"BEFORE=C:MIDIHubMT32 RESEND" '),
                    ("C:MIDIHubMT32 STATUS", "converter", "sysex"), ("C:MIDIHubMT32 STOP", "converter-stop", ""),
                    ("C:MIDIHubRouter STOP", "router-stop", "")]
        return [played("MIDIHub Synth", "song" if os.environ.get("SONG") else "general-midi")]
    if variant == "replay":
        return [(f"C:chipset-replay SYS:Fixtures/replay.trace {way} {options}", f"replay-{number}", "REPLAY PASS")
                for number, way in enumerate(("events", "instructions", "lines"))]
    if variant == "beacon" and os.environ.get("FAROL"):      # scripts/measure-playback.py --farol
        return [(f"C:Farol FROM 0 LIMIT {os.environ['FAROL']}", "farol", "FAROL PASS")]
    if variant in ("demo-full", "beacon"):
        program = "SYS:Fixtures/beacon" if variant == "beacon" else "C:JST StateOfTheArt.Slave"
        return [(f"C:ChipsetRun {options} {program}", "beacon" if variant == "beacon" else "sota-full", "CHIPSET RUN result=0")]
    if variant == "demo":
        return [("C:ChipsetRun C:JST StateOfTheArt.Slave TEST", "sota-test", "Test mode, exiting"),
                ("C:ChipsetRun WINDOW C:JST StateOfTheArt.Slave TEST", "sota-test-window", "Test mode, exiting"),
                # F10, the slave's own key to leave; LIMIT only ends a run that ignores it
                *((f"C:chipset-press-key {seconds} 59 C:ChipsetRun WINDOW LIMIT 40 C:JST StateOfTheArt.Slave",
                   f"sota-key-{seconds}", "KEY PASS") for seconds in (8, 12, 16))]
    if variant == "reference":
        return [activation("disabled", "before"), emulated("default"), emulated("view-default"), emulated("paula"), activation("disabled", "after")]
    commands = [activation("disabled", "before"), activation("invalid")]
    if variant == "absent":
        commands += [activation("missing"), activation("disabled", "after")]
        commands += [(f"C:chipset-static-tests {name}", f"static-{name}", f"PASS {name}") for name in SCENARIOS]
    elif variant == "incompatible":
        commands += [activation("incompatible"), activation("disabled", "after")]
    else:
        commands += [activation("active"), activation("disabled", "loaded"),
                     activation("negotiation"), activation("mixed")]
        commands += [(f"C:chipset-adapter-tests {name}", f"provider-{name}", f"PASS {name}") for name in SCENARIOS]
        commands += [("C:chipset-test_library", "library", "LIBRARY PASS"),
                     ("C:chipset-copper TEST", "copper", "COPPER PASS"),
                     *((f"C:Farol FROM {second} SHOT SYS:farol-{second}.ppm", f"farol-{second}", "FAROL PASS") for second in FAROL)]
        commands += [activation("expunge"), activation("disabled", "expunged")]
        commands += [("C:chipset-adapter-tests blitter", "reload-blitter", "PASS blitter"),
                     ("C:chipset-adapter-tests copper", "reload-copper", "PASS copper"),
                     activation("expunge", "final-expunge")]
    if m68kemu:
        commands += [emulated("default"), emulated("view-default"), emulated("invalid"), emulated("arguments")]
        if variant in ("absent", "incompatible"):
            commands.append(emulated("missing" if variant == "absent" else "incompatible"))
            commands.append(("C:chipset-sound-tests missing", "sound-missing", "SOUND PASS"))
            commands.append(("C:chipset-midi-tests missing", "midi-missing", "MIDI PASS"))
        else:
            commands += [emulated("selected"), ("C:chipset-window-tests", "window", "WINDOW PASS"),
                         ("C:chipset-sound-tests", "sound", "SOUND PASS"),
                         ("C:chipset-ahi-position", "ahi-position", "AHI POSITION PASS"), emulated("sound"), emulated("keyboard"), ("C:chipset-midi-tests", "midi", "MIDI PASS"),
                         emulated("paula"), emulated("view"), emulated("engine"), emulated("default", "default-after")]
    return commands


def stop(process):
    if process.poll() is None:
        os.killpg(process.pid, signal.SIGTERM)
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait(timeout=3)


def boot(guest, output, commands, watch=False, sync="events"):
    startup = [f"Set M68KEMU_CHIPSET_SYNC {sync}"] if sync != "events" else []
    if os.environ.get("CHIPSETRUN_SOUND"):          # the experiment in docs/sound-buffering.md
        startup.append(f"Set CHIPSETRUN_SOUND {os.environ['CHIPSETRUN_SOUND']}")
    startup += ["FailAt 21", "Stack 1048576", "Assign ENV: RAM:", "Assign T: RAM:"]
    if output.name.startswith("demo"):
        startup.append("CD SYS:Demos/StateOfTheArt")
    if output.name == "demo-full" and not watch:
        startup.append("Set M68KEMU_TRACE 1")
    (guest / "S/Tests").write_text("".join(f"{command} >SYS:{label}.log\n" for command, label, _ in commands))
    startup.append("C:chipset-run-tests S:Tests")
    startup += ["C:Shutdown"]
    (guest / "S/Startup-Sequence").write_text("\n".join(startup) + "\n")
    config = guest / "boot/linux/AROSBootstrap.conf"
    config.write_text(config.read_text() + f"\nmemory {512 if output.name in ('synth', 'replay') else 192}\n")
    environment = dict(os.environ)
    if any(re.search(r"SOUND|synth-play|Farol(?!.*SHOT)", command) for command, _, _ in commands) and "ALSA_CONFIG_PATH" not in environment \
            and not Path("/proc/asound/cards").exists() and not Path("/etc/asound.conf").exists() \
            and not (Path.home() / ".asoundrc").exists():
        environment["ALSA_CONFIG_PATH"] = str(ROOT / "scripts/alsa-pulse.conf")
        print("No sound card or ALSA configuration on this host; using scripts/alsa-pulse.conf", flush=True)
    display = []
    if not watch:
        environment.pop("DISPLAY", None)
        environment.pop("WAYLAND_DISPLAY", None)
        display = ["xvfb-run", "-a", "-s", "-screen 0 1280x1024x24"]
    log_path = output / "boot.log"
    with log_path.open("wb") as log:
        process = subprocess.Popen(
            [*display, sys.executable, str(Path(__file__).resolve()), "--bootstrap", str(guest)],
            cwd=output, env=environment,
            stdin=subprocess.PIPE, stdout=log, stderr=log, start_new_session=True)
        try:
            process.stdin.write(b"Execute S:Startup-Sequence\nEndCLI\n")
            process.stdin.close()
            deadline = time.monotonic() + (float("inf") if watch else GUEST_TIMEOUT)
            while process.poll() is None and time.monotonic() < deadline:
                if CRASH.search(log_path.read_text(errors="replace")):
                    raise RuntimeError(f"Guest crash: {log_path}")
                time.sleep(0.05)
            if process.poll() != 0:
                reason = "timeout" if process.poll() is None else f"exit {process.returncode}"
                raise RuntimeError(f"Guest did not shut down successfully ({reason}): {log_path}")
            if CRASH.search(log_path.read_text(errors="replace")):
                raise RuntimeError(f"Guest crash: {log_path}")
        finally:
            stop(process)
    results = []
    for _, label, expected in commands:
        path = guest / f"{label}.log"
        if not path.exists():
            raise RuntimeError(f"Missing guest result: {label}")
        shutil.copy2(path, output / path.name)
        report = path.read_text(errors="replace").strip()
        if expected not in report or "FAIL" in report:
            raise RuntimeError(f"Failed guest result {label}: {report}")
        results.append({"case": label, "report": report})
    return results


def silence(guest, variant):
    """Leave AHI only its silent mode, which keeps time without a sound card. With
    no mode at all it falls back to that one itself, if it is in Storage."""
    modes = guest / "Devs/AudioModes"
    for mode in modes.iterdir():
        mode.unlink()
    if variant == "incompatible":
        (guest / "Storage/AudioModes/VOID").unlink()
    if variant in ("incompatible", "absent"):
        (guest / "Libs/camd.library").unlink()
    if variant not in ("incompatible", "absent"):
        shutil.copy2(guest / "Storage/AudioModes/VOID", modes / "VOID")


def guest_worker(run_dir, variant):
    manifest = json.loads((run_dir / "manifest.json").read_text())
    pair, stage = Path(manifest["pair"]), Path(manifest["stage"])
    m68kemu = manifest.get("m68kemu", False)
    output = run_dir / variant
    output.mkdir()
    guest, upper, work = (output / name for name in ("guest", "upper", "overlay-work"))
    for path in (guest, upper, work):
        path.mkdir()
    layers = [stage / "stage-clients"]
    if variant == "synth":
        layers.insert(0, WORK / "synth/stage")
    if variant.startswith("demo"):
        layers.insert(0, stage / "stage-demo")
    if m68kemu:
        layers.insert(0, stage / "stage-m68k-clients")
        if variant != "reference":
            layers.append(stage / "stage-m68kemu")
    if variant in ("installed", "reference", "demo", "demo-full", "beacon", "synth", "replay"):
        layers.append(stage / "stage-library")
    elif variant == "incompatible":
        layers.append(stage / "stage-incompatible")
    layers.append(pair / "guest")
    if any("," in str(path) or ":" in str(path) for path in layers + [upper, work]):
        raise ValueError("Overlay layer paths cannot contain commas or colons")
    (output / "layers.json").write_text(json.dumps([str(path) for path in layers], indent=2) + "\n")
    run("mount", "-t", "overlay", "overlay", "-o",
        f"userxattr,lowerdir={':'.join(str(path) for path in layers)},upperdir={upper},workdir={work}", guest)
    try:
        if variant == "absent":
            # Hide any future library in the reference lower layer, without
            # altering that layer. Today the reference has none.
            (guest / "Libs/chipset.library").unlink(missing_ok=True)
        if m68kemu and not variant.startswith(("demo", "beacon", "synth", "replay")):
            silence(guest, variant)
        if variant == "synth":
            # AROS opens files for writing, so overlayfs copies them first. A copy this long
            # is interrupted by AROS's timer and starts again for ever.
            bank = guest / "Fixtures/bank.sf2"
            bank.unlink()
            shutil.copy2(WORK / "synth/stage/Fixtures/bank.sf2", bank)
            if os.environ.get("SONG"):      # scripts/play-sci.py
                shutil.copy2(os.environ["SONG"], guest / "Fixtures/song")
            if os.environ.get("SONG_CONVERTER"):
                for program in ("MIDIHubMT32", "MIDIHubRouter"):
                    shutil.copy2(Path(os.environ["SONG_CONVERTER"]) / program, guest / "C" / program)
                (guest / "Fixtures/Routes").write_text("route\t1\t1\tMIDIHub MT-32 Out\tMIDIHub Synth\n")
                (guest / "S/Converter").write_text("""MakeDir ENV:MidiHub
Copy SYS:Fixtures/Routes ENV:MidiHub/Routes
Run >SYS:mt32.log <NIL: C:MIDIHubMT32
Run >SYS:router.log <NIL: C:MIDIHubRouter
Wait 2
""")
        if variant == "replay":             # copied here for the same reason
            shutil.copy2(manifest["replay"], guest / "Fixtures/replay.trace")
        results = boot(guest, output, cases(variant, m68kemu, manifest.get("options")), manifest.get("watch", False),
                       manifest.get("sync", "events"))
        for picture in guest.glob("farol-*.ppm"):
            shutil.copy2(picture, output / picture.name)
        if not variant.startswith(("demo", "beacon", "synth", "replay")):
            before = (output / "activation-before.log").read_text()
            if "loaded_before=0 loaded_after=0" not in before:
                raise RuntimeError("A disabled fresh context unexpectedly loaded the provider")
        if variant == "installed":
            after = (output / "activation-loaded.log").read_text()
            if "loaded_before=1 loaded_after=1" not in after:
                raise RuntimeError("Disabled context changed the already resident library")
        (output / "results.json").write_text(json.dumps(results, indent=2) + "\n")
        if variant == "demo-full":
            print("demo-full: command returned; playback/presentation/audio remain unqualified", flush=True)
            print(results[0]["report"], flush=True)
        elif variant in ("beacon", "replay"):
            print(*(result["report"] for result in results), sep="\n", flush=True)
        else:
            print(f"{variant}: {len(results)} checks passed", flush=True)
    finally:
        # The bootstrap/X server can take a moment to release cwd references
        # after a forced timeout. Keep the mount namespace until they finish.
        for attempt in range(40):
            unmount = subprocess.run(["umount", str(guest)], capture_output=True, text=True)
            if unmount.returncode == 0:
                break
            if "busy" not in unmount.stderr.lower():
                raise RuntimeError(f"Could not unmount guest: {unmount.stderr.strip()}")
            time.sleep(0.05)
        else:
            raise RuntimeError(f"Guest mount stayed busy after bootstrap cleanup: {guest}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pair", type=Path,
                        help="hosted x86_64 AROS toolchain/image (default: make setup's, or AROS_PAIR)")
    parser.add_argument("--aros-source", type=Path,
                        help="AROS checkout with the pinned m68kemu revision (default: fetched copy)")
    parser.add_argument("--genmodule", type=Path,
                        help="host genmodule executable (default: built from the fetched copy)")
    parser.add_argument("--run-only", action="store_true", help="reuse the existing native artifacts")
    parser.add_argument("--build-only", action="store_true", help="build the AROS files without running guests")
    parser.add_argument("--m68kemu", action="store_true", help="build/test the private m68kemu integration proposal")
    parser.add_argument("--state-of-the-art", action="store_true", help="also prepare and attempt JST's demo test mode")
    parser.add_argument("--playback", action="store_true", help="observe a bounded full demo attempt; does not imply qualification")
    parser.add_argument("--watch", action="store_true", help="playback on your own X display, until its window is closed")
    parser.add_argument("--beacon", action="store_true", help="flash and beep on your own X display and sound output")
    parser.add_argument("--synth", action="store_true", help=argparse.SUPPRESS)  # scripts/check-synth.py
    parser.add_argument("--replay", type=Path, help=argparse.SUPPRESS)  # scripts/compare-layers.py
    parser.add_argument("--on-screen", action="store_true", help=argparse.SUPPRESS)  # with --synth
    parser.add_argument("--no-sound", action="store_true", help="leave Paula's sound out; the chipset behaves the same")
    parser.add_argument("--sound", action="store_true", help="play sound with --playback too")
    parser.add_argument("--give-time", action="store_true", help="with sound: the experimental recovery after a gap")
    parser.add_argument("--limit", type=int, metavar="SECONDS", help="end --watch, --playback or --beacon after this much emulated time")
    parser.add_argument("--sync", choices=("events", "instructions"), default="events",
                        help="how m68kemu keeps the chipset in step; the second is the earlier way, to compare with")
    parser.add_argument("--worker", type=Path, help=argparse.SUPPRESS)
    parser.add_argument("--variant", choices=("absent", "incompatible", "installed", "reference", "demo", "demo-full", "beacon", "synth", "replay"), help=argparse.SUPPRESS)
    parser.add_argument("--bootstrap", type=Path, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.bootstrap is not None:
        os.chdir(args.bootstrap)
        os.execv("./boot/linux/AROSBootstrap", ["./boot/linux/AROSBootstrap"])
    if args.worker is not None:
        disk_check()
        guest_worker(args.worker.resolve(strict=True), args.variant)
        return
    if args.beacon and not args.limit:
        raise RuntimeError("--beacon needs --limit")
    if args.watch or args.beacon or args.on_screen:
        if not os.environ.get("DISPLAY"):
            raise RuntimeError("This needs an X display (DISPLAY is not set)")
    if args.watch:
        args.playback = True
    if args.playback:
        args.state_of_the_art = True
    if args.state_of_the_art or args.beacon or args.synth or args.replay:
        args.m68kemu = True
    if args.pair is None:
        args.pair = Path(subprocess.check_output(["sh", str(ROOT / "scripts/pair.sh")], text=True).strip())
    missing = [name for name in PAIR_FILES if not (args.pair / name).exists()]
    if missing:
        raise RuntimeError(f"No usable AROS pair at {args.pair} (missing {', '.join(missing)}). "
                           "Run make setup AROS_BUILD=dir, or see docs/build.md. make test works without one")
    disk_check()
    pair = args.pair.resolve(strict=True)  # Resolve current once; retain this path.
    WORK.mkdir(exist_ok=True)
    with (WORK / "native.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        if args.genmodule is None or args.aros_source is None:
            run("sh", ROOT / "scripts/fetch-sources.sh", "aros")
        generator = (args.genmodule or WORK / "tools/genmodule").resolve(strict=True)
        aros_source = (args.aros_source or WORK / "aros-source").resolve(strict=True)
        if args.run_only:
            if built_pair() != str(pair):
                raise RuntimeError("The retained native build does not use the selected SDK pair")
            recorded = json.loads((BUILD / "build-inputs.json").read_text())
            if recorded != build_inputs():
                raise RuntimeError("Native build inputs changed; rerun without --run-only")
            if json.loads((BUILD / "build-mode.json").read_text()) != {
                    "m68kemu": args.m68kemu, "state_of_the_art": args.state_of_the_art}:
                raise RuntimeError("Native build mode changed; rerun without --run-only")
        else:
            if built_pair() not in (None, str(pair)):
                print("SDK pair changed; discarding the previous native build", flush=True)
                shutil.rmtree(BUILD)
            BUILD.mkdir(exist_ok=True)
            print(f"Building (log: {BUILD / 'build.log'})", flush=True)
            build(pair, generator, aros_source, args.m68kemu, args.state_of_the_art)
        if args.build_only:
            for path in sorted(BUILD.glob("stage-*/*/*")):
                if path.name in ("chipset.library", "m68kemu.library", "ChipsetRun") and "incompatible" not in str(path):
                    print(path)
            return
        stage, stage_key, files = publish_stage(args.m68kemu, args.state_of_the_art)
        others = residue.running()
        if others and (args.playback or args.beacon or args.replay):
            raise RuntimeError("Other guests are running, which would disturb this one: " + residue.describe(others))
        RUNS.mkdir(parents=True, exist_ok=True)
        run_dir = RUNS / f"run-{time.time_ns()}"
        run_dir.mkdir()
        manifest = {
            "pair": str(pair), "pair_manifest_sha256": sha256(pair / "pair.json") if (pair / "pair.json").is_file() else None,
            "rigel_revision": (ROOT / "deps/rigel.rev").read_text().strip(),
            "stage": str(stage), "stage_key": stage_key, "files": files,
            "generator": str(generator), "generator_sha256": sha256(generator),
            "guest_mode": "overlayfs", "kernel_sha256": sha256(pair / "guest/boot/linux/kernel"),
            "bootstrap_sha256": sha256(pair / "guest/boot/linux/AROSBootstrap"),
            "others_running": residue.describe(others),
            "build_inputs": build_inputs(), "runner_sha256": sha256(Path(__file__).resolve()),
            "m68kemu": args.m68kemu,
            "state_of_the_art": args.state_of_the_art,
            "playback_observation": args.playback,
            "watch": args.watch or args.beacon or args.on_screen,
            "sync": args.sync,
            "sound": os.environ.get("CHIPSETRUN_SOUND"),
            "replay": str(args.replay.resolve()) if args.replay else None,
            "options": "300" if args.replay else " ".join(["WINDOW"] * (args.on_screen or not args.synth)
                                + ["SOUND"] * ((args.synth or args.watch or args.beacon or args.sound) and not args.no_sound)
                                + ["GIVETIME"] * args.give_time
                                + ([f"LIMIT {args.limit}"] if args.limit else [])),
        }
        (run_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        print(f"AROS evidence: {run_dir}", flush=True)
        variants = (["reference"] if args.m68kemu else []) + ["absent", "incompatible", "installed"]
        if args.state_of_the_art:
            variants.append("demo")
        if args.playback:
            variants = ["demo-full"]
        if args.beacon:
            variants = ["beacon"]
        if args.synth:
            variants = ["synth"]
        if args.replay:
            variants = ["replay"]
        signal.signal(signal.SIGTERM, lambda *_: sys.exit("check-aros: ended from outside"))
        for variant in variants:
            disk_check()
            run(*residue.CONTAINED, sys.executable, Path(__file__).resolve(),
                "--worker", run_dir, "--variant", variant)
            residue.settled(others)
        if args.playback:
            (run_dir / "OBSERVED").write_text("Full demo command observed; playback is not qualified.\n")
            print("OBSERVED full demo command; inspect logs, not a playback qualification", flush=True)
        else:
            (run_dir / "PASS").write_text("All selected integration/loader checks passed.\n")
            print("PASS selected AROS integration and loader checks", flush=True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as error:
        print(f"check-aros: {error}", file=sys.stderr)
        raise SystemExit(1)
