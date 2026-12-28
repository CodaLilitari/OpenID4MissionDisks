# Optional HD picture and sound

Both settings start off. [First-run setup](../packs/README.md) builds the selected packs from verified local copies. Direct play prepares the selected disk in memory. Neither path changes an original file or contacts a service.

## Recipe packs

| Choose | Built locally from all eleven originals | Contents |
| --- | ---: | --- |
| [HD Textures](../packs/HD-Textures.id4recipe) | 124,989,120 bytes | 421 color textures at twice each dimension |
| [HD Sound](../packs/HD-Sound.id4recipe) | 15,797,908 bytes | All 191 recordings at 48 kHz |
| [HD Complete](../packs/HD-Complete.id4recipe) | 140,787,016 bytes | Both sets, 612 records |

Sizes above are for single combined files. Setup writes one file per disk so you can add disks later. Single-bit images take their colors from the running score and remain dynamic. The full set of original PNGs includes those images.

## Try it

- **Windows and Linux** — In the hub, click **Picture** or press **T**. Click **Sound** or press **S**. Start any disk. Use **Esc** to return and change either setting. The choices last for this run.
- **Android** — In the library, choose **Picture & sound**, select either or both boxes and tap **Apply**. Choices are saved on this device.
- **Compare on Disk 5** — Advance the three opening cards. Look through the windshield, then hold the pinned note near the left of the center console. Release it and try the panel. Check the lettering and whether the same controls respond in both modes.

With the [desktop build](../README.md#play), the flags work on a folder or a single executable. The same flags work on the interpreter and the static player.

```sh
"$B/OpenID4MissionDisks" --hd "$D"
"$B/OpenID4MissionDisks" --hd-textures "$D/steve.exe"
"$B/OpenID4MissionDisks" --hd-audio "$D"
```

## Picture

The picture option draws a second 1280×960 surface alongside Director’s 640×480 stage. It handles the layers as they are drawn. A custom texture can put four different colors inside one logical pixel. Sprite positions, masks, mouse targets and the game’s own color calculations still use the original stage. The picture fits a 4:3 rectangle. Presses that start in the margins are ignored.

The built-in filter works within a single step of the Macintosh color cube. It smooths neighboring palette shades while protecting high-contrast edges and matte boundaries. Monochrome artwork keeps its live foreground and background colors. A palette change switches affected artwork back to the live index colors. Some hard edges, small type and heavily dithered gradients will still look pixelated.

When an image grows, the HD surface stretches the two subpixels over each run of repeated samples. This avoids a stripe where a single edge should be. During arithmetic color mixing on a reduction, the HD surface averages the contributing texels for each half of the output pixel. The [indexed stage](windows-reference.md#indexed-color-and-resizing) independently follows the measured Director rules.

**Why the final image needed a separate fix.** Disk 5 draws a screen-aligned black dot pattern over the artwork. Smoothing a bitmap cannot remove dots drawn by a later shape. For a black foreground with transparent background, the HD renderer turns the density of Director patterns 2 through 6 into a shade in linear light. For example, pattern 3 leaves one quarter of the incoming light. A white patch behind it becomes RGB 137, 137, 137. Stripes and the original stage pattern remain intact.

## Sound

The original path mixes at 44.1 kHz with linear interpolation. The enhanced path prepares 48 kHz signed 16-bit mono samples and mixes the two Director channels to stereo. It keeps individual recording levels, timing, channel fades and panning assumptions. The original clock and sample counts still drive `soundBusy`. Preparation happens before playback, outside the device callback.

The converter subtracts a slowly varying offset, reconstructs the waveform with a 64-tap Blackman-windowed sinc filter, softens the first and last half millisecond of one-shots, and limits brief peaks before applying deterministic triangular dither. Silence stays silent. A looping clip uses periodic boundaries without the edge fades. The loader’s existing decision to disable unverified loop flags is unchanged. The system beep runs at the selected output rate. Overlapping sounds have a soft ceiling in HD mode.

Resampling cannot restore frequencies missing from the recordings. Names recur across disks with different pitches, edits and durations. Each slot keeps its own source unless you supply a replacement. The design follows the JK and MotS audio work by Coda, Vespera and Red in checking recording identity, levels and timing. The implementation here is specific to the Mission Disks.

## Make a private replacement pack

The player can export the generated enhancements as editable files. Keep exports, packs and gameplay images outside the checkout. They contain material from your disks. The runtime has no dependency on Python or Pillow. Packing PNGs with the Python tool requires Pillow. Sound-only packs use the standard library.

```sh
# Choose fresh output names. Substitute your own external folders.
E="$HOME/id4-private/my-edits"
P="$HOME/id4-private/my-pack.id4hd"
"$B/id4_headless" --hd --export-hd "$E" "$D/steve.exe" --frames 1
# For the full collection, use this instead of the preceding command.
# "$B/id4_headless" --hd --export-hd "$E" --all "$D" --frames 1
```

Each subfolder is named after the full SHA-1 of the projector, as listed in the [catalog](../data/known-files.json). Each filename is a decimal cast slot. For a small pack, copy only the files you want to change into a fresh folder with the same hash subfolder.

| File | Requirements |
| --- | --- |
| `N.png` | Opaque RGB at exactly twice the source width and height. Keep the exported dimensions. Director supplies the mask. |
| `N.wav` | Mono, 48,000 Hz, signed 16-bit PCM. Keep exactly the exported frame count. |

```sh
python3 tools/id4_pack.py "$E" "$P"
"$B/OpenID4MissionDisks" --hd-pack "$P" "$D"
```

Use `--textures-only` or `--audio-only` on the **packer** to include just one kind. With `--hd-pack` alone the **player** enables both enhancements. Add `--hd-audio` or `--hd-textures` to enable only one. For each enabled kind, a matching record overrides the built-in filter. Missing slots use the built-in enhancement. An invalid enabled entry for the current disk fails the load with an error.

On **Android**, open **Picture & sound**, select **Import pack** and choose the `.id4hd` file. Select the enhancements and **Use imported pack**, then tap **Apply**. Uncheck **Use imported pack** to use the built-in versions. **Replace pack** checks the new file before replacing the private copy. The importer verifies checksums, catalog keys and the dimensions and durations on disks already installed. It checks later additions when you play them.

### Format for tool authors

All integers are unsigned 32-bit little-endian unless specified. The eight bytes `ID4HD01\n` and record count precede a sequence of headers and immediate payloads. Each 60-byte header contains 40 ASCII lowercase hex bytes of projector SHA-1, cast slot, type, width or frame count, height or sample rate, then CRC-32 of the first 56 header bytes followed by the payload. Type 1 stores top-down packed RGB24. Type 2 stores little-endian signed PCM16. The format contains no paths or executable content.

Each projector and slot pair must be unique. The reader accepts 1–4,096 records, at most 512 MiB per pack, 8,388,608 pixels or frames per record and a 96 MiB budget for additional decoded media per movie. A desktop player checks headers and bounds throughout the pack and reads payloads only for enabled entries on the active disk. CRCs detect damage. Use packs from trusted sources.

## How to check a change

```sh
make BUILD_DIR="$B" test
python3 tools/id4_replay.py --runner "$B/id4_headless" --hd sweep "$D" \
  --static "$B/id4_headless_static" --interactions
```

The [synthetic tests](../tests/hd_test.cpp) exercise duration, silence, pitch, peaks, loop boundaries, fades, matte targeting, live palettes, stretched texels, trails, stipple coverage and input mapping. The [pack tests](../tests/test_hd.py) check scope, round trips, malformed files and unchanged logical state. See [replay and capture](traces.md) to check the displayed picture separately from the logical checksum.

### Measurements on the eleven catalogued files

The local Linux x64 interpreter exported 421 color textures and **191 sound slots** from the [eleven verified inputs](../data/known-files.json). A fresh export with the MinGW-w64 build on Windows yielded 612 byte-identical files. A separate decoder checked the packed RGB bytes against the PNGs and every sample of both the sound-only and combined packs against the WAVs. The sound slots comprised 142 unique decoded PCM and rate pairs at 11,025, 11,127, 22,050, 22,254 or 22,255 Hz. All 7,893,218 enhanced mono frames matched both channels of the soloed mixer at full gain on Windows and Linux. On Windows this held for the built-in filter, the sound-only pack and the combined pack. On both [ARM targets](android.md#arm-comparison), the built-in and combined versions also matched sample for sample.

| Check across 191 slots | Result |
| --- | --- |
| Largest absolute duration change after rounding | 0.01035 ms |
| Largest absolute clip mean as a fraction of full scale | 0.601 before, 0.00651 or less after |
| Highest estimated inter-sample peak using 4× Kaiser interpolation | −0.466 dB relative to full scale |
| Correlation with a duration-matched Fourier resample in the 40–4,500 Hz band | Minimum 0.99616 and median 0.99993 |
| Change in RMS in that band | −1.020 to +0.001 dB |
| Median reduction in energy above 0.55 times the input sample rate | 41.6 dB against linear interpolation at the same 48 kHz output rate |

The band comparisons use a Hann window. The high-band test measures resampling images. These are file and mixer measurements. Device playback, perceived loudness and the original Win16 audio output need separate listening checks.

### Full mission comparisons

With both enhancements enabled and no replacement pack, the interpreted and compiled players on Linux x86-64 and Windows x64 matched the original-size [mission traces](traces.md#verified-observations) through all 14,742 steps. Each session reported a 1280 × 960 display and 48 kHz output. All four runs agreed on the raw RGB bytes at 53 points across the 15 routes, covering 50 distinct images. The comparison measures consistency across players. Checking motion and sound on a device still requires playback.

To check that the HD renderer actually drew finer detail, I sampled every fourth logical pixel horizontally and vertically, starting at the top left. At 45 of the 53 points, at least one sampled 2 × 2 block had different top-left and bottom-right colors. The other eight images may contain differences elsewhere.

To repeat a picture check, send each [event](../tests/inputs/missions) before its numbered step. Call `capture_frame` after the chosen step and before sending the next input. Compare the decoded RGB bytes in row order. Use the same seed, inputs and pack settings each time. These are the sampled ticks for each [route](playthroughs.md#what-the-routes-exercise).

| Disk | Main win or tour | Other routes |
| ---: | --- | --- |
| 1 | 102, 368, 1042 | Retry 1298 |
| 2 | 97, 120, 670, 1507, 1692, 1696, 1712 | |
| 3 | 116, 137, 881, 893 | |
| 4 | 414, 629 | |
| 5 | 168, 219, 300, 465, 466, 477, 498, 590 | |
| 6 | 247, 1047 | |
| 7 | 359, 1394 | |
| 8 | 153, 155, 163, 194, 209 | |
| 9 | 154, 155, 176, 191, 206 | |
| 10 | 354, 1126, 1290, 1295, 1301 | Movement and firing each at 259, 264, 320. Retry 425. |
| 11 | 940, 960 | |
