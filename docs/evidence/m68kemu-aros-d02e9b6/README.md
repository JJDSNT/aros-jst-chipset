# m68kemu integration and JST loader on AROS d02e9b6ff6

2026-12-22: `make demo` passed its **62 checks** with all three patches and the
window; these files are from that run. The 58 checks before the window passed twice. The guests used the unmodified AROS image of that revision,
with a private m68kemu built from the same revision plus the patches.

| Guest | Checks |
| --- | ---: |
| Unmodified m68kemu | 4 |
| No `chipset.library` | 18 |
| Incompatible `chipset.library` | 9 |
| Working `chipset.library` | 29 |
| JST and State of the Art, `TEST` mode, with and without `WINDOW` | 2 |

Each test ran in its own process, because of the AROS problem described in
[the status](../../status.md#known-aros-problem). `chipset.library` was linked
without the C runtime libraries. For full playback, see
[the separate attempt](../state-of-the-art-window/README.md).

The five `view` checks compare `ActiView` before and after `LoadView()`, with and
without the chipset. `view-default` expects result 103: without the chipset, the
program's `ActiView` does not follow `LoadView(NULL)`, also on the unmodified
m68kemu.

Before the `LoadView()` correction, the other 53 checks also passed once with `chipset.library`, `ChipsetRun` and
`m68kemu.library` built by AROS's own build system from `mmakefile.src` and the patch.
