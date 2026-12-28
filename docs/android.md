# OpenID4 Mission Disks on Android

[Download OpenID4 Player v0.4.0 · APK](https://github.com/CodaLilitari/OpenID4MissionDisks/releases/download/v0.4.0/OpenID4MissionDisks-0.4.0-android.apk) for Android 8.0 or newer. The app supports ARM64, 32-bit ARMv7 and x86-64. It runs the same Director interpreter as the desktop player. It includes no game programs, artwork, sounds or translated scripts.

**Updating OpenID4 Player?** Install the new release over the existing app to keep its private library. If Android reports a signing conflict, check the package and certificate before making any changes. Uninstalling erases the private library.

**Already have a development build?** The signed release appears as **OpenID4 Player** (`org.openid4.missiondisks.player`). It can coexist with **OpenID4 Mission Disks** (`org.openid4.missiondisks`). Each app keeps a separate private library. Select your own originals once in the release. You can keep your existing installation.

## Add your disks

1. Copy your own installed `POWERDS` folder to the device. One disk is enough. To start with Disk 5, copy just `steve.exe`. Keep the original installation.
2. Launch **OpenID4 Player**. Optional upgrades appear under **Picture & sound**. Choose them before importing to build them during setup. Tap **Open folder** and select the folder containing the executables. The player looks for [catalog names](../data/known-files.json) directly inside it, ignoring letter case. It skips subfolders.
3. If your provider blocks folder selection, tap **Add files** and select individual executables. This also works for renamed copies. A valid import leaves the original alone and enables **PLAY** on the matching card.

<p align="center">
  <a href="screenshots/android-setup.png"><img src="screenshots/android-setup.png" width="285" alt="First launch with optional upgrades and controls to select a folder or individual files"></a>
  <a href="screenshots/android-library.png"><img src="screenshots/android-library.png" width="285" alt="Android library after importing all eleven disks, showing the first five Play buttons"></a>
</p>

The [Android document picker](https://developer.android.com/guide/topics/providers/document-provider) gives the player read access to your selection. The APK requests no network or broad storage permission. It reads each file as data and checks size and SHA-256 before replacing a private copy. A failed import leaves the previous copy intact. Files are checked again at launch. The native loader verifies the movie identity against the selected disk before playback. The player never runs the Windows executable.

After selection the player verifies each private copy, extracts the original bitmaps and sound, then builds the selected HD media. The progress line shows the current disk. All eleven projector copies use 19.3 MB, with about 94 MB for the decoded originals and 141 MB for both HD upgrades. Allow at least 300 MB free for a full first install. Keeping additional profiles or a custom pack uses more space. Clearing app data or uninstalling removes the private library. Keep your own originals. Progress in a mission stays in memory.

For updates, use the [project releases](https://github.com/CodaLilitari/OpenID4MissionDisks/releases). The [CI previews](https://github.com/CodaLilitari/OpenID4MissionDisks/actions/workflows/ci.yml) use a new development signing key on each build.

## Picture and sound

Tap **Picture & sound** in the library. Turn on **HD textures** for a 1280×960 stage, **HD sound** for 48 kHz playback or both. Tap **Apply** before opening a disk. Both start off. The two settings persist between launches. A short pause on opening a disk is normal while the player prepares the assets. On smaller displays the picture scales to fit, with the original touch and pointer positions.

**Import pack** also accepts an official [HD recipe](../packs/README.md). **Replace pack** can select a recipe while keeping your existing custom file. A recipe selects its own picture and sound settings and disables the custom pack. If there are already disks in your library, the player prepares them immediately. Otherwise it waits for the originals. Importing again repairs missing extractions. If setup runs out of storage after verification, the player can still use the verified copy and prepare the effects in memory.

A [private replacement pack](hd.md#make-a-private-replacement-pack) is optional. Choose **Import pack**, select one `.id4hd` file, then choose **Use imported pack** and the picture or sound setting you want. **Replace pack** validates the new file before replacing the app’s copy. Allow room for both copies during import. To revert, uncheck **Use imported pack** or clear the two HD options. The built-in enhancements require no pack and no network access.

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

The first target uses a Linux JVM with JNI checking and synthetic input. It needs no Android SDK. For a private run, repeat with `ID4_POWERDS_DIR=/path/to/POWERDS` in the environment. This checks available catalog files, startup, shutdown and HD setup. With Disk 5 it also checks the cockpit. With Disks 8 and 9 it opens the viewer directly, holds the down arrow across two [observed orientations](playthroughs.md#what-the-original-players-showed) and checks that the last view remains on screen after release. The test uses the Linux build of the bridge. It cannot exercise the Android window or audio device.

The second target uses the SDK and NDK directly. It builds the three shared libraries with [16 KB load alignment](https://developer.android.com/guide/practices/page-sizes), packages only the allowed files, then checks the signature, archive contents and ZIP alignment. The output is `$B/android/OpenID4MissionDisks.apk`. The external `local-debug.jks` is a **development key** with standard debug credentials. Keep it private and reuse that build directory for upgrades. A build signed with another key cannot replace this installation directly. Never publish this key or sign a release with it.

### Packaging a release

Use `python3 -B tools/id4_android.py --out "$B/android-release" --unsigned-release` to produce `OpenID4MissionDisks-unsigned.apk` for offline signing. This path uses the public application ID and never reads the development keystore. The Java and native player code are shared. For every update increase the version code in the source manifest and set the release version name in the packaging script. Verify the final APK with `apksigner verify --verbose --print-certs` before distribution. See [Android app signing](https://developer.android.com/studio/publish/app-signing).

## Checks and limits

I tested the 0.2 local APK on an isolated Android 11 x86-64 emulator with host audio disabled. I installed the same APK three times, selecting x86-64, ARM64 and ARMv7 in turn. Each installation matched the expected APK and native library hashes. The ARM runs used Android’s `libndk_translation`. They exercise the packaged ARM libraries on an x86-64 guest.

All three runs covered mixed good and bad files, folder import, rechecking the eleven files, touch, pointer, rotation and interruption during a hold. Each disk displayed a stage image matching a Windows desktop sample at both resolutions. The comparison uses the bitmap interior, including a two-pixel inset at 2×, before Android adds the pointer or scales the screen.

On Disk 5 the HD test checked the three cards, cockpit, held note, drag, release and open panel. A small custom pack changed the selected artwork. Two failed replacements, one with a checksum error and one with a wrong size, left the working copy intact. Picture only, sound only, both and the return to original settings passed.

The x86-64 run also imported the complete pack of 421 textures and 191 sounds. The stored pack matched the input hash. All eleven disks produced matching desktop samples with the pack enabled. The emulator logged successful AAudio starts for all 53 requested stereo streams at 48 kHz and 52 at 44.1 kHz across the test runs. A successful start does not establish output quality.

In an earlier test on an isolated Android 10 x86-64 emulator, an instrumentation test supplied content URIs from a local test provider at the picker result boundary. It covered mixed good and bad files, the folder import, rejection of unknown data and rechecking all eleven private copies. Each disk displayed a stage bitmap whose RGB interior matched a sample from the Windows desktop player. This comparison excludes the one-pixel border and the Android cursor overlay.

On Disk 5 that earlier test dispatched touch events through the stage view. The three card interiors, cockpit, held note region and open panel agreed with the [original-player samples](windows-reference.md). Tests covered rotation, restart, a cancelled switch press, pointer hover, hold and drag, and backgrounding during a hold. The emulator reported successful [AAudio](https://developer.android.com/ndk/guides/audio/aaudio/aaudio) stream starts with host sound disabled.

The actual system picker, physical devices, audible output, latency and full playthroughs still need checks. The Android player uses interpreted scripts. The desktop AOT, replay, JSON and MCP tools remain separate.

## ARM comparison

The Android build uses the desktop engine with a different front end. I linked the same NDK engine object files used by the APK into a private headless test for each ARM target. Under QEMU user mode 10.2.1, ARM64 and ARMv7 each matched all 33 [desktop replays](traces.md#verified-observations) across 4,971 steps with HD off and again with HD on. For each target and setting, 20 complete PNGs from those routes matched the corresponding desktop images byte for byte. The 19 recorded fields include framebuffer CRC, inputs and sound channel IDs. Both ARM targets also reproduced all 7,893,218 enhanced mono frames in each mixer channel when each sound played alone, for the built-in filter and the full pack. Both builds matched the in-memory [Disk 5 panel and Disk 10 beam](windows-reference.md) tests. These runs exercise the native code without Android input, compositing or audio output.

Before the [indexed color corrections](windows-reference.md#indexed-color-and-resizing), Android Emulator 32.1.11 running an AArch64 Android 8.0 guest displayed matching startup images on all eleven disks. It also matched the three Disk 5 cards, a cockpit state and the held note region. **The open panel failed the exact comparison on this setup.** In the closest sample, ten red indicator pixels had a blue value of 1 instead of 0. This guest used the API 26 system and kernel with a legacy virtual audio hardware profile and disabled host sound.

A standalone test reproduced the discrepancy without a window, JNI or game files. It compared all 65,536 ordered pairs of system palette colors after the Director `addPin` operation. Across four runs of the same ARM64 executable the older guest produced 24, 34, 39 and 29 wrong results. The other runtime produced zero in each run. The [stage regression](../tests/stage_test.cpp) checks operand order, palette membership and the two panel colors. The observed difference depends on the execution environment. A physical ARM device remains the deciding check. The Android 11 and QEMU comparisons above use the current color rules. The older Android 8.0 guest has not been retested with this build.
