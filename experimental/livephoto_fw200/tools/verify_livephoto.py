#!/usr/bin/env python3
"""Pure-stdlib verifier for LivePhoto.mod (SMOD v2) and optional LVxxxx.JPG outputs.

Usage:
  python3 tools/verify_livephoto.py [LivePhoto.mod] [--lv LV00001.JPG ...]

Checks:
  - SMOD v2 header magic, flags, FNV-1a code checksum, BSS size and hook table.
  - Cover-size hook targets libObj.so VA 0x289DF2 (0x05F89DF2 at ref base 0x05D00000).
  - RLC1 relocation table FNV-1a checksum.
  - SMNU submenu trailer checksum, items, option labels and BSS offsets.
  - Optional LV*.JPG: main JPEG SOF dimensions, MP4 ftyp box immediately after EOI,
    XMP GCamera:MicroVideoOffset == file_size - cover_end, embedded MP4 mvhd duration.
"""
from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

SMOD_MAGIC = 0x444F4D53
FLAG_RELOC = 4
FLAG_SUBMENU = 32
RELOC_MAGIC = 0x31434C52
SUBMENU_MAGIC = 0x554E4D53
SUBMENU_MAX_OPTS = 6
SUBMENU_ITEM_SIZE = 28 + SUBMENU_MAX_OPTS * 18  # 136 bytes


def fnv1a_32(data: bytes) -> int:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def cstr(raw: bytes) -> str:
    return raw.split(b"\x00", 1)[0].decode("utf-8", errors="replace")


def verify_mod(path: Path) -> None:
    data = path.read_bytes()
    fields = struct.unpack_from("<III32s6I", data, 0)
    magic, ver, flags, raw_name = fields[0], fields[1], fields[2], fields[3]
    code_sz, code_fnv, bss_sz, on_off, off_off, n_hooks = fields[4:]
    assert magic == SMOD_MAGIC, f"bad SMOD magic {magic:#x}"
    assert ver == 2, f"expected SMOD v2, got v{ver}"
    assert n_hooks >= 1, "no hook records present"
    assert flags & FLAG_SUBMENU, "FLAG_SUBMENU not set"

    pos = 68
    hooks = []
    for _ in range(n_hooks):
        target, length, fix = struct.unpack_from("<IBB", data, pos)
        orig = data[pos + 8 : pos + 8 + length]
        tmpl = data[pos + 24 : pos + 24 + length]
        hooks.append((target, length, fix, orig.hex(), tmpl.hex()))
        pos += 40

    code = data[pos : pos + code_sz]
    assert len(code) == code_sz, "truncated code section"
    assert fnv1a_32(code) == code_fnv, "code FNV-1a mismatch"
    assert (on_off & 1) and (off_off & 1), "on/off offsets must be Thumb pointers"
    pos += code_sz

    print(f"MOD {path.name}: {len(data)} B, flags={flags:#x}, bss={bss_sz}, "
          f"on={on_off:#x}, off={off_off:#x}, hooks={n_hooks}")
    for t, ln, fix, oh, th in hooks:
        print(f"  hook target={t:#x} len={ln} fix={fix} orig={oh} tmpl={th}")

    cover_hooks = [h for h in hooks if h[0] == 0x05F89DF2]
    assert len(cover_hooks) == 1, "expected exactly one hook at 0x05F89DF2"
    assert cover_hooks[0][3] == "80b500af137f052b07d00f2b", f"unexpected original bytes {cover_hooks[0][3]}"

    if flags & FLAG_RELOC:
        r_magic, n_libs, n_rel = struct.unpack_from("<IHH", data, pos)
        assert r_magic == RELOC_MAGIC, f"bad RLC1 magic {r_magic:#x}"
        end = pos + 8 + n_libs * 32 + n_rel * 4
        stored_fnv = struct.unpack_from("<I", data, end)[0]
        assert fnv1a_32(data[pos:end]) == stored_fnv, "RLC1 FNV-1a mismatch"
        libs = []
        for i in range(n_libs):
            lo, hi, nm = struct.unpack_from("<II24s", data, pos + 8 + i * 32)
            libs.append(f"{cstr(nm)}[{lo:#x}-{hi:#x}]")
        print(f"  RLC1: libs={libs}, reloc_words={n_rel}, checksum OK")
        pos = end + 4

    if flags & FLAG_SUBMENU:
        assert struct.unpack_from("<I", data, pos)[0] == SUBMENU_MAGIC, "missing SMNU trailer"
        n_items, bss_off, _reserved, cfg_off = struct.unpack_from("<BBHI", data, pos + 4)
        assert bss_off == 41, f"expected submenu bss_off=41, got {bss_off}"
        cursor = pos + 12
        items = []
        for _ in range(n_items):
            n_opts, default_idx = struct.unpack_from("<BB", data, cursor)
            label = cstr(data[cursor + 4 : cursor + 28])
            opts = [cstr(data[cursor + 28 + i * 18 : cursor + 28 + (i + 1) * 18]) for i in range(n_opts)]
            items.append((label, default_idx, opts))
            cursor += SUBMENU_ITEM_SIZE
        stored_fnv = struct.unpack_from("<I", data, cursor)[0]
        assert fnv1a_32(data[pos:cursor]) == stored_fnv, "SMNU FNV-1a mismatch"
        cursor += 4
        assert cfg_off & 1, "submenu cfg callback must be a Thumb pointer"
        for idx, (label, dflt, opts) in enumerate(items):
            print(f"  item[{idx}] {label} default={dflt} opts={opts} -> writes bss[{bss_off + idx}]")
        assert items == [
            ("时长", 0, ["2秒", "3秒", "5秒", "6秒", "8秒", "10秒"]),
            ("封面", 0, ["1080p", "4K", "原厂720p"]),
        ], f"unexpected submenu layout: {items}"
        assert cursor == len(data), "trailing bytes after SMNU trailer"
    print("  MOD static checks PASSED")


def parse_jpeg_header(f) -> tuple[int, int, int]:
    """Return (width, height, jpeg_end_offset) by walking JPEG marker segments."""
    assert f.read(2) == b"\xff\xd8", "not a JPEG (missing FFD8)"
    dims = None
    while True:
        b = f.read(1)
        while b == b"\xff":
            b = f.read(1)
        assert b and b != b"\x00", "unexpected byte before JPEG marker"
        m = b[0]
        if m == 0xD8 or (0xD0 <= m <= 0xD7) or m == 0x01:
            continue
        if m == 0xD9:
            end_pos = f.tell()
            assert dims is not None, "JPEG has no SOF segment"
            return dims[0], dims[1], end_pos
        seglen_raw = f.read(2)
        assert len(seglen_raw) == 2
        seglen = struct.unpack(">H", seglen_raw)[0]
        if m in (0xC0, 0xC1, 0xC2, 0xC3, 0xC5, 0xC6, 0xC7, 0xC9, 0xCA, 0xCB, 0xCD, 0xCE, 0xCF):
            payload = f.read(seglen - 2)
            h, w = struct.unpack_from(">HH", payload, 1)
            dims = (w, h)
        elif m == 0xDA:  # SOS: scan entropy-coded data up to EOI
            pos = f.tell()
            while True:
                chunk = f.read(65536)
                assert chunk, "unterminated JPEG scan"
                idx = chunk.find(b"\xff\xd9")
                if idx != -1:
                    end_pos = pos + idx + 2
                    assert dims is not None
                    return dims[0], dims[1], end_pos
                pos += len(chunk) - 1  # keep 1-byte overlap for FF D9 straddling boundary
                f.seek(pos)
        else:
            f.seek(seglen - 2, 1)


def verify_lv(path: Path) -> None:
    with path.open("rb") as f:
        f.seek(0, 2)
        size = f.tell()
        f.seek(0)
        w, h, cover_end = parse_jpeg_header(f)

        f.seek(cover_end)
        box = f.read(8)
        assert len(box) == 8 and box[4:8] == b"ftyp", f"expected MP4 ftyp at cover_end={cover_end}"
        box_size = struct.unpack(">I", box[:4])[0]
        assert box_size >= 16, f"invalid ftyp box size {box_size}"

        # XMP lives inside JPEG APP1, well before cover_end.
        f.seek(0)
        head = f.read(min(cover_end, 2 * 1024 * 1024))
        m = re.search(rb'GCamera:MicroVideoOffset="(\d+)"', head)
        assert m, "GCamera:MicroVideoOffset not found in XMP"
        mv_off = int(m.group(1))
        assert mv_off == size - cover_end, (
            f"MicroVideoOffset {mv_off} != file_size - cover_end ({size - cover_end})"
        )

        f.seek(max(cover_end, size - 4 * 1024 * 1024))
        tail = f.read()
        mvhd_pos = tail.rfind(b"mvhd")
        dur_s = None
        if mvhd_pos != -1:
            ver = tail[mvhd_pos + 4]
            if ver == 1:
                ts, dur = struct.unpack_from(">IQ", tail, mvhd_pos + 24)
            else:
                ts, dur = struct.unpack_from(">II", tail, mvhd_pos + 16)
            dur_s = dur / ts

    dur_str = f"{dur_s:.3f}s" if dur_s is not None else "not found in tail"
    print(f"LV {path.name}: cover={w}x{h}, cover_bytes={cover_end}, file={size} B, "
          f"MicroVideoOffset={mv_off} (matches file_size - cover_end), mp4_dur={dur_str}")
    print("  LV structure checks PASSED")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("mod", nargs="?", type=Path, default=None, help="Path to LivePhoto.mod")
    ap.add_argument("--lv", type=Path, action="append", default=[], help="Path to LVxxxx.JPG to verify (repeatable)")
    args = ap.parse_args()
    if args.mod is None and not args.lv:
        args.mod = Path("LivePhoto.mod")
    if args.mod is not None:
        verify_mod(args.mod)
    for p in args.lv:
        verify_lv(p)


if __name__ == "__main__":
    main()
