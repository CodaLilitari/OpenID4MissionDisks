# Roadmap

| Stage | Checks so far | Next evidence |
| --- | --- | --- |
| Identify | [11 cataloged inputs](mission-disks.md) verified by full file hash | Verify other pressing or language variants separately |
| Load and translate | Rebuild on input change, bind compiled scripts to the exact input and retain dynamic fallback | Exercise more of the 927 translated handlers |
| Exercise controls | [Idle, wait and interactive sweeps](traces.md) plus the original Disk 5 inputs, hold and drag | Complete each disk, including failure, retry and exit |
| Compare with Director | [Wine](disk5-reference.md) and [Windows GDI](windows-reference.md) reference runs. Matched Disk 5 panel motion and selected control outcomes across the collection | Resolve remaining image differences, measure cadence independently and check transitions, cursors and audio |
| [HD picture and sound](hd.md) | Optional 2× stage, 48 kHz sound and private media packs. Checked 421 textures and 191 sound slots. | Compare visible details and listen at matched levels on actual devices. Check long sessions and mid-mission palette changes. |
| [Local setup](../packs/README.md) | Verified disk imports, original PNG and WAV extraction, and checked HD recipes. Tested first launch and reopening on Windows and Linux. | Test additional storage devices, system pickers and permission failures on real desktops and phones. |
| Validate use | Native window and headless checks on Windows and Linux | Test actual input devices, audible output and long play sessions. |
| [Android](android.md) | Local APK tested with x86-64 and both translated ARM libraries on Android 11. Both ARM targets also matched 33 desktop replays and 20 images per mode in headless tests. | Exercise the system picker and audio on physical devices. Test longer routes and switches between applications. |

## Why the reference run matters

Both execution paths use `DirectorEngine`, `Stage` and `AudioMixer`. They agreed while skipping the same three opening cards on Disk 5. The original run exposed that mistake. The [handoff](handoff.md) separates reproducible comparisons from unanswered questions.

The original projector bundles a Win16 player and a Director movie. Keep the native runtime independent of the Windows stub. A single installed movie should remain usable without a compiler or the other ten disks.
