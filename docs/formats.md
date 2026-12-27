# Director 4.04 (`0x045d`) Projector & Movie Format Specification

All 11 Trendmasters *Independence Day* (ID4) Mission Disks (1996) were authored in **Macromedia Director 4.04** (`VWCF` version `0x045d` / `1117`) and packaged as standalone **16-bit Windows (Win16 NE) projectors** (`1.66–1.84 MB` each).

## 1. Win16 Projector Container

Each installed `.EXE` contains:
1. A ~686 KB Win16 NE Macromedia Director 4.04 player stub (`0x000000..0x0A76FD`).
2. A little-endian `XFIR` / `LPPA` (`APPL`) projector resource header at `0x0A76FD` (`685,821`).
3. A little-endian `XFIR` / `39VM` (`MV93`) Director 4.04 movie at `0x0A7843` (`f18.exe`), `0x0A7847` (8 disks), or `0x0A784F` (`area51.exe`, `bomber.exe`).

Inside the `XFIR`/`39VM` movie:
- `imap` immediately follows the 12-byte `XFIR` header; its `mmapOffset` field is **file-absolute** (measured from byte `0` of the `.EXE`, not relative to `XFIR`).
- Every chunk offset stored in `mmap` is likewise **file-absolute** (pointing at the chunk's 8-byte `[reversed-FourCC, uint32_le size]` header).
- All structural tables (`mmap`, `KEY*`) are **little-endian**, while all Director content payloads (`VWCF`, `CAS*`, `CASt`, `VWSC`, `SCVW`, `VWLB`, `Lctx`, `Lnam`, `Lscr`, `STXT`, `snd `) are **big-endian**!

## 2. Config (`VWCF`)

All 11 disks share an 80-byte `VWCF` chunk:
- Stage rect: `640 × 480`
- Version: `1117` (`0x045d`, Director 4.04)
- Color depth: `8` bits/pixel
- Default palette: `-1` (`System - Mac`), with 4 score frames across the collection switching to `-7` (`Metallic`)
- Stage color index: `255` (black; index `0` is white)
- Default tempo: `4`–`14` FPS depending on disk, overridden dynamically by the score tempo channel and `puppetTempo`.
- A tempo byte of `128` waits for a fresh press while retaining the previous frame rate. See the [Disk 5 observations](disk5-reference.md). Other special tempo bytes still need independent checks.

## 3. Cast Members (`CAS*`, `CASt`, `KEY*`)

Across all 11 disks, there are **2,491 cast members** spanning exactly 6 types (no QuickTime video, no XObjects, no custom `CLUT` chunks):

| `CASt` type | Name | Total across 11 disks | Payload chunk |
| --- | --- | ---: | --- |
| `1` | Bitmap | 1,397 | `BITD` (972 × 1-bit, 425 × 8-bit; 342 raw, 1,055 PackBits; 0 mismatches) |
| `2` | Film Loop | 94 | `SCVW` (miniature Director 4 score using the same 50-channel × 20-byte delta format as `VWSC`) |
| `3` | Field / Text | 24 | `STXT` (both rendered text overlays and Lingo data tables) |
| `6` | Sound | 191 | `snd ` (Mac Sound Manager Format 1 & 2, mono uncompressed PCM: 190 × 8-bit unsigned, 1 × 16-bit big-endian signed, 11025–22255 Hz) |
| `8` | Shape | 97 | Inline (`1` = rect, `2` = roundRect, `3` = oval, `4` = line) |
| `11` | Script | 688 | Linked via `CASt` info header `scriptId` → `Lctx` → `Lscr` |

## 4. Score (`VWSC`) & Film Loops (`SCVW`)

In both chunk types, bytes `0..3` of the payload are a big-endian offset to the end of the frame records, measured from the start of that payload. Bytes `4..7` give the header size. All 11 main scores and 94 film loops on the [cataloged disks](../data/known-files.json) end exactly at the declared offset. On 35 loops the next 348 bytes start with `ff ff`. Reading that as another frame length caused the earlier decoder to reject 818 valid frames. Keep the stream boundary separate from the enclosing chunk size.

After the 20-byte header, delta-compressed records update a 1,000-byte state buffer (50 × 20 bytes). The offsets below refer to that buffer.

- Bytes `0..19`: Main channel 1 (soundType1 at `1`, transition flags/chunk/type at `2,3,5`, tempo at `4`, `sound1` u16 at `6`, `sound2` u16 at `8`, soundType2 at `10`, `actionId` frame script u16 at `16`).
- Bytes `20..39`: Palette channel (`paletteId` i16 at `20`).
- Bytes `40..999`: 48 sprite channels (`20` bytes each):
  - `1`: `spriteType` (`1` = bitmap, `7` = shape, `16` = cast/bitmap/filmloop/field)
  - `2`: `foreColor`, `3`: `backColor`
  - `4`: `lineSize` (`& 0x0F`), `editable` (`0x10`), `moveable` (`0x40`)
  - `5`: `ink` (`& 0x3F`), `trails` (`0x40`), `stretch` (`0x80`)
  - `6..7`: `castId` (`u16`)
  - `8..9`: `locV` (`i16`), `10..11`: `locH` (`i16`)
  - `12..13`: `height` (`i16`), `14..15`: `width` (`i16`)
  - `16..17`: `scriptId` (`u16`, score sprite script cast ID)
  - `19`: `blendAmount` (`u8`, `0` = opaque, `255` = transparent)

## 5. Director 4.04 Lingo Bytecode (`Lctx`, `Lnam`, `Lscr`)

Key Director 4.04 differences from Director 5+:
- `Lscr` header length is `92` bytes (`0x5C`): `handlersCount` at `0x48` (`u16`), `handlersOffset` at `0x4A` (`u32`), `literalsCount` at `0x4E` (`u16`), `literalsOffset` at `0x50` (`u32`), `literalsDataOffset` at `0x58` (`u32`).
- Each handler entry is **42 bytes** (not 46).
- Each literal table entry is **6 bytes** (`u16 type`, `u32 value/offset`), and local/param/literal bytecode operands (`0x44`/`0x84`, `0x4B`, `0x4C`, `0x52`) are byte offsets in multiples of **6** (not 8).
- Across all 11 disks (**696 scripts, 927 handlers, 25,462 instructions**), only **46 unique opcodes**, **6 `theBuiltin` (`0x66`) properties**, and **25 Director built-in `extCall` commands** are used.
