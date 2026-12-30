#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
"${HOST_CC:-clang}" -Wall -Wextra -Werror -std=c11 -O1 -I. \
    -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
    tests/bounds.c overlay.c common.c geometry.c -o build/check_bounds
build/check_bounds
echo "LCD bounds verified for 32320 photo, orientation, location and zone combinations"
