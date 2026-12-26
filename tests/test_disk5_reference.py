"""Event-aligned checks against independent Win16 observations. See docs/disk5-reference.md."""
import hashlib
import os
from pathlib import Path
import tempfile
import unittest

from test_d4_loader import ROOT, id4_verify
from id4_replay import DEFAULT_RUNNER, Session, observations, read_json

try:
    from PIL import Image
except ImportError:
    Image = None


def digest(data):
    return hashlib.sha256(data).hexdigest()


def region(rgb, box):
    left, top, right, bottom = box
    return b"".join(rgb[(y * 640 + left) * 3:(y * 640 + right) * 3] for y in range(top, bottom))


@unittest.skipUnless(os.getenv("ID4_POWERDS_DIR") and DEFAULT_RUNNER.is_file() and Image,
                     "Requires local Disk 5, a headless runner and Pillow")
class TestDisk5Reference(unittest.TestCase):
    def test_win16_checkpoints(self):
        inputs = ROOT / "tests/inputs"
        ref = read_json(inputs / "steve-win16.json")
        folder = Path(os.environ["ID4_POWERDS_DIR"])
        report = id4_verify.verify_disks(folder)
        self.assertTrue(report["ok"])
        paths = [item["path"] for item in report["files"]
                 if item["status"] == "verified" and item["disk"] == 5]
        if not paths:
            self.skipTest("Disk 5 is not installed")
        disk = (folder if folder.is_dir() else folder.parent) / paths[0]
        self.assertEqual(digest(disk.read_bytes()), ref["projector_sha256"])

        def assert_change(expected, before, after):
            a, b = (region(rgb, expected["rect"]) for rgb in (before, after))
            mask = bytes(a[i:i + 3] != b[i:i + 3] for i in range(0, len(a), 3))
            self.assertEqual(sum(mask), expected["changed_pixels"])
            self.assertEqual(digest(mask), expected["mask_sha256"])

        def checkpoints(route, stops):
            events = read_json(inputs / (route + ".json"))
            frames = {}
            with tempfile.TemporaryDirectory() as tmp, Session(DEFAULT_RUNNER, disk) as session:
                for row in observations(session, 176, events):
                    t = row["tick"]
                    if t in stops:
                        self.assertEqual(row["waiting_for_input"], t in (15, 27, 39))
                        dest = Path(tmp) / f"{t}.png"
                        session.capture(dest)
                        with Image.open(dest) as img:
                            self.assertEqual((img.size, img.mode), ((640, 480), "RGB"))
                            frames[t] = img.tobytes()
                self.assertEqual(tuple(frames), stops)
                if session.state["mode"] == "static":
                    self.assertEqual(session.state["static_calls"], session.state["handlers"])
                    self.assertGreater(session.state["static_calls"], 0)
            return frames

        stops = (15, 27, 39, 120, 123, 137, 149, 150, 151, 164, 176)
        frames = checkpoints("steve-cockpit", stops)
        # The top scanline differs in Wine. Compare every other row of each card.
        self.assertEqual([digest(frames[t][640 * 3:]) for t in stops[:3]],
                         ref["cards_rgb_sha256_excluding_row_zero"])
        cockpit = ref["cockpit"]
        self.assertEqual(digest(region(frames[120], cockpit["rect"])), cockpit["rgb_sha256"])
        # The original lamp showed no local change after either release.
        lamp = (568, 37, 595, 81)
        for t in (123, 137):
            self.assertEqual(region(frames[120], lamp), region(frames[t], lamp))
        note = ref["note"]
        assert_change(note, frames[149], frames[150])
        self.assertEqual(digest(region(frames[150], note["rect"])), note["held_rgb_sha256"])
        self.assertEqual(region(frames[149], note["rect"]), region(frames[151], note["rect"]))
        # This checks the footprint only. Some panel colors still disagree.
        self.assertEqual(region(frames[151], ref["panel"]["rect"]), region(frames[164], ref["panel"]["rect"]))
        assert_change(ref["panel"], frames[164], frames[176])

        for name in ("steve-hold", "steve-drag"):
            with self.subTest(route=name):
                held = checkpoints(name, (121, 122, 140, 163, 164))
                for t in (122, 140, 163):
                    assert_change(note, held[121], held[t])
                    self.assertEqual(digest(region(held[t], note["rect"])), note["held_rgb_sha256"])
                self.assertEqual(region(held[121], note["rect"]), region(held[164], note["rect"]))
