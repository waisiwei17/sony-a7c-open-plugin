"""Pack the hook-free ILCE-7C 2.00 Playback AF module, off by default."""
import hashlib
import json
import os
from pathlib import Path
import sys

from tools.research.pack_mod_v2 import (
    FLAG_RELOC, FLAG_SUBMENU, extract_elf_text, pack_smod_v2,
    pack_submenu_table, read_layout, reloc_table,
)

HERE = Path(__file__).resolve().parent
DIGESTS = {
    "libObj.so": "ac07a5dfb140381bf95813a76794d83437726231a740928e590be8d4ea5dfdbd",
    "viewUnified2.so": "1e524d4e97e6f0a1fc45e45dbbabec2f5d1a84d59d27e2d22e76f5fad73e2abe",
    "libInfraFsys.so": "cd5da9bd1698ff052b0fc721fa8740485a7db7852826aa7f6af14062ba880d9a",
}
CONFIG = [
    ("Frame color", 0, ["Green", "Yellow"]),
    ("Rotation", 0, ["Follow Camera", "Unrotated", "Use EXIF"]),
]
BSS = 160 * 1024


def pack(out):
    libs = Path(os.environ["ALPHAPRISM_MOD_LIBS"])
    for name, digest in DIGESTS.items():
        if hashlib.sha256((libs / name).read_bytes()).hexdigest() != digest:
            raise ValueError("Expected original ILCE-7C 2.00 library " + name)
    elf = (out / "playback.elf").read_bytes()
    _, code, syms = extract_elf_text(elf, expected_code_addr=0)
    entry = syms["pa_life"]
    if not entry & 1 or entry >= len(code) or len(code) != syms["__smod_bss"]:
        raise ValueError("Invalid Thumb lifecycle or BSS boundary")
    layout = read_layout(HERE / "reference_layout_200.txt")
    table, report, _ = reloc_table(code, elf, layout, [])
    anchors = {"pa_obj": "libObj.so", "pa_view": "viewUnified2.so", "pa_fs": "libInfraFsys.so"}
    expected = {(syms[name], lib, layout[lib][0]) for name, lib in anchors.items()}
    found = {(int(r["offset"], 16), r["lib"], int(r["value"], 16)) for r in report}
    if len(report) != 3 or found != expected:
        raise ValueError("Unexpected RLC1 references " + repr(report))
    menu = pack_submenu_table(CONFIG, 0, BSS)
    data = pack_smod_v2("Playback AF", code, entry, entry, BSS,
                        hooks=(), flags=FLAG_RELOC | FLAG_SUBMENU) + table + menu
    (out / "PlaybackAF.mod").write_bytes(data)
    manifest = dict(sha256=hashlib.sha256(data).hexdigest(), file_bytes=len(data),
                    code_bytes=len(code), bss=BSS, hooks=0, auto_on=False, options=CONFIG,
                    relocations=report, entry=entry,
                    symbols={n: a for n, a in syms.items()
                             if n.startswith(("pa_", "st_")) or n == "__smod_bss"})
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")


if __name__ == "__main__":
    pack(Path(sys.argv[1]))
