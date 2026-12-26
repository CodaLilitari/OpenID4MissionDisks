#!/usr/bin/env python3
"""Clean-room synthetic unit tests for OpenID4MissionDisks (plus optional retail check)."""

from __future__ import annotations

import json
import os
import struct
import unittest
from pathlib import Path

import sys

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import id4_verify  # noqa: E402


def build_synthetic_d4_projector() -> bytes:
    """Construct a minimal synthetic Win16-prefixed Director 4.04 XFIR/39VM binary."""
    prefix = b"MZ" + b"\x00" * 62  # 64-byte stub

    # Build chunks: VWCF (80 bytes), VWLB (1 label), VWSC (1 frame)
    vwcf = bytearray(80)
    struct.pack_into(">HHhhhh", vwcf, 0, 80, 0x163C, 0, 0, 480, 640)
    vwcf[16] = 12
    vwcf[27] = 255
    struct.pack_into(">H", vwcf, 36, 0x045D)
    struct.pack_into(">h", vwcf, 44, -1)

    lbl = b"start"
    vwlb = struct.pack(">HHHHH", 1, 1, 0, 0, len(lbl)) + lbl

    vwsc = bytearray(20)
    struct.pack_into(">II", vwsc, 0, 26, 20)
    frame_rec = struct.pack(">HHHH", 6, 0, 0, 0)  # empty delta frame of size 6? Use size=2 (no deltas)
    vwsc += struct.pack(">H", 2) + struct.pack(">H", 0)

    movie_base = len(prefix)
    # Layout: XFIR(12) + imap(8+24) + VWCF + VWLB + VWSC + mmap
    out = bytearray(prefix)
    out += b"XFIR" + struct.pack("<I", 0) + b"39VM"

    imap_off = len(out)
    out += b"pami" + struct.pack("<I", 24) + b"\x00" * 24

    def add_chunk(tag: bytes, body: bytes) -> tuple[str, int, int]:
        off = len(out)
        out.extend(tag[::-1])
        out.extend(struct.pack("<I", len(body)))
        out.extend(body)
        if len(body) & 1:
            out.append(0)
        return tag.decode("latin1"), len(body), off

    recs = [
        ("RIFX", 0, movie_base),
        ("imap", 24, imap_off),
    ]
    recs.append(add_chunk(b"VWCF", bytes(vwcf)))
    recs.append(add_chunk(b"VWLB", vwlb))
    recs.append(add_chunk(b"VWSC", bytes(vwsc)))

    mmap_off = len(out)
    recs.append(("mmap", 24 + (len(recs) + 1) * 20, mmap_off))

    # Build mmap
    mbody = bytearray(24)
    struct.pack_into("<HHII", mbody, 0, 24, 20, len(recs), len(recs))
    for tag, sz, off in recs:
        mbody += tag.encode("latin1")[::-1] + struct.pack("<IIHHI", sz, off, 0, 0, 0)
    out += b"pamm" + struct.pack("<I", len(mbody)) + mbody

    # Patch imap mmapOffset (file-absolute) & XFIR size
    struct.pack_into("<I", out, imap_off + 12, mmap_off)
    struct.pack_into("<I", out, movie_base + 4, len(out) - movie_base - 8)
    return bytes(out)


class TestDirector4Parser(unittest.TestCase):
    def test_known_files_schema(self) -> None:
        known = id4_verify.load_known_files()
        self.assertEqual(len(known["disks"]), 11)
        nums = [d["disk"] for d in known["disks"]]
        self.assertEqual(nums, list(range(1, 12)))
        for d in known["disks"]:
            self.assertEqual(len(d["sha256"]), 64)
            self.assertEqual(len(d["sha1"]), 40)
            self.assertEqual(len(d["md5_tail5k"]), 32)

    def test_synthetic_d4_projector(self) -> None:
        blob = build_synthetic_d4_projector()
        info = id4_verify.parse_director4_summary(blob)
        self.assertEqual(info["director_version"], "0x045d")
        self.assertEqual(info["stage"], "640x480")
        self.assertEqual(info["default_tempo"], 12)
        self.assertEqual(info["frames"], 1)
        self.assertEqual(info["labels"], [(1, "start")])

    def test_optional_retail_dir(self) -> None:
        retail = os.environ.get("ID4_POWERDS_DIR")
        if not retail:
            self.skipTest("Set ID4_POWERDS_DIR=/path/to/POWERDS to run retail hash verification")
        rc = id4_verify.cmd_verify(Path(retail))
        self.assertEqual(rc, 0)


if __name__ == "__main__":
    unittest.main()
