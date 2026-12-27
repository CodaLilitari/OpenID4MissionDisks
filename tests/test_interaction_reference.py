"""Control routes and original-player samples for the other ten Mission Disks."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from test_d4_loader import ROOT, id4_verify
from test_disk5_reference import Image, digest, region
import id4_replay as replay


INPUTS = ROOT / "tests/inputs"
INTERIOR = [1, 1, 639, 479]


def sample(rgb, ref):
    pixels = region(rgb, ref["rect"])
    if "colors" not in ref:
        return digest(pixels)
    # Preserve the original two green intensity masks on Disk 3 even
    # where we can now compare the rest of the image independently.
    colors = {bytes(c): i for i, c in enumerate(ref["colors"], 1)}
    return digest(bytes(colors.get(pixels[i:i + 3], 0) for i in range(0, len(pixels), 3)))


class TestRoutes(unittest.TestCase):
    def test_all_routes_and_original_references(self):
        routes = replay.interaction_routes()
        refs = replay.read_json(INPUTS / "interactions-windows.json")
        self.assertEqual(set(refs), set(routes) - {"steve"})
        catalog = {d["slug"]: d for d in id4_verify.load_known_files()["disks"]}
        self.assertEqual(set(routes), set(catalog))
        for slug, route in routes.items():
            with self.subTest(slug=slug):
                if slug == "steve":
                    self.assertEqual(route["events"], replay.read_json(INPUTS / "steve-cockpit.json"))
                    continue
                ref = refs[slug]
                self.assertEqual(ref["projector_sha256"], catalog[slug]["sha256"])
                left, top, right, bottom = ref["rect"]
                self.assertTrue(0 < left < right < 640 and 0 < top < bottom < 480)
                ticks = [s["tick"] for s in ref["samples"]]
                self.assertEqual(ticks, sorted(set(ticks)))
                press = next(e["tick"] for e in route["events"] if e["action"] == "down")
                self.assertTrue(0 <= ticks[0] < press < ticks[-1] <= route["frames"])
                self.assertGreater(len({s["sha256"] for s in ref["samples"]}), 1)
                interior = ref.get("interior", [])
                for key in ("tick", "windows_ms"):
                    values = [s[key] for s in interior]
                    self.assertEqual(values, sorted(set(values)))
                for s in interior:
                    self.assertTrue(0 <= s["tick"] <= route["frames"])
                    self.assertGreater(s["windows_ms"], 0)
                    self.assertRegex(s["sha256"], r"^[0-9a-f]{64}$")
                if slug == "science":
                    self.assertEqual([s["tick"] for s in interior], list(range(123, 147)))
                    self.assertEqual(len({s["sha256"] for s in interior}), 24)

    def test_fixed_sweep_options(self):
        for options in (dict(frames=120), dict(seed=11), dict(advance_waits=True)):
            args = dict(frames=None, seed=replay.SEED, interactions=True)
            args.update(options)
            with self.subTest(options=options), self.assertRaisesRegex(ValueError, "fixed inputs"):
                replay.sweep(None, INPUTS, None, **args)

    def test_sweep_fails_when_both_modes_miss(self):
        route = dict(frames=2, input="control.json", events=[{}, {}],
                     checkpoints=[dict(tick=1, click_on=7), dict(tick=2, mouse_down=False)])
        disks = [dict(disk=1, slug="control", handlers=2, sha1="a" * 40)]
        files = [dict(disk=1, path="movie.exe", status="verified")]
        actual = dict(tick=1, click_on=0, different_pixels=80)
        end = dict(tick=2, mouse_down=False, different_pixels=20, loop_limits=0,
                   unresolved_calls=0, unknown_opcodes=0)
        trace = dict(sha1=disks[0]["sha1"], mode="dynamic", states=[{}, actual, end])
        report = dict(matched=True, frames=2, mode="static", static_fns=2, static_calls=1, handlers=1)
        with (patch.object(replay, "interaction_routes", return_value={"control": route}),
              patch.object(replay, "load_known_files", return_value=dict(disks=disks)),
              patch.object(replay, "verify_disks", return_value=dict(ok=True, files=files)),
              patch.object(replay, "record", return_value=trace),
              patch.object(replay, "compare", return_value=report)):
            result = replay.sweep(None, INPUTS, None, None, replay.SEED, interactions=True)
        self.assertFalse(result["ok"])
        self.assertTrue(result["disks"][0]["matched"])
        self.assertEqual(result["disks"][0]["checkpoint_difference"],
                         dict(tick=1, field="click_on", expected=7, actual=0))
        self.assertEqual((result["total_steps"], result["events"], result["checkpoints"]), (2, 2, 2))

    def test_missing_button_and_bad_route(self):
        stops = [dict(tick=1, frame=4, mouse_down=True, click_on=7)]
        trace = {"states": [{}, stops[0].copy()]}
        self.assertIsNone(replay.checkpoint_difference(trace, stops))
        trace["states"][1]["click_on"] = 8
        self.assertEqual(replay.checkpoint_difference(trace, stops),
                         dict(tick=1, field="click_on", expected=7, actual=8))
        original = replay.read_json
        routes = original(INPUTS / "interaction-routes.json")
        routes["supreme"]["checkpoints"] = stops
        with patch.object(replay, "read_json", side_effect=lambda path:
                          routes if path.name == "interaction-routes.json" else original(path)):
            with self.assertRaisesRegex(ValueError, "supreme"):
                replay.interaction_routes()


@unittest.skipUnless(os.getenv("ID4_POWERDS_DIR") and os.getenv("ID4_STAGE_TEST"),
                     "Requires local Disk 10 and the stage test binary")
class TestSynchronousBeam(unittest.TestCase):
    def test_transient_beam(self):
        root = Path(os.environ["ID4_POWERDS_DIR"])
        report = id4_verify.verify_disks(root)
        self.assertTrue(report["ok"])
        paths = [item["path"] for item in report["files"]
                 if item["status"] == "verified" and item["disk"] == 10]
        if not paths:
            self.skipTest("Disk 10 is not installed")
        disk = (root if root.is_dir() else root.parent) / paths[0]
        subprocess.run([os.environ["ID4_STAGE_TEST"], disk], check=True, timeout=30)


@unittest.skipUnless(os.getenv("ID4_POWERDS_DIR") and replay.DEFAULT_RUNNER.is_file() and Image,
                     "Requires local projectors, a headless runner and Pillow")
class TestInteractionReference(unittest.TestCase):
    def test_original_samples(self):
        root = Path(os.environ["ID4_POWERDS_DIR"])
        report = id4_verify.verify_disks(root)
        self.assertTrue(report["ok"])
        folder = root if root.is_dir() else root.parent
        installed = {f["disk"]: folder / f["path"] for f in report["files"] if f["status"] == "verified"}
        routes = replay.interaction_routes()
        refs = replay.read_json(INPUTS / "interactions-windows.json")
        if not installed.keys() - {5}:
            self.skipTest("Only Disk 5 is installed")
        for entry in id4_verify.load_known_files()["disks"]:
            slug = entry["slug"]
            if slug not in refs or entry["disk"] not in installed:
                continue
            with self.subTest(disk=entry["disk"]):
                disk = installed[entry["disk"]]
                ref, route = refs[slug], routes[slug]
                self.assertEqual(digest(disk.read_bytes()), ref["projector_sha256"])
                expected = {s["tick"]: s["sha256"] for s in ref["samples"]}
                full = {s["tick"]: s for s in ref.get("interior", [])}
                actual, rows = {}, []
                with tempfile.TemporaryDirectory() as tmp, replay.Session(replay.DEFAULT_RUNNER, disk) as player:
                    for row in replay.observations(player, route["frames"], route["events"]):
                        rows.append(row)
                        tick = row["tick"]
                        if tick in expected or tick in full:
                            dest = Path(tmp) / f"{tick}.png"
                            player.capture(dest)
                            with Image.open(dest) as image:
                                self.assertEqual((image.size, image.mode), ((640, 480), "RGB"))
                                rgb = image.tobytes()
                            if tick in expected:
                                actual[tick] = sample(rgb, ref)
                            if tick in full:
                                source = full[tick]
                                self.assertEqual(digest(region(rgb, INTERIOR)), source["sha256"],
                                                 f"{slug} tick {tick}, Windows {source['windows_ms']} ms")
                    self.assertEqual(len(rows), route["frames"] + 1)
                    self.assertIsNone(replay.checkpoint_difference({"states": rows}, route["checkpoints"]))
                    self.assertEqual(actual, expected)
                    if player.state["mode"] == "static":
                        self.assertEqual(player.state["static_calls"], player.state["handlers"])
                        self.assertGreater(player.state["static_calls"], 0)
