# Contributing

Start with `make test`: it needs only Linux, CMake and a C compiler. To test in
AROS, point the project at your own build with `make setup AROS_BUILD=dir`. The
[build guide](docs/build.md) has the details, and [docs/status.md](docs/status.md)
says what works, and the [roadmap](docs/roadmap.md) what to work on next.

## Where things are

| Path | Contents |
| --- | --- |
| `include/`, `src/` | The adapter around Rigel: portable C, tested on Linux |
| `native/` | `chipset.library` for AROS, its client code and the `ChipsetRun` command |
| `integration/m68kemu/` | The patches for AROS's `rom/m68kemu`, and the files they add |
| `tests/` | Adapter tests, AROS tests (`native/`), 68k programs (`m68kemu/`) and a test sound card (`host/`) |
| `examples/state-of-the-art/` | Download and preparation of the reference demo |
| `scripts/` | What the `Makefile` runs |
| `deps/` | Pinned revisions |
| `docs/` | Guides, investigation notes and recorded test results (`evidence/`) |
| `Makefile`, `CMakeLists.txt` | Standalone build |
| `mmakefile.src` | Build inside an AROS source tree |

## Changes

- Keep changes small, and run `make test`. Run `make check-aros` too when you touch
  `native/`, `integration/` or `tests/m68kemu/`.
- To change m68kemu, edit a patch or the files beside it. The sources below
  `.work/` are generated and replaced on every build.
- The chipset is used only when a program is started with it explicitly, for
  example through `ChipsetRun`. Programs must not be recognised by name, and a
  failed request must be reported instead of falling back.
- Say what you tested. A passing fixture does not show that the demo works.
- Do not add ROMs, games or demo files. The project's own code is
  [MIT licensed](LICENSE).
