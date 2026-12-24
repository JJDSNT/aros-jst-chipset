# MIDI from the emulated serial port

`ChipsetRun MIDI "cluster" FILE ARGS` sends what a program writes to the Amiga's serial port
to a CAMD cluster. The destination is the user's choice, for example `MIDIHub Synth` or the
output of a MIDI interface. It can be combined with `WINDOW` and `SOUND`.

```text
program -> SERDAT -> Rigel's serial port -> chipset.library -> m68kemu -> MIDI process -> CAMD
```

- **Rigel and `chipset.library` know nothing of MIDI.** They hand over serial words with the
  emulated time at which each was sent.
- **The MIDI process** puts bytes together into complete messages, since CAMD takes no
  others, and passes them on **unchanged**: running status is written out, clocks inside other
  messages keep their order, SysEx is complete. Nothing is filtered or translated, so a real
  MT-32 behind an interface receives what the program sent.
- **Rhythm.** Each message is sent at its own emulated time plus a fixed delay: 120 ms with `SOUND`,
  like the picture, or else 40 ms. Frames that arrive early, late or in pairs do not change it.
- **At the end**, also when the window is closed, the pedal is released and all notes are ended on
  the channels that were used. These are the only messages the program did not send.
- **Refused**, before the program starts, without `camd.library` or if CAMD does not accept the
  destination. A destination that nobody listens to yet is reported and used.

`ChipsetRun` prints the messages sent, the bytes lost, those that belonged to no message, and how
late a message was at most.

## Limits

- Output only. MIDI input is milestone S6 of the [roadmap](roadmap.md).
- The baud rate is not checked. Text on the serial port would be counted as bytes outside messages.
- SysEx is sent when it is complete, by CAMD at its own speed, and may be up to 64 KiB long.
- 68k programs that use `serial.device` or `camd.library` do not reach this port. m68kemu does not
  offer them those.

## Tested

2026-12-24, AROS `d02e9b6ff6`, hosted x86_64, Rigel `1dbb32c`. [Output](evidence/midi/tests.log):

- A 68k program sends 300 bytes of SysEx and 64 notes in running status with a clock after each. A
  CAMD receiver gets every message, in order, with the right contents.
- 300 notes with uneven spaces, handed over in pairs of frames: all right, and their delays
  differ by at most 10 ms (provisional: [unreliable clock](evidence/clock/README.md)). The frames
  alone would make that 40 ms.
- [Refused](evidence/midi/refused.log) without `camd.library`.
- On Linux: message forms, damaged and too long SysEx, and two million random bytes. In Rigel: one
  minute at 31250 baud without a loss.

- [Heard through MIDIHub Synth](evidence/synth/README.md) and a SoundFont, together with Paula:
  `make check-synth` measures it, `make listen` plays it on your own computer.

**Not tested:** a MIDI interface.

## Real programs

None plays yet. Tried on 2026-12-24, from Aminet's `mus/midi`:

| Program | Writes to the port itself | Result |
| --- | --- | --- |
| Camouflage 1.49E demo, a sequencer with General MIDI lists | Yes | Starts and recognises the processor. Then: "Unable to open the screen!" |
| Bars & Pipes demo | Yes | Crashes in `graphics.library`, `SetRast()` without a `RastPort` |
| Tracks & Fields 1.02 demo | Yes | Not run successfully yet; needs a missing directory |
| B5MIDI's `PlaySMF` | No, through `serial.device` | Not possible: m68kemu does not offer that device |

**These are matters of m68kemu, independent of the chipset.** Nothing in Rigel, `chipset.library`
or `ChipsetRun` works around them:

- **Bars & Pipes:** without the chipset selected it crashes too, in `GetBitMapAttr()`. Open; to be
  investigated in m68kemu's handling of `graphics.library`.
- **Camouflage:** opening its screen fails. Whether m68kemu's or AROS's Intuition refuses it is not known.

**Camouflage and the 68020.** "You need a 68020 or faster" is fixed text in its first window, shown on
every machine. It has three texts for the processor that it finds, and here shows the one for the
"68030/40/60". Its code uses real 68020 instructions, such as long multiplications and scaled
indexes. m68kemu announces a 68040 without FPU (`AttnFlags` `$000F`) and executes a 68LC040's instructions,
so nothing is announced that is not there, and nothing had to be changed.

**Music of a real game.** `scripts/play-sci.py` reads the songs of a game made for Sierra's SCI0 and lets
a 68k program of ours send their MT-32 parts through the emulated port; the game itself is not run. Tried
with [Betrayed Alliance, Book 1](https://github.com/Slattstudio/BetrayedAllianceBook1), a DOS game: 12 seconds each of songs 103 and 100, 1240 messages,
none lost, 5 ms late at most. This tests the way to a General MIDI synthesizer, not a conversion:
instrument numbers pass unchanged, so songs written for the MT-32 have wrong instruments, and the
game's own timbres (SysEx) are not sent on this route. The program lowers the expression controller, since the sound reached full scale without it.

**Through MIDIHub's MT-32 converter, inside AROS.** The converter is an ordinary CAMD program of
[aros-midihub](https://github.com/JJDSNT/aros-midihub), optional and with no knowledge of Rigel or ChipsetRun:

```text
68k program -> serial port -> ChipsetRun -> "MIDIHub MT-32 In" -> converter -> router -> MIDIHub Synth
```

`play-sci.py GAME 103 25 --convert DIR` sends the game's 64 timbres, patches and rhythm setup first, as SysEx through
the emulated port, then the songs. 2026-12-24, 10 seconds of each: 68 SysEx, up to 256 data bytes each, none cut, all taken by the converter;
824 other messages, none lost. The synthesizer received 969 messages, exactly those sent after it was ready. If it
is started after the router it misses the first state: run `MIDIHubMT32 RESEND`, as the test does.
To choose the converter in ChipsetRun: `MIDI "MIDIHub MT-32 In"`; to leave it out: `MIDI "MIDIHub Synth"`.

**Without Paula.** `MIDI` works without `SOUND`: no samples are made, AHI is not opened, and MIDI comes 80 ms
earlier. The chipset [behaves the same](evidence/paula/README.md).

**Games.** No game that can be freely distributed was found that sends MT-32 music to an *Amiga's* serial
port. Candidates from other systems, with their terms, are in aros-midihub's
`docs/mt32-gm-converter.md`.
