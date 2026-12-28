# Mission Disk HD packs

Bring the **installed EXE** for any disk you own, or your `POWERDS` folder. One disk is enough. The recipes work offline on Windows, Linux and Android. They contain transform names, sizes, disk fingerprints and output checks. Artwork, recordings and scripts come from your files.

[All three recipes · ZIP](https://github.com/CodaLilitari/OpenID4MissionDisks/releases/download/v0.4.0/OpenID4MissionDisks-0.4.0-HD-recipes.zip) · [Complete](https://github.com/CodaLilitari/OpenID4MissionDisks/releases/download/v0.4.0/HD-Complete.id4recipe) · [Textures](https://github.com/CodaLilitari/OpenID4MissionDisks/releases/download/v0.4.0/HD-Textures.id4recipe) · [Sound](https://github.com/CodaLilitari/OpenID4MissionDisks/releases/download/v0.4.0/HD-Sound.id4recipe) · [Release checksums](https://github.com/CodaLilitari/OpenID4MissionDisks/releases/download/v0.4.0/SHA256SUMS)

| Recipe | Picture | Sound |
| --- | --- | --- |
| [HD Complete](HD-Complete.id4recipe) | 2× | 48 kHz |
| [HD Textures](HD-Textures.id4recipe) | 2× | Original |
| [HD Sound](HD-Sound.id4recipe) | Original | 48 kHz |

## Use the setup screen

[![Linux setup with eleven disks verified and the HD Complete recipe loaded](../docs/screenshots/setup.png)](../docs/screenshots/setup.png)

1. Open **OpenID4MissionDisks**. On desktop, choose **Setup** or press **U** if the library is already open.
2. Choose **HD textures**, **HD sound**, both or neither. The switches use the built-in versions of these recipes. You can also drop one `.id4recipe` onto the setup window, open it with **Choose files** or pass it to the player. You can change its choices before preparing the library.
3. Drag in a folder or individual files, click **Choose folder** or **Choose files**, or paste a single path with **Ctrl+V**. A folder scan checks the EXEs directly inside. Select a renamed file individually. The numbered lights show verified disks. New selections add to the set. A duplicate counts once.
4. Select **Prepare library**. After verification and extraction, select **Open library**. Future launches use the saved disks and choices. **T** and **S** in the hub change only the current session.

On desktop, **F** opens the folder chooser, **O** opens the file chooser and **T** or **S** toggles the corresponding upgrade. Use **Tab** or **Shift+Tab** and **Enter** to activate a focused control. **Esc** stops preparation at the next safe step or closes setup. Completed disks remain installed.

On [Android](../docs/android.md), choose **Picture & sound** and tap **Apply**, or use **Import pack** to select a recipe. **Open folder** or **Add files** verifies your originals and starts preparation. The app can also apply a recipe to previously verified disks.

Raw floppy images and installers need to be unpacked to the installed projectors first. The player never executes the old EXEs. A recipe, a generated pack or a folder full of extracted assets cannot stand in for the matching game file.

## Where the files go

| System | Private library |
| --- | --- |
| Windows | `%LOCALAPPDATA%\OpenID4MissionDisks` |
| Linux | `$XDG_DATA_HOME/OpenID4MissionDisks` or `~/.local/share/OpenID4MissionDisks` |
| Android | App-private no-backup storage |

To choose a different desktop location, set `ID4_LIBRARY` to an absolute path **outside the source folder** before starting the player. Keep the same setting for later launches. Allow 300 MB for all eleven disks with both upgrades. Extra profiles and custom packs take additional space.

| Subfolder | What is saved |
| --- | --- |
| `disks/` | Verified projector copies. These supply the score, scripts and original media. |
| `originals/<sha1>/` | Decoded bitmap slots as PNG and mono recordings as 16-bit PCM WAV at their source rates. The full set has 1,392 PNGs and 191 WAVs. |
| `packs/` | One checked `.id4hd` per original fingerprint and chosen profile. The full HD set includes 421 color textures and 191 sound slots. |

Original PNGs use the movie's default palette, with black and white for one-bit masks. The live stage can change palettes, recolor masks and apply ink effects. For replacements, follow the [custom pack guide](../docs/hd.md#make-a-private-replacement-pack). Editing extracted originals alone does not change playback.

Setup can repair missing extractions and rebuild damaged generated packs. It preserves existing PNGs and WAVs. An installed desktop projector that conflicts with the catalog stops setup for that disk. Move that conflicting copy aside and select a verified original again. For a missing or damaged generated pack, normal playback can still prepare the selected upgrades in memory. An explicitly selected custom pack takes priority and is validated separately.

Keep the whole library, custom packs made from licensed media and any game-specific compiled build private. Share these small text recipes or your own independent work.

## Command line

From a desktop distribution folder, use these commands with your own paths. On Windows use `.\OpenID4MissionDisks.exe` and `.\id4_headless.exe`.

```sh
# Preselect a recipe and folder in the GUI.
./OpenID4MissionDisks --setup --recipe packs/HD-Complete.id4recipe "/games/POWERDS"

# Prepare a library without a display. Omit the final argument for original mode.
export ID4_LIBRARY="$HOME/Games/ID4-library"
./id4_headless --install "/games/POWERDS" "$ID4_LIBRARY" packs/HD-Sound.id4recipe
./OpenID4MissionDisks

# Make a standalone private pack. Choose a new file in a writable directory.
./id4_headless --build-pack packs/HD-Complete.id4recipe "/games/POWERDS" "$HOME/ID4.id4hd"
./OpenID4MissionDisks --hd --hd-pack "$HOME/ID4.id4hd" "/games/POWERDS"
```

A direct path without `--setup` bypasses the library. It works for a single disk or a folder. With a textures-only or sound-only standalone pack, explicitly pass `--hd-textures` or `--hd-audio` to leave the other setting off. A bare `--hd-pack` enables both and computes missing slots in memory.

## Verify a rebuild

`id4_headless --print-recipe complete` prints the built-in definition. Other names are `textures` and `sound`. A supplied recipe must match a supported definition, allowing line-ending differences. It cannot instruct the program to open a path, execute a command or fetch content. Setup matches the full input size and SHA-1 against the [catalog](../data/known-files.json). Android also verifies SHA-256 during import. The writer checks the record count, byte length and CRC-32 for each disk and reads the finished pack back before installing it.

For all eleven catalog originals, the single-file `--build-pack` outputs on Linux and Windows have these SHA-256 checksums. Partial sets and per-disk files have different hashes.

| Recipe | Bytes | SHA-256 |
| --- | ---: | --- |
| Textures | 124,989,120 | `45858257e3e3a0f8988af395b37e80cce2cf0a15e65a516ca9a960f4ed742513` |
| Sound | 15,797,908 | `824e499150c66d4831bb8f40f2febc881a25727b5670d19b03cb822f4214b933` |
| Complete | 140,787,016 | `47b5cf8ab86af483032896f727c917d490974809440b7aecb67e2c06e831c014` |
