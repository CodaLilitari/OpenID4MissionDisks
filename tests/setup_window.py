"""Run with xvfb-run. Drive only the player window with no real game files."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def run(app, args):
    def xdo(*command):
        return subprocess.run(["xdotool", *command], text=True, capture_output=True,
                              timeout=5).stdout.strip()

    with tempfile.TemporaryDirectory() as tmp:
        library = Path(tmp) / "library"
        env = dict(os.environ, HOME=tmp, GDK_BACKEND="x11", GSETTINGS_BACKEND="memory",
                   ID4_LIBRARY=str(library), SDL_AUDIODRIVER="dummy", NO_AT_BRIDGE="1")
        player = subprocess.Popen([app, *args], cwd=tmp, env=env)
        try:
            deadline = time.monotonic() + 20
            pid = str(player.pid)
            while time.monotonic() < deadline:
                assert player.poll() is None, "setup closed unexpectedly"
                targets = xdo("search", "--onlyvisible", "--pid", pid).splitlines()
                target = next((w for w in targets if xdo("getwindowpid", w) == pid
                               and xdo("getwindowname", w).endswith("Mission Disk setup")), None)
                if target:
                    break
                time.sleep(.1)
            else:
                raise AssertionError("setup was never shown")
            xdo("windowfocus", "--sync", target)
            assert xdo("getwindowfocus") == target
            # Enter with no selection cannot install anything or open a picker.
            xdo("key", "Return", "t", "s", "Escape")
            assert player.wait(timeout=10) == 0
            assert not library.exists()
        finally:
            if player.poll() is None:
                player.terminate()
                player.wait(timeout=10)


if __name__ == "__main__":
    if not os.environ.get("DISPLAY") or not shutil.which("xdotool"):
        raise SystemExit("Use an isolated Xvfb display and install xdotool.")
    executable = Path(sys.argv[1]).resolve(strict=True)
    recipe = ROOT / "packs/HD-Complete.id4recipe"
    for args in (["--recipe", "original.exe"], ["--recipe"], [recipe, recipe],
                 ["--recipe", recipe, "--hd"], ["--recipe", "--setup"]):
        bad = subprocess.run([executable, *args], capture_output=True, timeout=8)
        assert bad.returncode == 1 and b"--recipe" in bad.stderr, args
    run(executable, [])
    run(executable, ["--setup", "--recipe", recipe])
    with tempfile.TemporaryDirectory() as folder:
        uppercase = Path(folder) / "HD-SOUND.ID4RECIPE"
        shutil.copyfile(ROOT / "packs/HD-Sound.id4recipe", uppercase)
        run(executable, [uppercase])
    print("First launch and recipe-only setup passed without creating a library.")
