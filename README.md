# AROS JST Chipset

An experimental integration of classic Amiga chipset emulation into AROS's
existing m68kemu environment, using the original JST and WHDLoad slaves as
reference workloads.

AROS can run classic 68k applications through `m68kemu.library`, but software
that accesses Amiga hardware directly needs chipset behavior beyond ordinary
OS API compatibility. This project investigates whether Rigel can supply that
behavior through an optional native `chipset.library`, while AROS continues
running normally.

The immediate goal is complete audiovisual execution of **State of the Art
(Spaceballs, 1992)** with the original JST, followed by a clean return to AROS.
Broader classic software compatibility is a longer-term motivation.

## How the components fit together

AROS supplies the native OS and services. m68kemu executes the 68k CPU code and
bridges OS calls; JST loads the slave and classic workload. The experimental
`chipset.library` wraps Rigel's chipset core, sharing the selected guest's Chip
RAM and handling its hardware accesses, clocks, DMA and interrupts.

```mermaid
flowchart TD
    subgraph AROS["AROS native environment"]
        launch["ChipsetRun: explicit opt-in"]
        subgraph selected["Selected 68k guest context"]
            jst["Original JST + slave + demo"]
            cpu["m68kemu interpreter"]
            jst --> cpu
        end
        launch --> jst
        cpu -->|"Chip RAM / MMIO / timing / IRQ"| provider["Optional chipset.library"]
        provider --> rigel["Rigel chipset core"]
        other["Other 68k applications"] --> backend["m68kemu: existing chipset backend"]
        cpu <-->|"OS API bridge"| services["Native AROS services"]
        rigel -->|"Frames: ChipsetRun WINDOW"| services
        rigel -.->|"Audio output pending"| services
    end
```

The initial Rigel scope is **the explicitly selected JST/slave context**.
Installing the library or recognizing an executable name does not activate it.
Other 68k contexts retain the existing backend, and failed explicit requests
report errors without silent fallback. Dashed integration in the diagram is
unfinished.

This is an investigative prototype. Its launcher, private ABI, scheduling and
graphics strategy remain experimental, rather than settled architecture. It uses
m68kemu's interpreter; the JIT is future work. See the [initial research brief](docs/research-brief.md) for
alternatives and open architectural questions.

## Try it

```sh
git clone https://github.com/JJDSNT/aros-jst-chipset
cd aros-jst-chipset
make test
```

That needs only Linux, CMake and a C/C++ compiler. With your own hosted
linux-x86_64 AROS build, go on to:

```sh
make setup AROS_BUILD=/path/to/aros-build   # once
make check-aros                             # chipset.library and m68kemu inside AROS
make demo                                   # also downloads State of the Art; JST loads it (TEST mode)
make watch                                  # shows the demo in an AROS window on your display
```

`make doctor` shows what is missing on your machine. The [build guide](docs/build.md)
also covers building inside an AROS source tree with `mmakefile.src`.

## What works

**State of the Art runs with the original JST, with its picture in an AROS window and its
sound through AHI**, at full speed on the development machine. F10 ends it, as its
author intended. Neither picture nor sound has been compared with an Amiga. See
[docs/status.md](docs/status.md) for the tested scope, the next tasks and the open
questions for m68kemu, and [the window](docs/video-window.md) and [the sound](docs/sound.md) for how they get
there.

## Documentation

| Document | Purpose |
| --- | --- |
| [Contributing](CONTRIBUTING.md) | Map of the code and how to make a change |
| [Build guide](docs/build.md) | Requirements, commands and AROS versions |
| [Status](docs/status.md) | What works today |
| [Roadmap](docs/roadmap.md) | What comes next: qualification, JST, native programs and MIDI |
| [State of the Art example](examples/state-of-the-art/README.md) | The reference demo, its files and the commands inside AROS |
| [Integration investigation](docs/state-of-the-art-integration.md) | How the prototype works, the display boundary, and what is missing |
| [Adapter](docs/adapter-experiment.md), [native provider](docs/native-experiment.md), [research brief](docs/research-brief.md) | Earlier stages and design background |
| [Video window](docs/video-window.md) | How Rigel's picture reaches an AROS window, and the contracts |
| [MIDI](docs/midi.md) | How the serial port reaches CAMD |
| [Sound](docs/sound.md) | How the emulated Paula reaches AHI, and how it stays in time |
| [Sound buffering](docs/sound-buffering.md) | Why ChipsetRun gives AHI blocks of 40 ms: four ways compared |
| [chipset.library for native programs](docs/public-api.md) | The public interface, a draft, with [an example](examples/copper.c) and [the demo Farol](demo/farol) |
| [Evidence](docs/evidence/README.md) | Recorded test results |

Related projects: [AROS/m68kemu](https://github.com/aros-development-team/AROS/tree/master/rom/m68kemu),
[m68kjit](https://github.com/aros-development-team/AROS/tree/master/workbench/libs/m68kjit),
[JST](https://github.com/jotd666/jst) and [Rigel](https://github.com/JJDSNT/rigel).
Nothing from this experiment has been submitted to them.

## License

Original project code and documentation use the [MIT License](LICENSE).
Third-party components, patch context and downloaded assets retain their own
copyrights and licenses. Rigel and demo binaries are not vendored; the
[example guide](examples/state-of-the-art/README.md#original-inputs-and-redistribution)
explains asset provenance and redistribution limits.
