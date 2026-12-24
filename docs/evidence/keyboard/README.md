# Keyboard

2026-12-24, AROS `d02e9b6ff6`, hosted x86_64 under WSL2, Rigel `1dbb32c`. Keys were given to
AROS's `input.device`, as a keyboard driver does, not typed on a real keyboard.

- [state-of-the-art.log](state-of-the-art.log): F10 pressed 8, 12 and 16 seconds after the
  start ended the demo each time, one run after another in the same AROS. Each returned 0
  and none reached the limit of 40 seconds. JST returned 2 to 3 seconds after the key;
  what it does in that time was not examined.
- [tests.log](tests.log): 40 codes at once reach a 68k interrupt handler, complete and in
  order; the window passes keys on, drops repetition, and releases held keys when it stops
  being active.

`make demo`: 76 checks passed. `make test`: 12. Rigel: 31.

**Not shown:** a person at a real keyboard, the native screen and AROS's own sound looked at
or heard after the exit, and F10 together with `SOUND`. Times follow this machine's
[unreliable clock](../sound/gaps.md).
