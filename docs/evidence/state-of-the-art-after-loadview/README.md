# State of the Art after the LoadView correction

**Superseded:** `CPUSHA` was corrected later the same day; see the
[later attempt](../state-of-the-art-low-memory/README.md).

2026-12-22, AROS `d02e9b6ff6`. `make playback` no longer stops in the `ActiView`
loop. This is **not playback**: the demo itself does not start.

What the [trace](boot.log) shows, in order:

1. `LoadView(NULL)`, two `WaitTOF()` calls, and JST leaves its wait loop.
2. JST allocates the demo's memory, disables interrupts and enters supervisor mode.
3. It flushes the caches from its `TRAP #14` handler. `CPUSHA BC` at `00bdea66`
   raises exception 11 (Line-F), which JST reports as an error.
4. JST restores the saved View with `LoadView()`, closes its screen and returns to
   AROS. The guest shuts down normally. The chipset had run 7,025,465 colour clocks
   and handled 18,971 register accesses, without any DMA write or interrupt change.

[sota-full.log](sota-full.log) has JST's messages. The `CHIPSET RUN result=0` line
is JST's return code, not a sign that the demo ran. The
[investigation](../../state-of-the-art-integration.md#cache-instructions)
explains step 3.
