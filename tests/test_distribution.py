"""Ensure packages use only the explicitly named interpreters and public material."""
import hashlib
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import id4_android
import id4_dist


class PreviewPackage(unittest.TestCase):
    def test_public_apk_has_its_own_id_and_the_same_jni_activity(self):
        android = "{http://schemas.android.com/apk/res/android}"
        source = id4_android.ANDROID / "AndroidManifest.xml"
        original = source.read_bytes()
        dev = ET.fromstring(original)
        with tempfile.TemporaryDirectory() as scratch:
            path = id4_android.release_manifest(Path(scratch) / "AndroidManifest.xml")
            player = ET.parse(path).getroot()
        self.assertEqual(source.read_bytes(), original)
        self.assertNotEqual(dev.get("package"), player.get("package"))
        self.assertEqual(player.get("package"), "org.openid4.missiondisks.player")
        self.assertEqual(player.get(android + "versionCode"), dev.get(android + "versionCode"))
        self.assertRegex(player.get(android + "versionName"), r"^\d+\.\d+\.\d+$")
        self.assertEqual(player.find("application").get(android + "label"), "OpenID4 Player")
        self.assertEqual(player.find("application/activity").get(android + "name"),
                         "org.openid4.missiondisks.MissionActivity")
        self.assertEqual(player.findall("uses-permission"), [])

    def test_no_projectors_translations_or_generated_packs(self):
        with tempfile.TemporaryDirectory() as scratch:
            build = Path(scratch) / "build"
            build.mkdir()
            for name in ("steve.exe", "gallery.png", "audio.wav", "compiled.id4hd",
                         "id4_headless_static", "OpenID4MissionDisks-static.exe",
                         "recomp_scripts.cpp", "local-debug.jks", "private.id4recipe"):
                (build / name).write_bytes(b"keep private")
            for platform in ("windows", "linux"):
                ext = ".exe" if platform == "windows" else ""
                programs = {"OpenID4MissionDisks" + ext, "id4_recomp" + ext, "id4_headless" + ext}
                for name in programs:
                    (build / name).write_bytes(b"public")
                out = Path(scratch) / "out"
                archive = id4_dist.package(build, out, platform)
                if platform == "windows":
                    with zipfile.ZipFile(archive) as z:
                        files = {f.filename: z.read(f) for f in z.infolist()}
                        self.assertEqual(len(files), len(z.infolist()))
                else:
                    with tarfile.open(archive) as t:
                        files = {}
                        for member in t.getmembers():
                            self.assertTrue(member.isfile())
                            name = Path(member.name).relative_to("OpenID4MissionDisks").as_posix()
                            self.assertNotIn(name, files)
                            self.assertEqual(bool(member.mode & 0o111), name in programs)
                            files[name] = t.extractfile(member).read()
                recipes = {"packs/HD-" + p + ".id4recipe" for p in ("Sound", "Textures", "Complete")}
                self.assertEqual(set(files), programs | recipes | set(id4_dist.FILES)
                                 | {"SHA256SUMS", "START-HERE.txt"})
                checks = files.pop("SHA256SUMS").decode("ascii").splitlines()
                self.assertCountEqual(checks, [hashlib.sha256(data).hexdigest() + "  " + name
                                               for name, data in files.items()])
                for name, data in files.items():
                    if name in programs:
                        self.assertEqual(data, b"public")
                    elif name == "START-HERE.txt":
                        self.assertIn(b"POWERDS", data)
                    else:
                        self.assertEqual(data, (ROOT / name).read_bytes())
                with self.assertRaises(FileExistsError):
                    id4_dist.package(build, out, platform)

    def test_reject_output_in_checkout(self):
        with self.assertRaises(ValueError):
            id4_dist.package(ROOT, ROOT / "dist", "linux")
