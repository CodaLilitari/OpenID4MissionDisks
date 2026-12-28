"""Event-aligned Windows observations for the long mission routes."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from test_d4_loader import ROOT, id4_verify
from test_disk5_reference import Image, digest, region
import id4_replay as replay


REFERENCE = ROOT / "tests/inputs/mission-windows.json"
INTERIOR = (1, 1, 639, 479)


class TestMissionReferences(unittest.TestCase):
    def test_catalog_and_sampling(self):
        routes = replay.mission_routes()
        files = {d["slug"]: d for d in id4_verify.load_known_files()["disks"]}
        refs = replay.read_json(REFERENCE)
        self.assertEqual(set(refs), set(routes))
        self.assertEqual({name.split("-")[0] for name in refs}, set(files))
        for name, entry in refs.items():
            with self.subTest(route=name):
                self.assertEqual(entry["projector_sha256"], files[name.split("-")[0]]["sha256"])
                samples = entry["samples"]
                self.assertTrue(samples)
                for sample in samples:
                    self.assertTrue(1 <= sample["tick"] <= routes[name]["frames"])
                    self.assertGreater(sample["windows_ms"], 0)
                    self.assertRegex(sample["sha256"], r"^[0-9a-f]{64}$")
                    left, top, right, bottom = sample.get("rect", INTERIOR)
                    self.assertTrue(0 < left < right < 640 and 0 < top < bottom < 480)
        # The damage indicator persists after the unopposed pass. For
        # two shots along the same pointer path it stays at its initial value.
        def meter(name, tick):
            return next(s["sha256"] for s in refs[name]["samples"]
                        if s["tick"] == tick and s.get("rect") == [6, 428, 146, 464])

        for name in ("bomber-move", "bomber-hits"):
            self.assertEqual(meter(name, 304), meter(name, 320))
        self.assertNotEqual(meter("bomber-move", 320), meter("bomber-hits", 320))
        self.assertEqual(meter("bomber-move", 259), meter("bomber-hits", 320))
        # Each promotion changes the displayed rank and the shield strip.
        promotions = [s for s in refs["bomber-win"]["samples"]
                      if s["tick"] in (354, 547, 740, 935, 1126) and "rect" not in s]
        self.assertEqual(len({s["sha256"] for s in promotions}), 5)
        self.assertEqual([s["windows_ms"] for s in promotions],
                         sorted(s["windows_ms"] for s in promotions))

        ending = [s["tick"] for s in refs["bomber-win"]["samples"]
                  if 1290 <= s["tick"] <= 1301 and "rect" not in s]
        self.assertEqual(ending, list(range(1290, 1302)))

        # The result loops independently of the click. Compare the full
        # picture at both phases, including the dial and pointer tips.
        def interiors(name):
            return {s["tick"]: s for s in refs[name]["samples"] if "rect" not in s}

        lab = interiors("science-win")
        self.assertEqual([lab[t]["windows_ms"] for t in (1692, 1696)], [595697, 603730])
        self.assertNotEqual(lab[1692]["sha256"], lab[1696]["sha256"])
        self.assertEqual(routes["science-win"]["events"][-3]["tick"], 1697)
        stripes = interiors("warrior-win")
        self.assertEqual([stripes[t]["windows_ms"] for t in (116, 881, 883, 887)],
                         [29522, 292011, 308726, 309644])
        pilot = interiors("steve-win")
        self.assertEqual([pilot[t]["windows_ms"] for t in (219, 590)], [42813, 128987])
        radar = [s for s in refs["supreme-win"]["samples"] if s.get("run") == "radar"]
        self.assertEqual({(s["tick"], s["windows_ms"]) for s in radar}, {(102, 2711)})
        self.assertEqual(len({tuple(s["rect"]) for s in radar}), 4)

        indicator = [s["sha256"] for s in refs["prez-win"]["samples"] if s.get("run") == "indicator"]
        self.assertEqual(len(indicator), 3)
        self.assertEqual(indicator[0], indicator[2])
        self.assertNotEqual(indicator[0], indicator[1])

        # This result used to have two partial checks around a collapsed
        # text field. Require the entire picture, including that field.
        result = {t: s["sha256"] for t, s in pilot.items() if 464 <= t <= 498}
        self.assertEqual(set(result), {464, 465, 466, 477, 498})
        self.assertEqual(len(set(result.values())), 4)
        self.assertEqual(result[465], result[498])

        for name, first_page in (("alien_f-tour", 209), ("f18-tour", 206)):
            samples = refs[name]["samples"]
            self.assertTrue(all(a["tick"] < b["tick"] and a["windows_ms"] < b["windows_ms"]
                                for a, b in zip(samples, samples[1:])))
            images = {s["tick"]: s["sha256"] for s in samples if "rect" not in s}
            self.assertNotEqual(images[141], images[146])
            turns = [s["tick"] for s in routes[name]["checkpoints"]
                     if 148 <= s["tick"] < first_page and s.get("mouse_down") and "frame_crc32" in s]
            self.assertEqual(len(turns), 6)
            self.assertEqual(len({images[t] for t in turns}), 6)
            gallery = [s["sha256"] for s in samples if first_page <= s["tick"] <= first_page + 60]
            self.assertEqual(len(gallery), 5)
            # The pointer still highlights the menu button on the first
            # visit to page one. Page two is identical on both passes.
            self.assertEqual(len(set(gallery)), 4)
            self.assertEqual(gallery[1], gallery[3])
            self.assertNotEqual(gallery[0], gallery[4])

    def installed(self):
        folder = Path(os.environ["ID4_POWERDS_DIR"])
        report = id4_verify.verify_disks(folder)
        self.assertTrue(report["ok"])
        if folder.is_file():
            folder = folder.parent
        return {f["disk"]: folder / f["path"] for f in report["files"] if f["status"] == "verified"}

    @unittest.skipUnless(os.getenv("ID4_POWERDS_DIR") and os.getenv("ID4_STAGE_TEST"),
                         "Requires installed disks and the stage test binary")
    def test_radar_limits_and_held_rotation(self):
        installed = self.installed()
        for number in (1, 8, 9):
            with self.subTest(disk=number):
                if number not in installed:
                    self.skipTest(f"Disk {number} is not installed")
                subprocess.run([os.environ["ID4_STAGE_TEST"], installed[number]], check=True, timeout=45)

    @unittest.skipUnless(os.getenv("ID4_POWERDS_DIR") and replay.DEFAULT_RUNNER.is_file() and Image,
                         "Requires Disk 10, a headless runner and Pillow")
    def test_aim_before_ground_attack(self):
        disk = self.installed().get(10)
        if not disk:
            self.skipTest("Disk 10 is not installed")
        # Compare two input phases at the same point and score frame. Both
        # select channel 13. Only the earlier move places the ship in time.
        cards = replay.mission_routes()["bomber-win"]["events"][:4]
        # The original study panels at 116,430 and 243,082 ms establish
        # the two visible outcomes. They do not measure input latency.
        outcomes = [
            (201, (0, 0), "2bdb9142e43da6cbcb7eb1a79a43237e14e97f5fa16b8329859f51433536d783"),
            (200, (205, 206), "2c875e4dbb06eeb5704740d2cefb3ff94ed5f348c4062f5cfce00c09bc415d09"),
        ]
        for aim, sounds, expected in outcomes:
            events = cards + [dict(tick=t, action=a, x=x, y=y) for t, a, x, y in (
                (54, "move", 44, 234),
                (183, "move", 444, 443), (184, "down", 444, 443), (186, "up", 444, 443),
                (187, "move", 44, 234),
                (aim, "move", 85, 288), (201, "down", 85, 288), (203, "up", 85, 288),
                (204, "move", 44, 234),
                (209, "move", 557, 446), (210, "down", 557, 446), (213, "up", 557, 446),
            )]
            with (self.subTest(aim=aim), tempfile.TemporaryDirectory() as tmp,
                  replay.Session(replay.DEFAULT_RUNNER, disk) as session):
                for row in replay.observations(session, 213, events):
                    if row["tick"] == 201:
                        self.assertEqual((row["frame"], row["click_on"]), (220, 13))
                        self.assertEqual((row["sound1"], row["sound2"]), sounds)
                    if row["tick"] == 210:
                        self.assertEqual((row["frame"], row["click_on"]), (204, 42))
                        path = Path(tmp) / "study.png"
                        session.capture(path)
                        with Image.open(path) as im:
                            self.assertEqual(digest(region(im.tobytes(), (49, 207, 132, 346))), expected)

    @unittest.skipUnless(os.getenv("ID4_POWERDS_DIR") and replay.DEFAULT_RUNNER.is_file() and Image,
                         "Requires Disk 10, a headless runner and Pillow")
    def test_study_last_building(self):
        disk = self.installed().get(10)
        if not disk:
            self.skipTest("Disk 10 is not installed")
        # Reproduce the observed board independently of the host's timing.
        # Take one hit. Leave the building on channel 14 standing.
        events = [e for e in replay.mission_routes()["bomber-win"]["events"]
                  if e["tick"] <= 349 and e["tick"] not in (264, 266, 311, 313)]
        events.extend({"tick": tick, "action": action, "x": 557, "y": 446}
                      for tick, action in ((353, "move"), (354, "down"), (357, "up")))
        # Original interiors at 178,302 ms and 181,837 ms, respectively.
        grid = "6a59922857fdad29cc044825732a45d377c02b3838dfc00f1025cb8e60be4938"
        radar = "b8b63b4cf23e6b5ecca620ed87a119d7835ea61c0b3ea53525fc9ecafa8621a6"
        with tempfile.TemporaryDirectory() as tmp, replay.Session(replay.DEFAULT_RUNNER, disk) as session:
            seen = []
            for state in replay.observations(session, 357, events):
                tick = state["tick"]
                if tick < 353:
                    continue
                self.assertEqual(state["mouse_down"], 354 <= tick < 357)
                if tick >= 354:
                    self.assertEqual(state["click_on"], 42)
                path = Path(tmp) / f"{tick}.png"
                session.capture(path)
                with Image.open(path) as im:
                    seen.append(digest(region(im.tobytes(), INTERIOR)))
            self.assertEqual(seen, [radar, grid, grid, grid, radar])

    @unittest.skipUnless(os.getenv("ID4_POWERDS_DIR") and replay.DEFAULT_RUNNER.is_file() and Image,
                         "Requires original projectors, a headless runner and Pillow")
    def test_windows_checkpoints(self):
        installed = self.installed()
        routes = replay.mission_routes()
        catalog = {d["slug"]: d for d in id4_verify.load_known_files()["disks"]}
        count = 0
        for name, entry in replay.read_json(REFERENCE).items():
            disk = installed.get(catalog[name.split("-")[0]]["disk"])
            if not disk:
                continue
            count += 1
            route = routes[name]
            with self.subTest(route=name), tempfile.TemporaryDirectory() as tmp:
                self.assertEqual(digest(disk.read_bytes()), entry["projector_sha256"])
                samples = {}
                for sample in entry["samples"]:
                    samples.setdefault(sample["tick"], []).append(sample)
                with replay.Session(replay.DEFAULT_RUNNER, disk) as session:
                    rows = []
                    for row in replay.observations(session, route["frames"], route["events"]):
                        tick = row["tick"]
                        self.assertEqual(tick, len(rows))
                        rows.append(row)
                        if tick not in samples:
                            continue
                        path = Path(tmp) / f"{tick}.png"
                        session.capture(path)
                        with Image.open(path) as im:
                            self.assertEqual((im.size, im.mode), ((640, 480), "RGB"))
                            pixels = im.tobytes()
                        path.unlink()
                        for sample in samples.pop(tick):
                            box = sample.get("rect", INTERIOR)
                            self.assertEqual(digest(region(pixels, box)), sample["sha256"],
                                             f"{name} tick {tick}, Windows {sample['windows_ms']} ms")
                    self.assertFalse(samples)
                    self.assertEqual(len(rows), route["frames"] + 1)
                    self.assertIsNone(replay.checkpoint_difference({"states": rows}, route["checkpoints"]))
                    for key in ("unknown_opcodes", "unresolved_calls", "loop_limits"):
                        self.assertEqual(session.state[key], 0, key)
                    if session.state["mode"] == "static":
                        self.assertEqual(session.state["static_calls"], session.state["handlers"])
                        self.assertGreater(session.state["static_calls"], 0)
        if not count:
            self.skipTest("No matching projectors for the extended references")
