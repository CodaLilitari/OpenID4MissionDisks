"""Exercise the public protocols through real pipes and a native player."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from test_d4_loader import ROOT, build_polling_projector, build_score_with_trailer, build_scripted_projector
from id4_replay import DEFAULT_RUNNER, record


@unittest.skipUnless(DEFAULT_RUNNER.is_file(), "Build headless or set ID4_HEADLESS")
class ControlTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.disk = self.root / "movie" / "demo 1.exe"
        self.disk.parent.mkdir()
        self.disk.write_bytes(build_scripted_projector())

    def run_lines(self, mode, requests, *options):
        payload = "".join((r if isinstance(r, str) else json.dumps(r)) + "\n" for r in requests)
        result = subprocess.run([sys.executable, "-B", ROOT / "tools/id4_control.py", mode, *options],
                                input=payload, text=True, capture_output=True, timeout=20)
        self.assertEqual(result.returncode, 0, result.stderr)
        return [json.loads(line) for line in result.stdout.splitlines()]

    def test_hd_capture_through_both_protocols(self):
        logical = record(DEFAULT_RUNNER, self.disk, 1, [])["states"][1]
        results = []
        for mode in ("--json-control", "--mcp"):
            image = self.root / (mode + ".png")
            requests = [dict(cmd="load_disk", path=str(self.disk)),
                        dict(cmd="step_frames", count=1),
                        dict(cmd="capture_frame", out_png=str(image))]
            if mode == "--mcp":
                requests = [dict(jsonrpc="2.0", id=i, method="tools/call",
                                 params={"name": r["cmd"], "arguments": {k: v for k, v in r.items() if k != "cmd"}})
                            for i, r in enumerate(requests)]
            rows = self.run_lines(mode, requests, "--hd")
            if mode == "--mcp":
                rows = [row["result"]["structuredContent"] for row in rows]
            state, capture = rows[1:]
            self.assertEqual((state["width"], state["height"], state["output_rate"]), (640, 480, 48000))
            self.assertEqual((capture["width"], capture["height"]), (1280, 960))
            self.assertEqual(capture["frame_crc32"], logical["frame_crc32"])
            self.assertEqual(capture["sha256"], hashlib.sha256(image.read_bytes()).hexdigest())
            results.append(rows)
        self.assertEqual(*results)

    def test_same_dispatch_and_isolated_replay(self):
        trace_path = self.root / "sample.id4trace"
        trace = record(DEFAULT_RUNNER, self.disk, 3, [])
        trace["states"][2]["frame_crc32"] ^= 1
        trace_path.write_text(json.dumps(trace), encoding="utf-8")
        steps = [
            {"cmd": "read_state"},
            {"cmd": "load_disk", "path": str(self.disk), "seed": 11},
            {"cmd": "step_frames", "count": 4},
            {"cmd": "send_input", "action": "down", "x": 14, "y": 15},
            {"cmd": "compare_trace", "path": str(self.disk), "trace_path": str(trace_path)},
            {"cmd": "run_replay", "path": str(self.disk), "frames": 2},
            {"cmd": "load_disk", "path": str(self.root / "missing.exe")},
            {"cmd": "step_frames", "count": True},
            {"cmd": "send_input", "action": "up", "x": 640, "y": 1},
            {"cmd": "read_state"},
        ]
        plain = self.run_lines("--json-control", steps)
        self.assertEqual(len(plain), len(steps))
        self.assertEqual(plain[1]["rng"], 11)
        self.assertEqual(plain[2]["tick"], 4)
        self.assertTrue(plain[3]["mouse_down"])
        self.assertFalse(plain[4]["matched"])
        self.assertEqual(plain[4]["first_difference"]["tick"], 2)
        self.assertEqual(plain[5]["tick"], 2)
        self.assertEqual(plain[3], plain[-1])
        rpc = self.run_lines("--mcp", [
            dict(jsonrpc="2.0", id=f"case-{i}", method="tools/call",
                 params={"name": item["cmd"], "arguments": {k: v for k, v in item.items() if k != "cmd"}})
            for i, item in enumerate(steps)
        ])
        self.assertEqual(len(rpc), len(steps))
        for i, row in enumerate(rpc):
            self.assertEqual(row["id"], f"case-{i}")
            self.assertEqual(row["result"]["isError"], i in (0, 6, 7, 8))
            self.assertEqual(row["result"]["structuredContent"], plain[i])
            self.assertEqual(json.loads(row["result"]["content"][0]["text"]), plain[i])

    def test_hold_and_release_through_both_protocols(self):
        for poll_in_frame in (False, True):
            with self.subTest(poll_in_frame=poll_in_frame):
                self.check_hold(poll_in_frame)

    def check_hold(self, poll_in_frame):
        self.disk.write_bytes(build_polling_projector(poll_in_frame=poll_in_frame))
        requests = [
            {"cmd": "load_disk", "path": str(self.disk)},
            {"cmd": "send_input", "action": "down", "x": 10, "y": 20},
            {"cmd": "step_frames", "count": 40},
            {"cmd": "send_input", "action": "move", "x": 90, "y": 50},
            {"cmd": "send_input", "action": "up", "x": 90, "y": 50},
            {"cmd": "step_frames", "count": 1},
        ]
        plain = self.run_lines("--json-control", requests)
        self.assertEqual([r["mouse_down"] for r in plain], [False, True, True, True, False, False])
        self.assertEqual((plain[3]["tick"], plain[3]["frame"], plain[3]["mouse_x"]), (40, 1, 90))
        # Releasing a suspended exitFrame completes its original step.
        self.assertEqual((plain[4]["tick"], plain[4]["frame"]), (40, 2 if poll_in_frame else 1))
        self.assertEqual((plain[5]["tick"], plain[5]["frame"], plain[5]["handlers"]),
                         (41, 3, 5) if poll_in_frame else (41, 2, 3))
        self.assertTrue(all(r["loop_limits"] == 0 for r in plain))
        rpc = self.run_lines("--mcp", [
            dict(jsonrpc="2.0", id=i, method="tools/call",
                 params={"name": req["cmd"], "arguments": {k: v for k, v in req.items() if k != "cmd"}})
            for i, req in enumerate(requests)
        ])
        self.assertEqual([r["result"]["structuredContent"] for r in rpc], plain)
        self.assertFalse(any(r["result"]["isError"] for r in rpc))

    def test_handshake_notifications_and_recovery(self):
        rows = self.run_lines("--mcp", [
            "bad-json", [], dict(jsonrpc="2.0", id=0, method="initialize",
                                 params={"protocolVersion": "2025-06-18"}),
            dict(jsonrpc="2.0", method="notifications/initialized"),
            dict(jsonrpc="2.0", id=1, method="tools/list"),
            dict(jsonrpc="2.0", id=2, method="ping"),
        ])
        self.assertEqual(len(rows), 5)
        self.assertEqual([r["error"]["code"] for r in rows[:2]], [-32700, -32600])
        self.assertEqual(rows[2]["result"]["protocolVersion"], "2025-06-18")
        self.assertEqual({tool["name"] for tool in rows[3]["result"]["tools"]},
                         {"load_disk", "read_state", "step_frames", "send_input",
                          "capture_frame", "run_replay", "compare_trace"})
        self.assertEqual(rows[4]["result"], {})

    def test_native_score_boundary(self):
        for size in (36, 0, 19, 29, 35, 38, 39):
            with self.subTest(size=size):
                self.disk.write_bytes(build_score_with_trailer(size))
                result = subprocess.run([DEFAULT_RUNNER, self.disk, "--frames", "1", "--json"],
                                        text=True, capture_output=True, timeout=10)
                if size == 36:
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual(json.loads(result.stdout)["frame"], 2)
                else:
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn("score", result.stderr)

    def test_cli_failure_and_json(self):
        def run(*args):
            return subprocess.run([DEFAULT_RUNNER, self.disk, *args], text=True, capture_output=True, timeout=10)

        for args in [("--frames", "0"), ("--frames", "4x"), ("--click", "1"),
                     ("--click", "640,0"), ("--unknown",), ("--out-dir", self.disk)]:
            self.assertNotEqual(run(*args).returncode, 0)
        result = run("--json", "--frames", "3", "--click", "100,80")
        self.assertEqual(result.returncode, 0, result.stderr)
        state = json.loads(result.stdout)
        self.assertEqual((state["tick"], state["frame"], state["handlers"], state["mouse_x"]), (3, 1, 1, 100))
        self.disk.write_bytes(self.disk.read_bytes().replace(b"CSWV", b"abcd"))
        invalid = run("--json")
        self.assertNotEqual(invalid.returncode, 0)
        self.assertFalse(invalid.stdout)
        self.assertIn("score", invalid.stderr)

    def test_unsupported_or_incomplete_instruction_is_counted(self):
        for code in (b"\x1e", b"\x41"):
            self.disk.write_bytes(build_scripted_projector(code))
            state, = self.run_lines("--json-control", [{"cmd": "load_disk", "path": str(self.disk)}])
            self.assertEqual(state["unknown_opcodes"], 1)
