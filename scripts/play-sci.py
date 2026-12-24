#!/usr/bin/env python3
"""Play the music of a game made for Sierra's SCI0 on the emulated serial port.

The game itself is not run. Its songs are read from resource.map and resource.001, the
parts meant for a Roland MT-32 are put into a 68k program, and that program sends them
through SERDAT, ChipsetRun and CAMD to MIDIHub Synth. Nothing is translated: a song written for
the MT-32 has the MT-32's instrument numbers, which a General MIDI SoundFont reads as other
instruments. The game's own MT-32 timbres (patch 1) are not sent.

Tried with Betrayed Alliance, Book 1 (https://github.com/Slattstudio/BetrayedAllianceBook1).
No game file is part of this repository.
"""
import argparse
import importlib.util
import os
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
FRAMES = 3546895 / 70824         # PAL pictures of 312 lines in a second, as Rigel makes them
SOUND, MT32, CONTROL = 4, 0x01, 15
EXPRESSION = 64
BYTES = 60                      # what 31250 baud carries in one picture


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def songs(game):
    """The uncompressed sound resources: {number: bytes}."""
    index, volume = (game / "resource.map").read_bytes(), (game / "resource.001").read_bytes()
    found = {}
    for at in range(0, len(index) - 5, 6):
        name, place = struct.unpack_from("<HI", index, at)
        if name == 0xffff:
            break
        if name >> 11 == SOUND and place >> 26 == 1:
            _, packed, _, method = struct.unpack_from("<4H", volume, place & 0x3ffffff)
            if method == 0:
                start = (place & 0x3ffffff) + 8
                found[name & 0x7ff] = volume[start:start + packed - 4]
    return found


def messages(song):
    """(time in 1/60 s, MIDI message) for the channels that the MT-32 plays."""
    masks = [song[2 + 2 * channel] for channel in range(16)]
    at, time, status = 33, 0, 0
    while True:
        while song[at] == 0xf8:
            time, at = time + 240, at + 1
        time, at = time + song[at], at + 1
        if song[at] & 0x80:
            status, at = song[at], at + 1
        if status == 0xfc:
            return
        if status == 0xf0:
            at = song.index(0xf7, at) + 1
            continue
        count = 1 if status >> 4 in (0xc, 0xd) else 2
        message, at = bytes([status]) + song[at:at + count], at + count
        # Channel 15 speaks to the game, and controllers from 0x4b to the sound driver
        internal = status >> 4 == 0xb and message[1] in (0x4b, 0x4c, 0x4e, 0x50, 0x60)
        if status & 15 != CONTROL and masks[status & 15] & MT32 and not internal:
            yield time, message


def fresh(channel):
    """No notes, controllers as at first, and softer: many loud voices pass 16 bits in the mix."""
    return b"".join(bytes([0xb0 | channel, *pair]) for pair in ((123, 0), (121, 0), (7, 100), (11, EXPRESSION)))


def filtered(command, before, timed):
    """The messages after another program, which reads and writes lines of time and bytes. The
    song starts half a second later, when what the program sends at first is through."""
    timed = [(time + 30, message) for time, message in timed]
    lines = "".join(f"{time} {message.hex()}\n" for time, message in [*((0, m) for m in before), *timed])
    result = subprocess.run([command], input=lines, text=True, stdout=subprocess.PIPE, check=True).stdout
    messages = [(int(time), bytes.fromhex(message)) for time, message in map(str.split, result.splitlines())]
    softer = [(20, bytes([0xb0 | channel, 11, 96])) for channel in range(16)]
    return [m for m in messages if m[0] < 30] + softer + [m for m in messages if m[0] >= 30]


def arrange(game, numbers, seconds, command=None, before=()):
    """What each picture sends, one song after another, and the glow of the screen."""
    frames, start, late = {0: [0, bytes.fromhex("f07e7f0901f7")]}, 25, 0
    for i in range(0, 16, 5):
        frames[5 + i] = [0, b"".join(fresh(channel) for channel in range(i, min(i + 5, 16)))]
    for number in numbers:
        end, notes, playing = 0, 0, set()
        song = messages(game[number])
        for time, message in filtered(command, before, song) if command else song:
            if seconds and time > seconds * 60:
                break
            frame = start + round(time / 60 * FRAMES)
            wanted = frame
            while len(frames.get(frame, (0, b""))[1]) + len(message) > BYTES or frame < end:
                frame += 1
            end, late = frame, max(late, frame - wanted)
            entry = frames.setdefault(frame, [None, b""])
            entry[1] += message
            if message[0] >> 4 in (8, 9):
                on = message[0] >> 4 == 9 and message[2] > 0
                notes += on
                (playing.add if on else playing.discard)((message[0] & 15, message[1]))
                entry[0] = min(len(playing), 15)
        for i in range(0, 16, 5):
            frames[end + 100 + i] = [0, b"".join(fresh(channel) for channel in range(i, min(i + 5, 16)))]
        print(f"song {number}: {(end - start) / FRAMES:.0f} s, {notes} notes", flush=True)
        start = end + 150
    print(f"latest message: {late} pictures after its time")
    return frames


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("game", type=Path, help="the directory with resource.map and resource.001")
    parser.add_argument("songs", type=int, nargs="*", help="numbers of songs; none lists them")
    parser.add_argument("--seconds", type=int, help="only the beginning of each song")
    parser.add_argument("--record", action="store_true", help="on the test card, without your screen or sound output")
    parser.add_argument("--no-paula", action="store_true", help="ChipsetRun without SOUND: MIDI only, 80 ms earlier")
    parser.add_argument("--filter", help="a program that changes the messages before they are put into the 68k program")
    parser.add_argument("--before", type=Path, help="with --filter: a file of SysEx messages that it gets first")
    args = parser.parse_args()
    game = songs(args.game)
    if not args.songs:
        for number, song in sorted(game.items()):
            played = list(messages(song))
            if played:
                kind = "every device alike" if all(song[2 + 2 * c] == 0xff for c in {m[0] & 15 for _, m in played}) else "MT-32"
                print(f"{number:4}  {played[-1][0] / 60:4.0f} s  {kind}")
        return
    synth = load("synth", "scripts/check-synth.py")
    synth.WORK.mkdir(parents=True, exist_ok=True)
    program = synth.WORK / "song"
    before = [part + b"\xf7" for part in args.before.read_bytes().split(b"\xf7") if part] if args.before else []
    program.write_bytes(load("fixtures", "tests/m68kemu/fixtures.py").player(
        arrange(game, args.songs, args.seconds, args.filter, before), 0x012, paula=False))
    synth.build_synth(None)
    environment, raw = dict(os.environ, SONG=str(program)), synth.WORK / "song.raw"
    if args.record:
        raw.unlink(missing_ok=True)
        environment.update(ALSA_CONFIG_PATH=str(synth.test_card()), ALSA_CLOCK_FILE=str(raw))
    subprocess.run([sys.executable, ROOT / "scripts/check-aros.py", "--synth", *["--on-screen"] * (not args.record),
                    *["--no-sound"] * args.no_paula],
                   env=environment, check=True)
    log = max((ROOT / ".work/runs").glob("run-*/synth/synth-play.log"), key=lambda path: path.stat().st_mtime)
    print(log.read_text(errors="replace"))
    if args.record:
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "s16le", "-ar", str(synth.RATE), "-ac", "2",
                        "-i", raw, raw.with_suffix(".wav")], check=True)
        print(f"Listen: {raw.with_suffix('.wav')}")


if __name__ == "__main__":
    main()
