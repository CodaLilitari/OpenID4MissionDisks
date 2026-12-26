#!/usr/bin/env python3
"""Clean-room verifier and Director 4.04 inspector for the 11 Trendmasters ID4 Mission Disks.
Zero external dependencies (Python 3.10+ stdlib only).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KNOWN_FILES_PATH = ROOT / "data" / "known-files.json"


def load_known_files() -> dict:
    return json.loads(KNOWN_FILES_PATH.read_text(encoding="utf-8"))


def hash_file(path: Path) -> dict:
    data = path.read_bytes()
    return {
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "sha1": hashlib.sha1(data).hexdigest(),
        "md5_full": hashlib.md5(data).hexdigest(),
        "md5_tail5k": hashlib.md5(data[-5000:]).hexdigest() if len(data) >= 5000 else "",
    }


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
    mmap_off = struct.unpack_from(end + "I", data, movie_base + 24)[0]
    mpos = movie_base + mmap_off
    off_base = movie_base
    if mpos + 8 > len(data) or data[mpos : mpos + 4] not in (b"mmap", b"pamm"):
        mpos = mmap_off
        off_base = 0
    mlen = struct.unpack_from(end + "I", data, mpos + 4)[0]
    mb = data[mpos + 8 : mpos + 8 + mlen]
    hdr_sz, ent_sz = struct.unpack_from(end + "HH", mb, 0)
    used_res = struct.unpack_from(end + "I", mb, 8)[0]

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

    stage = (640, 480)
    version = 0
    tempo = 12
    for tstr, sz, body in chunks.values():
        if tstr == "VWCF" and len(body) >= 40:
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
            p = 20
            while p + 2 <= len(body):
                fsz = struct.unpack_from(">H", body, p)[0]
                if fsz == 0:
                    break
                p += fsz
                frames += 1
            break

    return {
        "mv93_offset": movie_base,
        "director_version": f"0x{version:04x}",
        "stage": f"{stage[0]}x{stage[1]}",
        "default_tempo": tempo,
        "frames": frames,
        "labels": labels,
        "chunks": dict(tag_counts),
    }


def cmd_verify(path: Path) -> int:
    known = load_known_files()
    by_name = {d["filename"].lower(): d for d in known["disks"]}
    by_sha256 = {d["sha256"]: d for d in known["disks"]}

    files = [path] if path.is_file() else sorted(p for p in path.rglob("*") if p.is_file() and p.suffix.lower() == ".exe")
    if not files:
        print(f"No .exe files found in {path}", file=sys.stderr)
        return 1

    matched = 0
    failed = 0
    for f in files:
        h = hash_file(f)
        rec = by_sha256.get(h["sha256"]) or by_name.get(f.name.lower())
        if not rec:
            print(f"[SKIP] {f.name}: unrecognized executable ({h['size']} bytes)")
            continue
        ok = (
            h["size"] == rec["size"]
            and h["sha256"] == rec["sha256"]
            and h["md5_tail5k"] == rec["md5_tail5k"]
        )
        status = "OK  " if ok else "FAIL"
        print(f"[{status}] Disk {rec['disk']:2d} ({rec['filename']:11s}) {rec['title']} — {h['size']} bytes")
        if ok:
            matched += 1
        else:
            failed += 1
    print(f"\nVerified {matched}/11 Mission Disks ({failed} mismatches).")
    return 0 if failed == 0 and matched > 0 else 1


def cmd_inspect(path: Path) -> int:
    info = parse_director4_summary(path.read_bytes())
    h = hash_file(path)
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
    p_ins = sub.add_parser("inspect", help="Inspect Director 4.04 metadata inside a Mission Disk .exe")
    p_ins.add_argument("path", type=Path)
    args = ap.parse_args()
    if args.cmd == "verify":
        return cmd_verify(args.path)
    return cmd_inspect(args.path)


if __name__ == "__main__":
    raise SystemExit(main())
