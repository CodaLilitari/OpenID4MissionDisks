# OpenID4 Mission Disks on Android

Install `OpenID4MissionDisks.apk` on an Android 8.0 or newer device. The local build supports ARM64, 32-bit ARMv7 and x86-64. It runs the same Director interpreter as the desktop player. It includes no game programs, artwork, sounds or translated scripts.

## Add your disks

1. Copy your own installed `POWERDS` folder to the device. One disk is enough. To start with Disk 5, copy just `steve.exe`. Keep the original installation.
2. Launch **OpenID4 Mission Disks**. Tap **Open folder** and select the folder containing the executables. The player looks for [catalog names](../data/known-files.json) directly inside it, ignoring letter case. It skips subfolders.
3. If your provider blocks folder selection, tap **Add files** and select individual executables. This also works for renamed copies. A valid import leaves the original alone and enables **PLAY** on the matching card.

<p align="center"><a href="screenshots/android-library.png"><img src="screenshots/android-library.png" width="300" alt="The Android library after importing all eleven disks. Tap a disk marked PLAY to start."></a></p>

The [Android document picker](https://developer.android.com/guide/topics/providers/document-provider) gives the player read access to your selection. The APK requests no network or broad storage permission. It reads each file as data and checks size and SHA-256 before replacing a private copy. A failed import leaves the previous copy intact. Files are checked again at launch. The native loader verifies the movie identity against the selected disk before playback. The player never runs the Windows executable.

Verified copies live in the app's private no-backup directory. All eleven occupy about 19.3 MB. Clearing the app's data or uninstalling it removes those copies. Progress in a mission stays in memory.

## Play

| Control | Action |
| --- | --- |
| Tap | Advance one opening card or click a target. Use a fresh tap for each card. |
| Touch and hold | Inspect a note. Move your finger to drag and lift to release. |
| **Pointer** | Switch to a movable cursor for small targets. Slide anywhere to aim and lift without clicking. Tap to click or hold still before dragging. **Touch** returns to direct input. |
| Double tap | Send a double-click at the same position. |
| Hold **Pointer** or **Touch** | Arm Option for the next click. Hold again to cancel. A hardware Alt modifier also works on a pointer press. |
| **Mute**, **Unmute** | Change output. Scripted sound timers still advance when muted. |
| **Restart** | Start this disk over. |
| **Disks** or Android Back | Return to the library. |

With a keyboard, use **F1** through **F11** to select an available disk, **Space** for the next waiting card, **R** to restart and **Esc** to leave a disk. A mouse uses absolute coordinates, even in pointer mode.

Rotate for a larger stage. The player keeps the 640 × 480 image proportional. Losing focus pauses playback and cancels a held gesture without clicking on release. Returning resumes the same session while the process is still alive.

## Try Disk 5

1. Tap **Captain Steve Hiller**. Advance three separate cards to reach the cockpit.
2. Hold the yellow note on the left side of the console. Keep holding as you move away. Release to close it.
3. Tap the green half of the red and green switch below it. A panel opens at the lower right. Its indicator alternates amber and red.
4. Try **Pointer**. Slide over an object and lift. A tap at your new resting position should click where the cursor points.

## Build on Linux or WSL

Use Python 3.10+, GNU Make, a C++20 compiler and a JDK with `java`, `javac` and `keytool` on PATH. The tested build uses OpenJDK 17, Android SDK Platform 34, Build Tools 34.0.0 and NDK r27d (27.3.13750724). Use a checkout and an external build directory with no spaces in their paths. Set `ANDROID_HOME` to the SDK root. You can set `ANDROID_NDK_HOME` to override the side-by-side NDK path.

```sh
export ANDROID_HOME=/path/to/android-sdk
export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/27.3.13750724"
B=/absolute/path/outside/the/checkout
make test-android BUILD_DIR="$B"
make android BUILD_DIR="$B"
"$ANDROID_HOME/build-tools/34.0.0/apksigner" verify --verbose "$B/android/OpenID4MissionDisks.apk"
```

The first target uses a Linux JVM with JNI checking and synthetic input. It needs no Android SDK. For a private run, repeat with `ID4_POWERDS_DIR=/path/to/POWERDS` in the environment. This checks the available catalog files, startup, shutdown and the Disk 5 route if present. The test uses the Linux build of the bridge. It cannot exercise the Android window or audio device.

The second target uses the SDK and NDK directly. It builds the three shared libraries with [16 KB load alignment](https://developer.android.com/guide/practices/page-sizes), packages only the allowed files, then checks the signature, archive contents and ZIP alignment. The output is `$B/android/OpenID4MissionDisks.apk`. The external `local-debug.jks` is a **development key** with standard debug credentials. Keep it private and reuse that build directory for upgrades. A build signed with another key cannot replace this installation directly. Never publish this key or sign a release with it.

## Checks and limits

On an isolated Android 10 x86-64 emulator, an instrumentation test supplied content URIs from a local test provider at the picker result boundary. It covered mixed good and bad files, the folder import, rejection of unknown data and rechecking all eleven private copies. Each disk displayed a stage bitmap whose RGB interior matched a sample from the Windows desktop player. This comparison excludes the one-pixel border and the Android cursor overlay.

On Disk 5 the test dispatched touch events through the stage view. The three card interiors, cockpit, held note region and open panel agreed with the [original-player samples](windows-reference.md). Tests covered rotation, restart, a cancelled switch press, pointer hover, hold and drag, and backgrounding during a hold. The emulator reported successful [AAudio](https://developer.android.com/ndk/guides/audio/aaudio/aaudio) stream starts with host sound disabled.

The actual system picker, physical devices, audible output, latency and full playthroughs still need checks. The Android player uses interpreted scripts. The desktop AOT, replay, JSON and MCP tools remain separate.

## ARM comparison

The Android build uses the desktop engine with a different front end. I linked the same NDK engine object files used by the APK into a private headless test for each ARM target. Under QEMU user mode 10.2.1, ARM64 and ARMv7 each matched all 33 [desktop replays](traces.md#verified-observations) across 4,971 steps. The 19 recorded fields include framebuffer CRC, inputs and sound channel IDs. Both builds also matched the in-memory [Disk 5 panel and Disk 10 beam](windows-reference.md) tests. These runs exercise the native code without Android input, compositing or audio output.

An older Android Emulator 32.1.11 running an AArch64 Android 8.0 guest displayed matching startup images on all eleven disks. It also matched the three Disk 5 cards, a cockpit state and the held note region. **The open panel failed the exact comparison on this setup.** In the closest sample, ten red indicator pixels had a blue value of 1 instead of 0. This guest used the API 26 system and kernel with a legacy virtual audio hardware profile and disabled host sound.

A standalone test reproduced the discrepancy without a window, JNI or game files. It compared all 65,536 ordered pairs of system palette colors after the Director `addPin` operation. Across four runs of the same ARM64 executable the older guest produced 24, 34, 39 and 29 wrong results. The other runtime produced zero in each run. The [stage regression](../tests/stage_test.cpp) checks operand order, palette membership and the two panel colors. The observed difference depends on the execution environment. A physical ARM device remains the deciding check. The Windows reference hashes and color rules are unchanged.
