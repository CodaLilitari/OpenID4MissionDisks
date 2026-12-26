# Current handoff

The [December 26 review](review-2026-12-26.md) starts from `0bbb7ee`. The [test instructions](traces.md) reproduce its interpreted and compiled comparisons. No original Win16 observation is included in the baseline.

## Next check

1. Use the verified disk 5 projector in a compatible original environment. Record the version, stage size, timing and exact point where the cockpit is ready. Keep captures local.
2. Exercise the lamp twice, the note and the green control using [the recorded positions](../tests/inputs/steve.json). Align on the visible event before comparing step numbers. Record the first different hit, frame, change in the image or sound.
3. Check a held button and a drag separately. Headless waits may release a synthetic press. The original may wait for real input. Verify both before changing event dispatch.
4. Add a targeted synthetic regression for a confirmed discrepancy. Re-run the dynamic player, the compiled player and the original. Expand to other disks once this sequence has a reliable reference.

## Remaining work

- `DirectorEngine::callExt` acknowledges `cursor`, `preload` and `puppetTransition` without reproducing their effects. A zero unresolved-call counter cannot prove those operations work.
- Compare transitions, palette, film-loop timing, text and sprite inks with original frames. Inspect the first divergence in each class before generalizing.
- Check audio against the actual output device. Headless audio advances by simulation time and reports cast IDs. The loader currently forces the inspected sound looping flag off.
- Exercise the interactive players with real input, including opening a file, returning to the hub and switching disks during playback. Keep a failed load from disturbing the running movie.
- Before a public release, test the drop-in package on a clean machine. Ship only the runtime and tools, original documentation and license files. Keep all game-specific output private.
