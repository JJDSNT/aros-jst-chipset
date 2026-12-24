#!/usr/bin/env python3
"""Play the music of a game made for Sierra's SCI0 on the emulated serial port.

The game itself is not run. Its songs are read from resource.map and resource.001, the
parts meant for a Roland MT-32 are put into a 68k program, and that program sends them
through SERDAT, ChipsetRun and CAMD to MIDIHub Synth. Nothing here is translated: a song written for
the MT-32 has the MT-32's instrument numbers, which a General MIDI SoundFont reads as other
instruments. With --convert they are sent after the game's own MT-32 sounds, still unchanged, to MIDIHub's converter,
an ordinary CAMD program that ChipsetRun and Rigel know nothing about.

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
SOUND, PATCH, MT32, CONTROL = 4, 9, 0x01, 15
BYTES = 60                      # what 31250 baud carries in one picture


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def resources(game, kind):
    """The uncompressed resources of a kind: {number: bytes}."""
    index, volume = (game / "resource.map").read_bytes(), (game / "resource.001").read_bytes()
    found = {}
    for at in range(0, len(index) - 5, 6):
        name, place = struct.unpack_from("<HI", index, at)
        if name == 0xffff:
            break
        if name >> 11 == kind and place >> 26 == 1:
            _, packed, _, method = struct.unpack_from("<4H", volume, place & 0x3ffffff)
            if method == 0:
                start = (place & 0x3ffffff) + 8
                found[name & 0x7ff] = volume[start:start + packed - 4]
    return found


def timbres(game):
    """The game's own sounds for the MT-32 (patch 1), as the SysEx that puts them there: up to 64
    timbres, the patches that use them, and the rhythm setup. The parts must add up to the
    resource's exact size."""
    data = resources(game, PATCH).get(1)
    if data is None or len(data) < 492:
        raise SystemExit("This game has no sounds of its own for the MT-32 (patch 1)")
    count, end = data[491], 492 + 246 * data[491]
    if (data[end:end + 2], data[end + 386:end + 388], len(data)) != (b"\xab\xcd", b"\xdc\xba", end + 653):
        raise SystemExit("Patch 1 has another layout than expected")
    parts = [(0x05 << 14, data[107:491] + data[end + 2:end + 386])]
    parts += [((0x08 << 14) + 256 * i, data[492 + 246 * i:738 + 246 * i]) for i in range(count)]
    parts += [(0x03 << 14 | 0x01 << 7 | 0x10, data[end + 388:end + 644])]
    stream = b""
    for address, contents in parts:
        for at in range(0, len(contents), 256):
            place = address + at
            body = bytes([place >> 14 & 127, place >> 7 & 127, place & 127]) + contents[at:at + 256]
            stream += b"\xf0\x41\x10\x16\x12" + body + bytes([-sum(body) & 127, 0xf7])
    return stream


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


def fresh(channel, expression):
    """No notes, controllers as at first, and softer: many loud voices pass 16 bits in the mix."""
    return b"".join(bytes([0xb0 | channel, *pair]) for pair in ((123, 0), (121, 0), (7, 100), (11, expression)))


def arrange(game, numbers, seconds, setup, expression):
    """What each picture sends, one song after another, and the glow of the screen. First the
    setup, which takes several seconds at 31250 baud."""
    frames, late = {}, 0
    for at in range(0, len(setup), BYTES):
        frames[at // BYTES] = [None, setup[at:at + BYTES]]
    start = len(frames) + 25

    def quiet(frame):
        for i in range(0, 16, 5):
            frames[frame + i] = [0, b"".join(fresh(channel, expression) for channel in range(i, min(i + 5, 16)))]

    quiet(start - 20)
    for number in numbers:
        end, notes, playing = 0, 0, set()
        for time, message in messages(game[number]):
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
        quiet(end + 100)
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
    parser.add_argument("--convert", type=Path, metavar="DIR",
                        help="inside AROS, send to MIDIHub's MT-32 converter instead of straight to the synthesizer; "
                             "DIR holds MIDIHubMT32 and MIDIHubRouter for the pair in use")
    args = parser.parse_args()
    game = resources(args.game, SOUND)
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
    setup = timbres(args.game) if args.convert else bytes.fromhex("f07e7f0901f7")
    program.write_bytes(load("fixtures", "tests/m68kemu/fixtures.py").player(
        arrange(game, args.songs, args.seconds, setup, 96 if args.convert else 64), 0x012, paula=False))
    synth.build_synth(None)
    environment, raw = dict(os.environ, SONG=str(program)), synth.WORK / "song.raw"
    if args.convert:
        environment["SONG_CONVERTER"] = str(args.convert.resolve(strict=True))
    if args.record:
        raw.unlink(missing_ok=True)
        environment.update(ALSA_CONFIG_PATH=str(synth.test_card()), ALSA_CLOCK_FILE=str(raw))
    subprocess.run([sys.executable, ROOT / "scripts/check-aros.py", "--synth", *["--on-screen"] * (not args.record),
                    *["--no-sound"] * args.no_paula],
                   env=environment, check=True)
    log = max((ROOT / ".work/runs").glob("run-*/synth/synth-play.log"), key=lambda path: path.stat().st_mtime)
    for path in (log, log.with_name("converter.log")):
        if path.exists():
            print(path.read_text(errors="replace"))
    if args.record:
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "s16le", "-ar", str(synth.RATE), "-ac", "2",
                        "-i", raw, raw.with_suffix(".wav")], check=True)
        print(f"Listen: {raw.with_suffix('.wav')}")


if __name__ == "__main__":
    main()
