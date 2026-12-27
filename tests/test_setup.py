"""Public recipes contain metadata. Actual media only comes from private inputs."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
import wave
import zlib

from test_d4_loader import ROOT
from test_hd import synthetic
from id4_replay import DEFAULT_RUNNER

PACKS = ROOT / "packs"
RECIPES = {k: PACKS / f"HD-{k.title()}.id4recipe" for k in ("textures", "sound", "complete")}
CATALOG = json.loads((ROOT / "data/known-files.json").read_bytes())["disks"]


@unittest.skipUnless(DEFAULT_RUNNER.is_file(), "Build id4_headless first")
class Setup(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        self.source = self.base / "my games" / "POWERDS"
        self.source.mkdir(parents=True)
        self.library = self.base / "Mission Disks \u2605"
        self.pack = self.base / "collection.id4hd"

    def invoke(self, *args, success=True):
        proc = subprocess.run([DEFAULT_RUNNER, *args], capture_output=True, timeout=90)
        self.assertEqual(proc.returncode, 0 if success else 1, proc.stdout + proc.stderr)
        return proc.stdout.decode("utf8").splitlines() if success else proc.stderr.decode("utf8")

    def test_declarative_recipes_are_exactly_the_built_in_profiles(self):
        for name, path in RECIPES.items():
            with self.subTest(profile=name):
                lines = path.read_text("ascii").splitlines()
                self.assertEqual(lines, self.invoke("--print-recipe", name))
                self.assertEqual(len(lines), 5 + len(CATALOG))
                self.assertEqual(lines[0], "ID4RECIPE 1")
                self.assertEqual(lines[3], "output ID4HD01")
                for disk, row in zip(CATALOG, lines[5:]):
                    i, size, sha1, count, length, crc = row.split()
                    self.assertEqual((int(i), int(size), sha1), (disk["disk"], disk["size"], disk["sha1"]))
                    self.assertGreater(int(count), 0)
                    self.assertGreater(int(length), 60 * int(count))
                    self.assertRegex(crc, "^[0-9a-f]{8}$")
        self.invoke("--print-recipe", "other", success=False)

    def test_name_and_parseable_movie_do_not_authorize_setup(self):
        source = self.source / "steve.exe"
        data = synthetic().ljust(CATALOG[4]["size"], b"\0")
        source.write_bytes(data)
        for item in (self.source, source, self.base / "absent"):
            message = self.invoke("--install", item, self.library, success=False)
            self.assertIn("No verified disk", message)
            self.invoke("--build-pack", RECIPES["sound"], item, self.pack, success=False)
            self.assertFalse(self.pack.exists())
            self.assertFalse(self.library.exists())
        self.assertEqual(source.read_bytes(), data)
        self.assertEqual(list(self.source.iterdir()), [source])

    def test_changed_or_oversized_recipe_rejected_before_any_output(self):
        path = self.base / "bad.id4recipe"
        recipe = RECIPES["complete"].read_bytes()
        for body in (b"", recipe[:70], recipe + b"extra\n", recipe.replace(b"48000", b"44100"), b"?" * 4097):
            path.write_bytes(body)
            self.assertIn(".id4recipe", self.invoke("--install", self.source, self.library, path, success=False))
            self.assertIn(".id4recipe", self.invoke("--build-pack", path, self.source, self.pack, success=False))
        self.assertFalse(self.library.exists())
        self.assertFalse(self.pack.exists())

    @unittest.skipUnless(os.environ.get("ID4_POWERDS_DIR"), "Optional local originals")
    def test_one_original_is_enough_and_required_again_for_repair(self):
        folder = Path(os.environ["ID4_POWERDS_DIR"])
        disk = next((d for d in CATALOG if (folder / d["filename"]).is_file()), None)
        self.assertIsNotNone(disk)
        renamed = self.source / "Renamed.EXE"
        shutil.copyfile(folder / disk["filename"], renamed)
        src = renamed.read_bytes()
        self.assertEqual(hashlib.sha256(src).hexdigest(), disk["sha256"])
        (self.source / disk["filename"]).write_bytes(src)
        recipe = RECIPES["complete"]
        self.invoke("--install", self.source, self.source / "output", success=False)
        self.assertFalse((self.source / "output").exists())
        self.invoke("--install", self.source, self.library)
        self.assertEqual(list((self.library / "packs").iterdir()), [])
        originals = self.library / "originals" / disk["sha1"]
        image = next(originals.glob("*.png"))
        self.assertEqual(image.read_bytes()[:8], b"\x89PNG\r\n\x1a\n")
        sound = next(originals.glob("*.wav"))
        with wave.open(str(sound)) as stream:
            self.assertEqual((stream.getnchannels(), stream.getsampwidth()), (1, 2))
            self.assertLess(stream.getframerate(), 48000)
        original_wav = sound.read_bytes()
        sound.unlink()
        image.write_bytes(b"user artwork")
        self.invoke("--install", self.source, self.library, recipe)
        self.assertEqual(image.read_bytes(), b"user artwork")
        self.assertEqual(sound.read_bytes(), original_wav)
        self.assertEqual(len(list((self.library / "disks").iterdir())), 1)
        installed = self.library / "disks" / disk["filename"]
        self.assertEqual(installed.read_bytes(), src)
        local = self.library / "packs" / (disk["sha1"] + "-complete-v1.id4hd")
        self.invoke("--build-pack", recipe, renamed, self.pack)
        data = self.pack.read_bytes()
        self.assertEqual(data, local.read_bytes())
        row = recipe.read_text("ascii").splitlines()[4 + disk["disk"]].split()
        self.assertEqual(data[:12], struct.pack("<8sI", b"ID4HD01\n", int(row[3])))
        self.assertEqual(len(data), 12 + int(row[4]))
        self.assertEqual(zlib.crc32(data[12:]), int(row[5], 16))
        self.invoke("--build-pack", recipe, renamed, self.pack, success=False)
        self.assertEqual(self.pack.read_bytes(), data)
        local.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
        self.invoke("--install", self.pack, self.library, recipe, success=False)
        self.invoke("--install", installed, self.library, recipe)
        self.assertEqual(local.read_bytes(), data)
        installed.write_bytes(b"private conflict")
        self.invoke("--install", renamed, self.library, recipe, success=False)
        self.assertEqual(installed.read_bytes(), b"private conflict")
        self.assertEqual(renamed.read_bytes(), src)
        self.assertFalse(list(self.library.glob(".id4-preparing-*")))
