# Current handoff

The [initial review](review-2026-12-26.md) led to `3046e40`. The [Wine reference](disk5-reference.md) led to `fdfe016` and restored the three input waits. The [Windows run](windows-reference.md) now checks the cockpit, the moving panel and one interaction on each other disk.

## Reproduce the current checks

1. Use a private copy of a cataloged installation. Follow the [build instructions](../README.md) with an external build folder. Use `ID4_POWERDS_DIR="$D" make BUILD_DIR="$B" test` for the optional reference tests. Install Pillow for the RGB checks and check the test log for skips.
2. Run the [three sweeps](traces.md#check-all-eleven-disks). The fixed control sweep uses 61 input events, 60 checkpoints and 2,331 steps. A matching replay with a failed checkpoint still fails the sweep.
3. To diagnose a change, record just the affected route with its documented frame count. Compare the first different tick and field, then examine the corresponding original-player landmark. Keep generated code, static players, media, captures and full traces private.
4. For the [Android player](android.md), run `make test-android BUILD_DIR="$B"` with a Linux JDK and optionally `ID4_POWERDS_DIR`. Build the APK with `make android BUILD_DIR="$B"`. Keep the development key in that external build directory.

## Next discriminating checks

- **Disk 5 timing.** Measure release, first movement, full panel, first lit state and next color in a full-system Windows guest. Repeat with sparse external capture. All 51 sampled panel images already agree in order. A wall-clock delay chosen from the observed hosts would hide the unresolved timing question.
- **Disk 2.** Compare the lower band at y = 126–183 while the upper glyphs agree. Isolate the first divergent layer before changing text or palette behavior. The upper-left fighter images on Disks 8 and 9 now agree at the sampled animation phases after the [one-bit matte correction](windows-reference.md#disk-10-beam).
- **Disk 10.** The transient beam colors now agree. Repeat the original-player route with the same pointer path and no press, then a press at a second aircraft position. Look for persistent score or damage changes. The ship strip follows movement and cannot prove a hit.
- **Disks 1, 3 and 11.** Separate the moving marker from the scene on Disk 1. On Disk 3 all 16 remaining differences at tick 137 fall on the film loop on channel 24. Compare its blend ink to the indexed palette. On Disk 11 check the clipped tank and the additive layers on channels 14, 17 and 19 against their source rows. [Disk 7](windows-reference.md#disk-7-display-and-cursor) now agrees at ten sampled states. Do not generalize scaling from a single edge.
- **Player controls and audio.** Verify a hardware mouse, file selection, focus changes during a hold, device output and synchronization. Native window testing covered restart, switching, hub return and failed loads on a private desktop. A cast ID only identifies the requested sound. The loader still disables the inspected sound looping flag.
- **Android.** On a physical phone try a document provider that restricts folder selection, then use individual files. Check small controls in both orientations, drag during an interruption, listen through a route change and return from the background. Check the [ARM palette discrepancy](android.md#arm-comparison) on the same hardware with the synthetic stage test and the Disk 5 panel. Separate bitmap comparisons from display latency and sound.
- **Coverage.** `DirectorEngine::callExt` acknowledges `cursor`, `preload` and `puppetTransition` without reproducing their effects. Check those visibly, finish each mission and validate a drop-in player on a clean machine before release.
