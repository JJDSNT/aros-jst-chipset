# m68kemu integration and JST loader on AROS d02e9b6ff6

2026-12-22: `make demo` passed its **53 checks three times in a row**; these files
are from the last run. The guests used the unmodified AROS image of that revision,
with a private m68kemu built from the same revision plus the patch.

| Guest | Checks |
| --- | ---: |
| Unmodified m68kemu | 3 |
| No `chipset.library` | 16 |
| Incompatible `chipset.library` | 8 |
| Working `chipset.library` | 25 |
| JST and State of the Art, `TEST` mode | 1 |

Each test ran in its own process, because of the AROS problem described in
[the status](../../status.md#known-aros-problem). `chipset.library` was linked
without the C runtime libraries. Full playback was not attempted.

The same checks also passed once with `chipset.library`, `ChipsetRun` and
`m68kemu.library` built by AROS's own build system from `mmakefile.src` and the patch.
