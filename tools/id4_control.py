#!/usr/bin/env python3
"""Plain JSON and MCP stdio adapters for the same headless Director session."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys

from id4_replay import (ACTIONS, DEFAULT_RUNNER, MAX_STEPS, SEED, Session, check,
                        compare, read_json, record, save_trace)

STRING = {"type": "string", "minLength": 1}
COUNT = {"type": "integer", "minimum": 1, "maximum": MAX_STEPS}
RNG = {"type": "integer", "minimum": 1, "maximum": 0xffffffff, "default": SEED}
MOUSE = {"action": {"type": "string", "enum": list(ACTIONS)},
         "x": {"type": "integer", "minimum": 0}, "y": {"type": "integer", "minimum": 0}}


def schema(props, optional=()):
    return {"type": "object", "properties": props, "additionalProperties": False,
            "required": [key for key in props if key not in optional]}


TOOLS = {
    "load_disk": ("Start one local projector. Replace the active session only on success.",
                  schema({"path": STRING, "seed": RNG}, ("seed",))),
    "read_state": ("Inspect the active movie without advancing time.", schema({})),
    "send_input": ("Dispatch one mouse event immediately in stage coordinates.", schema(MOUSE)),
    "step_frames": ("Advance the active movie by count score steps or until it quits.",
                    schema({"count": COUNT})),
    "capture_frame": ("Save the last rendered stage to a new local PNG outside the input folder.",
                      schema({"out_png": STRING})),
    "run_replay": ("Run a separate movie. Apply events before their 1-based steps. Optionally save a new trace.",
                   schema({"path": STRING, "frames": COUNT, "seed": RNG, "out_trace": STRING,
                           "events": {"type": "array", "items": schema({"tick": COUNT, **MOUSE})}},
                          ("seed", "events", "out_trace"))),
    "compare_trace": ("Compare a local .id4trace in isolation. A valid difference returns matched=false.",
                      schema({"path": STRING, "trace_path": STRING})),
}


class Control:
    def __init__(self, runner):
        self.runner = runner
        self.active = None

    def close(self):
        if self.active:
            self.active.close()
            self.active = None

    def call(self, name, args):
        check(isinstance(name, str) and name in TOOLS, "Unknown tool")
        spec = TOOLS[name][1]
        check(isinstance(args, dict) and set(spec["required"]) <= args.keys() <= spec["properties"].keys(),
              f"Invalid arguments for {name}")
        for key, value in args.items():
            if spec["properties"][key]["type"] == "string":
                check(isinstance(value, str) and value, f"Expected nonempty {key}")
        if name == "load_disk":
            new = Session(self.runner, Path(args["path"]), args.get("seed", SEED))
            self.close()
            self.active = new
            return new.state
        if name == "compare_trace":
            return compare(self.runner, Path(args["path"]), read_json(args["trace_path"]))
        if name == "run_replay":
            path = Path(args["path"]).resolve()
            trace = record(self.runner, path, args["frames"], args.get("events", []), args.get("seed", SEED))
            if "out_trace" in args:
                save_trace(Path(args["out_trace"]), trace, path.parent)
            return {**trace["states"][-1], "sha1": trace["sha1"], "mode": trace["mode"]}
        check(self.active is not None, "Load a disk first")
        if name == "read_state":
            return self.active.request("read")
        if name == "send_input":
            return self.active.send_input(**args)
        if name == "step_frames":
            return self.active.step(**args)
        return self.active.capture(**args)

    def invoke(self, name, args):
        try:
            return self.call(name, args)
        except (OSError, ValueError) as exc:
            return {"error": str(exc)}

    def dispatch(self, req, allow_plain=False):
        if not isinstance(req, dict):
            return error(None, -32600, "Invalid Request")
        if allow_plain and "cmd" in req and "jsonrpc" not in req:
            return self.invoke(req["cmd"], {key: v for key, v in req.items() if key != "cmd"})
        rid = req.get("id")
        method = req.get("method")
        if req.get("jsonrpc") != "2.0" or not isinstance(method, str):
            return error(None, -32600, "Invalid Request")
        if "id" not in req:
            return None  # no replies to notifications, no side effects
        params = req.get("params", {})
        if not isinstance(params, dict):
            return error(rid, -32602, "Invalid params")
        if method == "initialize":
            version = params.get("protocolVersion")
            if version not in ("2024-11-05", "2025-03-26", "2025-06-18", "2025-11-25"):
                version = "2025-06-18"
            result = {"protocolVersion": version, "capabilities": {"tools": {}},
                      "serverInfo": {"name": "openid4missiondisks", "version": "0.1.0"}}
        elif method == "ping":
            result = {}
        elif method == "tools/list":
            result = {"tools": [{"name": k, "description": desc, "inputSchema": spec}
                                for k, (desc, spec) in TOOLS.items()]}
        elif method == "tools/call":
            name = params.get("name")
            if not isinstance(name, str) or name not in TOOLS:
                return error(rid, -32602, "Unknown tool")
            data = self.invoke(name, params.get("arguments", {}))
            result = {"content": [{"type": "text", "text": json.dumps(data)}],
                      "structuredContent": data, "isError": "error" in data}
        else:
            return error(rid, -32601, "Method not found")
        return {"jsonrpc": "2.0", "id": rid, "result": result}


def error(rid, code, message):
    return {"jsonrpc": "2.0", "id": rid, "error": {"code": code, "message": message}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runner", type=Path, default=DEFAULT_RUNNER)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--json-control", action="store_true")
    modes.add_argument("--mcp", action="store_true")
    args = parser.parse_args()
    control = Control(args.runner)
    try:
        for line in sys.stdin.buffer:
            try:
                request = json.loads(line)
            except (ValueError, RecursionError):
                reply = error(None, -32700, "Parse error")
            else:
                reply = control.dispatch(request, args.json_control)
            if reply is not None:
                print(json.dumps(reply), flush=True)
    finally:
        control.close()


if __name__ == "__main__":
    main()
