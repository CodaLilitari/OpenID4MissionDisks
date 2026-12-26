---
name: openid4-engine
description: Check installed ID4 Mission Disks and drive the native Director headless player through JSON, MCP or deterministic replay.
---

# OpenID4MissionDisks

Use the [handoff](../../docs/handoff.md) and [replay guide](../../docs/traces.md) for the current baseline.

1. Keep projectors read-only and outside the repository. Run `python3 tools/id4_verify.py verify "$D" --json`. Require `--require-all` when reporting a complete collection.
2. Build `make BUILD_DIR="$B" headless` in a separate directory. Use `python3 tools/id4_control.py --runner "$B/id4_headless" --json-control` or `--mcp`. On Windows point to the console executable.
3. Call `load_disk` with an exact file path and seed. Record the file hash, platform, seed, mode and step count. Check `read_state` before and after an input. A change in mouse position alone does not establish that a handler fired.
4. Reproduce a single route with `run_replay` and `compare_trace`. Compare the first differing tick and field. A valid mismatch has `matched=false`. For AOT check static registrations and calls independently.
5. Keep generated C++, static builds, traces and captures local. Report test counts and remaining gaps. Reserve claims of original fidelity for comparisons with a separately observed original.
