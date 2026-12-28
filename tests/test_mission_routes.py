"""Extended playthrough fixtures. No installed movies required for these tests."""
import unittest
from unittest.mock import patch

from test_d4_loader import ROOT, id4_verify
import id4_replay as replay


INPUTS = ROOT / "tests/inputs"


class TestMissionRoutes(unittest.TestCase):
    def test_endings(self):
        routes = replay.mission_routes()
        catalog = id4_verify.load_known_files()["disks"]
        for disk in catalog:
            name = disk["slug"] + ("-tour" if disk["disk"] in (8, 9) else "-win")
            with self.subTest(name=name):
                route = routes[name]
                last = route["checkpoints"][-1]
                self.assertTrue(last["quit"])
                self.assertEqual(last["tick"], route["frames"])
                self.assertTrue(all(1 <= s["frame"] <= disk["frames"] for s in route["checkpoints"]))

        # A quit alone cannot establish completion. Check the paths through
        # both failures and successes, including every data page in the tours.
        landmarks = {
            "supreme-win": [511, 945, 404, 106, 106, 106, 106, 1141, 1213],
            "supreme-retry": [106, 106, 1067, 1266, 51, 1141],
            "science-win": [679, 730, 681, 803, 904, 951, 955, 1200, 1231],
            "warrior-win": [130, 112, 242, 299, 518, 617],
            "nav-win": [24, 69, 91],
            "steve-win": [239, 24, 40, 141, 205],
            "dave-win": [309, 358, 604, 824],
            "prez-win": [350, 383, 685, 448, 796, 913],
            "alien_f-tour": [174, 206, 213, 221, 89, 80, *range(227, 248, 5),
                             *range(242, 226, -5), 256, 356, 362, 5, 362, 384],
            "f18-tour": [190, 206, 213, 158, 92, 85, *range(227, 278, 5),
                         *range(272, 226, -5), 283, 383, 389, 5, 389, 411],
            "bomber-retry": [192, 214, 23, 192, 200, 24, 225],
            "bomber-win": [41, 41, 41, 41, 41, 58, 70, 23],
            "area51-win": [227, 1142, 254, 283, 583, 1461, 278],
        }
        for name, sequence in landmarks.items():
            with self.subTest(name=name):
                frames = (s["frame"] for s in routes[name]["checkpoints"])
                for frame in sequence:
                    self.assertIn(frame, frames, f"{name} missing score frame {frame} in sequence")

    def test_motion_control(self):
        routes = replay.mission_routes()
        motion, shots = routes["bomber-move"], routes["bomber-hits"]
        self.assertEqual(motion["frames"], shots["frames"])
        self.assertEqual(motion["events"], [e for e in shots["events"] if e["action"] not in ("down", "up")])
        self.assertEqual([e["tick"] for e in shots["events"] if e["action"] == "down"], [260, 264])
        a, b = ({s["tick"]: s for s in r["checkpoints"]} for r in (motion, shots))
        self.assertEqual(a[259], b[259])
        for tick in (260, 264, 270, 304):
            self.assertNotEqual(a[tick]["frame_crc32"], b[tick]["frame_crc32"])

    def test_reject_incomplete_or_ambiguous_runs(self):
        read = replay.read_json
        for change in ("missing", "unpaired", "released", "unordered", "quit", "duplicate", "input"):
            cases = read(INPUTS / "mission-routes.json")
            name = "alien_f-tour" if change == "released" else "supreme-win"
            route = cases[name]
            events = read(INPUTS / "missions" / route["input"])
            if change == "missing":
                del cases[name]
            elif change == "unpaired":
                events[:] = [e for e in events if e["action"] != "up"]
            elif change == "released":
                next(s for s in route["checkpoints"] if s["tick"] == 148)["mouse_down"] = False
            elif change == "unordered":
                events[0], events[1] = events[1], events[0]
            elif change == "quit":
                route["checkpoints"][-1]["quit"] = False
            elif change == "duplicate":
                cases["supreme-tour"] = route
            else:
                route["input"] = "../supreme-win.json"

            def altered(path):
                if path.name == "mission-routes.json":
                    return cases
                if path.name == name + ".json":
                    return events
                return read(path)

            with self.subTest(change=change), patch.object(replay, "read_json", side_effect=altered):
                with self.assertRaises(ValueError):
                    replay.mission_routes()

    def test_fixed_options(self):
        for option in (dict(frames=10), dict(seed=7), dict(interactions=True), dict(advance_waits=True)):
            args = dict(frames=None, seed=replay.SEED, missions=True)
            args.update(option)
            with self.subTest(option=option), self.assertRaisesRegex(ValueError, "fixed"):
                replay.sweep(None, INPUTS, None, **args)
