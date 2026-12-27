# Disk 5 playback comparison under Wine

This is the historical comparison at `fdfe016`. The [Windows follow-up](windows-reference.md) resolves the placement of the ovals and the two indicator colors. It supersedes the earlier cockpit fill phase, timing estimates and open questions below. The [replay guide](traces.md) describes the current regression baseline.

On 26 December 2026 the original Win16 player held each of three opening cards until a new press. At `3046e40` both native runners reached the cockpit without input. Their first **behavioral** difference from the original was leaving card one at tick 11. The native score went to frame 12 instead of holding frame 11. A separate one-row image difference is visible earlier.

## Reference and scope

| Item | Measurement |
| --- | --- |
| Input | [Disk 5](../data/known-files.json), `steve.exe`, 1,797,301 bytes, Director 4.04 (`0x045d`) |
| SHA-256 | `2ce7b5aba04e5a77a2ff2c4d8229019dfce6b733b4f4af4b29f462c5c5e097bf` |
| SHA-1 used in traces | `98818b041dd108c7e46a9a97bce537fc6e0ebd3a` |
| Independent run | Original projector under 32-bit Wine 10.0 (Ubuntu 26.04 on WSL2), isolated Xvfb display, no network or host audio |
| Display | 800 × 600 TrueColor, depth 24. The 640 × 480 stage began at (80, 60). Also checked at (81, 61) on 802 × 602 and at depth 16 on 800 × 600. |
| Native runs | Linux SDL2 software display, Windows x64 instrumented hidden window, and both systems' headless players. Interpreter and compiled handlers exercised separately. |

Only the original run executed the Windows stub. Its isolated environment used a disposable Win32 prefix, a private display and a read-only mount of this single projector. The native player reads the file as data. The reference gives evidence about this projector in Wine. No physical Windows 3.x display, audible output or complete playthrough was tested.

## Reproduce the interaction

Use stage coordinates from the upper left. Record window geometry, actual input times and observations on the same monotonic clock. Compare corresponding visible events across players. Wall time, headless ticks and Director score positions are distinct.

1. In a fresh run, leave the first card untouched for 30 seconds. In the reference it stayed on screen through the last sample. Try holding the left button through card two on a separate run. Releasing it left the second card in place. A fresh left press or Space advanced it.
2. Start again and press at (320, 240) once after each card settles. One reference run measured presses at 3.077, 6.159 and 9.260 seconds after attaching to the window. The cockpit settled at 10.464 seconds. These are sample times, not a startup deadline.
3. For the four-click measurement, schedule three 85 ms presses at 3.05, 6.15 and 9.25 seconds. Check that the cockpit is visible. Start [the recorded events](../tests/inputs/steve.json) at 11.9 seconds, taking tick 121 as time zero for this part and adding (tick − 121) / 30 seconds. Capture the stage frequently enough to see the short note press. The reference sampled approximately every 8 ms during input.
4. For each sustained press, start with a fresh cockpit. Press the note for 1.4 seconds. In the drag case, move to (320, 200) after 0.6 seconds and release there. A separate 0.8-second hold on the green control checked whether opening started before release.

| Event | Win16 observation | Native observation after correction |
| --- | --- | --- |
| Three opening cards | One fresh press per card | Score frames 11, 16 and 20 hold. A press dismisses only its own card. |
| Cockpit ready | Stable stage before the first lamp press | Native score cycles through 35 and 36. Tick 120 of [the new route](../tests/inputs/steve-cockpit.json) is the ready checkpoint. |
| Lamp at (582, 63), twice | No local visual change after either release | Channel 10 twice. Sound channel 1 reported cast 100 twice. Original audio remains unchecked. |
| Note at (185, 241) | The note appeared while pressed, stayed during dragging and disappeared on release | Channel 5. All 29,219 changed positions and the held RGB rectangle agreed on the click, hold and drag. |
| Green control at (237, 357) | The panel opened after release | Channel 8. All 20,478 changed positions agreed. The settled indicator differs. Native sound channel 1 reported cast 91. |

The headless route clicks at ticks 16, 28 and 40, then preserves every event from the original input file. The [hold](../tests/inputs/steve-hold.json) and [drag](../tests/inputs/steve-drag.json) press at 122 and release at 164. Drag moves at 140. The old input file still runs unchanged, now using the first three presses to advance the opening cards.

## What changed

- The score holds tempo byte `128` on entry and retains the preceding frame rate. A held button, movement, release or repeating Space cannot clear another wait. A consumed press and its release stay out of movie handlers.
- A headless script polling the mouse used to lose the press after a few loop iterations. It now services reads, captures, movement, steps and release while the handler stays on the stack. The simulation clock and mixer advance on steps. An atomic click supplies both edges.
- The cockpit uses shape pattern 3. The old 75% fill left gaps in aligned columns. The original staggered them by two pixels on alternating rows, including on the shifted and 16-bit displays. At the same ready checkpoint this correction reduced differing pixels from **29,013 to 3,663** of 307,200. [Synthetic tests](../tests/test_replay.py) check an 8 × 8 shape, input waits and the held handler.
- The green control caused 82 scripted redraws. Waiting for display refresh or sleeping after each update delayed the panel. SDL now presents scripted updates immediately and repaints the normal stage on input, window events and score steps. Windows also presents those updates without the extra sleep.

## Timing and remaining differences

| Sample | Before the redraw change | After |
| --- | ---: | ---: |
| SDL interpreter, release to first full panel footprint | 1,278 ms | 354 ms |
| SDL compiled, same measurement | 1,272 ms | 385 ms |
| Hidden Windows interpreter, release to redraw 82 | 1,292 ms | 340 ms |
| Hidden Windows compiled, release to redraw 82 | Unmeasured | 350 ms |

Wine first showed the complete panel footprint about 80 ms after release in the four-click run. The SDL measurements sample displayed pixels. The Windows probe posted messages to its own hidden window, disabled audio and timed the redraw calls. It also exercised a Space press, a drag, restart and return to the hub. These are individual local observations. They do not establish original speed, audio synchronization or visible Windows presentation.

- On each card, 639 pixels differ at y = 0, x = 1 through 639. All other rows agree.
- Six white ovals in the Wine capture account for 2,970 of the 3,663 ready-stage differences. Their positions appear vertically reflected relative to the score. Wine reported `CreateDC16` bitmap errors. The relationship to those errors is unresolved.
- The panel can briefly match the original before the native indicator appears. The settled panel differs at 116 pixels within [585, 595) × [416, 430). Delaying the final three input events by 0 through 11 ticks produced two native indicator colors according to the score frame at release. Both runners reproduced both colors at the corresponding frame. Both colors differ from the Wine sample. Check this on a second display driver before changing visibility or placement.

## Run the checks

Follow the [build and replay guide](traces.md) for `B` and `D`. Install Pillow in your test environment for PNG decoding. Check the output for an executed test in each mode. The independent check skips if the runner, local disk or Pillow is unavailable.

```sh
for exe in id4_headless id4_headless_static; do
  ID4_HEADLESS="$B/$exe" ID4_POWERDS_DIR="$D" python3 -B -m unittest discover -s tests -p test_disk5_reference.py -v
done
```

The [reference data](../tests/inputs/steve-win16.json) contains only hashes, rectangles and counts measured from the original. [The test](../tests/test_disk5_reference.py) compares RGB bytes in row-major order with no padding. Rectangles are [left, top, right, bottom) in stage pixels. A change mask has one byte per pixel, 1 for different RGB and 0 for equal. Card hashes exclude row zero. The cockpit hash covers a patterned region. The note includes both the mask and held pixels. Only the mask is asserted for the panel.

### Regression baseline

[The native digests](../tests/inputs/headless-v1.json) cover 20 recordings and are separate from the original measurements. The default seed is `490740118`. The [catalog](../data/known-files.json) gives every full input hash.

| 120 steps on each of 11 disks, per system | Matched steps | Nonuniform steps | Handler calls | Distinct handlers |
| --- | ---: | ---: | ---: | ---: |
| No input | 1,320 | 1,300 | 842 | 48 / 927 |
| 13 recorded wait presses | 1,320 | 1,270 | 948 | 70 / 927 |

Linux and Windows reported the same sweep results. Every call in each compiled run used a compiled handler. There were no loop-limit hits, unknown instructions or unresolved external calls.

Both Windows modes replayed the 20 Linux recordings through both JSON and MCP. All 2,624 steps matched in each combination. Each compiled pass dispatched 1,168 calls to generated handlers. This set includes the 11 idle traces, five additional traces with wait presses and four 176-step Disk 5 traces. The cockpit route exercised 16 distinct handlers in 79 calls. The hold and drag each exercised 12 in 52 calls.

| Cause of rebaseline | First affected ticks |
| --- | --- |
| Wait handling compared to `3046e40`, idle | `warrior` 26, `steve` 11, `bomber` 5, `area51` 40. `dave` already changes at 2 because the card at score position 725 is now rendered on entry. |
| Recorded center presses for reachability | `warrior` 26 and 48, `steve` 11, 16 and 20, `bomber` 5, 10, 15 and 20, `dave` 3, 94 and 96, `area51` 40 |
| Staggered pattern compared with the wait correction alone | `prez` 9, `warrior-advance` 98, `steve-advance` 24, cockpit/hold/drag 44, unchanged input sequence 154. Only frame checksums and pixel counts changed. |

Keep captures, generated translations, full traces and static players outside the checkout. The [handoff](handoff.md) lists the next reference checks.
