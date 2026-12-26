# Roadmap

| Stage | Evidence to advance | Status |
| --- | --- | --- |
| Identify | Reproducible hashes, version and frame counts for every installed projector | Verified on the [11 cataloged inputs](mission-disks.md) |
| Load and translate | Build both targets, regenerate when inputs change and bind compiled scripts to the correct file | Tested on both systems. Generated code remains local. |
| Exercise the runtime | Measure handler execution, inspect the rendered stage and compare the two execution paths | [120 steps per disk and one input route](review-2026-12-26.md). Many handlers still unexercised. |
| Compare with Director | Replay a specific interaction in the original and compare timing, state and pixels at equivalent events | Open |
| Validate play and distribution | Test each disk's interaction flow, audible output, input, restarts and clean installation using only the drop-in player | Open |

## Why the reference run matters

Both paths use `DirectorEngine`, `Stage` and `AudioMixer`. A mistake in any shared component can leave their comparison green. Start with one reproducible mismatch against the original before broadening coverage. The first candidate is the disk 5 mouse route in the [handoff](handoff.md).

The original projector bundles a Win16 player and a Director movie. Keep the native runtime independent of the Windows stub. Preserve the option to run a single installed movie without a compiler or a complete disk set.
