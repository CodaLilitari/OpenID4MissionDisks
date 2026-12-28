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


def build_synthetic_d4_projector(extra_chunks: tuple[tuple[bytes, bytes], ...] = (),
                                 *, tempos: tuple[int, ...] = (), first_sprite: bytes = b"") -> bytes:
    """Construct a minimal synthetic Win16-prefixed Director 4.04 XFIR/39VM binary."""
    prefix = b"MZ" + b"\x00" * 62  # 64-byte stub

    # Build chunks: VWCF (80 bytes), VWLB (1 label), VWSC (one frame by default)
    vwcf = bytearray(80)
    struct.pack_into(">HHhhhh", vwcf, 0, 80, 0x163C, 0, 0, 480, 640)
    vwcf[16] = 12
    vwcf[27] = 255
    struct.pack_into(">H", vwcf, 36, 0x045D)
    struct.pack_into(">h", vwcf, 44, -1)

    lbl = b"start"
    vwlb = struct.pack(">HHHHH", 1, 1, 0, 0, len(lbl)) + lbl

    vwsc = bytearray(20)
    if first_sprite:
        # Each consecutive 20-byte channel is a sprite in the initial score frame.
        assert len(first_sprite) % 20 == 0 and len(first_sprite) <= 48 * 20
        vwsc += struct.pack(">HHH", 6 + len(first_sprite), len(first_sprite), 40) + first_sprite
    for tempo in tempos:
        # Patch the tempo byte and clear the transition type in the main channel.
        vwsc += struct.pack(">HHHBB", 8, 2, 4, tempo, 0)
    if not tempos and not first_sprite:
        vwsc += struct.pack(">H", 2)
    vwsc += struct.pack(">H", 0)
    struct.pack_into(">II", vwsc, 0, len(vwsc), 20)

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
    # Additional resources start at mmap index 5.
    for tag, body in extra_chunks:
        recs.append(add_chunk(tag, body))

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


def build_scripted_projector(bytecode: bytes = b"\x03\x01", *,
                             handlers: tuple[tuple[bytes, bytes], ...] = (),
                             tempos: tuple[int, ...] = (), first_sprite: bytes = b"",
                             cast_chunks: tuple[tuple[bytes, bytes], ...] = ()) -> bytes:
    """One movie script, returning zero from startMovie by default. No retail data."""
    lctx = bytearray(44)
    struct.pack_into(">I", lctx, 8, 1)
    struct.pack_into(">HH", lctx, 16, 36, 8)
    struct.pack_into(">I", lctx, 32, 6)  # Lnam
    struct.pack_into(">I", lctx, 40, 7)  # Lscr
    entries = ((b"startMovie", bytecode), *handlers)
    lnam = bytes(16) + struct.pack(">HH", 20, len(entries))
    lscr = bytearray(92 + 42 * len(entries))
    struct.pack_into(">HI", lscr, 72, len(entries), 92)
    for idx, (name, code) in enumerate(entries):
        lnam += bytes([len(name)]) + name
        struct.pack_into(">HxxII", lscr, 92 + 42 * idx, idx, len(code), len(lscr))
        lscr += code
    return build_synthetic_d4_projector((
        (b"Lctx", bytes(lctx)), (b"Lnam", lnam), (b"Lscr", bytes(lscr))
    ) + cast_chunks, tempos=tempos, first_sprite=first_sprite)


def build_score_with_trailer(size: int = 36) -> bytes:
    # Both frame records are eight bytes long. The container continues
    # beyond the declared score with metadata that looks like a bad frame.
    data = bytearray(build_scripted_projector(tempos=(10, 20)))
    start = data.index(b"CSWV") + 8
    struct.pack_into(">I", data, start, size)
    struct.pack_into(">H", data, start + 36, 0xffff)
    return bytes(data)


def build_polling_projector(*, poll_in_frame: bool = False) -> bytes:
    # Read mouseDown (name 1), exit on false, otherwise jump back to the read.
    polling = b"\x5f\x01\x55\x04\x54\x04\x01"
    # A movie can also start polling on the next score step, long after
    # the original input callback returned. Keep the name indices fixed.
    handlers = [(b"mouseDown", b"\x01" if poll_in_frame else polling), (b"mouseUp", b"\x01")]
    if poll_in_frame:
        handlers.append((b"exitFrame", polling))
    return build_scripted_projector(handlers=tuple(handlers), tempos=(10, 20, 30))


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

    def test_score_stops_at_declared_size(self) -> None:
        self.assertEqual(id4_verify.parse_director4_summary(build_score_with_trailer())["frames"], 2)
        for size in (0, 19, 29, 35, 38, 39):
            with self.subTest(size=size), self.assertRaises(ValueError):
                id4_verify.parse_director4_summary(build_score_with_trailer(size))

    def test_optional_retail_dir(self) -> None:
        retail = os.environ.get("ID4_POWERDS_DIR")
        if not retail:
            self.skipTest("Set ID4_POWERDS_DIR=/path/to/POWERDS to run retail hash verification")
        rc = id4_verify.cmd_verify(Path(retail))
        self.assertEqual(rc, 0)

    def test_missing_projector_sections(self) -> None:
        blob = build_synthetic_d4_projector()
        for tag in (b"pami", b"pamm", b"FCWV", b"CSWV"):
            with self.subTest(tag=tag), self.assertRaises(ValueError):
                id4_verify.parse_director4_summary(blob.replace(tag, b"----"))


if __name__ == "__main__":
    unittest.main()
