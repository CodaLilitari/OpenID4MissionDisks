#!/usr/bin/env python3
"""Pack private 2x textures and/or 48 kHz audio exported by id4_headless."""

import argparse
from pathlib import Path
import re
import struct
import wave
import zlib

MIB = 1024 * 1024
MAX_SAMPLES = 8 * MIB
HEADER = struct.Struct("<40sIIII")


def entries(source, textures, audio):
    result = []
    for folder in sorted(source.iterdir()):
        if not re.fullmatch(r"[0-9a-f]{40}", folder.name) or not folder.is_dir():
            continue
        if folder.is_symlink() or (hasattr(folder, "is_junction") and folder.is_junction()):
            raise ValueError("Use a real export folder")
        slots = set()
        for item in sorted(folder.iterdir()):
            if item.suffix not in (".png", ".wav"):
                continue
            if not (textures if item.suffix == ".png" else audio):
                continue
            if (item.is_symlink() or not item.is_file() or
                    not re.fullmatch(r"[1-9][0-9]{0,4}", item.stem) or int(item.stem) > 65535):
                raise ValueError(f"Expected a cast number and a regular file at {item}")
            if item.stem in slots:
                raise ValueError(f"More than one asset for slot {item.stem} in {folder.name}")
            slots.add(item.stem)
            result.append(item)
            if len(result) > 4096:
                raise ValueError("An HD pack can have at most 4096 entries")
    if not result:
        raise ValueError("No matching assets. Choose the folder above the projector hashes.")
    return result


def asset(item):
    if item.stat().st_size > 32 * MIB:
        raise ValueError(f"File exceeds 32 MiB at {item}")
    if item.suffix == ".png":
        from PIL import Image
        with Image.open(item, formats=("PNG",)) as im:
            w, h = im.size
            if w % 2 or h % 2 or w * h > MAX_SAMPLES or getattr(im, "is_animated", False):
                raise ValueError(f"Expected an even-sized, single-frame 2x PNG at {item}")
            if "A" in im.getbands() or "transparency" in im.info:
                if im.convert("RGBA").getchannel("A").getextrema() != (255, 255):
                    raise ValueError(f"Use an opaque image. Director supplies the matte for {item}")
            return 1, w, h, im.convert("RGB").tobytes()

    with wave.open(str(item), "rb") as wav:
        count = wav.getnframes()
        if (wav.getnchannels() != 1 or wav.getframerate() != 48000 or wav.getsampwidth() != 2
                or wav.getcomptype() != "NONE" or not 1 <= count <= MAX_SAMPLES):
            raise ValueError(f"Expected mono signed 16-bit PCM at 48000 Hz at {item}")
        data = wav.readframes(count)
        if len(data) != 2 * count:
            raise ValueError(f"Truncated WAV at {item}")
        return 2, count, 48000, data


def pack(source, dest, *, textures=True, audio=True):
    if dest.suffix != ".id4hd":
        raise ValueError("Choose a new .id4hd file")
    files = entries(source, textures, audio)
    counts = [0, 0, 0]
    with dest.open("xb") as out:
        try:
            out.write(struct.pack("<8sI", b"ID4HD01\n", len(files)))
            for item in files:
                kind, w, h, data = asset(item)
                if out.tell() + HEADER.size + 4 + len(data) > 512 * MIB:
                    raise ValueError("Use separate packs for collections larger than 512 MiB")
                header = HEADER.pack(item.parent.name.encode("ascii"), int(item.stem), kind, w, h)
                out.write(header)
                out.write(struct.pack("<I", zlib.crc32(data, zlib.crc32(header))))
                out.write(data)
                counts[kind] += 1
            out.flush()
        except BaseException:
            out.close()
            dest.unlink()
            raise
    return counts[1:]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("dest", type=Path)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--audio-only", action="store_true")
    group.add_argument("--textures-only", action="store_true")
    args = parser.parse_args()
    try:
        images, sounds = pack(args.source, args.dest, textures=not args.audio_only,
                              audio=not args.textures_only)
    except ImportError:
        parser.error("Install Pillow to pack PNG textures")
    except (OSError, ValueError, wave.Error, EOFError) as error:
        parser.error(str(error))
    print(f"Wrote {images} textures and {sounds} sounds to {args.dest}. Keep this pack private.")


if __name__ == "__main__":
    main()
