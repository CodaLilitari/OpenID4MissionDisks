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

### Window checks

The Windows x64 test client posted input to its own window on a private desktop with audio disabled. Nine client readbacks per run matched the native interior. It checked Space, clicks, a drag, a failed load preserving the active movie and pixels, restart, all eleven function-key switches and return to the hub. The message loop can process a release while the press handler is still active. A first test sampled the note before it cleared. A short-delay repeat caught the release inside the nested pump in both modes. Waiting for the handler to return gave a clear note area and 82 redraws within the subsequent green release. The native file picker, hardware inputs and audible output still need separate checks.

## Other disks

The [input routes](../tests/inputs/interaction-routes.json) check the local score, clicked channel and selected sound IDs and frame checksums. The [Windows samples](../tests/inputs/interactions-windows.json) independently check 48 original-player observations. A separate in-memory test checks a transient on Disk 10 between score steps. A region match applies only to the indicated region. The last column counts differing RGB pixels across the **entire interior** at each sample, including outside the checked region.

| Disk | Control and native press tick | Matching observation and native sample ticks | Interior differences |
| --- | --- | --- | ---: |
| 1 `supreme` | Moving red target, 123 | Right half at 102 and 229. The selected scene changes 135,573 pixels there. | 1,897 / 1,161 |
| 2 `science` | (308, 379), 123 | Upper glyph area at 120 and 182. The lower translation band still differs. | 6,093 / 3,685 |
| 3 `warrior` | (344, 251), 133 | Two green intensity masks at 116 and 137. They distinguish 1,132 and 974 pixels after activation. Other colors in that region differ. | 262 / 16 |
| 4 `nav` | (318, 237), 63 | Interior at 60 and 66 | 0 / 0 |
| 6 `dave` | (261, 301), 163 | Interior at 135, 167, 169, 172, 217 and 219 | 0 at all six |
| 7 `prez` | (340, 420), 199 | Interior at 15, 73, 76, 79, 82, 85, 157, 196, 264 and 265. The central display changes by 2,855 pixels between 196 and 265. | 0 at all ten |
| 8 `alien_f` | (606, 179), 55, then (572, 209), 94 | Interior at 52, 54, 59, 62, 65, 68, 93, 94 and 95 | 0 at all nine |
| 9 `f18` | Same two controls | Interior at 52, 54, 60, 63, 65, 74, 90, 92, 94 and 95 | 0 at all ten |
| 10 `bomber` | (399, 85), 260 | Ship strip at 259, 260 and 262 | 1,392 / 1,125 / 440 |
| 11 `area51` | (238, 467), 133 | Right half at 130 and 164, after the lights settle | 1,134 / 2,284 |

- On Disk 1, track the red marker rather than reusing a screen location. It was at (109, 180) on Windows, (55, 213) in Wine and (130, 117) in the fixed native run. On Disk 10 the original press was triggered by the leading aircraft near (360, 72). On Disk 11 allow the new lights to settle. An early post-click capture gives a different result.
- Removing control presses and releases while keeping the pointer movements and opening clicks changed the sampled outcome on ten disks. Disk 10 was the exception. Its ship follows movement. The press also selected channel 4 and sound cast 207 and produced a transient redraw between native ticks. The ship samples alone cannot establish a shot, a scored hit or audible playback.
- Disks 8 and 9 share input and several images. They have different projector hashes and are exercised separately. Across all ten disks, 37 samples match the entire interior. The remaining 11 match a region or the two green masks.

### Disk 7 display and cursor

In both the ready and selected scenes, 333 differing pixels came from a background-transparent, unoutlined rounded rectangle. A one-pixel cursor accounted for the other two. The player drew the cursor between the extreme corners, losing its first pixel and extending past both edges. Thin horizontal and vertical lines now fill the corresponding one-pixel strip. A line whose foreground is its own transparent background disappears. On Disk 1 this also removed 121 white pixels over the scene at tick 229.

The measured fill leaves the last row and column untouched. The upper and lower arcs have different scanline insets. Both a 261 × 174 display with pattern 2 and a blinking 68 × 27 control with pattern 3 constrain those insets. They agree across the selected images, including six lit states with 1,275 red pixels. The rule applies to fills large enough for both arcs. Very small shapes and outlines still need independent checks.

The Windows control press was at 28,399 ms and release at 28,932 ms. The six early interior samples precede the control. The next two at 18,282 and 26,618 ms correspond to ticks 157 and 196. The last two at 33,882 and 33,948 ms correspond to ticks 264 and 265. These are matches of image content and event phase. Repeated images do not identify a unique clock offset.

### Disk 10 beam

The original Windows run pressed (399, 85) at 51,051 ms and released at 51,765 ms. Samples at 51,433, 52,199 and 52,649 ms agree on a two-color mask in [308, 328) × [73, 314). It contains 1,655 yellow pixels (255, 204, 0) and 465 cream pixels (255, 255, 204). Both colors were absent at 53,099 ms. The native route advances the four cards at ticks 10, 20, 30 and 40. At score position 206 it moves to the same point and presses just before tick 260. The first of three synchronous redraws has the exact color mask. The other two have neither color. A capture after the step misses the beam.

The earlier renderer drew the yellow pixels and lost all 465 cream pixels. With matte ink, a one-bit image uses the exterior mask for transparency. Zero bits enclosed by the drawing use the sprite's background color. Restoring them also removed differences of 5,405 to 5,816 pixels on the additional fighter samples and reduced the Disk 3 tick 137 difference from 1,935 to 16. Comparing the same native redraw against the three lit samples leaves 122, 249 and 310 other differing pixels in the rectangle. The aircraft behind the beam is moving. See the [handoff](handoff.md) for the remaining checks.

### Runtime changes to test together

Bitmap drawing and mouse targeting now share the same scaled registration point and source samples. A decorative channel can cover a button. A press or release prefers the frontmost draggable sprite or one with a mouse handler, including a release-only button. Geometric rollover checks remain separate. A script-controlled, visible film loop can keep its position and still advance at a score change. Resizing the loop also resizes its children. The [synthetic stage tests](../tests/stage_test.cpp) cover these drawing rules, pattern alignment, indexed additive ink, matte colors and reuse of unchanged layers. The [control checkpoints](../tests/inputs/interaction-routes.json) cover mouse dispatch on the cataloged files.
