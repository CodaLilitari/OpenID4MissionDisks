#!/usr/bin/env python3
"""Stage a desktop preview from a clean build, using an explicit allowlist."""
import argparse
import hashlib
from pathlib import Path
import shutil
import tarfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
PROGRAMS = ("OpenID4MissionDisks", "id4_headless", "id4_recomp")
RECIPES = ("HD-Complete.id4recipe", "HD-Textures.id4recipe", "HD-Sound.id4recipe")
FILES = ("README.md", "NOTICE", "LICENSE", "LICENSE-ADDENDUM.md",
         "packs/README.md", "docs/hd.md", "docs/android.md", "data/known-files.json",
         "docs/playthroughs.md", "docs/traces.md", "docs/windows-reference.md",
         "docs/screenshots/setup.png", "docs/screenshots/windows-ready.png",
         "docs/screenshots/linux-hub.png",
         "docs/screenshots/android-library.png", "docs/screenshots/android-setup.png")


def instructions(windows: bool):
    start = ("Double-click OpenID4MissionDisks.exe." if windows else
             "Install SDL2 and GTK 3, then run ./OpenID4MissionDisks from this folder.")
    return f"""OPEN ID4   /   MISSION DISK SETUP

1. {start}
2. Choose your installed POWERDS folder or an original Mission Disk EXE.
   One verified disk is enough. The player only reads it as data.
3. Leave both upgrades off for original playback, or choose HD textures
   and HD sound independently. The three files in packs/ are offline recipes.
   Drop one onto setup to select its settings. It needs your own originals.
4. Click Prepare library, then Open library. Allow 300 MB for the full set.
   The player extracts the art and sound into your private library.
5. Select a disk. Use a fresh click or Space for each opening card.
   Press U in the hub to add disks or change the saved choices.

See packs/README.md for locations, rebuilds and command-line instructions.
Keep your original files, extracted assets and generated packs private.

Project, full documentation and credits
https://github.com/CodaLilitari/OpenID4MissionDisks
See README.md, NOTICE, LICENSE and LICENSE-ADDENDUM.md.
"""


def package(build: Path, out: Path, platform: str):
    build, out = build.resolve(), out.resolve()
    if out == ROOT or ROOT in out.parents or any((p / ".git").exists() for p in (out, *out.parents)):
        raise ValueError("Choose an output directory outside a Git checkout")
    windows = platform == "windows"
    exe = ".exe" if windows else ""
    names = [program + exe for program in PROGRAMS]
    inputs = [(build, name) for name in names]
    inputs.extend((ROOT, name) for name in FILES)
    inputs.extend((ROOT, "packs/" + name) for name in RECIPES)
    for base, name in inputs:
        source = base / name
        if not source.is_file() or source.is_symlink() or source.resolve() != source:
            raise ValueError(f"Missing or redirected input {name}")
    folder = out / platform
    archive = out / ("OpenID4MissionDisks-" + platform + "-x64" + (".zip" if windows else ".tar.gz"))
    if archive.exists():
        raise FileExistsError(archive)
    folder.mkdir(parents=True)
    start = instructions(windows).encode("utf8")
    (folder / "START-HERE.txt").write_bytes(start)
    checks = [hashlib.sha256(start).hexdigest() + "  START-HERE.txt\n"]
    for base, name in inputs:
        dest = folder / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(base / name, dest)
        dest.chmod(0o755 if name in names else 0o644)
        checks.append(hashlib.sha256(dest.read_bytes()).hexdigest() + "  " + name + "\n")
    (folder / "SHA256SUMS").write_bytes("".join(checks).encode("utf8"))
    files = ["START-HERE.txt", *(name for _, name in inputs), "SHA256SUMS"]
    if windows:
        with zipfile.ZipFile(archive, "x", compression=zipfile.ZIP_DEFLATED) as z:
            for name in files:
                z.write(folder / name, name)
    else:
        with tarfile.open(archive, "x:gz") as t:
            for name in files:
                # NTFS and Windows hosts cannot preserve POSIX modes. Assign
                # them in the archive and leave host ownership details out.
                entry = tarfile.TarInfo("OpenID4MissionDisks/" + name)
                entry.mode = 0o755 if name in names else 0o644
                entry.size = (folder / name).stat().st_size
                with (folder / name).open("rb") as source:
                    t.addfile(entry, source)
    return archive


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--platform", required=True, choices=("windows", "linux"))
    options = parser.parse_args()
    print(package(options.build, options.out, options.platform))
