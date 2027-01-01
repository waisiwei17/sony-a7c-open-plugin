#!/bin/bash
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${1:-$HERE/LivePhoto.mod}"
BUILD="${LP_BUILD_DIR:-$HERE/build}"
mkdir -p "$BUILD"

ZCC="python3 -m ziglang cc"
LLD="python3 -m ziglang ld.lld"

# Target: thumb + cortex-a5 + VFPv3-D16, NEON explicitly disabled. cortex-a7 would let
# clang emit NEON (vmov.i32 q8 / vst1.8 d16,d17), which faults on this CPU. Same flags as
# the proven LookPicker build.
$ZCC -target thumb-linux-gnueabi -mcpu=cortex_a5 -Xclang -target-feature -Xclang -neon \
    -mfloat-abi=softfp -mfpu=vfpv3-d16 \
    -fno-vectorize -fno-slp-vectorize -fno-unroll-loops \
    -fPIC -O2 -fomit-frame-pointer -fno-unwind-tables -fno-asynchronous-unwind-tables \
    -ffreestanding -fno-builtin -fno-stack-protector -fvisibility=hidden \
    -Wall -Wextra -Wno-unused-function -Wno-unused-parameter \
    -c -o "$BUILD/livephoto.o" "$HERE/livephoto.c"
$LLD -T "$HERE/mod_v2.ld" -o "$BUILD/LivePhoto.elf" "$BUILD/livephoto.o"
python3 "$HERE/check_neon.py" "$BUILD/LivePhoto.elf"
python3 "$HERE/pack_smod.py" \
    --elf "$BUILD/LivePhoto.elf" \
    --name "LivePhoto" \
    --on lp_on --off lp_off --bss 8192 \
    --reloc-layout "$HERE/reference_layout_fw200.txt" \
    --submenu-item "时长:0:2秒|3秒|4秒|5秒" \
    --submenu-bss-off 41 \
    --submenu-cfg lp_cfg \
    --out "$OUT"
sha256sum "$OUT"
ls -la "$OUT"
