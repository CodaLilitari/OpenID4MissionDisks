# OpenID4MissionDisks

A clean-room **Macromedia Director 4.04 (`0x045d`) static recompiler and native Linux/Windows runtime** for all **11 Trendmasters *Independence Day* (ID4) Mission Disks (1996)**.

> [!IMPORTANT]
> **Binary forensics finding:** Every one of the 11 Trendmasters 3.5" floppy Mission Disks installs a standalone 16-bit Windows 3.1 **Macromedia Director 4.04 projector** (`640×480`, 8-bit palettized, `1.66–1.84 MB`), with zero external DLLs, zero XObjects, and zero QuickTime dependencies. Across all 11 Mission Disks combined there are **696 Lingo scripts, 927 handlers, 25,462 Lingo instructions, 9,061 score frames, 1,397 bitmaps, 191 PCM sounds, and 94 film loops** — all lifted ahead of time to native C++20 by `id4_recomp`.

## All 11 Supported Mission Disks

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

## Quick Start

### 1. Verify your own Mission Disk `.EXE` files

```sh
python3 tools/id4_verify.py verify /path/to/POWERDS
python3 tools/id4_verify.py inspect /path/to/POWERDS/supreme.exe
```

### 2. Build the recompiler and BYOA players (Linux SDL2 + standalone Windows x64)

Requires `g++` (C++20), `sdl2` (`libsdl2-dev`) for Linux, and optionally `x86_64-w64-mingw32-g++` for cross-compiling standalone zero-DLL Windows x64 binaries:

```sh
# Build Linux recompiler, headless runner, and SDL2 player
make build/id4_recomp build/id4_headless linux

# Or build everything including standalone Windows x64 binaries
make all

# Launch the 11-disk hub on Linux
./build/OpenID4MissionDisks /path/to/POWERDS

# Or launch a single disk directly
./build/OpenID4MissionDisks /path/to/POWERDS/supreme.exe
```

### 3. True Ahead-Of-Time Static Recompilation (all 11 disks -> native C++20)

Lifts all **696 scripts / 927 handlers / 25,462 Lingo instructions** from your own `POWERDS/` directory into native C++20 (`build/generated/recomp_scripts.cpp`, `.gitignore`d) and compiles them directly into the executable:

```sh
# Linux native SDL2 statically-recompiled build
make linux-static DISKS_DIR=/path/to/POWERDS
./build/OpenID4MissionDisks-static /path/to/POWERDS

# Windows x64 standalone statically-recompiled build
make win64-static DISKS_DIR=/path/to/POWERDS

# Headless verification across all 11 statically-recompiled disks (optional PNG dumps)
make headless-static DISKS_DIR=/path/to/POWERDS
./build/id4_headless_static --all /path/to/POWERDS --frames 90 --out-dir /tmp/id4-shots
```

### 4. Run Tests

```sh
make test
# Optional: verify against your local POWERDS directory
ID4_POWERDS_DIR=/path/to/POWERDS make test
```

## Controls

- **Mouse:** Full point-and-click, drag (`moveableSprite` + `constraint`), double-click, and hover (`rollOver`).
- **`Esc`:** Return to the 11-disk launcher hub (or quit from hub).
- **`F1`–`F11`:** Jump directly to Mission Disk 1–11 from the hub or in-game.
- **`R`:** Restart the active Mission Disk from frame 1.
- **`O` (Windows):** Open a `.EXE` file via the native Windows file picker.

## What Is Here

- [docs/formats.md](docs/formats.md): Byte-level specification of the Director 4.04 (`0x045d`) Win16 projector container, `VWCF`, `BITD`, `SCVW`, `STXT`, `snd `, `VWSC`, and 6-byte-slot Lingo bytecode.
- [docs/mission-disks.md](docs/mission-disks.md): Complete technical profile of all 11 Mission Disks.
- [data/known-files.json](data/known-files.json): Verified sizes, SHA-256, SHA-1, and ScummVM tail-5k MD5 hashes for all 11 retail executables and 3 icons.
- [src/extract/](src/extract/): Zero-dependency Director 4.04 Win16 projector & MV93 binary loader.
- [src/recomp/](src/recomp/): Ahead-of-time Director 4.04 Lingo-to-C++20 static recompiler (`id4_recomp`).
- [src/runtime/](src/runtime/): Director 4.04 stage renderer (`640×480`, 1/8-bit `BITD`, flood-fill matte + all 13 inks, `SCVW` film loops, shapes, `STXT` fields), 2-channel PCM audio mixer, and Lingo runtime.
- [src/platform/](src/platform/): Native Linux SDL2 player, standalone Windows x64 Win32 player, and headless verification runner.
- [tools/id4_verify.py](tools/id4_verify.py) & [tests/test_d4_loader.py](tests/test_d4_loader.py): Zero-dependency Python verifier and synthetic clean-room test suite.

## No Game Files

This repository contains **no copyrighted game binaries**, no floppy images, no extracted bitmaps or audio, and no generated Lingo C++ output. Bring your own installed Trendmasters ID4 Mission Disk `.EXE` files. Please do not upload copyrighted assets to issues or pull requests.

## Credits

- **Andrei Kiralv**: project lead
- **Vespera (Antigravity, Google DeepMind)**: Director 4.04 binary forensics across all 11 Mission Disks, clean-room projector loader, ahead-of-time Lingo-to-C++20 static recompiler, native runtime and Linux/Windows front-ends, and verification harness

## Licence

Apache License 2.0 with an [attribution addendum](LICENSE-ADDENDUM.md). See [NOTICE](NOTICE).

This project is not affiliated with or endorsed by Trendmasters, Twentieth Century Fox, Disney, Macromedia, or Adobe. All trademarks belong to their respective owners.
