# Full State of the Art attempt: video-preparation blocker

**Superseded:** this loop was corrected on 2026-12-22; see the
[later attempt](../state-of-the-art-after-loadview/README.md).

Captured on 2026-12-21 from `run-1797830119768500529`. This is a **failed bounded
full-execution observation**, not a playback qualification. The preceding
[JST/slave TEST run](../m68kemu-jst-load/demo/results.json) returned successfully.

- [boot.log](boot.log): full hosted guest trace. Its tail repeats PCs
  `00bfb5aa`/`00bfb5ae` after native `LoadView(NULL)` and two `WaitTOF` calls.
- [sota-full.log](sota-full.log): loader messages; no successful return.
- [Startup-Sequence](Startup-Sequence): actual traced full command.
- [manifest.json](manifest.json): SDK/kernel/bootstrap identities, build-input
  hashes, artifact hashes and runner hash.
- [layers.json](layers.json): identities/order of the read-only guest layers.
- [observation.json](observation.json): recorded 45-second timeout, scope and
  SHA-256 values for the captured files. Timeout metadata records the session's
  harness outcome; it is not an additional successful test report.

Absolute `.work/` paths in these manifests identify the original execution.
Those directories are disposable; these copied logs and metadata are the
durable evidence. No JST/demo binaries are included here.

The [example reproduction procedure](../../../examples/state-of-the-art/README.md#reproduce-the-full-execution-blocker)
and [technical continuation notes](../../state-of-the-art-integration.md)
explain the guest `ActiView` loop, native graphics-state boundary, proposed
selected-context correction, and remaining Rigel presentation/audio/input work.
