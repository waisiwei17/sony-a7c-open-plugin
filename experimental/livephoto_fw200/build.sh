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
    --hook 0x5f89df2:80b500af137f052b07d00f2b:lp_thm_size_hook \
    --submenu-item "时长:0:2秒|3秒|5秒|6秒|8秒|10秒" \
    --submenu-item "封面:0:1080p|4K|原厂720p" \
    --submenu-bss-off 41 \
    --submenu-cfg lp_cfg \
    --out "$OUT"
python3 "$HERE/tools/verify_livephoto.py" "$OUT"
sha256sum "$OUT"
ls -la "$OUT"
