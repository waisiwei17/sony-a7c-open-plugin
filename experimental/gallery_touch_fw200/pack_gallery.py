"""Build the ILCE-7C 2.00 image with the Prism SMOD v2 packer."""

import hashlib
import os
from pathlib import Path
import struct
import sys

from tools.research.pack_mod_v2 import (
    FLAG_RELOC, FLAG_SUBMENU, extract_elf_text, pack_smod_v2, pack_submenu_table,
    read_layout, reloc_table, thumb_abs_template,
)

HERE = Path(__file__).resolve().parent
BSS_SIZE = 432
LIBOBJ_SHA256 = "ac07a5dfb140381bf95813a76794d83437726231a740928e590be8d4ea5dfdbd"
SITES = (
    (0x61CDB4, 16, "gt_dispatch", "59af10a88c661ab82331d55625b7ad5f3e95005ac10c9c931820fc4f3a01a77e"),
    (0x61CB1C, 12, "gt_tick", "2c58d489b0e280160285c3fc1fae932980cbb9f380c1135a43f69b9ad0db39e1"),
    (0x8BB3B4, 16, "gt_input", "02497baaf489f3754476d26e6aa6939b5ae9acfb162fedc7aadf572494f83b8a"),
)


def original_guards():
    """Read only the three pinned match patterns from the distribution or a local ELF."""
    inputs = os.environ.get("ALPHAPRISM_MOD_LIBS")
    if inputs:
        obj = (Path(inputs) / "libObj.so").read_bytes()
        if hashlib.sha256(obj).hexdigest() != LIBOBJ_SHA256:
            raise ValueError("expected the original ILCE-7C 2.00 libObj.so")
    else:
        image = (HERE / "GalleryTouch.mod").read_bytes()
    for i, (rva, size, name, digest) in enumerate(SITES):
        if inputs:
            # All three RVAs are in the identity-mapped executable segment.
            guard = obj[rva:rva + size]
        else:
            address, length, data = struct.unpack_from("<IB3x16s", image, 68 + 40 * i)
            if (address, length) != (0x20000000 + rva, size):
                raise ValueError(f"wrong guarded site for {name}")
            guard = data[:size]
        if hashlib.sha256(guard).hexdigest() != digest:
            raise ValueError(f"wrong original bytes for {name}")
        yield rva, name, guard


def build(elf):
    _, code, symbols = extract_elf_text(elf, expected_code_addr=0)
    layout = read_layout(HERE / "reference_layout_200.txt")

    def thumb(name):
        offset = symbols[name]
        if not (0 < offset < len(code) and offset & 1):
            raise ValueError(f"invalid Thumb entry for {name}")
        return offset

    if len(code) != symbols["__smod_bss"] or len(code) + BSS_SIZE > 5 * 4096:
        raise ValueError("invalid SMOD code or state size")
    hooks = []
    for rva, name, guard in original_guards():
        address = layout["libObj.so"][0] + rva
        template, fixup = thumb_abs_template(address, thumb(name), len(guard))
        hooks.append((address, guard, template, fixup))
    table, relocations, _ = reloc_table(code, elf, layout, [h[0] for h in hooks])
    if len(relocations) != 5:
        raise ValueError("expected five relocated words")
    settings = pack_submenu_table(
        [("Pinch speed", 2, ["Classic", "Fine", "Smooth", "Fast"])], 12, BSS_SIZE
    )
    life = thumb("gt_life")
    return pack_smod_v2("Gallery Touch", code, life, life, BSS_SIZE, hooks,
                        flags=FLAG_RELOC | FLAG_SUBMENU) + table + settings


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: pack_gallery.py input.elf output.mod")
    result = build(Path(sys.argv[1]).read_bytes())
    Path(sys.argv[2]).write_bytes(result)
