"""Exercise replay, diagnostics and capture against the native headless runner."""

import copy
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

from test_d4_loader import ROOT, build_scripted_projector
import id4_replay as replay


RUNNER = replay.DEFAULT_RUNNER


@unittest.skipUnless(RUNNER.is_file(), "Build id4_headless or set ID4_HEADLESS")
class TestReplay(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="id4-replay-")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.disk = self.root / "input files" / "synthetic.exe"
        self.disk.parent.mkdir()
        self.disk.write_bytes(build_scripted_projector())
        self.events = [
            dict(tick=1, action="click", x=75, y=60),
            dict(tick=1, action="down", x=0, y=479),
            dict(tick=2, action="move", x=639, y=0),
            dict(tick=3, action="up", x=22, y=77),
            dict(tick=4, action="double", x=5, y=4),
        ]

    def test_deterministic_record_and_replay(self):
        args = (RUNNER, self.disk, 4, self.events, 0xffffffff)
        trace = replay.record(*args)
        self.assertEqual(trace, replay.record(*args))
        self.assertEqual(trace["sha1"], hashlib.sha1(self.disk.read_bytes()).hexdigest())
        rows = trace["states"]
        self.assertEqual(rows[0]["rng"], 0xffffffff)
        self.assertEqual(rows[0]["handlers"], 1)
        self.assertEqual([(r["tick"], r["mouse_x"], r["mouse_y"], r["mouse_down"]) for r in rows],
                         [(0, 320, 240, False), (1, 0, 479, True), (2, 639, 0, True),
                          (3, 22, 77, False), (4, 5, 4, False)])
        # The fixture's stage is solid black in the native 0xAARRGGBB buffer.
        self.assertEqual(rows[0]["frame_crc32"], zlib.crc32(b"\0\0\0\xff" * (640 * 480)))
        self.assertEqual(rows[0]["different_pixels"], 0)
        report = replay.compare(RUNNER, self.disk, trace)
        self.assertTrue(report["matched"])
        self.assertEqual(report["matched_steps"], 4)
        self.assertIsNone(report["first_difference"])

    def test_first_difference_including_initial_state(self):
        trace = replay.record(RUNNER, self.disk, 4, self.events)
        trace["events"][2]["x"] = 12
        trace["states"][3]["frame_crc32"] ^= 1
        report = replay.compare(RUNNER, self.disk, trace)
        self.assertFalse(report["matched"])
        self.assertEqual(report["matched_steps"], 1)
        self.assertEqual(report["first_difference"],
                         dict(tick=2, field="mouse_x", expected=639, actual=12))
        trace["states"][0]["frame_crc32"] ^= 1
        report = replay.compare(RUNNER, self.disk, trace)
        self.assertEqual(report["matched_steps"], 0)
        self.assertEqual(report["first_difference"]["tick"], 0)
        self.assertEqual(report["first_difference"]["field"], "frame_crc32")

    def test_different_projector_is_an_error(self):
        trace = replay.record(RUNNER, self.disk, 1, [])
        self.disk.write_bytes(build_scripted_projector(b"\x41\x01\x01"))
        with self.assertRaisesRegex(ValueError, "different projector"):
            replay.compare(RUNNER, self.disk, trace)

    def test_malformed_trace_is_an_error(self):
        trace = replay.record(RUNNER, self.disk, 1, [])
        for key, value in (("format", "unknown"), ("seed", True), ("seed", 0),
                           ("seed", 2**32), ("mode", "other"), ("frames", replay.MAX_STEPS + 1),
                           ("states", trace["states"][:1]), ("events", {})):
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                replay.compare(RUNNER, self.disk, {**trace, key: value})
        for key, value in (("tick", 2), ("handlers", True), ("quit", 0), ("extra", 0)):
            malformed = copy.deepcopy(trace)
            malformed["states"][1][key] = value
            with self.subTest(key=key), self.assertRaises(ValueError):
                replay.compare(RUNNER, self.disk, malformed)

    def test_invalid_input_and_step_leave_the_session_unchanged(self):
        with replay.Session(RUNNER, self.disk) as session:
            initial = session.state
            for count in (0, True, 1.5, replay.MAX_STEPS + 1):
                with self.subTest(count=count), self.assertRaises(ValueError):
                    session.step(count)
            for change in (dict(x=-1), dict(y=480), dict(x=640), dict(x=False), dict(action="bad")):
                event = {**self.events[0], **change}
                with self.subTest(change=change), self.assertRaises(ValueError):
                    session.send_input(event["action"], event["x"], event["y"])
            for change in (dict(tick=0), dict(tick=2), dict(tick=True), dict(extra=0)):
                with self.subTest(change=change), self.assertRaises(ValueError):
                    list(replay.observations(session, 1, [{**self.events[0], **change}]))
            self.assertEqual(session.request("read"), initial)
            self.assertEqual(session.step(2)["tick"], 2)

    def test_capture_is_read_only_and_exclusive(self):
        dest = self.root / "stage.png"
        with replay.Session(RUNNER, self.disk) as session:
            state = session.step()
            result = session.capture(dest)
            image = dest.read_bytes()
            self.assertEqual(image[:8], b"\x89PNG\r\n\x1a\n")
            self.assertEqual(struct.unpack_from(">II", image, 16), (640, 480))
            self.assertEqual(result["sha256"], hashlib.sha256(image).hexdigest())
            self.assertEqual(result["frame_crc32"], state["frame_crc32"])
            self.assertEqual(session.state, state)
            with self.assertRaises(FileExistsError):
                session.capture(dest)
            with self.assertRaises(ValueError):
                session.capture(self.disk.with_suffix(".png"))
            self.assertEqual(dest.read_bytes(), image)
            self.assertFalse(self.disk.with_suffix(".png").exists())

    def cli(self, *args, expected=0):
        result = subprocess.run([sys.executable, "-B", ROOT / "tools/id4_replay.py", *args],
                                text=True, capture_output=True, timeout=30)
        self.assertEqual(result.returncode, expected, result.stdout + result.stderr)
        if expected == 1:
            self.assertTrue(result.stderr)
            self.assertNotIn("Traceback", result.stderr)
            self.assertEqual(result.stdout, "")
            return None
        return json.loads(result.stdout)

    def test_cli_match_mismatch_and_error_exit_codes(self):
        path = self.root / "recording.id4trace"
        events = self.root / "events.json"
        events.write_text(json.dumps(self.events), encoding="utf-8")
        args = ("record", self.disk, path, "--frames", "4", "--events", events, "--seed", "88")
        result = self.cli(*args)
        self.assertEqual(result["seed"], 88)
        self.assertTrue(self.cli("compare", self.disk, path)["matched"])
        self.cli(*args, expected=1)
        self.cli("record", self.disk, self.disk.with_suffix(".id4trace"), "--frames", "1", expected=1)
        trace = replay.read_json(path)
        self.assertEqual(trace["events"], self.events)
        trace["states"][-1]["frame_crc32"] ^= 1
        path.write_text(json.dumps(trace), encoding="utf-8")
        mismatch = self.cli("compare", self.disk, path, expected=2)
        self.assertFalse(mismatch["matched"])
        self.assertEqual(mismatch["first_difference"]["tick"], 4)
        path.write_text("{", encoding="utf-8")
        self.cli("compare", self.disk, path, expected=1)
        self.cli("sweep", self.disk.parent, "--static", RUNNER, expected=1)
