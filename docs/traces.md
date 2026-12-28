# Replay and agent controls

The same player that drives the Linux and Windows applications can run without a window. The headless program reads a projector and advances the engine at its current tempo. All commands below assume an external build folder `B` and a local installed folder `D` as in the [build guide](../README.md). Use a fresh output directory `R` outside both the checkout and the installed files.

## Check one interaction

```sh
R="$(mktemp -d)"
python3 tools/id4_replay.py --runner "$B/id4_headless" record "$D/steve.exe" "$R/steve-cockpit.id4trace" --events tests/inputs/steve-cockpit.json --frames 176
python3 tools/id4_replay.py --runner "$B/id4_headless_static" compare "$D/steve.exe" "$R/steve-cockpit.id4trace"
```

The [cockpit route](../tests/inputs/steve-cockpit.json) advances the three opening cards, then reuses the four clicks from [the original input file](../tests/inputs/steve.json). Running that file unchanged now spends its first three presses on the cards. For a sustained press or a drag, substitute [steve-hold.json](../tests/inputs/steve-hold.json) or [steve-drag.json](../tests/inputs/steve-drag.json) and use a fresh trace name. See the [Windows comparison](windows-reference.md) for the event landmarks.

An input is a JSON object such as `{"tick":122,"action":"down","x":582,"y":63}`. Supply an array. Events run in list order within each tick, immediately before that numbered step. Tick zero captures the result of `startMovie`. The default seed is `490740118`, applied once before startup. Use `--seed` on record for another positive 32-bit seed. A replay never restores random state between steps.

The trace uses compact UTF-8 JSON and one final LF on both systems. Readers also accept older CRLF files. The trace identifies the complete source file by SHA-1. A mismatched projector or malformed trace is an error. A valid comparison returns `matched`, the length of the matching prefix, and either `null` or the first differing tick, field and values. For a successful cross-mode check also verify `source_mode`, `mode`, `static_fns` and `static_calls`. A dynamic fallback can reproduce the same observations.

## Check all eleven disks

```sh
python3 tools/id4_verify.py verify "$D" --require-all --json
python3 tools/id4_replay.py --runner "$B/id4_headless" sweep "$D" --static "$B/id4_headless_static" --trace-dir "$R" --frames 120
mkdir "$R/advanced"
python3 tools/id4_replay.py --runner "$B/id4_headless" sweep "$D" --static "$B/id4_headless_static" --trace-dir "$R/advanced" --frames 120 --advance-waits
mkdir "$R/controls"
python3 tools/id4_replay.py --runner "$B/id4_headless" sweep "$D" --static "$B/id4_headless_static" --trace-dir "$R/controls" --interactions
mkdir "$R/missions"
python3 tools/id4_replay.py --runner "$B/id4_headless" sweep "$D" --static "$B/id4_headless_static" --trace-dir "$R/missions" --missions
```

By default a sweep sends no input. With `--advance-waits`, the interpreter records a center click just before the next step whenever a card is waiting. The compiled run replays that exact input list. Each disk's `wait_clicks` lists the event ticks. This lets the check reach more handlers without silently skipping input waits in the player.

The sweep requires all eleven distinct verified inputs. Each disk must use both requested modes, match from startup through the last step, register the cataloged handler count and exercise compiled handlers with no fallback calls. A completely uniform run, loop-limit hit, unknown instruction or unresolved external call also fails the check. A uniform individual frame is allowed. `--trace-dir` is optional. Output files must be new.

Replay CLI status is 0 for success, 1 for input or runner errors and 2 for a completed difference or failed sweep. Argument syntax errors also use 2 and print usage on stderr. Inspect the JSON result.

With `--interactions`, each disk uses a [fixed route](../tests/inputs/interaction-routes.json) at seed `490740118`. Omit `--frames` and `--advance-waits`. Each press must select the expected channel and have a checked release. A wrong target fails the sweep even if both modes miss in the same way. `first_difference` compares the players. `checkpoint_difference` compares the interpreter to the route. Each reports the first affected tick, field and values. Check `ok` as well as `matched`.

The per-disk `frames` counts vary in this mode, so the top-level `frames` is null. The top-level `total_steps`, `events` and `checkpoints` give the totals. For example, to investigate the first fighter independently, use `record "$D/alien_f.exe" "$R/alien.id4trace" --frames 149 --events tests/inputs/fighters-controls.json` with the runner from the first example. Disk 9 shares that event file but needs its own recording.

Use `--missions` for the [longer routes](playthroughs.md). Each entry in [the manifest](../tests/inputs/mission-routes.json) names one event file under [missions](../tests/inputs/missions). One disk can have several entries. The result’s `disks` array has one row per route, identified by `disk` and `input`. The trace name uses the route, so separate controls for the same disk can share a new output directory. Use a fresh directory each time. Both fixed suites require the default seed and their own step counts. The four sweep modes are mutually exclusive.

To isolate the two Disk 10 outcomes, run the following from the repository root with a private, empty `$R` directory.

```sh
for case in bomber-move bomber-hits; do
  python3 tools/id4_replay.py --runner "$B/id4_headless" record "$D/bomber.exe" "$R/$case.id4trace" --frames 320 --events "tests/inputs/missions/$case.json"
  python3 tools/id4_replay.py --runner "$B/id4_headless_static" compare "$D/bomber.exe" "$R/$case.id4trace"
done
```

The two event files share the same four opening clicks and two pointer moves. Only the second file presses and releases over the aircraft. The recordings are expected to diverge from each other. Compare each against its own compiled run.

### Verified observations

The [catalog](../data/known-files.json) binds each disk number and slug to its full input hashes. Linux x86-64 and Windows x64 compared interpreted and AOT runs using the same 11 inputs. Distinct handlers are counted once per disk in each sweep. Do not add the rows together for coverage.

| Sweep | Matched steps | Nonuniform steps | Handler calls | Distinct handlers |
| --- | ---: | ---: | ---: | ---: |
| Idle | 1,320 | 1,300 | 842 | 48 / 927 |
| 13 recorded wait presses | 1,320 | 1,270 | 948 | 70 / 927 |
| 61 events, 62 control checkpoints | 2,331 | 2,281 | 1,907 | 130 / 927 |
| Eleven main mission routes | 11,337 | 11,226 | 7,159 | 538 / 927 |
| All 15 mission routes, including retries and controls | 14,742 | 14,617 | 9,032 | Includes repeated disks |

All compiled calls in these sweeps used translated handlers. Neither mode reported a loop-limit hit, unknown instruction or unresolved call. The [original-player observations](windows-reference.md) are a separate test. All 48 recordings across the four modes were byte-identical across Linux x86-64 and the MinGW-w64 Windows player. The 15 mission routes include multiple runs on Disks 1 and 10. The count of 538 distinct handlers uses just one complete route per disk.

The two control protocols also replayed each mission in a separate interpreted session and compared the result in a compiled session. Both plain JSON and MCP checked 14,742 steps and 9,032 handler calls on each system. The recordings matched the corresponding CLI files. A failed load and a deliberate mouse-coordinate difference at tick 12 left the existing session unchanged.

With `--hd`, both players on each system also reproduced the standard logical observations for all 15 mission routes. The [HD comparison](hd.md#full-mission-comparisons) separately covered 53 displayed images.

#### Earlier short-route and HD checks

For the three shorter sweeps, all 33 recordings were byte-identical across Linux x86-64, Windows x64 with MSVC and Windows x64 with MinGW-w64. The same comparison passed with `--hd` across all three builds. Separately, 20 full-size HD captures across the eleven disks matched in the Windows and Linux interpreters and in the Linux AOT player. Loading the full [private replacement pack](hd.md#make-a-private-replacement-pack) reproduced those 20 HD images in both the Windows and Linux AOT players.

The cross-platform control check used 30 recordings. These cover 11 idle runs, five additional runs with recorded wait presses, the four 176-step Disk 5 variants and the ten other control routes. The Disk 5 cockpit recording already belongs to both sets. Each mode on each system compared all 4,779 steps through plain JSON and again through MCP. Each pass had 2,996 handler calls. These results held with both enhancements off and again with both on. In a separate live session a failed load and a comparison with a deliberate checksum difference at tick 165 left the held note and live tick intact.

### Regression hashes

Four of the 20 stored digests changed relative to `1441c6f`. Only image checksums and counts of nonuniform pixels changed. The input file, seed, events, duration and non-image fields stayed the same.

| Recording | Affected ticks | Independent check |
| --- | --- | --- |
| `supreme` | 14–120 | [Radar edge](windows-reference.md#oval-boundaries-and-film-loops) |
| `science` | 2–120 | [Title enlargement](windows-reference.md#indexed-color-and-resizing) |
| `warrior-advance` | 98–120 | [Small oval](windows-reference.md#oval-boundaries-and-film-loops) and the full image at mission tick 116 |
| `prez` | 51, 53, 55, 57 | The [flashing indicator](playthroughs.md#what-the-original-players-showed) agrees with the original lit region at 7,698 ms. |

#### Before the mission work

All 20 stored digests matched the previous receipts before the [renderer corrections](windows-reference.md#indexed-color-and-resizing). The seed, events and duration stayed unchanged. Of the 2,624 steps, 319 changed `frame_crc32` and 194 changed `different_pixels`. All other fields and thirteen complete recordings stayed identical.

| First changed tick | Baseline recording |
| ---: | --- |
| 3 | `science`, `supreme` |
| 4 | `alien_f`, `f18` |
| 23 | `bomber-advance` |
| 79 | `area51-advance` |
| 98 | `warrior-advance` |

The eleven longer control routes use separate checkpoints. In those routes the first image changes occurred at ticks 3 (Disks 1 and 2), 4 (8 and 9), 43 (10), 84 (11) and 110 (3). Five checked frame CRCs changed. The previous and current values remain in revision history. The corrected [matte collision](windows-reference.md#disk-10-beam) also changes Disk 10’s handler counts and second sound channel at tick 190, then its first channel at tick 265. Both steps have new checkpoints. The five fewer handler calls and one fewer distinct handler reflect removal of an accidental collision. The scripts and recorded input did not shrink.

### Earlier comparisons

Before replacing any [baseline digest](../tests/inputs/headless-v1.json), the `fdfe016` player reproduced all 20 prior digests with the existing seed and inputs. Seven stayed identical. Of the 2,624 steps, 977 changed `frame_crc32` and 964 changed `different_pixels`. No other observation fields changed. This rebaseline covers stage-relative patterns and borders, animated and scaled film loops, bitmap sampling and indexed additive ink. It does not imply that every changed pixel has been independently validated.

| First changed tick | Recording |
| ---: | --- |
| 2 | `science` |
| 3 | `supreme` |
| 4 | `alien_f`, `f18` |
| 8 | `prez` |
| 23 | `bomber-advance` |
| 24 | `steve-advance` |
| 44 | `steve-cockpit`, `steve-drag`, `steve-hold` |
| 79 | `area51-advance` |
| 98 | `warrior-advance` |
| 154 | `steve-input` |

The subsequent correction to one-bit matte ink did not change any of those 20 digests. Relative to the first pass over the ten new control routes, it changed 212 frame checksums across Disks 3, 6, 8, 9 and 10. Only Disk 3 also changed the count of differing pixels, at 61 steps. Input, score positions, sound IDs and handler observations were unchanged. The new Disk 3 checkpoint at tick 137 uses the corrected frame.

A final comparison against that pass isolated the [rounded fills and lines](windows-reference.md#disk-7-display-and-cursor). It changed only rendering observations on the idle Disk 7 recording and the Disk 1 and Disk 7 controls. The table above describes the net difference from `fdfe016`. The tests now compare the full Disk 7 interior on both sides of the press.

### Original-player tests

`ID4_POWERDS_DIR="$D" make BUILD_DIR="$B" test` runs the synthetic stage checks and supplies the in-memory stage test executable to the optional real-file tests. The original RGB tests require Pillow. To exercise both the compiled headless runner and the compiled stage test on Linux, use the following command.

```sh
make BUILD_DIR="$B" DISKS_DIR="$D" test-reference-static
```

For a Windows host, cross-build `win64-stage-tests` alongside `win64` and `win64-headless-static` with the same `DISKS_DIR`. Set `ID4_POWERDS_DIR` to the local input folder. Set `ID4_HEADLESS` and `ID4_STAGE_TEST` to the paths to `id4_headless.exe` and `stage_test.exe`, then run `python -B -m unittest discover -s tests -p "test_*reference.py" -v`. Repeat with `id4_headless_static.exe` and `stage_test_static.exe`. The compiled stage test fails on fallback. Check for skipped tests when the stage binary, Pillow or inputs are absent. No stored screenshots are needed.

## Check HD presentation

Set `--hd`, `--hd-textures`, `--hd-audio` or `--hd-pack PATH` on the command line for `id4_control.py` or `id4_replay.py`. Put the options before the replay subcommand. A sweep forwards the same settings to both players.

```sh
python3 tools/id4_replay.py --runner "$B/id4_headless" --hd sweep "$D" --static "$B/id4_headless_static" --interactions
python3 tools/id4_replay.py --runner "$B/id4_headless" --hd sweep "$D" --static "$B/id4_headless_static" --missions
python3 tools/id4_control.py --runner "$B/id4_headless" --hd --json-control
```

In HD mode, `read_state` adds `display_width`, `display_height` and `output_rate`. The original `width`, `height`, input coordinates and `frame_crc32` still refer to the logical stage. `capture_frame` saves the displayed pixels and reports the actual image dimensions. Compare the PNG hashes to test the [enhanced image](hd.md). A matching version 1 trace says nothing about subpixels or the audio waveform.

## Read the observations

- `tick` counts calls completed by the simulation. `frame` is a one-based Director score position that can loop or jump. The framebuffer describes the last render, which can precede a score advance.
- The live state includes `waiting_for_input`. A score wait holds the rendered card until a new press. The simulation clock continues and `paused` remains a separate Lingo property. Version 1 trace fields are unchanged. Presses live in the event list, and tests check the wait flag directly on live observations.
- The comparison covers the fields in [FIELDS](../tools/id4_replay.py), including tempo, pause and quit flags, RNG state, handler counts, diagnostic counters, mouse state, the clicked sprite channel, sound cast IDs and the stage checksum. `different_pixels` counts pixels differing from the top left. `frame_crc32` covers little-endian 32-bit ARGB pixels in scanline order.
- The two sound fields are active cast IDs, with 0 for idle. No sound samples, graphics or game text are recorded. A checksum is a regression signal. It cannot establish a visual match to an unobserved original.
- `unknown_opcodes` includes incomplete bytecode operands. `unresolved_calls` covers external names that did not resolve. Some built-ins return without performing an effect. See the [review](review-2026-12-26.md).
- A quick `id4_headless --all "$D" --frames 120 --json` prints one JSON object per discovered disk. It accepts subsets. Use `sweep` for complete-set coverage.

## Plain JSON and MCP

Start one of the following commands. Python 3.10+ handles the wire protocol. The native headless child owns the live movie. Set `ID4_HEADLESS` or pass `--runner` when the binary is outside `build/`.

```sh
python3 tools/id4_control.py --runner "$B/id4_headless" --json-control
python3 tools/id4_control.py --runner "$B/id4_headless" --mcp
```

Send one JSON object per line. For example, in plain mode replace the path with a real local file.

```jsonl
{"cmd":"load_disk","path":"/path/to/POWERDS/steve.exe","seed":490740118}
{"cmd":"step_frames","count":15}
{"cmd":"send_input","action":"click","x":320,"y":240}
{"cmd":"step_frames","count":12}
{"cmd":"send_input","action":"click","x":320,"y":240}
{"cmd":"step_frames","count":12}
{"cmd":"send_input","action":"click","x":320,"y":240}
{"cmd":"step_frames","count":81}
{"cmd":"send_input","action":"move","x":582,"y":63}
{"cmd":"step_frames","count":1}
{"cmd":"send_input","action":"down","x":582,"y":63}
{"cmd":"step_frames","count":1}
{"cmd":"read_state"}
{"cmd":"send_input","action":"up","x":582,"y":63}
{"cmd":"step_frames","count":1}
```

For a hold, send `down`, then `move` or `step_frames` as needed and finally `up`. Only one left button can be down. A polling loop can begin in the press handler or on a later score step. While it runs, reads and captures remain available. Each step advances the clock and mixer without recursively calling the frame script. The script can jump to a new score frame and show it before returning. For example, on Disks 8 and 9 the down arrow at (160, 390) turns the aircraft through eight views on ticks 148–155. Releasing the button lets the suspended script finish. Closing the pipe releases the hold. Atomic `click` and `double` supply both edges immediately.

| Tool | Arguments | Behavior |
| --- | --- | --- |
| `load_disk` | `path`, optional `seed` | Starts one projector. Failure leaves any live movie intact. |
| `read_state` | None | Current observation without a step |
| `send_input` | `action`, `x`, `y` | Immediate `move`, `down`, `up`, `click` or `double`. The last sends a double-click flag on down followed by up. Use separate actions to hold or drag. |
| `step_frames` | `count` | Advances 1–10,000 steps, stopping at movie exit |
| `capture_frame` | `out_png` | Writes the current stage to a new local PNG outside the projector folder and returns the SHA-256, size in pixels and tick |
| `run_replay` | `path`, `frames`, optional `seed`, `events`, `out_trace` | Fresh process, final observation and optional new `.id4trace` |
| `compare_trace` | `path`, `trace_path` | Fresh process, same report as CLI compare. Live input and state are unchanged. |

MCP mode uses newline-delimited JSON-RPC with `initialize`, `ping`, `tools/list` and `tools/call`. Notifications have no reply. The text content and `structuredContent` carry the same value. Check `isError` first and then `matched`. A comparison difference is a successful measurement. EOF closes the session. The programs expose no network listener.

To check the two Disk 10 controls through either interface, start a controller for each runner. On the interpreter, call `run_replay` with the path to `bomber.exe`, `frames` set to 320, the [move](../tests/inputs/missions/bomber-move.json) or [hits](../tests/inputs/missions/bomber-hits.json) array as `events`, and a new private `out_trace` filename ending in `.id4trace`. Use the default seed. Pass that same disk path and the saved `trace_path` to `compare_trace` on the compiled player. Expect 320 matched steps and 429 static calls for movement alone, or 437 with firing. If a live movie is open, `read_state` should return identical values before and after each call.

For an MCP client, set the command to your Python executable and the argument array to `["/absolute/path/tools/id4_control.py","--mcp","--runner","/absolute/path/id4_headless"]`. Use `id4_headless.exe` on Windows. The controller uses local filesystem paths. Run it only with trusted local inputs.
