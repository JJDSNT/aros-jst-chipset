#!/usr/bin/env python3
"""Listen to a 68k program's MIDI through MIDIHub Synth and a SoundFont, inside AROS.

ChipsetRun runs the General MIDI fixture with SOUND and MIDI "MIDIHub Synth". Both the
emulated Paula and the synthesizer play through AHI, and the test sound card
(tests/host/alsa_clock.c) records them. Paula is heard on the left only, and the
synthesizer, which is mono, on both sides: the right side is the synthesizer alone, and
the difference is Paula alone. This checks the pitch of notes on three instruments and
measures how much later than Paula's the synthesizer's sound comes.
Needs Xvfb, a C compiler, and the ALSA headers.
"""
import argparse
import array
import importlib.util
import math
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import wave

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work/synth"
MIDIHUB = ROOT / ".work/midihub"
RATE = 44100
FRAME = 70824 / 3546895         # seconds in a PAL picture of 312 lines, as Rigel makes them
# The bass of GeneralUser GS is a quarter of a semitone flat: the same note rendered by
# TinySoundFont on Linux has this pitch too.
NOTES = (("flute, A4", 50, 440.0), ("trumpet, A5", 110, 880.0), ("bass, A2", 170, 108.4))
CLICKS = [250 + 23 * i for i in range(24)]  # video frames, as in tests/m68kemu/fixtures.py


def test_card():
    spec = importlib.util.spec_from_file_location("measure", ROOT / "scripts/measure-playback.py")
    measure = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(measure)
    return measure.test_card()


def build_synth(bank):
    subprocess.run(["sh", ROOT / "scripts/fetch-sources.sh", "midihub"], check=True)
    pair = Path(subprocess.check_output(["sh", ROOT / "scripts/pair.sh"], text=True).strip()).resolve()
    stage = WORK / "stage"
    shutil.rmtree(stage, ignore_errors=True)
    for name in ("C", "Fixtures"):
        (stage / name).mkdir(parents=True)
    compiler = next(path for path in (pair / "bin/x86_64-aros-gcc", pair / "crosstools/x86_64-aros-gcc") if path.exists())
    subprocess.run([compiler, "-O2", "-std=gnu11", "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
                    "-I", MIDIHUB / "include", "-I", MIDIHUB / "third_party/TinySoundFont",
                    MIDIHUB / "ports/aros/synth_service.c", MIDIHUB / "src/synth.c", "-lm",
                    "-o", stage / "C/MIDIHubSynth"], check=True)
    shutil.copy2(bank or MIDIHUB / "soundfonts/GeneralUser-GS/GeneralUser-GS.sf2", stage / "Fixtures/bank.sf2")


def onset(signal, start, end, level):
    """The first sample at which the sound passes a level, or None."""
    return next((i for i in range(max(start, 0), min(end, len(signal))) if abs(signal[i]) > level), None)


def loudest(signal):
    return max(map(abs, signal), default=0)


def strength(signal, frequency, rate):
    """How much of one frequency there is (Goertzel)."""
    factor, last, before = 2 * math.cos(2 * math.pi * frequency / rate), 0.0, 0.0
    for sample in signal:
        last, before = sample + factor * last - before, last
    return math.sqrt(max(last * last + before * before - factor * last * before, 0))


def pitch(signal, expected):
    """The strongest frequency, with its harmonics, within an octave of the expected one."""
    count, rate = len(signal) // 4, RATE / 4
    signal = [sum(signal[4 * i:4 * i + 4]) * (1 - math.cos(2 * math.pi * i / count)) for i in range(count)]

    def score(cents):
        frequency = expected * 2 ** (cents / 1200)
        return sum(strength(signal, frequency * harmonic, rate) / harmonic for harmonic in (1, 2, 3))

    middle = max(range(-1200, 1201, 25), key=score)
    return max(range(middle - 25, middle + 26, 5), key=score)


def analyse(raw):
    samples = array.array("h", raw.read_bytes())
    synth = samples[1::2]
    paula = [left - right for left, right in zip(samples[::2], synth)]
    passed = True
    print(f"recorded {len(synth) / RATE:.1f} s; loudest: Paula {loudest(paula)}, synthesizer {loudest(synth)}")
    wrapped = sum(abs(value) > 32767 for value in paula)
    if wrapped:
        print(f"{wrapped} samples went past 16 bits in the mix and came out with the wrong sign")
    passed &= wrapped == 0
    first = onset(paula, 0, len(paula), 1000)
    if first is None or loudest(synth) < 300:
        raise SystemExit("FAIL: Paula or the synthesizer was not heard")

    def sample(frame):
        return first + round((frame - CLICKS[0]) * FRAME * RATE)

    for name, frame, expected in NOTES:
        middle = synth[sample(frame + 15):sample(frame + 45)]
        cents = pitch(middle, expected)
        good = abs(cents) <= 25 and loudest(middle) > 100
        passed &= good
        print(f"{name}: {expected * 2 ** (cents / 1200):.1f} Hz, {expected:.1f} expected, {'right' if good else 'WRONG'}")
    delays, paula_errors = [], []
    for frame in CLICKS:
        beep = onset(paula, sample(frame) - RATE // 10, sample(frame) + RATE // 5, 1000)
        if beep is None:
            print(f"no beep at frame {frame}")
            continue
        block = onset(synth, beep - RATE // 10, beep + RATE * 3 // 10, loudest(synth[beep:beep + RATE * 3 // 10]) / 5)
        paula_errors.append((beep - sample(frame)) / RATE * 1000)
        if block is not None:
            delays.append((block - beep) / RATE * 1000)
    passed &= len(delays) == len(CLICKS)
    if not delays:
        raise SystemExit("FAIL: no wood block was heard")
    print("synthesizer after Paula, ms: " + " ".join(f"{delay:.0f}" for delay in delays))
    print(f"  least {min(delays):.0f}, median {statistics.median(delays):.0f}, most {max(delays):.0f}; "
          f"Paula's own beeps moved by at most {max(map(abs, paula_errors)):.1f} ms")
    with wave.open(str(raw.with_suffix(".wav")), "wb") as output:
        output.setnchannels(2)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes(samples.tobytes())
    print(f"Listen: {raw.with_suffix('.wav')}")
    return passed


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--bank", type=Path, help="another SoundFont (default: GeneralUser GS)")
    parser.add_argument("--listen", action="store_true", help="in a window and on your own sound output; nothing is measured")
    parser.add_argument("--run-only", action="store_true", help="reuse what was built")
    parser.add_argument("--analyse", type=Path, help="only analyse this recording")
    args = parser.parse_args()
    if args.analyse is None:
        WORK.mkdir(parents=True, exist_ok=True)
        if not args.run_only or args.bank:
            build_synth(args.bank)
        raw = WORK / "synth.raw"
        environment = dict(os.environ)
        if not args.listen:
            for path in (raw, WORK / "synth.raw.txt"):
                path.unlink(missing_ok=True)
            environment.update(ALSA_CONFIG_PATH=str(test_card()), ALSA_CLOCK_FILE=str(raw))
        subprocess.run([sys.executable, ROOT / "scripts/check-aros.py", "--synth", *["--run-only"] * args.run_only,
                        *["--on-screen"] * args.listen],
                       env=environment, check=True)
        run = max((ROOT / ".work/runs").glob("run-*/synth/synth-play.log"), key=lambda path: path.stat().st_mtime)
        report = run.read_text(errors="replace")
        print(report)
        if "CHIPSET RUN result=55" not in report:
            raise SystemExit("FAIL: the program did not finish")
        if args.listen:
            return
        events = (WORK / "synth.raw.txt").read_text()
        print(f"test card: {events.count('underrun')} underruns")
    passed = analyse(args.analyse or raw)
    print("SYNTH SOUND PASS" if passed else "SYNTH SOUND FAIL")
    sys.exit(not passed)


if __name__ == "__main__":
    main()
