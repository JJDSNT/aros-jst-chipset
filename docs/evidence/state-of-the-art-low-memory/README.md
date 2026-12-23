# State of the Art after the cache instruction correction

Superseded by [the next attempt](../state-of-the-art-running/README.md).

2026-12-22, AROS `d02e9b6ff6`. This is **not playback**, but the first attempt in
which JST completed its takeover and the slave ran.

The slave starts with `move.l a0,$100.w`, which stores the address of JST's
functions. Later it does `movea.l $100.w,a2` and `jsr 40(a2)`. The value it reads
back is `4e73....`: the `RTE` instruction that m68kemu keeps at `$100`. m68kemu had
dropped the slave's write, so the program jumps to `4e730028` and is stopped.

The [trace](boot.log) ends after 2,994,951 instructions, 8,047,411 colour clocks and
28,406 register accesses, still without a DMA write or interrupt change.
`CHIPSET RUN result=0` in [sota-full.log](sota-full.log) is not a sign of success.
See [the diagnosis](../../state-of-the-art-integration.md#low-memory).
