"""Event-aligned checks against independent Win16 observations. See docs/windows-reference.md."""
import hashlib
import os
from pathlib import Path
import subprocess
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


@unittest.skipUnless(os.getenv("ID4_POWERDS_DIR"), "Requires a local copy of Disk 5")
class TestDisk5Reference(unittest.TestCase):
    def setUp(self):
        inputs = ROOT / "tests/inputs"
        self.ref = read_json(inputs / "steve-win16.json")
        folder = Path(os.environ["ID4_POWERDS_DIR"])
        report = id4_verify.verify_disks(folder)
        self.assertTrue(report["ok"])
        paths = [item["path"] for item in report["files"]
                 if item["status"] == "verified" and item["disk"] == 5]
        if not paths:
            self.skipTest("Disk 5 is not installed")
        disk = (folder if folder.is_dir() else folder.parent) / paths[0]
        self.assertEqual(digest(disk.read_bytes()), self.ref["projector_sha256"])
        self.disk = disk

    @unittest.skipUnless(os.getenv("ID4_STAGE_TEST"), "Requires the stage test binary")
    def test_synchronous_panel(self):
        subprocess.run([os.environ["ID4_STAGE_TEST"], self.disk], check=True, timeout=30)

    @unittest.skipUnless(DEFAULT_RUNNER.is_file() and Image, "Requires a headless runner and Pillow")
    def test_win16_checkpoints(self):
        disk, ref = self.disk, self.ref
        inputs = ROOT / "tests/inputs"
        windows = read_json(inputs / "steve-windows.json")
        self.assertEqual(windows["projector_sha256"], ref["projector_sha256"])

        def assert_change(expected, before, after):
            a, b = (region(rgb, expected["rect"]) for rgb in (before, after))
            mask = bytes(a[i:i + 3] != b[i:i + 3] for i in range(0, len(a), 3))
            self.assertEqual(sum(mask), expected["changed_pixels"])
            self.assertEqual(digest(mask), expected["mask_sha256"])

        def checkpoints(route, stops):
            events = read_json(inputs / (route + ".json"))
            frames = {}
            with tempfile.TemporaryDirectory() as tmp, Session(DEFAULT_RUNNER, disk) as session:
                for row in observations(session, max(stops), events):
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

        # Exercise every observed combination of the two cockpit lights and
        # the open-panel indicator. Input ticks are local, not capture times.
        stops = (15, 27, 39, *range(66, 70), 120, 123, 137, 149, 150, 151, 164,
                 *range(165, 177), 178, 189)
        frames = checkpoints("steve-cockpit", stops)
        # The top scanline differs in Wine. Compare every other row of each card.
        self.assertEqual([digest(frames[t][640 * 3:]) for t in stops[:3]],
                         ref["cards_rgb_sha256_excluding_row_zero"])
        # Windows GDI and Wine disagree on some patterned fills and ovals.
        # Exclude the one-pixel window edge, which varies even within a run.
        interior = {t: digest(region(rgb, windows["rect"])) for t, rgb in frames.items()}
        self.assertEqual([interior[t] for t in stops[:3]], windows["cards_rgb_sha256"])
        self.assertEqual(sorted({interior[t] for t in stops if 66 <= t <= 164 and t != 150}),
                         windows["cockpit_rgb_sha256"])
        self.assertEqual(interior[150], windows["held_rgb_sha256"])
        self.assertEqual(sorted({interior[t] for t in stops if t >= 165}), windows["open_rgb_sha256"])
        indicator = windows["indicator"]
        colors = [digest(region(frames[t], indicator["rect"])) for t in range(165, 177)]
        # The final synchronous redraw in this route is amber. The following
        # score step changes 105 pixels to the alternate indicator state.
        self.assertEqual(colors, [indicator["amber_rgb_sha256"], indicator["red_rgb_sha256"]] * 6)
        # The original lamp showed no local change after either release.
        lamp = (568, 37, 595, 81)
        for t in (123, 137):
            self.assertEqual(region(frames[120], lamp), region(frames[t], lamp))
        note = ref["note"]
        assert_change(note, frames[149], frames[150])
        self.assertEqual(digest(region(frames[150], note["rect"])), note["held_rgb_sha256"])
        self.assertEqual(region(frames[149], note["rect"]), region(frames[151], note["rect"]))
        # Independently check the footprint observed on Wine, including the edge.
        self.assertEqual(region(frames[151], ref["panel"]["rect"]), region(frames[164], ref["panel"]["rect"]))
        assert_change(ref["panel"], frames[164], frames[176])

        for name in ("steve-hold", "steve-drag"):
            with self.subTest(route=name):
                held = checkpoints(name, (121, 122, 140, 163, 164))
                for t in (122, 140, 163):
                    assert_change(note, held[121], held[t])
                    self.assertEqual(digest(region(held[t], note["rect"])), note["held_rgb_sha256"])
                self.assertEqual(region(held[121], note["rect"]), region(held[164], note["rect"]))
