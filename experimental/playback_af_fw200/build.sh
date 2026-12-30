#!/usr/bin/env bash
# Offline only. No camera, SD card or installation commands.
set -euo pipefail
cd "$(dirname "$0")"
out="$PWD/build"
mkdir -p "$out"
sdk="${PRISM_ROOT:?Set PRISM_ROOT to a prism-loader checkout}"
: "${ALPHAPRISM_MOD_LIBS:?Set ALPHAPRISM_MOD_LIBS to the ILCE-7C 2.00 library directory}"
cross="${CROSS_COMPILE:-arm-linux-gnueabi-}"
py="${PYTHON:-python3}"
export PYTHONDONTWRITEBYTECODE=1
shared=(-std=c11 -Wall -Wextra -Werror -I. -ffunction-sections -fdata-sections)
flags=(-Os -mthumb -mcpu=cortex-a5 -mgeneral-regs-only -mfloat-abi=soft
       -ffreestanding -fno-builtin -nostdlib -nostartfiles -fno-stack-protector
       -fomit-frame-pointer -fpie -fvisibility=hidden -fno-unwind-tables)
objects=()
for file in bases.S runtime.c io.c playback.c overlay.c focus.c track.c common.c geometry.c; do
    obj="$out/$file.o"
    "${cross}gcc" "${shared[@]}" "${flags[@]}" -c "$file" -o "$obj"
    objects+=("$obj")
done
"${cross}ld" --build-id=none --gc-sections -e pa_life -T "$sdk/tools/native_camera/mlv2/mod_v2.ld" \
    "${objects[@]}" -o "$out/playback.elf"
"${cross}objdump" -d --no-show-raw-insn "$out/playback.elf" > "$out/playback.dis"
if grep -Eq '^[[:space:]]*[[:xdigit:]]+:[[:space:]]+v[a-z][a-z0-9.]*[[:space:]]|__aeabi_' "$out/playback.dis"; then
    echo 'Unexpected vector instruction or runtime helper' >&2
    exit 1
fi
PYTHONPATH="$sdk${PYTHONPATH:+:$PYTHONPATH}" "$py" pack.py "$out"
sha256sum "$out/PlaybackAF.mod"
if [[ ${1:-} == --test ]]; then
    cmp "$out/PlaybackAF.mod" PlaybackAF.mod
    cmp "$out/manifest.json" tests/manifest.json
    "$py" -m unittest discover -s tests -v
fi
