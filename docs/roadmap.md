# Roadmap

| Stage | Evidence to advance | Status |
| --- | --- | --- |
| Identify | Reproducible hashes, version and frame counts for every installed projector | Verified on the [11 cataloged inputs](mission-disks.md) |
| Load and translate | Build both targets, regenerate when inputs change and bind compiled scripts to the correct file | Tested on both systems. Generated code remains local. |
| Exercise the runtime | Measure handler execution, inspect the rendered stage and compare the two execution paths | [Idle and input sweeps](traces.md) across 11 disks, plus four Disk 5 routes. Many handlers remain unexercised. |
| Compare with Director | Replay a specific interaction in the original and compare timing, state and pixels at equivalent events | [Disk 5, original Win16 player under Wine](disk5-reference.md). Opening waits, note interaction and panel footprint checked. Other disks, full images, timing and audio remain open. |
| Validate play and distribution | Test each disk's interaction flow, audible output, input, restarts and clean installation using only the drop-in player | Open |

## Why the reference run matters

Both paths use `DirectorEngine`, `Stage` and `AudioMixer`. They agreed while skipping the same three opening cards on Disk 5. The original run exposed that mistake. The next [reference check](handoff.md) targets the remaining graphical differences on an independent Windows display driver.

The original projector bundles a Win16 player and a Director movie. Keep the native runtime independent of the Windows stub. Preserve the option to run a single installed movie without a compiler or a complete disk set.
