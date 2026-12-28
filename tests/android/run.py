"""Run the Android bridge under a Linux JVM. Optional reference input stays local."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from id4_android import external, run


def test(out, sources):
    java = ROOT / "android/src/org/openid4/missiondisks"
    include = Path(shutil.which("javac")).resolve().parents[1] / "include"
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        work = Path(tmp)
        run("javac", "--release", "8", "-h", work, "-d", work,
            java / "DiskFiles.java", java / "HdPack.java", java / "Viewport.java",
            java / "PlayerSession.java", java / "Pointer.java",
            ROOT / "tests/android/PlayerTest.java")
        run(os.environ.get("CXX", "g++"), "-std=c++20", "-O2", "-Wall", "-Wextra",
            "-fPIC", "-shared", "-pthread", "-Isrc", f"-I{include}", f"-I{include / 'linux'}",
            f"-I{work}", *sources, "src/platform/android_player.cpp", "-o", work / "libmission.so", timeout=600)
        jvm = ["java", "-Xcheck:jni", f"-Djava.library.path={work}", "-cp", work,
               "org.openid4.missiondisks.PlayerTest", work]
        run(*jvm, timeout=30)
        if not os.environ.get("ID4_POWERDS_DIR"):
            print("Skipping optional reference checks. Set ID4_POWERDS_DIR for a local run.")
            return
        folder = Path(os.environ["ID4_POWERDS_DIR"])
        catalog = json.loads((ROOT / "data/known-files.json").read_bytes())
        win = json.loads((ROOT / "tests/inputs/steve-windows.json").read_bytes())
        note = json.loads((ROOT / "tests/inputs/steve-win16.json").read_bytes())["note"]
        missions = json.loads((ROOT / "tests/inputs/mission-windows.json").read_bytes())
        tested = 0
        for entry in catalog["disks"]:
            path = folder / entry["filename"]
            if not path.is_file():
                print("Skipped absent disk", entry["disk"])
                continue
            if hashlib.sha256(path.read_bytes()).hexdigest() != entry["sha256"]:
                raise SystemExit("Unrecognized input " + entry["filename"])
            print("Linux JVM, interpreter, disk", entry["disk"], entry["sha256"], flush=True)
            samples = []
            if entry["disk"] == 5:
                samples = [*win["cards_rgb_sha256"], ",".join(win["cockpit_rgb_sha256"]),
                           note["held_rgb_sha256"], ",".join(win["open_rgb_sha256"])]
            elif entry["disk"] in (8, 9):
                tour = missions[entry["slug"] + "-tour"]
                by_tick = {s["tick"]: s["sha256"] for s in tour["samples"] if "rect" not in s}
                samples = [by_tick[t] for t in (54, 141, 146, 153 if entry["disk"] == 8 else 154, 155)]
            run(*jvm, path, str(entry["disk"]), *samples, timeout=90)
            with tempfile.TemporaryDirectory(dir=work) as private:
                library = Path(private)
                copy = library / "disks" / path.name
                copy.parent.mkdir()
                shutil.copyfile(path, copy)
                run(*jvm[:-1], library, copy, str(entry["disk"]), "--hd", timeout=90)
                assert hashlib.sha256(copy.read_bytes()).hexdigest() == entry["sha256"]
                assert len(list((library / "packs").glob("*-complete-v1.id4hd"))) == 1
                assert any((library / "originals").glob("*/*.wav"))
                assert any((library / "originals").glob("*/*.png"))
            tested += 1
        if not tested:
            raise SystemExit("No catalog files in ID4_POWERDS_DIR")
        print(f"JNI original and HD checks passed on {tested} disk(s).")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("sources", nargs="+")
    args = parser.parse_args()
    test(external(args.out), args.sources)
