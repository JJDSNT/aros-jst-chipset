# m68kemu integration and exact JST/slave loader test

2026-12-21, source run `run-1797829805824818768`: **53 report groups passed**.

| Fresh guest | Reports |
| --- | ---: |
| Reference emulator / unselected control | 3 |
| Provider absent | 16 |
| Incompatible provider | 8 |
| Working provider installed | 25 |
| Original JST + State of the Art slave, TEST mode | 1 |

Each directory's `results.json` preserves command reports and `boot.log`
preserves guest output. [manifest.json](manifest.json) records exact build inputs,
artifact hashes, SDK/kernel/bootstrap and generator. `layers.json` records the
private overlay layers. Absolute disposable workspace paths identify the run,
but the evidence files here survive cleanup of that workspace.

The loader report is `Test mode, exiting` followed by `CHIPSET RUN result=0`.
It establishes loading/argument handling for these exact original inputs;
it does not establish slave takeover, visible demo frames, audio or F10 exit.
The separate [full-attempt evidence](../state-of-the-art-video-blocker/README.md)
captures the subsequent video-preparation blocker.
