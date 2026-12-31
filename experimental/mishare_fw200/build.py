#!/usr/bin/env python3
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ZIG = Path(os.environ.get("ZIG") or shutil.which("zig") or "zig")
BD = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else (HERE / "build-out")
BD.mkdir(parents=True, exist_ok=True)
MLV2 = HERE
SRC = HERE / "a7c_mishare.c"
OBJ = BD / "a7c_mishare.o"
OBJ_BSSADDR = BD / "bssaddr.o"
OBJ_IKCP = BD / "ikcp.o"
OBJ_DIV = BD / "div.o"
OBJ_HOOKS = BD / "a7c_hooks.o"
ELF = BD / "a7c_mishare.elf"
MAP = BD / "a7c_mishare.map"
MOD = BD / "MiShare.mod"
REF_LAYOUT = HERE / "reference_layout_a7c200.txt"

sys.path.insert(0, str(MLV2))
import pack_smod as ps
from elftools.elf.elffile import ELFFile

FLAGS = [
    "-target", "thumb-linux-gnueabi", "-mcpu=cortex_a5",
    "-mfpu=vfpv3-d16", "-mfloat-abi=softfp",
    "-Os", "-ffreestanding", "-fno-builtin", "-nostdlib", "-nostartfiles",
    "-fno-stack-protector", "-fomit-frame-pointer", "-fpie", "-fvisibility=hidden",
    "-Wall", "-Wextra",
]


def run(cmd):
    print("$", " ".join(str(x) for x in cmd), flush=True)
    p = subprocess.run([str(x) for x in cmd], capture_output=True, text=True)
    if p.stdout:
        print(p.stdout)
    if p.stderr:
        print(p.stderr, file=sys.stderr)
    if p.returncode:
        raise SystemExit(p.returncode)


def main():
    (BD / "obj").mkdir(exist_ok=True)
    
    (BD / ".zig-cache" / "global").mkdir(parents=True, exist_ok=True)
    (BD / ".zig-cache" / "local").mkdir(parents=True, exist_ok=True)
    (BD / "tmp").mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env["ZIG_GLOBAL_CACHE_DIR"] = str(BD / ".zig-cache" / "global")
    env["ZIG_LOCAL_CACHE_DIR"] = str(BD / ".zig-cache" / "local")
    env["TMP"] = str(BD / "tmp")
    env["TEMP"] = str(BD / "tmp")
    if os.name == "nt":
        os.environ.update({k: env[k] for k in ("TMP", "TEMP")})

    # compile (subprocess inherits env we pass explicitly)
    p = subprocess.run([str(ZIG), "cc", *FLAGS, "-I", str(HERE),
                        "-c", str(SRC), "-o", str(OBJ)], capture_output=True, text=True, env=env)
    print(p.stderr)
    if p.returncode:
        raise SystemExit(p.returncode)
    p = subprocess.run([str(ZIG), "cc", *FLAGS, "-c", str(HERE / "bssaddr.c"),
                        "-o", str(OBJ_BSSADDR)], capture_output=True, text=True, env=env)
    print(p.stderr)
    if p.returncode:
        raise SystemExit(p.returncode)
    p = subprocess.run([str(ZIG), "cc", *FLAGS, "-DNDEBUG", "-I", str(HERE),
                        "-c", str(HERE / "ikcp.c"), "-o", str(OBJ_IKCP)],
                       capture_output=True, text=True, env=env)
    print(p.stderr)
    if p.returncode:
        raise SystemExit(p.returncode)
    p = subprocess.run([str(ZIG), "cc", *FLAGS, "-c", str(HERE / "div.c"),
                        "-o", str(OBJ_DIV)], capture_output=True, text=True, env=env)
    print(p.stderr)
    if p.returncode:
        raise SystemExit(p.returncode)
    p = subprocess.run([str(ZIG), "cc", *FLAGS, "-c", str(HERE / "a7c_hooks.S"),
                        "-o", str(OBJ_HOOKS)], capture_output=True, text=True, env=env)
    print(p.stderr)
    if p.returncode:
        raise SystemExit(p.returncode)

    e = ELFFile(open(OBJ, "rb"))
    symtab = e.get_section_by_name(".symtab")
    onsym = None
    offsym = None
    for s in symtab.iter_symbols():
        if s.name == "a7c_mishare_on":
            onsym = s["st_value"]
        elif s.name == "a7c_mishare_off":
            offsym = s["st_value"]
    if onsym is None:
        raise SystemExit("a7c_mishare_on symbol not found")
    if offsym is None:
        raise SystemExit("a7c_mishare_off symbol not found")
    print("on symbol value:", hex(onsym), "off symbol value:", hex(offsym))

    ld = str(MLV2 / "mod_v2.ld")
    cmd = [str(ZIG), "cc", *FLAGS, str(OBJ), str(OBJ_IKCP), str(OBJ_DIV), str(OBJ_HOOKS),
           str(OBJ_BSSADDR), "-static", "-no-pie",
           "-Wl,-T," + ld, "-Wl,--no-gc-sections", "-Wl,-e,a7c_mishare_on",
           "-Wl,--build-id=none", "-o", str(ELF)]
    p = subprocess.run(cmd, capture_output=True, text=True, env=env)
    print(p.stderr)
    if p.returncode:
        raise SystemExit(p.returncode)

    _addr, code, syms = ps.extract_elf_text(ELF.read_bytes(), expected_code_addr=0)
    print("linked syms:", {k: hex(v) for k, v in syms.items()
                           if "tramp" in k or k == "a7c_mishare_on"})

    def obj_text(path):
        ee = ELFFile(open(path, "rb"))
        ss = ee.get_section_by_name(".text")
        raw = ss.data()
        return raw, ee

    main_t, _ = obj_text(OBJ)
    ikcp_t, _ = obj_text(OBJ_IKCP)
    div_t, _ = obj_text(OBJ_DIV)
    hooks_t, hooks_elf = obj_text(OBJ_HOOKS)
    hookbase = 0
    for path in (OBJ, OBJ_IKCP, OBJ_DIV):
        ee = ELFFile(open(path, "rb"))
        ss = ee.get_section_by_name(".text")
        al = max(1, ss["sh_addralign"])
        hookbase = (hookbase + al - 1) // al * al
        hookbase += ss["sh_size"]
    al = max(1, ELFFile(open(OBJ_HOOKS, "rb")).get_section_by_name(".text")["sh_addralign"])
    hookbase = (hookbase + al - 1) // al * al
    if code[hookbase:hookbase + 4] != hooks_t[:4]:
        raise SystemExit("hook object aligned base mismatch")
    hsyms = {}
    for s in hooks_elf.get_section_by_name(".symtab").iter_symbols():
        if s.name in ("a7c_event_tramp", "a7c_fsys_tramp"):
            hsyms[s.name] = s["st_value"]
    ev_off = hookbase + hsyms["a7c_event_tramp"]
    fs_off = hookbase + hsyms["a7c_fsys_tramp"]
    print("hookbase", hex(hookbase), "ev_off", hex(ev_off), "fs_off", hex(fs_off))

    hook_defs = [
        (0x0659A0C8, bytes.fromhex("0d461646fff76cff"), ev_off),
        (0x04B15422, bytes.fromhex("2b4602af364e2246cdf80080"), fs_off),
    ]
    hooks = []
    for target, orig, entry_off in hook_defs:
        if target % 4 == 0 and len(orig) == 8:
            # ldr.w pc,[pc,#0] ; .word entry  (same as the 12-byte helper's
            # first instruction, without its two nop padding halfwords)
            tmpl = bytes.fromhex("dff800f0") + struct.pack("<I", entry_off)
            fix = 4
        else:
            tmpl, fix = ps.thumb_abs_template(target, entry_off, len(orig))
        hooks.append((target, orig, tmpl, fix))
        print("hook", hex(target), "fix", fix, "tmpl", tmpl.hex())

    layout = ps.read_layout(REF_LAYOUT)
    table, report, libs = ps.reloc_table(code, ELF.read_bytes(), layout,
                                         [h[0] for h in hooks])
    print("rlc libs", libs)
    print("rlc report", report)
    # reloc_table relies on assembler $d mapping symbols.  The three literals
    # emitted by a7c_hooks.S are not discovered by it, so add them explicitly.
    libnames = list(libs.keys())
    rel_words = []
    for value, libname in ((0x06599FA9, "libObj.so"),
                           (0x0659A0D1, "libObj.so"),
                           (0x04B1542F, "libInfraFsys.so")):
        off = code.find(struct.pack("<I", value))
        if off < 0 or code.find(struct.pack("<I", value), off + 1) >= 0:
            raise SystemExit("reloc literal not found/unambiguous: %#x" % value)
        rel_words.append(off | (libnames.index(libname) << 24))
    rlc = struct.pack("<IHH", 0x31434C52, len(libnames), len(rel_words))
    for name in libnames:
        lo, hi = layout[name]
        rlc += struct.pack("<II24s", lo, hi, name.encode())
    for w in rel_words:
        rlc += struct.pack("<I", w)
    rlc += struct.pack("<I", ps.fnv1a_32(rlc))
    table = rlc
    print("manual RLC rels", [hex(x) for x in rel_words])
    blob = ps.pack_smod_v2("A7C MiShare", code, on_off=onsym, off_off=offsym,
                           bss_size=0x60000, hooks=hooks,
                           flags=(4 if table else 0)) + table
    MOD.write_bytes(blob)
    print("mod bytes:", len(blob), "code bytes:", len(code), "on_off:", hex(onsym),
          "off_off:", hex(offsym))
    print("mod:", MOD)


if __name__ == "__main__":
    main()
