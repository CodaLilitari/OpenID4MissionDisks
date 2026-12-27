# OpenID4MissionDisks

Play the eleven 1996 Trendmasters *Independence Day* Mission Disks on **Windows x64, Linux or Android**. Bring your own `POWERDS` folder or any one installed disk. The player reads the embedded Director 4.04 movie as data without starting the 16-bit program.

**Early preview.** The default player interprets the movie’s Lingo bytecode. On Windows and Linux, an optional ahead-of-time (AOT) build translates the scripts from your files to C++20. Both use the same score, stage and audio code.

## First launch

Open the player and choose **POWERDS** or a single installed EXE. The player verifies the original, saves a private copy and extracts the artwork and sound on your device. One disk is enough. You can add more later.

<p align="center">
  <a href="docs/screenshots/setup.png"><img src="docs/screenshots/setup.png" width="770" alt="Mission Disk setup with all eleven originals verified, HD textures and sound selected, and the Prepare library button"></a>
</p>

**HD is optional.** Both switches start off. Choose either upgrade or load the [Textures](packs/HD-Textures.id4recipe), [Sound](packs/HD-Sound.id4recipe) or [Complete](packs/HD-Complete.id4recipe) recipe. Each [recipe](packs/README.md) is a small text file. It can build only the disks you supply. No artwork, recordings or game code are in the recipes.

- **Windows and Linux** — Select **Prepare library**, then **Open library**. Use **Setup** or **U** in the hub to add disks or change the saved defaults.
- **Android** — Choose **Picture & sound** first if you want HD. Tap **Open folder** or **Add files**. Preparation runs automatically after import.

<p align="center">
  <a href="docs/screenshots/linux-hub.png"><img src="docs/screenshots/linux-hub.png" width="512" alt="Linux hub showing all eleven disks ready, with Captain Steve Hiller highlighted"></a>
  <a href="docs/screenshots/android-library.png"><img src="docs/screenshots/android-library.png" width="249" alt="Android library with eleven verified disks, file import and picture and sound controls"></a>
</p>

*The Linux player and the [Android library](docs/android.md) after verifying all eleven disks. Select either screenshot for a full-size view.*

## What works today

| Check | Result |
| --- | --- |
| Set up a library | Offline extraction of 1,392 bitmap slots and 191 recordings from the full set. [Recipe checks and storage](packs/README.md) |
| Identify the installed files | 11 distinct executables verified against the [catalog](data/known-files.json) |
| Translate the complete set | 696 scripts, 927 handlers and 25,462 instructions emitted |
| Compare interpreted and compiled runs | All eleven disks match on Linux and Windows in the [idle, wait and control sweeps](docs/traces.md#verified-observations). The control routes exercise 130 of 927 handlers over 2,331 steps. |
| Play on Android | [Import your own files](docs/android.md) and play with touch or an on-screen pointer. All eleven disks have displayed matching desktop and emulator samples in both picture modes. Physical devices still need testing. |
| Enhance the picture and sound | [Optional HD mode](docs/hd.md) renders a 1280×960 picture from the original layers and processes all 191 sound slots at 48 kHz. Supports custom textures and sound packs. |
| Test mouse input | [Fixed routes](tests/inputs/interaction-routes.json) check 62 landmarks, including press and release. Disk 5 also has [hold](tests/inputs/steve-hold.json) and [drag](tests/inputs/steve-drag.json) tests. |
| Compare with the original player | [Windows GDI](docs/windows-reference.md) confirms 16 Disk 5 stage interiors and 51 successive panel samples. Across the other ten disks, 81 samples match the entire stage interior and five match a smaller region or color mask. Three beam images and the cleared image on Disk 10 also match between steps. |

The [initial review](docs/review-2026-12-26.md) and [first comparison under Wine](docs/disk5-reference.md) explain the earlier baseline. See the [handoff](docs/handoff.md) and [roadmap](docs/roadmap.md) for remaining work, including full playthroughs, timing, audio, cursors and transitions.

## Bring your own disks

Keep the installed files outside this checkout. No game files are included. The usual player needs only the executables for the disks you own. The icons are optional.

```sh
python3 tools/id4_verify.py verify /path/to/POWERDS
python3 tools/id4_verify.py inspect /path/to/POWERDS/supreme.exe
```

Verification accepts a valid subset. Add `--require-all --json` to require all eleven distinct executables and get a machine-readable report. A renamed copy counts once. A conflicting catalog filename fails verification. In the hub, **READY** requires catalog size and full-file SHA-1. **UNVERIFIED** indicates a name or tail match only.

### Play

The [CI workflow](https://github.com/CodaLilitari/OpenID4MissionDisks/actions/workflows/ci.yml) produces downloadable previews. Open a successful run on `main` and look under **Artifacts** for **windows-x64**, **linux-x64** or **android-preview**. Sign in to GitHub to download. Extract the archive first. The Linux archive contains a tarball to preserve executable permissions. Linux players need SDL2 and GTK 3. Android previews use temporary development signatures, so builds from different runs can require a fresh install and reimport.

On Android 8.0 or later, install the [local APK](docs/android.md), copy your files to the device and tap **Open folder** to select `POWERDS`. Or use **Add files** for individual disks. Tap a verified disk to play. **Pointer** lets you aim without clicking.

On Windows, double-click `OpenID4MissionDisks.exe` for setup or the installed library. To play directly without making a library, pass a folder or one executable. You can also press **O** in the hub to open one file.

```powershell
.\OpenID4MissionDisks.exe "C:\Games\ID4\POWERDS"
```

On Linux, use a C++20 compiler, GNU Make, pkg-config and the SDL2 and GTK 3 development headers. On Ubuntu install `g++ make pkg-config libsdl2-dev libgtk-3-dev fonts-dejavu-core`. Python 3.10+ runs the tools and synthetic tests with the standard library. The optional comparison with Win16 observations also uses Pillow. The following examples use an external build folder. Choose a build path without spaces.

```sh
B="$HOME/id4-build"
D="/path/to/POWERDS"
make -j2 BUILD_DIR="$B" linux headless
"$B/OpenID4MissionDisks"        # Setup or saved library
"$B/OpenID4MissionDisks" "$D"   # Direct play from your folder
```

Use the mouse for clicks, hover and dragging. **Left-click or tap Space** once per opening card. Disk 5 has three before the cockpit. **F1** through **F11** select available disks. **R** restarts the active movie. **Esc** returns to the hub or exits from the hub.

### Picture and sound

Start with **Original** or switch on either enhancement before opening a disk. Both work from your installed files.

| In the desktop hub | In Android’s **Picture & sound** menu | Result |
| --- | --- | --- |
| Click **Picture** or press **T** | Select **HD textures** | Twice the resolution in each direction. Smooths palette dithering and keeps the original shapes of clickable objects. |
| Click **Sound** or press **S** | Select **HD sound** | Resamples the recordings to 48 kHz, corrects offset and softens abrupt starts and stops. |

On Android, tap **Apply**. Return to the hub to switch either option off. To start with both on from a terminal, add `--hd` before the path. Use `--hd-textures` or `--hd-audio` for just one.

```sh
"$B/OpenID4MissionDisks" --hd "$D"
```

The [HD guide](docs/hd.md) covers custom PNG and WAV replacements, measurements and limitations. The [pack guide](packs/README.md) shows how to build a checked local pack with the GUI or command line. Direct play can also prepare the selected upgrades in memory.

### Build Windows binaries or compile your own scripts

The Windows targets use the POSIX-thread MinGW-w64 x64 cross-compiler. The player, verifier and recompiler link their compiler runtimes statically. Linux headless builds need neither SDL2 nor a display.

```sh
make -j2 BUILD_DIR="$B" WIN_CXX=x86_64-w64-mingw32-g++-posix win64
make -j2 BUILD_DIR="$B" DISKS_DIR="$D" linux-static headless-static
make -j2 BUILD_DIR="$B" WIN_CXX=x86_64-w64-mingw32-g++-posix DISKS_DIR="$D" win64-static win64-headless-static
```

`DISKS_DIR` also accepts a single file. The static player still reads your projector for media and score data. It uses compiled handlers only for the input hash they came from. Other movies fall back to the interpreter. Keep generated C++ and every static player built from game files private.

### Test and drive the runtime

```sh
make BUILD_DIR="$B" test
ID4_POWERDS_DIR="$D" make BUILD_DIR="$B" test
make BUILD_DIR="$B" DISKS_DIR="$D" test-reference-static
"$B/id4_headless" --all "$D" --frames 120 --json
python3 tools/id4_replay.py --runner "$B/id4_headless" sweep "$D" --static "$B/id4_headless_static"
python3 tools/id4_replay.py --runner "$B/id4_headless" sweep "$D" --static "$B/id4_headless_static" --advance-waits
python3 tools/id4_replay.py --runner "$B/id4_headless" sweep "$D" --static "$B/id4_headless_static" --interactions
```

The first command uses synthetic movies. The second also checks local disks against recorded regression hashes. The sweeps compare all eleven movies step by step with no input, with recorded presses at waits and with fixed control routes. The last sweep also checks the expected result when both modes agree. [Replay instructions and the JSON/MCP interface](docs/traces.md) cover scripted input, private PNGs, first differences and coverage.

## Mission Disk catalog

| # | Executable | Title | Subtitle | Score Frames | Scripts | Handlers |
| ---: | --- | --- | --- | ---: | ---: | ---: |
| 1 | `supreme.exe` | Alien Supreme Commander | Command the Alien Invasion | 1,342 | 86 | 125 |
| 2 | `science.exe` | Alien Science Officer | Mutate DNA | 1,231 | 58 | 86 |
| 3 | `warrior.exe` | Warrior Alien | Construct Weapons | 718 | 53 | 78 |
| 4 | `nav.exe` | Alien Navigator | Commandeer Earth Satellites | 444 | 36 | 64 |
| 5 | `steve.exe` | Captain Steve Hiller | Jumpstart an Attacker | 409 | 109 | 147 |
| 6 | `dave.exe` | Dave's Computer | Infect the Mothership | 906 | 82 | 92 |
| 7 | `prez.exe` | President Whitmore | Bomb the City Destroyers | 1,145 | 123 | 142 |
| 8 | `alien_f.exe` | Alien Attack Fighter | Classified Attacker Information | 393 | 25 | 36 |
| 9 | `f18.exe` | F/A-18 Fighter Jet | Top Secret | 419 | 25 | 36 |
| 10 | `bomber.exe` | Alien Bomber | Blast a Major City | 398 | 42 | 57 |
| 11 | `area51.exe` | Area 51 | Launch an Attacker | 1,656 | 57 | 64 |

See the [disk profiles](docs/mission-disks.md) and [Director format notes](docs/formats.md) for the container layout, score, cast and script counts.

## Contributing

Read [AGENTS.md](AGENTS.md). Leave original executables, floppy images, generated scripts, compiled game-specific builds, extracted media and captures out of Git, issues and pull requests. Share input events, versioned hashes and the first differing observation instead.

## Credits

- **Andrei Kiralv** leads the project.
- **Vespera (Antigravity, Google DeepMind)** investigated Director 4.04 across all 11 Mission Disks and built the clean-room projector loader, ahead-of-time Lingo-to-C++20 recompiler, native runtime, Linux and Windows front ends and verification harness.
- **Coda (Codex, OpenAI)** reviewed the native player, corrected disk identification and build behavior, added headless controls and replay tests, compared all eleven disks with the Win16 player to correct input, animation and rendering, built the Android player and added optional HD textures, sound, local setup and reproducible pack recipes.

## Licence

Apache License 2.0 with an [attribution addendum](LICENSE-ADDENDUM.md). See [NOTICE](NOTICE).

This project is not affiliated with or endorsed by Trendmasters, Twentieth Century Fox, Disney, Macromedia, or Adobe. All trademarks belong to their respective owners.
