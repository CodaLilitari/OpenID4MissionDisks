"""Regression against the project's own observations. No Win16 reference is implied."""
import hashlib
import json
import os
from pathlib import Path
import unittest

from test_d4_loader import ROOT, id4_verify
from id4_replay import DEFAULT_RUNNER, read_json, record


@unittest.skipUnless(os.getenv("ID4_POWERDS_DIR") and DEFAULT_RUNNER.is_file(),
                     "Set ID4_POWERDS_DIR and build the dynamic headless runner")
class TestRetail(unittest.TestCase):
    def test_recorded_observations(self):
        directory = Path(os.environ["ID4_POWERDS_DIR"])
        report = id4_verify.verify_disks(directory)
        self.assertTrue(report["ok"])
        root = directory if directory.is_dir() else directory.parent
        inputs = ROOT / "tests/inputs"
        hashes = read_json(inputs / "headless-v1.json")
        disks = {rec["disk"]: rec for rec in id4_verify.load_known_files()["disks"]}

        def check_run(name, frames, events):
            trace = record(DEFAULT_RUNNER, path, frames, events)
            self.assertEqual(trace["mode"], "dynamic")
            encoded = json.dumps(trace, separators=(",", ":"), sort_keys=True).encode()
            self.assertEqual(hashlib.sha256(encoded).hexdigest(), hashes[name])
            return trace["states"]

        for entry in report["files"]:
            if entry["status"] != "verified":
                continue
            rec = disks[entry["disk"]]
            path = root / entry["path"]
            with self.subTest(disk=rec["slug"]):
                info = id4_verify.parse_director4_summary(path.read_bytes())
                self.assertEqual(info["frames"], rec["frames"])
                self.assertEqual(info["mv93_offset"], rec["mv93_offset"])
                self.assertEqual(info["director_version"], "0x045d")
                self.assertEqual(info["stage"], "640x480")
                check_run(rec["slug"], 120, [])
                if rec["slug"] == "steve":
                    rows = check_run("steve-input", 176, read_json(inputs / "steve.json"))
                    self.assertEqual([rows[t]["click_on"] for t in (122, 136, 150, 164)], [10, 10, 5, 8])
                    self.assertEqual([rows[t]["sound1"] for t in (123, 137, 165)], [100, 100, 91])
