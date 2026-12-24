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

**Not tested:** `MIDIHub Synth` or any sound (S4), a MIDI interface, and a real program (S5).
