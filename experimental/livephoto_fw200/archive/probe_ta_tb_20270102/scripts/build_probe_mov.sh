#!/bin/bash
set -e
cd "$(dirname "$0")"
ZCC="python3 -m ziglang cc"
LLD="python3 -m ziglang ld.lld"
mkdir -p build
# -mcpu=cortex_a5 + -mfpu=vfpv3-d16: same target the proven LookPicker build uses.
# cortex-a7 would let clang emit NEON (vmov.i32 q8 / vst1.8 d16,d17), which faults on this CPU.
$ZCC -target thumb-linux-gnueabi -mcpu=cortex_a5 -Xclang -target-feature -Xclang -neon \
    -mfloat-abi=softfp -mfpu=vfpv3-d16 \
    -fno-vectorize -fno-slp-vectorize -fno-unroll-loops \
    -fPIC -O2 -fomit-frame-pointer -fno-unwind-tables -fno-asynchronous-unwind-tables -ffreestanding -fno-builtin -fno-stack-protector -fvisibility=hidden \
    -Wall -Wextra -Wno-unused-function -Wno-unused-parameter \
    -c -o build/lp_probe2.o src/lp_probe2.c
$LLD -T mod_v2.ld -o build/LPMovProbe.elf build/lp_probe2.o
python3 build/check_neon.py build/LPMovProbe.elf
python3 pack_smod.py \
    --elf build/LPMovProbe.elf \
    --name "LPMovProbe" \
    --on lp_on --off lp_off --bss 8192 \
    --reloc-layout reference_layout_fw200.txt \
    --out build/LPMovProbe.mod
sha256sum build/LPMovProbe.mod
ls -la build/LPMovProbe.mod
