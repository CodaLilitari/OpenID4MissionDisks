"""Exercise catalog verification with generated data, never retail projectors."""

from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import id4_verify  # noqa: E402


class TestTracker(unittest.TestCase):
    def test_recomp_manifest_identifies_each_disk(self):
        root = Path(__file__).resolve().parents[1]
        data = json.loads((root / ".recomp.json").read_bytes())
        self.assertEqual(data["$schema"], "https://recomp.fyi/schema/v1.json")
        self.assertEqual(data["type"], "recomp")
        self.assertTrue({"Windows", "Linux", "Android"}.issubset(data["targets"]))
        known = id4_verify.load_known_files()["disks"]
        self.assertCountEqual([entry["sha1"] for entry in data["original"]],
                              [disk["sha1"] for disk in known])
        for disk in known:
            entry = next(item for item in data["original"] if item["sha1"] == disk["sha1"])
            self.assertIn(disk["filename"], entry["revision"])


class TestVerify(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        catalog = id4_verify.load_known_files()
        self.disks = catalog["disks"]
        self.contents = {}
        for disk in self.disks:
            payload = bytes([disk["disk"]]) + bytes(5000)  # same size and tail across disks
            self.contents[disk["filename"]] = payload
            disk.update(id4_verify.hash_bytes(payload))
        mock = patch.object(id4_verify, "load_known_files", return_value=catalog)
        mock.start()
        self.addCleanup(mock.stop)

    def test_partial_and_complete_cli(self):
        def run(*flags):
            out = io.StringIO()
            argv = ["id4_verify.py", "verify", str(self.root), "--json", *flags]
            with patch.object(sys, "argv", argv), redirect_stdout(out):
                code = id4_verify.main()
            return code, json.loads(out.getvalue())

        (self.root / "SUPREME.ExE").write_bytes(self.contents["supreme.exe"])
        (self.root / "setup.exe").write_bytes(b"unrelated")
        code, report = run()
        self.assertEqual(code, 0)
        self.assertFalse(report["complete"])
        self.assertEqual(report["verified_disks"], [1])
        self.assertEqual(report["missing_disks"], list(range(2, 12)))
        self.assertEqual(run("--require-all")[0], 1)

        for disk in self.disks[1:]:
            name = disk["filename"]
            (self.root / name).write_bytes(self.contents[name])
        code, report = run("--require-all")
        self.assertEqual(code, 0)
        self.assertTrue(report["complete"])
        self.assertEqual(report["missing_disks"], [])

    def test_duplicate_renamed_files_are_one_disk(self):
        directory = self.root / "disk copies"
        directory.mkdir()
        for n in range(11):
            (directory / f"copy{n}.EXE").write_bytes(self.contents["area51.exe"])
        report = id4_verify.verify_disks(self.root, require_all=True)
        self.assertFalse(report["ok"])
        self.assertEqual(report["verified_disks"], [11])
        self.assertEqual(sum(f["status"] == "duplicate" for f in report["files"]), 10)
        self.assertEqual(report["files"][0]["path"], "disk copies/copy0.EXE")

    def test_known_filename_with_wrong_contents_fails_even_with_a_good_disk(self):
        (self.root / "supreme.exe").write_bytes(self.contents["supreme.exe"])
        for wrong in (b"", self.contents["dave.exe"], b"X" + bytes(5000)):
            with self.subTest(size=len(wrong)):
                (self.root / "NAV.EXE").write_bytes(wrong)
                report = id4_verify.verify_disks(self.root)
                self.assertFalse(report["ok"])
                self.assertEqual(report["verified_disks"], [1])
                self.assertEqual(report["mismatches"], 1)

    def test_all_catalog_hashes_checked(self):
        path = self.root / "science.exe"
        path.write_bytes(self.contents["science.exe"])
        self.assertTrue(id4_verify.verify_disks(path)["ok"])
        for key in ("sha1", "sha256", "md5_full", "md5_tail5k"):
            with self.subTest(key=key), patch.dict(self.disks[1], {key: "incorrect"}):
                report = id4_verify.verify_disks(path)
                self.assertFalse(report["ok"])
                self.assertEqual(report["files"][0]["mismatches"], [key])

    def test_missing_empty_and_unrecognized_fail(self):
        self.assertFalse(id4_verify.verify_disks(self.root)["ok"])
        unknown = self.root / "unknown.exe"
        self.assertFalse(id4_verify.verify_disks(unknown)["ok"])
        unknown.write_bytes(bytes(5001))
        report = id4_verify.verify_disks(unknown)
        self.assertFalse(report["ok"])
        self.assertEqual(report["files"][0]["status"], "skipped")
