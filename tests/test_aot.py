"""Build and exercise an isolated native AOT player using synthetic inputs."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

from test_d4_loader import ROOT, build_polling_projector, build_scripted_projector
from id4_replay import Session


@unittest.skipUnless(sys.platform.startswith("linux") and shutil.which("make") and shutil.which("g++"),
                     "Native AOT test requires Linux, make and g++")
class TestStaticDispatch(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="id4-aot-")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.build = self.root / "build"
        self.generated = self.build / "generated" / "recomp_scripts.cpp"

    def compile(self, source: Path, *, expect_success=True):
        # Do not reuse or overwrite a user's static build, even under make test.
        result = subprocess.run(
            ["make", "-j2", "headless-static", f"BUILD_DIR={self.build}", f"DISKS_DIR={source}"],
            cwd=ROOT, capture_output=True, text=True, timeout=180,
            env={k: v for k, v in os.environ.items() if k not in {"MAKEFLAGS", "MAKEOVERRIDES"}},
        )
        self.assertEqual(result.returncode == 0, expect_success, result.stdout + result.stderr)

    def check_dispatch(self, disk: Path, *, static: bool):
        result = subprocess.run(
            [self.build / "id4_headless_static", disk, "--frames", "1"],
            capture_output=True, text=True, timeout=10,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("mode=STATIC_RECOMP" if static else "mode=DYNAMIC", result.stdout)
        self.assertIn(f"staticFns={int(static)} ", result.stdout)
        self.assertIn(f"handlers=1 staticCalls={int(static)} ", result.stdout)

    def test_static_dispatch_and_incremental_rebuild(self):
        first = self.root / "first" / "supreme.exe"
        other = self.root / "other folder" / "supreme.exe"
        first.parent.mkdir()
        other.parent.mkdir()
        # Same filename, length and final 5,000 bytes. Only the code differs.
        first.write_bytes(build_scripted_projector(b"\x41\x01\x01").ljust(100_000, b"\0"))
        other.write_bytes(build_scripted_projector(b"\x41\x02\x01").ljust(100_000, b"\0"))
        renamed = self.root / "renamed.exe"
        shutil.copyfile(first, renamed)
        self.compile(first.parent)
        original = first.read_bytes()
        collision = subprocess.run([self.build / "id4_recomp", first, first],
                                   capture_output=True, timeout=10)
        self.assertNotEqual(collision.returncode, 0)
        self.assertEqual(first.read_bytes(), original)
        self.check_dispatch(first, static=True)
        self.check_dispatch(renamed, static=True)
        self.check_dispatch(other, static=False)

        self.compile(other.parent)
        self.check_dispatch(other, static=True)
        self.check_dispatch(first, static=False)

        # An in-place change can leave both the directory and file times intact.
        before = other.stat()
        other.write_bytes(first.read_bytes())
        os.utime(other, ns=(before.st_atime_ns, before.st_mtime_ns))
        self.compile(other.parent)
        self.check_dispatch(other, static=True)

        # An explicit single file can also be small and have a custom filename.
        renamed.write_bytes(build_scripted_projector())
        self.compile(renamed)
        self.check_dispatch(renamed, static=True)

        # A compiled mouse or frame handler must stay live while servicing the pipe.
        for poll_in_frame in (False, True):
            renamed.write_bytes(build_polling_projector(poll_in_frame=poll_in_frame))
            self.compile(renamed)
            with (self.subTest(poll_in_frame=poll_in_frame),
                  Session(self.build / "id4_headless_static", renamed) as s):
                self.assertEqual(s.state["mode"], "static")
                self.assertTrue(s.send_input("down", 10, 20)["mouse_down"])
                held = s.step(40)
                self.assertEqual((held["tick"], held["frame"], held["mouse_down"]), (40, 1, True))
                self.assertTrue(s.send_input("move", 90, 50)["mouse_down"])
                released = s.send_input("up", 90, 50)
                self.assertFalse(released["mouse_down"])
                calls = 4 if poll_in_frame else 3
                self.assertEqual((released["handlers"], released["static_calls"]), (calls, calls))
                self.assertEqual(s.step()["frame"], 3 if poll_in_frame else 2)

        previous = self.generated.read_bytes()
        for bytecode in (b"\x1e", b"\x41"):  # unsupported opcode, truncated operand
            with self.subTest(bytecode=bytecode):
                renamed.write_bytes(build_scripted_projector(bytecode))
                self.compile(renamed, expect_success=False)
                self.assertEqual(self.generated.read_bytes(), previous)
