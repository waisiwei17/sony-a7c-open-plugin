#!/usr/bin/env bash
# Offline build and tests for MiShare.mod. Never deploys to a camera or SD card.
# Requires: Zig (ZIG=/path/to/zig or zig in PATH) and Python 3 with pyelftools.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
if (( $# > 1 )); then
    echo "Usage: bash build.sh [--test | output.mod]" >&2
    exit 2
fi
zig="${ZIG:-zig}"
python="${PYTHON:-python3}"
command -v "$zig" >/dev/null 2>&1 || { echo "Zig not found (set ZIG=/path/to/zig)" >&2; exit 1; }
"$python" -B -c 'from elftools.elf.elffile import ELFFile' || {
    echo "pyelftools is required (pip install pyelftools, or set PYTHONPATH)" >&2
    exit 1
}
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
export PYTHONDONTWRITEBYTECODE=1
export ZIG_GLOBAL_CACHE_DIR="$tmp/zig-global"
export ZIG_LOCAL_CACHE_DIR="$tmp/zig-local"
mkdir -p "$ZIG_GLOBAL_CACHE_DIR" "$ZIG_LOCAL_CACHE_DIR"

ZIG="$zig" "$python" -B "$here/build.py" "$tmp"
"$python" -B "$here/test_mod.py" "$tmp/MiShare.mod"

if command -v "${CC:-cc}" >/dev/null 2>&1; then
    host_cc=("${CC:-cc}")
else
    host_cc=("$zig" cc)
fi
"${host_cc[@]}" -std=c11 -Wall -Wextra -Werror -O1 \
    "$here/test_nfc_wsc.c" -o "$tmp/test_nfc_wsc"
"$tmp/test_nfc_wsc"

sha_cmd() {
    if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi
}

if [[ $# == 0 || $1 == --test ]]; then
    cmp "$tmp/MiShare.mod" "$here/MiShare.mod"
    echo "PASS byte-for-byte match with checked-in MiShare.mod"
    sha_cmd "$here/MiShare.mod"
else
    cp "$tmp/MiShare.mod" "$1"
    sha_cmd "$1"
fi
