# Replay and agent controls

The same player that drives the Linux and Windows applications can run without a window. The headless program reads a projector and advances the engine at its current tempo. All commands below assume an external build folder `B` and a local installed folder `D` as in the [build guide](../README.md). Use a fresh output directory `R` outside both the checkout and the installed files.

## Check one interaction

```sh
R="$(mktemp -d)"
python3 tools/id4_replay.py --runner "$B/id4_headless" record "$D/steve.exe" "$R/steve-cockpit.id4trace" --events tests/inputs/steve-cockpit.json --frames 176
python3 tools/id4_replay.py --runner "$B/id4_headless_static" compare "$D/steve.exe" "$R/steve-cockpit.id4trace"
```

The [cockpit route](../tests/inputs/steve-cockpit.json) advances the three opening cards, then reuses the four clicks from [the original input file](../tests/inputs/steve.json). Running that file unchanged now spends its first three presses on the cards. For a sustained press or a drag, substitute [steve-hold.json](../tests/inputs/steve-hold.json) or [steve-drag.json](../tests/inputs/steve-drag.json) and use a fresh trace name. See the [Win16 comparison](disk5-reference.md) for the event landmarks.

An input is a JSON object such as `{"tick":122,"action":"down","x":582,"y":63}`. Supply an array. Events run in list order within each tick, immediately before that numbered step. Tick zero captures the result of `startMovie`. The default seed is `490740118`, applied once before startup. Use `--seed` on record for another positive 32-bit seed. A replay never restores random state between steps.

The trace identifies the complete source file by SHA-1. A mismatched projector or malformed trace is an error. A valid comparison returns `matched`, the length of the matching prefix, and either `null` or the first differing tick, field and values. For a successful cross-mode check also verify `source_mode`, `mode`, `static_fns` and `static_calls`. A dynamic fallback can reproduce the same observations.

## Check all eleven disks

```sh
python3 tools/id4_verify.py verify "$D" --require-all --json
python3 tools/id4_replay.py --runner "$B/id4_headless" sweep "$D" --static "$B/id4_headless_static" --trace-dir "$R" --frames 120
mkdir "$R/advanced"
python3 tools/id4_replay.py --runner "$B/id4_headless" sweep "$D" --static "$B/id4_headless_static" --trace-dir "$R/advanced" --frames 120 --advance-waits
```

By default a sweep sends no input. With `--advance-waits`, the interpreter records a center click just before the next step whenever a card is waiting. The compiled run replays that exact input list. Each disk's `wait_clicks` lists the event ticks. This lets the check reach more handlers without silently skipping input waits in the player.

The sweep requires all eleven distinct verified inputs. Each disk must use both requested modes, match from startup through the last step, register the cataloged handler count and exercise compiled handlers with no fallback calls. A completely uniform run, loop-limit hit, unknown instruction or unresolved external call also fails the check. A uniform individual frame is allowed. `--trace-dir` is optional. Output files must be new.

Replay CLI status is 0 for success, 1 for input or runner errors and 2 for a completed difference or failed sweep. Argument syntax errors also use 2 and print usage on stderr. Inspect the JSON result.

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

For a hold, send `down`, then `move` or `step_frames` as needed and finally `up`. Only one left button can be down. A handler that polls the button stays active during a hold. Reads and captures are available. Steps advance the headless clock and mixer without recursively running a score frame. Closing the pipe releases the hold. Atomic `click` and `double` supply both edges immediately.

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

For an MCP client, set the command to your Python executable and the argument array to `["/absolute/path/tools/id4_control.py","--mcp","--runner","/absolute/path/id4_headless"]`. Use `id4_headless.exe` on Windows. The controller uses local filesystem paths. Run it only with trusted local inputs.
