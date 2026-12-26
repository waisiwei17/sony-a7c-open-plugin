#!/usr/bin/env bash
# Offline build. Never deploy to a camera or card.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
if (( $# > 1 )); then
    echo "Usage: bash build.sh [--test | output.mod]" >&2
    exit 2
fi
root="$(cd "${PRISM_ROOT:?Set PRISM_ROOT to a prism-loader checkout}" && pwd)"
linker="$root/tools/native_camera/mlv2/mod_v2.ld"
cross="${CROSS_COMPILE:-arm-linux-gnueabi-}"
python="${PYTHON:-python3}"
tmp="$(mktemp -d)"
trap 'rm -f "$tmp/gallery_touch.o" "$tmp/dispatch.o" "$tmp/gallery.elf" "$tmp/asm" "$tmp/GalleryTouch.mod"; rmdir "$tmp"' EXIT
export PYTHONDONTWRITEBYTECODE=1
for src in gallery_touch.c dispatch.S; do
    "${cross}gcc" -mthumb -mcpu=cortex-a5 -mfpu=vfpv3-d16 -mfloat-abi=softfp \
        -Os -ffreestanding -fno-builtin -nostdlib -nostartfiles -fno-stack-protector \
        -fomit-frame-pointer -Wall -Wextra -Werror -fpie -fvisibility=hidden \
        -c "$here/$src" -o "$tmp/${src%.*}.o"
done
"${cross}ld" --build-id=none -T "$linker" "$tmp/gallery_touch.o" "$tmp/dispatch.o" -o "$tmp/gallery.elf"
"${cross}objdump" -d --no-show-raw-insn "$tmp/gallery.elf" > "$tmp/asm"
if grep -Eq '^[[:space:]]*[[:xdigit:]]+:[[:space:]]+v[a-z]|__aeabi_' "$tmp/asm"; then
    echo 'Unexpected vector instruction or runtime helper' >&2
    exit 1
fi
PYTHONPATH="$root${PYTHONPATH:+:$PYTHONPATH}" \
    "$python" "$here/pack_gallery.py" "$tmp/gallery.elf" "$tmp/GalleryTouch.mod"
if [[ $# == 0 || $1 == --test ]]; then
    cmp "$here/GalleryTouch.mod" "$tmp/GalleryTouch.mod"
    sha256sum "$here/GalleryTouch.mod"
    if [[ ${1:-} == --test ]]; then
        "$python" -m unittest discover -s "$here" -q
    fi
else
    cp -- "$tmp/GalleryTouch.mod" "$1"
    sha256sum -- "$1"
fi
