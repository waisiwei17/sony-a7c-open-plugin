#!/usr/bin/env python3
"""Verify MiShare.mod SMOD v2 header, hook table, RLC1 checksum, and default-OFF flags."""

import hashlib
import struct
import sys
from pathlib import Path

SMOD_MAGIC = 0x444F4D53  # b"SMOD"
FLAG_RELOC = 4
FLAG_AUTO_ON = 8
EXPECTED_NAME = b"A7C MiShare"
EXPECTED_BSS = 0x60000
EXPECTED_HOOKS = {0x0659A0C8, 0x04B15422}


def fnv1a_32(data: bytes) -> int:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def check_mod(path: Path) -> None:
    blob = path.read_bytes()
    if len(blob) < 68:
        raise SystemExit("file smaller than SMOD v2 header")
    magic, ver, flags, raw_name, code_len, code_hash, bss, on_off, off_off, n_hooks = struct.unpack_from(
        "<III32s6I", blob, 0
    )
    if magic != SMOD_MAGIC or ver != 2:
        raise SystemExit(f"bad SMOD magic/version: {magic:#x} v{ver}")
    if flags != FLAG_RELOC or (flags & FLAG_AUTO_ON):
        raise SystemExit(f"expected RELOC only (default OFF, no AUTO_ON), got flags={flags:#x}")
    name = raw_name.split(b"\0", 1)[0]
    if name != EXPECTED_NAME:
        raise SystemExit(f"unexpected menu name: {name!r}")
    if bss != EXPECTED_BSS:
        raise SystemExit(f"unexpected bss size: {bss:#x}")
    if not (0 < on_off < code_len and on_off % 2 == 1):
        raise SystemExit(f"bad on_off: {on_off:#x}")
    if not (0 < off_off < code_len and off_off % 2 == 1) or on_off == off_off:
        raise SystemExit(f"bad off_off: {off_off:#x}")
    if n_hooks != 2:
        raise SystemExit(f"expected 2 static hooks, got {n_hooks}")

    off = 68
    targets = set()
    for _ in range(n_hooks):
        tgt, patch_len, fix = struct.unpack_from("<IBB2x", blob, off)
        if not (1 <= patch_len <= 16) or fix > 16 or tgt in targets:
            raise SystemExit(f"invalid hook record at file offset {off}: tgt={tgt:#x}")
        targets.add(tgt)
        off += struct.calcsize("<IBB2x16s16s")
    if targets != EXPECTED_HOOKS:
        raise SystemExit(f"unexpected hook targets: {sorted(hex(t) for t in targets)}")

    code_start = off
    code_end = code_start + code_len
    if code_end >= len(blob):
        raise SystemExit("code length overruns file")
    code = blob[code_start:code_end]
    if fnv1a_32(code) != code_hash:
        raise SystemExit("code FNV-1a checksum mismatch")

    rlc = blob[code_end:]
    if len(rlc) < 12:
        raise SystemExit("truncated RLC1 table")
    r_magic, n_libs, n_rel = struct.unpack_from("<IHH", rlc, 0)
    if r_magic != 0x31434C52:  # "RLC1"
        raise SystemExit(f"bad RLC1 magic: {r_magic:#x}")
    expected_rlc_len = 8 + n_libs * 32 + n_rel * 4 + 4
    if len(rlc) != expected_rlc_len:
        raise SystemExit(f"RLC1 length mismatch: got {len(rlc)} expected {expected_rlc_len}")
    stored_crc = struct.unpack_from("<I", rlc, len(rlc) - 4)[0]
    if fnv1a_32(rlc[:-4]) != stored_crc:
        raise SystemExit("RLC1 table FNV-1a checksum mismatch")

    print(f"PASS SMOD v2 structure ({len(blob)} bytes, flags={flags}, hooks={n_hooks}, RLC1 libs={n_libs} rels={n_rel})")
    print(f"SHA-256: {hashlib.sha256(blob).hexdigest()}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python test_mod.py <path-to-MiShare.mod>")
    check_mod(Path(sys.argv[1]))
