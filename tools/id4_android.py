#!/usr/bin/env python3
"""Assemble a local, interpreter-only Android player with the SDK and NDK."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[1]
ANDROID = ROOT / "android"
ABIS = ("arm64-v8a", "armeabi-v7a", "x86_64")
APK = "OpenID4MissionDisks.apk"
ASSETS = ("data/known-files.json", "LICENSE", "LICENSE-ADDENDUM.md", "NOTICE", "README.md",
          "packs/HD-Complete.id4recipe", "packs/HD-Sound.id4recipe", "packs/HD-Textures.id4recipe")


def external(path):
    path = path.resolve()
    if ROOT == path or ROOT in path.parents or any((p / ".git").exists() for p in [path, *path.parents]):
        raise SystemExit("Choose a BUILD_DIR outside a Git checkout.")
    if any(c.isspace() for c in str(path) + str(ROOT)):
        raise SystemExit("The NDK makefiles need paths without spaces.")
    path.mkdir(parents=True, exist_ok=True)
    return path


def run(*args, timeout=240):
    subprocess.run(args, cwd=ROOT, timeout=timeout, check=True)


def release_manifest(target):
    # A stable application ID lets the public APK coexist with locally signed
    # previews. Java and JNI still use the original class names.
    android = "{http://schemas.android.com/apk/res/android}"
    tree = ET.parse(ANDROID / "AndroidManifest.xml")
    manifest = tree.getroot()
    application = manifest.find("application")
    activity = application.find("activity")
    name = activity.get(android + "name")
    if name.startswith("."):
        activity.set(android + "name", manifest.get("package") + name)
    manifest.set("package", "org.openid4.missiondisks.player")
    manifest.set(android + "versionName", "0.3.0")
    application.set(android + "label", "OpenID4 Player")
    ET.register_namespace("android", android[1:-1])
    tree.write(target, encoding="utf-8", xml_declaration=True)
    return target


def build(out, jobs, unsigned_release=False):
    sdk = Path(os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT") or "")
    ndk = Path(os.environ.get("ANDROID_NDK_HOME") or sdk / "ndk/27.3.13750724")
    tools = sdk / "build-tools/34.0.0"
    jar = sdk / "platforms/android-34/android.jar"
    if not (jar.is_file() and (tools / "aapt2").is_file() and (ndk / "ndk-build").is_file()):
        raise SystemExit("Check ANDROID_HOME and ANDROID_NDK_HOME (see docs/android.md).")
    key = out / "local-debug.jks"
    aapt, signer = tools / "aapt2", tools / "apksigner"
    with tempfile.TemporaryDirectory(prefix="apk-", dir=out) as scratch:
        tmp = Path(scratch)
        classes, dex, assets = tmp / "classes", tmp / "dex", tmp / "assets"
        res, apk, aligned, signed = (tmp / n for n in ("res.zip", "raw.apk", "aligned.apk", APK))
        for path in (classes, dex, assets, out / "jni"):
            path.mkdir(exist_ok=True)
        for source in ASSETS:
            shutil.copyfile(ROOT / source, assets / Path(source).name)
        run(aapt, "compile", "--dir", ANDROID / "res", "-o", res)
        manifest = release_manifest(tmp / "AndroidManifest.xml") if unsigned_release else ANDROID / "AndroidManifest.xml"
        run(aapt, "link", "-I", jar, "--manifest", manifest,
            "-A", assets, "-o", apk, res)
        run("javac", "-encoding", "UTF-8", "-source", "8", "-target", "8",
            "-bootclasspath", f"{jar}:{tools / 'core-lambda-stubs.jar'}",
            "-d", classes, "-h", out / "jni", *sorted((ANDROID / "src").rglob("*.java")))
        run(tools / "d8", "--lib", jar, "--min-api", "26", "--output", dex,
            *sorted(classes.rglob("*.class")))
        run(ndk / "ndk-build", f"-j{jobs}", "NDK_PROJECT_PATH=null",
            f"APP_BUILD_SCRIPT={ANDROID / 'Android.mk'}", "APP_PLATFORM=android-26",
            "APP_STL=c++_static", f"APP_ABI={' '.join(ABIS)}",
            "APP_SUPPORT_FLEXIBLE_PAGE_SIZES=true", f"NDK_OUT={out / 'obj'}",
            f"NDK_LIBS_OUT={out / 'lib'}", f"JNI_HEADERS={out / 'jni'}", timeout=2400)
        with zipfile.ZipFile(apk, "a", compression=zipfile.ZIP_DEFLATED) as package:
            package.write(dex / "classes.dex", "classes.dex")
            for abi in ABIS:
                library = f"lib/{abi}/libmission.so"
                package.write(out / library, library)
        run(tools / "zipalign", "-f", "4", apk, aligned)
        if unsigned_release:
            # The signing key is never given to this build process.
            target = out / "OpenID4MissionDisks-unsigned.apk"
            run(tools / "zipalign", "-c", "4", aligned)
            check_apk(aligned, signed=False)
            aligned.replace(target)
            print(hashlib.sha256(target.read_bytes()).hexdigest(), target)
            return
        # A fresh, local development key. Never use a publication key for this target.
        if not key.exists():
            run("keytool", "-genkeypair", "-storetype", "JKS", "-keystore", key,
                "-alias", "androiddebugkey", "-storepass", "android", "-keypass", "android",
                "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
                "-dname", "CN=Android Debug,O=Android,C=US", "-noprompt")
            key.chmod(0o600)
        run(signer, "sign", "--ks", key, "--ks-key-alias", "androiddebugkey",
            "--ks-pass", "pass:android", "--key-pass", "pass:android", "--out", signed, aligned)
        run(signer, "verify", "--verbose", signed)
        run(tools / "zipalign", "-c", "4", signed)
        check_apk(signed, signed=True)
        signed.replace(out / APK)
    print(hashlib.sha256((out / APK).read_bytes()).hexdigest(), out / APK)


def check_apk(apk, signed):
    with zipfile.ZipFile(apk) as package:
        entries = package.namelist()
        expected = {"AndroidManifest.xml", "classes.dex", "resources.arsc", "res/drawable/ic_disk.xml"}
        expected.update("assets/" + Path(name).name for name in ASSETS)
        expected.update(f"lib/{abi}/libmission.so" for abi in ABIS)
        if signed:
            expected.update(("META-INF/MANIFEST.MF", "META-INF/ANDROIDD.SF", "META-INF/ANDROIDD.RSA"))
        if set(entries) != expected or len(entries) != len(expected) or package.testzip():
            raise SystemExit("Unexpected APK contents.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--unsigned-release", action="store_true",
                        help="Build the separate public application for offline signing")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    build(external(args.out), args.jobs, args.unsigned_release)
