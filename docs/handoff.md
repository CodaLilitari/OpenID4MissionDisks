# Current handoff

The [first review](review-2026-12-26.md) led to `3046e40`. The [Disk 5 comparison](disk5-reference.md) adds an independent Win16 observation, corrects three skipped input waits and the staggered fill, and keeps held input live through both native runners. Use the [new cockpit route](../tests/inputs/steve-cockpit.json) for interaction tests.

## Next check

1. Repeat the same Disk 5 route in an isolated Windows environment with an independent 16-bit display driver. Record the stage origin, resolution, color depth, projector hash and driver. Keep all captures private.
2. Compare the six white ovals and the two animated controls at the ready cockpit. Wine placed the ovals at vertically reflected locations and reported bitmap errors. Confirm their positions before changing the renderer.
3. After the green control is released, compare the first fully open panel and the next settled image separately. Inspect the small indicator at x = 585–594, y = 416–429. Record the elapsed time to each in the same environment.
4. Keep the [trace checks](traces.md) separate from the original-player measurements. Re-run the synthetic tests, the optional Win16 image checks and both 11-disk sweeps after any correction.

## Remaining work

- `DirectorEngine::callExt` acknowledges `cursor`, `preload` and `puppetTransition` without reproducing their effects. A zero unresolved-call counter cannot prove those operations work.
- Compare transitions, palette, film-loop timing, text and sprite inks with original frames. Inspect the first divergence in each class before generalizing.
- Check audio against the actual output device. Headless audio advances by simulation time and reports cast IDs. The loader currently forces the inspected sound looping flag off.
- Verify visible Windows presentation and hardware input. The hidden window probe covered restart and return to the hub. File selection, switching disks during play and preserving the active movie on a failed load still need interactive checks.
- Before a public release, test the drop-in package on a clean machine. Ship only the runtime and tools, original documentation and license files. Keep all game-specific output private.
