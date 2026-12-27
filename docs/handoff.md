# Current handoff

The [initial review](review-2026-12-26.md) led to `3046e40`. The [Wine reference](disk5-reference.md) led to `fdfe016` and restored the three input waits. The [Windows run](windows-reference.md) now checks the cockpit, the moving panel and one interaction on each other disk.

The [HD picture and sound options](hd.md) are off by default. Keep the original-player comparisons in that mode. Repeat the control sweep with `--hd` and compare trace fields, then check the displayed PNGs and exported sounds separately. A pack can change visible or audible output without changing the trace.

For [first-run setup](../packs/README.md), use a fresh external `ID4_LIBRARY`. Verify a single disk first, repeat with a set, then remove access to the source folder and start the player again. Confirm that a recipe or media pack alone cannot open a disk. Keep all extracted files and generated packs outside Git. Desktop setup and Android use the same C++ transforms and record checks.

## Reproduce the current checks

1. Use a private copy of a cataloged installation. Follow the [build instructions](../README.md) with an external build folder. Use `ID4_POWERDS_DIR="$D" make BUILD_DIR="$B" test` for the optional reference tests. Install Pillow for the RGB checks and check the test log for skips.
2. Run the [three sweeps](traces.md#check-all-eleven-disks). The fixed control sweep uses 61 input events, 62 checkpoints and 2,331 steps. A matching replay with a failed checkpoint still fails the sweep.
3. To diagnose a change, record just the affected route with its documented frame count. Compare the first different tick and field, then examine the corresponding original-player landmark. Keep generated code, static players, media, captures and full traces private.
4. For the [Android player](android.md), run `make test-android BUILD_DIR="$B"` with a Linux JDK and optionally `ID4_POWERDS_DIR`. Build the APK with `make android BUILD_DIR="$B"`. Keep the development key in that external build directory.

## Next discriminating checks

- **Disk 5 timing.** Measure release, first movement, full panel, first lit state and next color in a full-system Windows guest. Repeat with sparse external capture. All 51 sampled panel images already agree in order. A wall-clock delay chosen from the observed hosts would hide the unresolved timing question.
- **Disk 2.** All 24 steps from tick 123 to 146 now match the [Windows fade](windows-reference.md#indexed-color-and-resizing). Compare the phase of the animated lower band before the press and after the last matched frame, including the 33 differing pixels near the title at tick 120. Keep the two title checks independent.
- **Disk 10.** Compare a no-press run and a second aircraft position with the original. The first hit and its cleared image now agree between steps. Check whether later score changes persist. The ship follows the pointer even without a press.
- **Disks 1 and 3.** Track the red marker in local coordinates on Disk 1. Check the patterned ellipse separately. Disk 3 agrees at tick 137 and two later samples. Advance or hold the loop in the earlier scene to isolate the remaining 254 pixels at tick 116. Both Disk 11 samples now agree.
- **Scaling.** Test more combinations of matte ink and mixed edge pixels when two columns reduce to one. Repeat the color charts with other palettes before extending the Mac palette rule.
- **Player controls and audio.** Check a physical mouse, file selection, focus changes during a hold, device output and synchronization. Native window testing covered restart, switching, hub return and failed loads on a private desktop. A cast ID identifies the requested sound. The loader still disables the inspected sound looping flag.
- **Android.** On a physical phone try a document provider that restricts folder selection, then use individual files. Check small controls in both orientations, drag during an interruption, listen through a route change and return from the background. Recheck the [earlier ARM palette discrepancy](android.md#arm-comparison) with the synthetic stage test and the Disk 5 panel on physical hardware. Separate bitmap comparisons from display latency and sound.
- **Coverage.** `DirectorEngine::callExt` acknowledges `cursor`, `preload` and `puppetTransition` without reproducing their effects. Check those visibly, finish each mission and validate a drop-in player on a clean machine before release.
