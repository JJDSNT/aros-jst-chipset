# Qualification evidence

These records distinguish
independent fixtures, original-workload loading and attempted full playback.
Counts from successive stages overlap and must not be added as coverage totals.

| Record | Established scope | Result |
| --- | --- | --- |
| [Host adapter](adapter-host.md) | Eight fixtures against real Rigel, including DMA/IRQ, plus ASan/UBSan/LSan | Passed; no AROS or CPU guest in this stage |
| [Native provider](adapter-aros.md) and [raw manifest](native-aros/manifest.json) | Loading/ABI, explicit activation, mixed contexts, fixtures through the library, expunge/reload | 35 reports passed in three AROS guests |
| [First module integration](m68kemu-first-pass/manifest.json) | Earlier 68k execution/MMIO/DMA/IRQ checkpoint | 49 reports passed; historical, superseded by the loader checkpoint |
| [Keyboard](keyboard/README.md) | F10 through JST's slave, 2026-12-24 | Ends the demo, three times in a row; keys sent by `input.device`, not typed |
| [MIDI](../midi.md#tested) | 68k program to a CAMD receiver, 2026-12-24 | Complete and in order |
| [MIDI through a SoundFont](synth/README.md) | The same program recorded through MIDIHub Synth and Paula, 2026-12-24 | Right pitches, both at once; the synthesizer about 80 ms late |
| [Sound through AHI](sound/README.md) | Demo for 4 minutes, timing for 10, 2026-12-24 | Sound and picture stay together; a few short gaps; not compared with an Amiga |
| [Real display and output](sound/host.md) | Four combinations and a control, 2026-12-24 | No blocking calls; the emulation has no time to spare when anything else is active |
| [Cost of a frame](performance/README.md) | Three environments, both ways of synchronizing, 2026-12-24 | Same output; emulating a frame of the demo takes 7.8 ms instead of 13.4 |
| [Full demo in an AROS window](state-of-the-art-window/README.md) | `make watch`, 2026-12-22 | The picture is visible at about 50 frames a second; no sound or input |
| [Full demo attempt after the low memory correction](state-of-the-art-running/README.md) | `make playback`, 2026-12-22 | The demo's code runs until the time limit; no picture or sound presented |
| [Full demo attempt after the cache instruction correction](state-of-the-art-low-memory/README.md) | `make playback`, 2026-12-22 | The slave runs; stops at low memory use; no playback |
| [Full demo attempt after the LoadView correction](state-of-the-art-after-loadview/README.md) | `make playback`, 2026-12-22 | Passes the `ActiView` loop; stops at `CPUSHA`; no playback |
| [m68kemu and JST loader on current AROS](m68kemu-aros-d02e9b6/README.md) | The same checks on AROS `d02e9b6ff6`, 2026-12-22 | 62 checks passed |
| [m68kemu and JST loader](m68kemu-jst-load/README.md) | With AROS `37ec9a91d0`, 2026-12-21: 52 integration reports plus original JST/slave `TEST` | 53 reports passed in five fresh guests; no demo playback claim |
| [Full demo attempt](state-of-the-art-video-blocker/README.md) | Traced full command and video-preparation loop | Timed out after 45 seconds; no frames/audio/clean exit qualified |
| [Asset preparation](state-of-the-art-assets.json) | Origins, sizes, hashes, slave metadata, notices and raw-disk layout | Preparation complete; does not imply execution compatibility |

Run manifests preserve SDK, generator, kernel/bootstrap and source/artifact
identities. Per-guest `results.json` and logs preserve observations. Absolute
disposable-workspace paths identify the original run; these captured records
survive removal of those paths. Downloaded JST/demo binaries are not included.

For reproduction, follow [the build guide](../build.md) and
[the demo guide](../../examples/state-of-the-art/README.md). Interpret coverage
using the [technical investigation](../state-of-the-art-integration.md),
not solely a PASS marker or the presence of a subsystem in Rigel's source.
