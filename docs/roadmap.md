# Roadmap

| Stage | Checks so far | Next evidence |
| --- | --- | --- |
| Identify | [11 cataloged inputs](mission-disks.md) verified by full file hash | Verify other pressing or language variants separately |
| Load and translate | Rebuild on input change, bind compiled scripts to the exact input and retain dynamic fallback | Exercise branches beyond the 538 distinct handlers reached by the eleven main playthroughs |
| Exercise controls | [Nine wins and two tours](playthroughs.md) through scripted exits, plus two retries and two paired controls | Extend original-player coverage of alternate choices, failures, restarts and exits |
| Compare with Director | [Wine](disk5-reference.md) and [Windows GDI](windows-reference.md) reference runs. Matched Disk 5 panel motion and selected control outcomes across the collection | Resolve remaining image differences, measure cadence independently and check transitions, cursors and audio |
| [HD picture and sound](hd.md) | Checked 421 textures, 191 sound slots and [53 HD views on 15 routes](hd.md#full-mission-comparisons). | Compare mid-mission palette changes, motion and audio synchronization on actual devices at matched listening levels. |
| [Local setup](../packs/README.md) | Verified disk imports, original PNG and WAV extraction, and checked HD recipes. Tested first launch and reopening on Windows and Linux. | Test additional storage devices, system pickers and permission failures on real desktops and phones. |
| Validate use | Native window and headless checks on Windows and Linux | Test actual input devices, audible output and long play sessions. |
| [Android](android.md) | Local APK tested with x86-64 and both translated ARM libraries on Android 11. Both ARM targets also matched 33 desktop replays and 20 images per mode in headless tests. | Exercise the system picker and audio on physical devices. Test longer routes and switches between applications. |

## Why the reference run matters

Both execution paths use `DirectorEngine`, `Stage` and `AudioMixer`. They agreed while skipping the same three opening cards on Disk 5. The original run exposed that mistake. The [handoff](handoff.md) separates reproducible comparisons from unanswered questions.

The original projector bundles a Win16 player and a Director movie. Keep the native runtime independent of the Windows stub. A single installed movie should remain usable without a compiler or the other ten disks.
