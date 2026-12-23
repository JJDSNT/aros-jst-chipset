# State of the Art after the low memory correction

Superseded by [the demo in a window](../state-of-the-art-window/README.md).

2026-12-22, AROS `d02e9b6ff6`, `GUEST_TIMEOUT=230 make playback`. This is **not
qualified playback**: nothing presents Rigel's picture or sound in AROS, and nobody
has seen a frame.

The slave now reads back the pointer it stores at `$100`. The program ran for more
than 134 million instructions, against 3 million in the previous attempt, until the
time limit ended the test. It was not stopped by an error, and `make playback`
reports the time limit as a failure.

The [trace](boot.log) samples the program counter every second. It moves between
several areas, `$3Exxx`-`$3Fxxx`, `$40xxx`, `$45xxx`, `$50xxx` and `$52xxx`, with
loader calls between them. This suggests that the demo loads and runs successive
parts. It does not show that they draw correctly or at the right speed.

The trace also shows writes to addresses 0-7 being dropped. Because the test was cut
off, there are no totals for colour clocks, register accesses or DMA.
See [the diagnosis](../../state-of-the-art-integration.md#low-memory).
