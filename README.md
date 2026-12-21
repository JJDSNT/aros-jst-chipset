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
        rigel -.->|"Video / audio output pending"| services
    end
```

The initial Rigel scope is **the explicitly selected JST/slave context**.
Installing the library or recognizing an executable name does not activate it.
Other 68k contexts retain the existing backend, and failed explicit requests
report errors without silent fallback. Dashed integration in the diagram is
unfinished; the native screen opened during loader setup is not Rigel playback.

This is an investigative prototype. Its launcher, private ABI, scheduling and
graphics strategy remain experimental, rather than settled architecture. The
focus is m68kemu and its optional m68kjit engine; the current selected path uses
the interpreter. See the [initial research brief](docs/research-brief.md) for
alternatives and open architectural questions.

## What works, and what remains

At the **2026-12-21 checkpoint**, the original JST and State of the Art slave
load and return successfully in JST's `TEST` mode. **Full demo playback remains
blocked during video preparation, before entering the demo.**

| Boundary | Qualified result |
| --- | --- |
| Adapter and native provider | Real-Rigel fixtures and native library lifecycle/activation checks pass |
| m68kemu integration | Independent 68k fixtures pass for execution, arguments, shared Chip RAM, MMIO, Copper, Blitter and IRQ handling |
| Original JST/slave | Loader-only `TEST` passes; 53 reports in the combined integration/loader checkpoint |
| Full audiovisual demo | Not qualified: `LoadView`/shadow `ActiView` setup loop; presentation, audio, input/F10 and full restoration remain pending |

Fixture coverage is separate from demo coverage. CPU/chipset timing fidelity,
blocking native waits and performance remain unqualified; selected JIT/auto is
refused. The qualified target is hosted x86_64 AROS. See the
[investigation and qualification scope](docs/state-of-the-art-integration.md)
and [evidence index](AI_context/evidence/README.md) for precise limits.

## Running the First Demo — State of the Art

Prepare the environment using [Building and testing](docs/build.md), then
follow the [reference demo guide](examples/state-of-the-art/README.md) for
original downloads, installation and the bounded full-execution attempt.
The current scripts require the documented SDK/image, generator and source
paths; a clean AROS installation alone is not sufficient yet.

From the repository root, with those prerequisites in place:

```sh
python3 scripts/check-aros.py --state-of-the-art
```

This builds the components, prepares pinned original assets and runs the
integration and loader checks. In the prepared AROS guest, the loader command is:

```text
CD SYS:Demos/StateOfTheArt
C:ChipsetRun C:JST StateOfTheArt.Slave TEST
```

Expected: `Test mode, exiting` and `CHIPSET RUN result=0`. Removing `TEST`
currently reaches the documented blocker; it does not produce a working demo.
The example guide explains reproduction and termination of that attempt.

## Documentation and contributing

| Document | Purpose |
| --- | --- |
| [Build guide](docs/build.md) | Dependencies, qualified inputs, builds, tests and portability constraints |
| [State of the Art example](examples/state-of-the-art/README.md) | Asset preparation, AROS installation, commands, expected results and exit |
| [Integration investigation](docs/state-of-the-art-integration.md) | Prototype mechanics, video diagnosis, decisions and next experiments |
| [Adapter](docs/adapter-experiment.md) and [native provider](docs/native-experiment.md) | Earlier experimental contracts and their qualification boundaries |
| [Evidence](AI_context/evidence/README.md) | Detailed reports, traces, provenance and checksums |

Contributions should help establish the first complete playback while keeping
changes small and reversible. Start with the investigation's next experiments;
distinguish source observations, independent test results and actual demo
behavior. Preserve explicit selection and the existing application path, and
follow [AGENTS.md](AGENTS.md) when working in this repository. No related
upstream repository has been modified or submitted to by this experiment.

Related projects: [AROS/m68kemu](https://github.com/aros-development-team/AROS/tree/master/rom/m68kemu),
[m68kjit](https://github.com/aros-development-team/AROS/tree/master/workbench/libs/m68kjit),
[JST](https://github.com/jotd666/jst) and [Rigel](https://github.com/JJDSNT/rigel).

## License

Original project code and documentation use the [MIT License](LICENSE).
Third-party components, patch context and downloaded assets retain their own
copyrights and licenses. Rigel and demo binaries are not vendored; the
[example guide](examples/state-of-the-art/README.md#original-inputs-and-redistribution)
explains asset provenance and redistribution limits.
