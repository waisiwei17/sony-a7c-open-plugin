#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Rebuild DblExp.mod (in-camera double exposure, v0.11.14) from this folder.

Usage:
    python build_dblexp.py
    A7C_ARM_TC=/path/to/arm-toolchain/bin python build_dblexp.py   # optional

Requires an Arm GNU Toolchain providing arm-none-linux-gnueabihf-gcc / -ld / -readelf
(tested: Arm GNU Toolchain 14.3.Rel1, gcc 14.3.1, 2025-06-23).  If A7C_ARM_TC is not
set, the binaries are looked up on PATH.

Output: DblExp.mod next to this script.
Expected SHA-256: d6a54bdf11ddf31ab073970569dd65ab44c61281fa72c4699557ca695b1f77b1
"""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
EXPECTED_SHA256 = "d6a54bdf11ddf31ab073970569dd65ab44c61281fa72c4699557ca695b1f77b1"

CFLAGS = [
    "-mthumb", "-mcpu=cortex-a5", "-mfpu=vfpv3-d16", "-mfloat-abi=hard",
    "-O2", "-fomit-frame-pointer",
    "-ffreestanding", "-fno-builtin", "-fno-stack-protector", "-fno-jump-tables",
    "-ffunction-sections", "-fdata-sections", "-fpie", "-fvisibility=hidden",
    "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
    "-I", str(HERE),
]

SUBMENU = [
    "模式:0:滤色|明亮|平均|加法|黑暗",
    "残影:0:40%|关闭",
    "拍完行为:0:连续两张组|单次拍完停",
]


def tool(name: str) -> Path:
    tc = os.environ.get("A7C_ARM_TC")
    dirs = [Path(tc)] if tc else []
    # The original A7C LOOK development machine (Windows). Only a fallback.
    dirs.append(Path(r"C:\tools\a7c-dev\arm-toolchain\bin"))
    for d in dirs:
        for fn in (name + ".exe", name):
            p = d / fn
            if p.is_file():
                return p
    found = shutil.which(name)
    if found:
        return Path(found)
    raise SystemExit(f"[FAIL] {name} not found. Set A7C_ARM_TC to the toolchain bin directory or add it to PATH.")


def run(cmd, **kw):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True,
                       encoding="utf-8", errors="replace", **kw)
    return r.returncode, (r.stdout or "") + (r.stderr or "")


def main() -> int:
    gcc, ld, readelf = tool("arm-none-linux-gnueabihf-gcc"), tool("arm-none-linux-gnueabihf-ld"), tool("arm-none-linux-gnueabihf-readelf")

    rc, libgcc = run([gcc, "-mthumb", "-mfloat-abi=hard", "-print-libgcc-file-name"])
    if rc != 0:
        print("[FAIL] gcc -print-libgcc-file-name\n" + libgcc[-1500:])
        return 1
    libgcc = libgcc.strip().splitlines()[-1]

    with tempfile.TemporaryDirectory(prefix="dblexp-build-") as td:
        tmp = Path(td)
        stub_obj, obj, elf = tmp / "stub.o", tmp / "dbl_mod.o", tmp / "DblExp.elf"
        for src, dst in ((HERE / "stub.c", stub_obj), (HERE / "dbl_mod.c", obj)):
            rc, out = run([gcc, *CFLAGS, "-c", src, "-o", dst])
            if rc != 0:
                print(f"[FAIL] compile {src.name}\n{out[-3000:]}")
                return 1

        rc, out = run([ld, "--build-id=none", "--gc-sections",
                       "-u", "zvc_life", "-u", "zvc_cfg",
                       "-T", HERE / "mod_v2_bss.ld", obj, stub_obj, libgcc, "-o", elf])
        if rc != 0:
            print(f"[FAIL] link\n{out[-3000:]}")
            return 1

        rc, out = run([readelf, "-SW", elf])
        m = re.search(r"\.bss\s+NOBITS\s+[0-9a-f]+\s+[0-9a-f]+\s+([0-9a-f]+)", out)
        bss = int(m.group(1), 16) if m else 0
        if not bss:
            print("[FAIL] no .bss in linked ELF")
            return 1

        out_mod = tmp / "DblExp.mod"
        cmd = [sys.executable, str(HERE / "pack_smod.py"), "--elf", str(elf), "--name", "机内双曝",
               "--on", "zvc_life", "--off", "zvc_life", "--bss", str(bss),
               "--submenu-bss-off", "0", "--submenu-cfg", "zvc_cfg"]
        for item in SUBMENU:
            cmd += ["--submenu-item", item]
        cmd += ["--out", str(out_mod)]
        rc, out = run(cmd, cwd=str(HERE))
        if rc != 0:
            print(f"[FAIL] pack\n{out[-3000:]}")
            return 1

        data = out_mod.read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        shutil.copyfile(out_mod, HERE / "DblExp.mod")
        print(f"[OK] DblExp.mod  {len(data)} B  bss={bss}  sha256={sha}")
        if sha != EXPECTED_SHA256:
            print("[WARN] rebuilt bytes differ from the v0.11.14 release asset (toolchain/source drift?)")
            return 2
        print("[OK] byte-identical to the v0.11.14 release asset")
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
