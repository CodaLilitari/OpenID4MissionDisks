#!/usr/bin/env python3
"""Clean-room verifier and Director 4.04 inspector for the 11 Trendmasters ID4 Mission Disks.
Zero external dependencies (Python 3.10+ stdlib only).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import struct
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KNOWN_FILES_PATH = ROOT / "data" / "known-files.json"


def load_known_files() -> dict:
    return json.loads(KNOWN_FILES_PATH.read_text(encoding="utf-8"))


def hash_bytes(data: bytes) -> dict:
    return {
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "sha1": hashlib.sha1(data).hexdigest(),
        "md5_full": hashlib.md5(data).hexdigest(),
        "md5_tail5k": hashlib.md5(data[-5000:]).hexdigest() if len(data) >= 5000 else "",
    }


def hash_file(path: Path) -> dict:
    return hash_bytes(path.read_bytes())


def parse_director4_summary(data: bytes) -> dict:
    pos = 0
    movie_base = None
    le = True
    while pos + 12 <= len(data):
        if data[pos : pos + 4] == b"XFIR" and data[pos + 8 : pos + 12] == b"39VM":
            movie_base = pos
            le = True
            break
        if data[pos : pos + 4] == b"RIFX" and data[pos + 8 : pos + 12] == b"MV93":
            movie_base = pos
            le = False
            break
        pos += 1
    if movie_base is None:
        raise ValueError("No embedded Director 4 MV93/39VM movie found")

    end = "<" if le else ">"
    if data[movie_base + 12 : movie_base + 16] != (b"pami" if le else b"imap"):
        raise ValueError("Missing imap chunk")
    mmap_off = struct.unpack_from(end + "I", data, movie_base + 24)[0]
    mpos = movie_base + mmap_off
    off_base = movie_base
    if mpos + 8 > len(data) or data[mpos : mpos + 4] not in (b"mmap", b"pamm"):
        mpos = mmap_off
        off_base = 0
    mlen = struct.unpack_from(end + "I", data, mpos + 4)[0]
    if data[mpos : mpos + 4] != (b"pamm" if le else b"mmap") or mpos + 8 + mlen > len(data):
        raise ValueError("Missing or truncated mmap chunk")
    mb = data[mpos + 8 : mpos + 8 + mlen]
    hdr_sz, ent_sz = struct.unpack_from(end + "HH", mb, 0)
    used_res = struct.unpack_from(end + "I", mb, 8)[0]
    if not 12 <= hdr_sz <= mlen or ent_sz < 12 or used_res > (mlen - hdr_sz) // ent_sz:
        raise ValueError("Invalid Director resource directory")

    chunks = {}
    tag_counts = Counter()
    for i in range(used_res):
        eo = hdr_sz + i * ent_sz
        tag = mb[eo : eo + 4]
        if le:
            tag = tag[::-1]
        tstr = tag.decode("latin1")
        sz, off = struct.unpack_from(end + "II", mb, eo + 4)
        body = data[off_base + off + 8 : off_base + off + 8 + sz] if tstr not in ("free", "junk") else b""
        chunks[i] = (tstr, sz, body)
        if tstr not in ("free", "junk"):
            tag_counts[tstr] += 1

    stage = (0, 0)
    version = 0
    tempo = 12
    for tstr, sz, body in chunks.values():
        if tstr in ("VWCF", "DRCF") and len(body) >= 48:
            top, left, bottom, right = struct.unpack_from(">hhhh", body, 4)
            stage = (right - left, bottom - top)
            tempo = body[16]
            version = struct.unpack_from(">H", body, 36)[0]
            break

    labels = []
    for tstr, sz, body in chunks.values():
        if tstr == "VWLB" and len(body) >= 2:
            cnt = struct.unpack_from(">H", body, 0)[0]
            tbl_end = 2 + (cnt + 1) * 4
            for i in range(cnt):
                fr, loff = struct.unpack_from(">HH", body, 2 + i * 4)
                _, noff = struct.unpack_from(">HH", body, 2 + (i + 1) * 4)
                if 1 <= fr < 60000 and noff >= loff:
                    lbl = body[tbl_end + loff : tbl_end + noff].decode("mac_roman", errors="replace").strip("\r\n")
                    if lbl:
                        labels.append((fr, lbl))
            break

    frames = 0
    for tstr, sz, body in chunks.values():
        if tstr == "VWSC" and len(body) >= 20:
            end, header = struct.unpack_from(">II", body)
            if not 20 <= end <= len(body):
                raise ValueError("Invalid score length")
            p = header if 16 <= header <= 64 else 20
            while p < end:
                if end - p < 2:
                    raise ValueError("Incomplete score frame size")
                fsz = struct.unpack_from(">H", body, p)[0]
                if fsz == 0:
                    break
                if fsz < 2 or p + fsz > end:
                    raise ValueError("Incomplete score frame")
                p += fsz
                frames += 1
            break

    if min(stage) <= 0 or not frames:
        raise ValueError("Missing stage configuration or score")
    return {
        "mv93_offset": movie_base,
        "director_version": f"0x{version:04x}",
        "stage": f"{stage[0]}x{stage[1]}",
        "default_tempo": tempo,
        "frames": frames,
        "labels": labels,
        "chunks": dict(tag_counts),
    }


def verify_disks(path: Path, *, require_all: bool = False) -> dict:
    """Count distinct verified disks. A catalog filename also asserts the disk's identity."""
    disks = load_known_files()["disks"]
    by_name = {d["filename"].casefold(): d for d in disks}
    by_sha256 = {d["sha256"]: d for d in disks}
    sizes = {d["size"] for d in disks}
    verified: set[int] = set()
    results = []
    errors = []

    if path.is_dir():
        def scan_error(exc: OSError) -> None:
            errors.append(str(exc))

        files = sorted(
            (Path(base) / name for base, _, names in os.walk(path, onerror=scan_error)
             for name in names if name.casefold().endswith(".exe")),
            key=lambda p: (p.as_posix().casefold(), p.as_posix()),
        )
        root = path
    elif path.is_file():
        files = [path]
        root = path.parent
    else:
        files = []
        errors.append(f"Not a file or directory: {path}")
    if not files and not errors:
        errors.append(f"No .exe files found in {path}")

    for f in files:
        name = f.relative_to(root).as_posix()
        rec = by_name.get(f.name.casefold())
        try:
            size = f.stat().st_size
            # Don't read unrelated executables that cannot match any known disk.
            hashes = hash_file(f) if size in sizes else {"size": size}
        except OSError as exc:
            errors.append(f"{name}: {exc.strerror}")
            continue
        if rec is None:
            rec = by_sha256.get(hashes.get("sha256"))
        row = {"path": name, "size": hashes["size"]}
        results.append(row)
        if rec is None:
            row["status"] = "skipped"
            continue

        row.update(disk=rec["disk"], filename=rec["filename"])
        if "sha256" in hashes:
            row["sha256"] = hashes["sha256"]
        mismatches = [key for key, value in hashes.items() if rec[key] != value]
        if mismatches:
            row.update(status="mismatch", mismatches=mismatches)
        else:
            row["status"] = "duplicate" if rec["disk"] in verified else "verified"
            verified.add(rec["disk"])

    missing = sorted({d["disk"] for d in disks} - verified)
    failures = sum(r["status"] == "mismatch" for r in results)
    valid = bool(verified) and not errors and not failures
    return {
        "ok": valid and (not require_all or not missing),
        "complete": valid and not missing,
        "require_all": require_all,
        "verified_disks": sorted(verified),
        "missing_disks": missing,
        "mismatches": failures,
        "files": results,
        "errors": errors,
    }


def cmd_verify(path: Path, *, require_all: bool = False, as_json: bool = False) -> int:
    report = verify_disks(path, require_all=require_all)
    if as_json:
        print(json.dumps(report))
    else:
        for error in report["errors"]:
            print(error, file=sys.stderr)
        for row in report["files"]:
            info = f"{row['path']} ({row['size']} bytes)"
            if "disk" in row:
                info += f" - disk {row['disk']} ({row['filename']})"
            if "mismatches" in row:
                info += " differs in " + ", ".join(row["mismatches"])
            print(f"[{row['status'].upper()}] {info}")
        count = len(report["verified_disks"])
        missing = report["missing_disks"]
        print(f"\nVerified {count}/{count + len(missing)} distinct Mission Disks ({report['mismatches']} mismatches).")
        if require_all and missing:
            print("Missing or unverified disks: " + ", ".join(map(str, missing)), file=sys.stderr)
    return 0 if report["ok"] else 1


def cmd_inspect(path: Path) -> int:
    try:
        data = path.read_bytes()
        info = parse_director4_summary(data)
    except (OSError, ValueError, struct.error) as exc:
        print(f"Cannot inspect {path.name}: {exc}", file=sys.stderr)
        return 1
    h = hash_bytes(data)
    print(f"File: {path.name} ({h['size']} bytes)")
    print(f"SHA-256:    {h['sha256']}")
    print(f"SHA-1:      {h['sha1']}")
    print(f"MD5 tail5k: {h['md5_tail5k']}")
    print(f"MV93 off:   0x{info['mv93_offset']:x} ({info['mv93_offset']})")
    print(f"Director:   {info['director_version']}  stage={info['stage']}  tempo={info['default_tempo']} FPS  frames={info['frames']}")
    print(f"Chunks:     {info['chunks']}")
    print(f"Labels ({len(info['labels'])}): {info['labels']}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="Verify or inspect Trendmasters ID4 Mission Disk executables.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p_ver = sub.add_parser("verify", help="Verify a Mission Disk .exe or directory against known-files.json")
    p_ver.add_argument("path", type=Path)
    p_ver.add_argument("--require-all", action="store_true", help="Fail unless all 11 distinct disks verify")
    p_ver.add_argument("--json", action="store_true", help="Print a machine-readable verification report")
    p_ins = sub.add_parser("inspect", help="Inspect Director 4.04 metadata inside a Mission Disk .exe")
    p_ins.add_argument("path", type=Path)
    args = ap.parse_args()
    if args.cmd == "verify":
        return cmd_verify(args.path, require_all=args.require_all, as_json=args.json)
    return cmd_inspect(args.path)


if __name__ == "__main__":
    raise SystemExit(main())
