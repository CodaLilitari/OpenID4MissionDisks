# Windows playback comparison

The original Windows player settles three questions from the [Wine comparison at `fdfe016`](disk5-reference.md). The six ovals belong at their score positions. The open panel changes from dark to a lit indicator that alternates amber and red. Matching the motion does not establish the original wall-clock speed.

## How the reference was made

On 26 December 2026, each [cataloged projector](../data/known-files.json) was checked by size and file hash, then run from a private copy. Disk 5 was the same 1,797,301-byte `steve.exe` used for the Wine run, SHA-256 `2ce7b5aba04e5a77a2ff2c4d8229019dfce6b733b4f4af4b29f462c5c5e097bf`.

- The second display path was 32-bit Windows GDI under Windows 11 x64 build 26300. [OTVDM build 2716](https://github.com/otya128/winevdm/tree/e5190eb915d3278f934974660b0afe1aa6498342) hosted the Win16 player on a separate desktop in a temporary AppContainer with no network capability. The build archive had SHA-256 `e1d9ebddbfb3de346d67b3f270d6f6a5931266ca9e1bb9c13adc757a2dacd79e`. OTVDM uses Wine-derived code. Its Windows presentation path is independent of the earlier Wine/X11 display. Neither run establishes behavior on 1996 hardware.
- The DPI-unaware client saw 1280 × 720 logical pixels on a 3840 × 2160 display. The stage was 640 × 480 at (320, 120). A private harness verified the child process and player window class and sampled the client with `PrintWindow` flags 3. It read the centered stage as top-down RGB and ignored alpha. The outer pixel varied even within a run. “Interior” below always means [1, 639) × [1, 479), or 304,964 pixels.
- Posted clicks in the stock host advanced the opening cards. Controls also poll the pointer. For the interactive run, a test build of OTVDM's USER component supplied the same stage position and left-button state to the Win16 cursor and key-state queries as to the posted events. Projector bytes and the display implementation were unchanged. This tests scripted input, with no physical pointer or audio measurement.
- Match visible landmarks and input order before comparing pixels. A projector can display the same score position repeatedly or draw many times before returning from a single click. Original capture times, native ticks and Director score frames each have a different meaning. Some runs reported OTVDM system-level or allocation diagnostics. No cause was assigned to the remaining discrepancies.

Only events, counts, rectangles and digests are in the repository. The [tests](../tests/test_disk5_reference.py) compare row-major RGB bytes, without padding, against the [Windows observations](../tests/inputs/steve-windows.json). All rectangle ends are exclusive.

## Disk 5

| Landmark in the [cockpit route](../tests/inputs/steve-cockpit.json) | Native tick | Independent observation |
| --- | --- | --- |
| Three separate cards | 15, 27, 39 | All three interiors agree. Each card needs a new press. |
| Ready cockpit | 66–69 and later samples | Four distinct interior images agree, including the two animated controls and the six white ovals. The reflected positions seen on Wine were absent. |
| Lamp at (582, 63) | Releases 123 and 137 | No lasting change in [568, 595) × [37, 81). The native player reports sound cast 100. |
| Hold note at (185, 241) | 150 | The held interior agrees. The note covers 29,219 changed pixels. Release restores the underlying area. Moving off the note keeps it visible until release in both native players. |
| Green control at (237, 357) | Down 164, release 165 | Opening changes 20,478 pixels in the earlier Wine mask. Eight lit-panel interior images agree with Windows across the two controls and two indicator states. |

These are **16 distinct exact interior matches** across the selected states. A correctly drawn note can coincide with a different phase of the lights. Check the note rectangle separately for a hold or drag. No reason was found to reflect the ovals or hide the indicator.

### Motion and timing

In the Windows run the three advancing presses arrived at 5,314, 10,206 and 14,811 ms. The two lamp presses arrived at 22,414 and 24,547 ms. The note was held from 26,847 to 28,281 ms. The green control went down at 30,232 ms and up at 31,407 ms. Times use the observation harness clock.

The native release handler made 82 scripted redraws. **All 51 consecutive Windows panel samples** from the first moving image through the first amber image matched unique native redraws in increasing order. The comparison uses [397, 639) × [371, 479). The 31 intervening native redraws were not sampled individually by Windows. The [in-memory stage test](../tests/stage_test.cpp) retains the observed indices and checks the concatenated RGB bytes. Its shorter route skips the unrelated lamp and note, including one tick spent inside the note handler. The full route checks the next score steps.

| Event after green release | Windows observation | Native correspondence |
| --- | ---: | --- |
| First sampled motion | +141 ms | Redraw 1 |
| First full panel, dark indicator | +5,941 ms | Redraw 81 |
| Amber | +6,074 ms | Redraw 82 in the fixed route |
| Red | +6,094 ms | Next score step in the fixed route |

The two lit states differ at exactly 105 pixels inside [585, 595) × [416, 430). Timing the press one score step later changes which lit state appears first. The regression checks both the order for this particular route and the alternating colors.

The native player now reuses unchanged lower layers within repeated script updates. It still presents every update. Ordinary rendering, trails, resetting the stage and changes to the background, palette or field text prevent stale reuse. A forced full redraw gave the same framebuffer checksums throughout the 82 updates. In local Linux measurements the renderer work fell from about 169 to 15 ms. SDL software presentation reached the panel in roughly 135–168 ms across both modes, versus 354–385 ms previously. Instrumented Windows x64 clients built with MSVC took about 35–45 ms to reach redraw 82 across three trials per mode. These measurements include different amounts of presentation work.

A follow-up on the same 82-redraw sequence measured 68.23 ms in the Windows interpreter and 58.68 ms in the compiled client. A separate Linux software-display check first sampled the open panel after 285.6 and 53.0 ms respectively. Both Linux runs found the same panel interior. These single observations mix redraw time, scheduling and capture latency. They do not establish a speed ratio between modes.

Wine/X11 showed the panel at roughly +80 ms. Windows client sampling and emulation were much slower. Neither establishes a portable delay. To distinguish player speed from observation overhead, repeat on a period Windows system or a full-system VM using guest-side timestamps and a second pass with sparse external capture. Measure the first motion and the first fully open panel separately.

In three more runs with the same projector, the first amber image was observed at +4,966 ms, +2,525 ms and +1,771 ms from release. The first of those runs also matched redraw 81 at +4,566 ms. The variation across hosts and sampling schedules makes a fixed artificial stall inappropriate. A sparse capture from a full-system Windows guest would help separate the original cadence from time spent drawing under emulation.

### Collapsed text field

The [longer Disk 5 run](playthroughs.md#what-the-original-players-showed) exposed a difference in the result screen. At tick 498, comparing against 122,066 ms left 12 extra black pixels in the native image inside `[68,247,83,254)`. Channel 17 puts a populated text field at (64, 245) and gives it a width of one and a height of zero. The renderer substituted a height from the text member and treated zero usable width as unrestricted.

Keeping the field contents but skipping the draw when either dimension is empty restored the underlying pixels. The [stage test](../tests/stage_test.cpp) checks both dimensions in the original and HD buffers. The [Windows samples](../tests/inputs/mission-windows.json) check 16 newly matching full interiors from ticks 300 through 498, including four different views of the result. The same result image recurs at ticks 465 and 498. It cannot establish a unique time offset.

### Window checks

The Windows x64 test client posted input to its own window on a private desktop with audio disabled. Nine client readbacks per run matched the native interior. It checked Space, clicks, a drag, a failed load preserving the active movie and pixels, restart, all eleven function-key switches and return to the hub. The message loop can process a release while the press handler is still active. A first test sampled the note before it cleared. A short-delay repeat caught the release inside the nested pump in both modes. Waiting for the handler to return gave a clear note area and 82 redraws within the subsequent green release. The native file picker, hardware inputs and audible output still need separate checks.

## Other disks

The [input routes](../tests/inputs/interaction-routes.json) check the local score, clicked channel, selected sound IDs and frame checksums. The [Windows samples](../tests/inputs/interactions-windows.json) compare **86 native steps** on the ten other disks against original-player captures. The full interior agrees at 81. At the other five only the specified area or color mask agrees. A step with multiple checks counts once. The separate Disk 10 beam test runs between steps. This table describes the original short-route checks. The [longer playthroughs](playthroughs.md) add more samples, including complete interior matches for Disk 2 at ticks 120 and 183 and Disk 3 at tick 116.

| Disk | Control and native press tick | Matching native sample ticks | Limited checks and differing pixels across the interior |
| --- | --- | --- | --- |
| 1 `supreme` | Moving red target, 123 | 165, 169, 170, 171, 178, 180, 198 and 201 | Right half only at 102 and 229. The earlier comparison had 1,501 and 2,399 differences. See the radar correction below. |
| 2 `science` | (308, 379), 123 | Every step from 123 through 146 | The previous pairings at 120 and 182 differed by 6,093 and 11,766 pixels. See the new title comparison below. |
| 3 `warrior` | (344, 251), 133 | 137, 143 and 149 | Two green intensity masks at 116. The initial pairing differed by 254 pixels. The longer run matches at 116. |
| 4 `nav` | (318, 237), 63 | 60 and 66 | None |
| 6 `dave` | (261, 301), 163 | 135, 167, 169, 172, 217 and 219 | None |
| 7 `prez` | (340, 420), 199 | 15, 73, 76, 79, 82, 85, 157, 196, 264 and 265 | None |
| 8 `alien_f` | (606, 179), 55, then (572, 209), 94 | 52, 54, 59, 62, 65, 68, 93, 94 and 95 | None |
| 9 `f18` | Same two controls | 52, 54, 60, 63, 65, 74, 90, 92, 94 and 95 | None |
| 10 `bomber` | (399, 85), 260 | 259, 260, 262, 264, 265, 268 and 270 | None |
| 11 `area51` | (238, 467), 133 | 130 and 164, after the lights settle | None |

The older comparisons in `samples` remain independent of the added full-image checks in `interior`. Each new entry includes the Windows capture time in milliseconds. The latter hashes use the same interior crop and RGB byte order as Disk 5. Times identify recorded images. They do not prescribe a frame rate or a unique offset.

- Disk 1’s moving marker appeared at (109, 180) on Windows, (55, 213) in Wine and (130, 117) in the fixed native run. Compare it in local coordinates. Restoring a missing animation changed the light on channel 42. The previous right-side digest from 13,461 ms is preserved at tick 170, where the entire interior agrees. The right half at 229 agrees with 15,728 ms. The left half is at a different phase. With the oval correction, comparing tick 102 against 2,711 ms leaves 1,008 differences within the two marker positions.
- Disk 2’s 24 consecutive full matches are **24 distinct images**, from 16,647 to 20,095 ms. The older title comparison at tick 182 uses a region also seen at tick 131. It cannot establish the phase of the lower animation.
- Disk 3 retains both green intensity masks at 137 even though the complete interior now agrees. Both Disk 11 samples also retain their right-side checks. The clock, exit behavior and other untested scenes remain independent questions.
- The Windows Disk 10 press was triggered by the leading aircraft near (360, 72). The full image at tick 260 agrees with 53,466 ms. The ship strip also agrees at 53,484 ms, when 685 other pixels have moved. Removing the press still moves the ship with the pointer. The [synchronous redraws](#disk-10-beam) distinguish the hit.
- Disks 8 and 9 share input and several images. They have different projector hashes and are exercised separately.

### Oval boundaries and film loops

The Windows calibration renders solid and patterned geometric primitives on a uniform background. The measurements are independent of the mission artwork. A 181 × 176 solid oval covers 24,776 pixels. Its right and left insets differ on some rows. On the smaller ovals the left and right agree, but the upper and lower arcs differ. The renderer uses the measured scanline insets at these sizes. Uncalibrated filled ovals without outlines use pixel centers in a box one pixel smaller along each axis. In a separate grid this reduced the error for all 20 tested sizes. The 9 × 9 circle now agrees exactly. The 12 × 11 ellipse still differs by two pixels in solid ink.

- In the 28 × 27 dial test, the outer oval and its two successive one-pixel insets cover 552, 476 and 398 pixels. The inverse-transparent fill paints only the gaps in the pattern inside the outline. With subtraction the inner stroke can pass over an already painted stripe. Moving the origin one column changes the number of twice-painted pixels from 44 to 34. The tests cover both phases with the same insets and include a rectangular control.
- At Disk 3 tick 116 the earlier comparison against 40,975 ms left 254 differing pixels. The small oval correction removed two. The other 252 belonged to three blinking lights. Comparing the corresponding phase at 29,522 ms in the full run gives a complete match.
- Pattern 7 paints odd stage columns. The Disk 3 comparison at tick 881 went from 461 differing pixels to zero. The same striped region agrees at three earlier stages of the puzzle.
- On Disk 1 the measured oval changes 57 pixels along the radar edge. Each agrees with the original while the 722-pixel red marker moves independently. The four radar bands at tick 102 exclude the moving target.
- A film loop can place a scaled bitmap one row past its declared bounds. At Disk 2 tick 1696 the two pointers contributed seven excess green pixels on row 26. Clipping the destination at the loop edge preserves the scale and source origin. This also removes 27 stray pixels at Disk 5 tick 219 and 41 at tick 590. The paired samples use the full stage interior. The bitmap test includes all four edges, parent scaling and the HD surface.

### Disk 7 display and cursor

In both the ready and selected scenes, 333 differing pixels came from a background-transparent, unoutlined rounded rectangle. A one-pixel cursor accounted for the other two. The player drew the cursor between the extreme corners, losing its first pixel and extending past both edges. Thin horizontal and vertical lines now fill the corresponding one-pixel strip. A line whose foreground is its own transparent background disappears. On Disk 1 this also removed 121 white pixels over the scene at tick 229.

The measured fill leaves the last row and column untouched. The upper and lower arcs have different scanline insets. Both a 261 × 174 display with pattern 2 and a blinking 68 × 27 control with pattern 3 constrain those insets. They agree across the selected images, including six lit states with 1,275 red pixels. The rule applies to fills large enough for both arcs. Very small shapes and outlines still need independent checks.

The Windows control press was at 28,399 ms and release at 28,932 ms. The six early interior samples precede the control. The next two at 18,282 and 26,618 ms correspond to ticks 157 and 196. The last two at 33,882 and 33,948 ms correspond to ticks 264 and 265. These are matches of image content and event phase. Repeated images do not identify a unique clock offset.

### Disk 10 beam

The original Windows run pressed (399, 85) at 51,051 ms and released at 51,765 ms. Samples at 51,433, 52,199 and 52,649 ms agree on a two-color mask in [308, 328) × [73, 314). It contains 1,655 yellow pixels (255, 204, 0) and 465 cream pixels (255, 255, 204). Both colors were absent at 53,099 ms.

The native route advances the four cards at ticks 10, 20, 30 and 40. At score position 206 it moves to the same point and presses just before tick 260. The first of six synchronous redraws shows the cream pixels. Redraws 2–4 match all three lit Windows interiors in order, including the moving aircraft. The two cleared redraws match the 53,099 ms interior. A capture after stepping misses the beam.

Two corrections matter here.

1. On one-bit artwork with matte ink, only the exterior is transparent. Enclosed zero bits use the background color. Keeping those pixels fixed the cream part of the beam and the additional fighter samples.
2. At tick 190 the rectangles of channels 18 and 40 overlap by 75 × 20 pixels with **no opaque overlap**. The rectangle-only test moved a meter from 90 to 91, requested sound 205 and changed the aircraft path before the shot. For two matte sprites the runtime now intersects the actual masks. At the press, 39 opaque pixels overlap. The later hit, its position and sound requests now have separate checks. The reference images establish visuals, not audible output or final scoring.

The [paired controls](playthroughs.md#what-the-original-players-showed) also check a lasting change to the damage meter with the same movements and two different firing patterns. In a later run, opening **Study targets** after clearing twelve buildings revealed a single building on channel 14. At 178,302 ms the entire grid matched the native interior with one unit of shield damage, the same target and the pointer at (557, 446). The radar after release matched again at 181,837 ms.

The [grid regression](../tests/test_mission_reference.py) recreates that board by omitting the second beam and the attack on that building. It checks the hold, the release and restoration of the radar. It does not equate a skipped attack with the original player's handling of a late press. In a follow-up, the first attack run left eight targets standing. With longer gaps, all eight registered. Seven retries used the same point. A later test isolated one cause of misses in the native player.

### Disk 10 ground attacks

The [attack timing test](../tests/test_mission_reference.py) changes one event. Place the pointer at (85, 288) on tick 200 or 201. Press on 201 in both cases, release on 203 and inspect the grid at 210. The press selects channel 13 at score frame 220 in both runs. With the earlier move the ship has updated, the two sound slots request 205 and 206, and the building disappears. With both events on tick 201 the slots remain zero and the building stays. Thus checking the clicked channel alone would miss the difference.

The grid rectangle `[49,207,132,346)` matches the two observed outcomes at 243,082 ms (cleared) and 116,430 ms (standing) in the Windows selector recording. Those observations come from different attempts and shield settings. At 235,888 ms the host posted a move and a press together, and the next grid showed the cleared building. The Windows message queue can separate posting from delivery. The observation does not establish how many score updates occurred between those inputs. To distinguish the effects of aiming and input delivery, align presses to the ship's first displayed position above the target and compare with an immediate press on the same wave.

### Indexed color and resizing

The original Windows player was also tested on procedural color grids. These are separate calibration inputs. Disposable copies used the same verified player prefix, isolated host and desktop. Only the movie data for the test score and bitmaps changed. The catalog files remained untouched. The repository stores grid recipes as C++ tests and expected digests. No player or chart files are required to run them.

- A 256 × 256 grid places each background index on one row and each foreground index on one column. This checks all 65,536 ordered pairs per operation. For the Mac palette, round each RGB component to five bits with `min(31, (c + 4) >> 3)`. Pick the palette entry minimizing the largest component error in that space. The earlier entry wins ties except for five blue-ramp cases recorded in the code. A second chart at blend 23 confirmed those exceptions.
- A second grid checks reverse ink on a system palette. All 65,536 eight-bit results equal the color at `source_index XOR destination_index`. A monochrome strip put 13 clear and 13 set rows across every background index for eight foreground and background color pairs. Clear bits preserve the destination. Set bits XOR the index with 255, independently of both tints. The HD surface uses the same rule for exact palette samples. For off-palette RGB replacements, white preserves detail and black inverts the three channels. That last choice is a presentation policy.
- For indexed blend, byte 0 copies and byte 255 leaves the background. For intermediate values the background weight is `2 × (floor(blend / 2) + 1)` out of 256. Truncate each mixed component before the palette lookup. The HD surface keeps continuous RGB values. A standalone background-transparent bitmap ignores the stored fade. The animated child on Disk 2 uses the fade after testing the transparent key.
- In a horizontal reduction the observed eight-bit copy and keyed sprites retain the larger palette index. One-bit labels on Disk 1 retain the smaller bit. The tested arithmetic inks average RGB before compositing. For saturated addition, two separate stripe tests showed that the stretch flag disables the exterior matte on eight-bit bitmaps, even at the source dimensions. The unscaled sprites on Disks 8, 9 and 11 require that matte.
- During horizontal enlargement of a fully visible bitmap, rounding the 16.16 source step upward reproduces both narrow strokes in a 509-to-558 test. This is a working sampling rule. Its historical implementation is unknown. The Disk 2 title now agrees across the entire interior at 14 comparisons, covering 11 distinct images. The lower band repeats. Ticks 100 and 120 both match 9,728 ms. Selecting the corresponding phase had left 33 differences near the title before the sampling fix. All 24 later fade checks still pass.
- Mixed exterior edges with matte ink are still approximate. Vertical reductions, other palette families and untested ink combinations need separate checks. The [stage tests](../tests/stage_test.cpp) and [HD checks](../tests/hd_test.cpp) distinguish original palette output from true-color replacements.

### Runtime changes to test together

Bitmap drawing and mouse targeting now share the same scaled registration point and source samples. A decorative channel can cover a button. A press or release prefers the frontmost draggable sprite or one with a mouse handler, including a release-only button. Geometric rollover checks remain separate. A script-controlled, visible film loop can keep its position and still advance at a score change. Resizing the loop also resizes its children. The [synthetic stage tests](../tests/stage_test.cpp) cover these drawing rules, pattern alignment, indexed additive ink, matte colors and reuse of unchanged layers. The [control checkpoints](../tests/inputs/interaction-routes.json) cover mouse dispatch on the cataloged files.
