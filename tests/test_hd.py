"""Exercise both presentation modes on a two-member, entirely synthetic cast."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import wave

from test_d4_loader import build_synthetic_d4_projector
import id4_pack
import id4_replay as replay

try:
    from PIL import Image
except ImportError:
    Image = None

RUNNER = replay.DEFAULT_RUNNER


def synthetic():
    # mmap chunk numbers 6 and 7 are cast members, 8 and 9 their data.
    keys = struct.pack("<HHIIII4sII4s", 12, 12, 2, 2, 8, 6, b"DTIB", 9, 7, b" dns")
    bitmap = struct.pack(">BBHhhhh8xhhHh", 1, 0, 2, 0, 0, 2, 2, 0, 0, 8, -1)
    sound = struct.pack(">HHHHHI", 2, 0, 1, 0x8051, 0, 14)
    sound += struct.pack(">IIIIIBB", 0, 441, 11025 << 16, 0, 440, 0, 60)
    sound += b"\x80" * 220 + b"\xf0" + b"\x80" * 220
    chunks = ((b"CAS*", struct.pack(">II", 6, 7)),
              (b"CASt", struct.pack(">HI", len(bitmap), 0) + bitmap),
              (b"CASt", struct.pack(">HIBB", 2, 0, 6, 0)),
              (b"BITD", bytes([0, 1, 1, 0])), (b"snd ", sound), (b"KEY*", keys))
    sprite = struct.pack(">6BHhhhh4x", 0, 1, 0, 255, 0, 0, 1, 0, 0, 2, 2)
    return build_synthetic_d4_projector(chunks, first_sprite=sprite)


@unittest.skipUnless(RUNNER.is_file(), "Build the headless player")
class TestMedia(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.disk = self.root / "game" / "custom.exe"
        self.disk.parent.mkdir()
        self.disk.write_bytes(synthetic())
        self.key = hashlib.sha1(self.disk.read_bytes()).hexdigest()
        self.edit = self.root / "private"
        self.pack = self.root / "custom.id4hd"

    def play(self, *flags, ok=True):
        proc = subprocess.run([RUNNER, self.disk, "--frames", "1", "--json", *flags],
                              capture_output=True, text=True, timeout=30)
        if ok:
            self.assertEqual(proc.returncode, 0, proc.stderr)
            return json.loads(proc.stdout)
        self.assertNotEqual(proc.returncode, 0, proc.stdout)
        self.assertTrue(proc.stderr)

    def test_independent_switches_and_simulation(self):
        baseline = self.play()
        for flag, w, rate in [("--hd", 1280, 48000), ("--hd-textures", 1280, 44100),
                              ("--hd-audio", 640, 48000)]:
            state = self.play(flag)
            self.assertEqual(state.pop("display_width"), w)
            self.assertEqual(state.pop("display_height"), w * 3 // 4)
            self.assertEqual(state.pop("output_rate"), rate)
            self.assertEqual(state, baseline)
        player = replay.Player(RUNNER, ("--hd",))
        classic = replay.record(RUNNER, self.disk, 4, [])
        self.assertEqual(replay.record(player, self.disk, 4, []), classic)
        self.assertTrue(replay.compare(player, self.disk, classic)["matched"])
        with replay.Session(player, self.disk) as s:
            image = self.root / "stage.png"
            saved = s.capture(image)
            self.assertEqual((saved["width"], saved["height"]), (1280, 960))
            self.assertEqual(struct.unpack_from(">II", image.read_bytes(), 16), (1280, 960))
            with self.assertRaises(ValueError):
                s.send_input("click", 640, 200)

    def test_audio_round_trip_and_failure_cases(self):
        self.play("--hd-audio", "--export-hd", self.edit)
        folder = self.edit / self.key
        self.assertEqual([p.name for p in folder.iterdir()], ["2.wav"])
        filename = folder / "2.wav"
        with wave.open(str(filename)) as wav:
            self.assertEqual(wav.getparams()[:4], (1, 2, 48000, 1920))
            original = wav.readframes(1920)
        self.assertGreater(len(set(original)), 10)
        self.play("--hd-audio", "--export-hd", self.edit, ok=False)
        with wave.open(str(filename), "wb") as wav:
            wav.setparams((1, 2, 48000, 1920, "NONE", ""))
            wav.writeframes(bytes(3840))
        self.assertEqual(id4_pack.pack(self.edit, self.pack), [0, 1])
        with self.assertRaises(FileExistsError):
            id4_pack.pack(self.edit, self.pack)
        other = self.root / "readback"
        self.play("--hd-pack", self.pack, "--hd-audio", "--export-hd", other)
        with wave.open(str(other / self.key / "2.wav")) as wav:
            self.assertEqual(wav.readframes(1920), bytes(3840))
        raw = self.pack.read_bytes()
        for invalid in (raw[:6], raw[:-1], raw + b"x", raw[:-1] + b"!", raw[:8] + b"\xff" * 4 + raw[12:],
                        raw[:60] + struct.pack("<I", 0xffffffff) + raw[64:],
                        raw[:8] + struct.pack("<I", 2) + raw[12:] * 2):
            self.pack.write_bytes(invalid)
            self.play("--hd-pack", self.pack, ok=False)
        with wave.open(str(filename), "wb") as wav:
            wav.setparams((1, 2, 48000, 1919, "NONE", ""))
            wav.writeframes(bytes(3838))
        wrong = self.root / "wrong.id4hd"
        id4_pack.pack(self.edit, wrong)
        self.play("--hd-audio", "--hd-pack", wrong, ok=False)
        self.play("--hd-textures", "--hd-pack", wrong)
        with wave.open(str(filename), "wb") as wav:
            wav.setparams((1, 2, 44100, 1919, "NONE", ""))
            wav.writeframes(bytes(3838))
        bad = self.root / "bad.id4hd"
        with self.assertRaises(ValueError):
            id4_pack.pack(self.edit, bad)
        self.assertFalse(bad.exists())

    @unittest.skipIf(Image is None, "Pillow needed to author textures")
    def test_texture_replacement_is_scoped_to_hash_and_slot(self):
        self.play("--hd-textures", "--export-hd", self.edit)
        path = self.edit / self.key / "1.png"
        with Image.open(path) as im:
            self.assertEqual(im.size, (4, 4))
        colour = (23, 101, 41)
        image = Image.new("RGB", (4, 4), colour)
        image.putpixel((1, 0), (11, 42, 231))
        image.save(path)
        self.assertEqual(id4_pack.pack(self.edit, self.pack), [1, 0])
        out = self.root / "captures"
        actual = self.play("--hd-textures", "--hd-pack", self.pack, "--out-dir", out)
        self.assertEqual(actual, self.play("--hd-textures"))
        png = next(out.glob("*.png"))
        with Image.open(png) as frame:
            self.assertEqual(frame.crop((0, 0, 4, 4)).tobytes(), image.tobytes())
        # Changing just the unused stub identifies a different input movie.
        self.disk.write_bytes(synthetic()[:2] + b"z" + synthetic()[3:])
        self.play("--hd-pack", self.pack, "--out-dir", out)
        with Image.open(png) as frame:
            self.assertNotEqual(frame.getpixel((0, 0)), colour)
        self.disk.write_bytes(synthetic())
        Image.new("RGB", (2, 2)).save(path)
        wrong = self.root / "wrong.id4hd"
        id4_pack.pack(self.edit, wrong)
        self.play("--hd-pack", wrong, ok=False)
        Image.new("RGBA", (4, 4)).save(path)
        with self.assertRaises(ValueError):
            id4_pack.pack(self.edit, self.root / "transparent.id4hd")


if __name__ == "__main__":
    unittest.main()
