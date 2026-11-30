#!/bin/sh
set -eu
objdump=${1:-llvm-objdump}
shift
if [ "$#" -eq 0 ]; then
  echo "usage: check_user_elf.sh [objdump] image.elf ..." >&2
  exit 2
fi
for image in "$@"; do
  [ -f "$image" ] || { echo "FAIL: missing user image: $image" >&2; exit 1; }
  if "$objdump" -d "$image" | grep -Eiq '\\b(xmm|ymm|zmm)[0-9]+|\\b(st|mm)[0-7]\\b|ldmxcsr|stmxcsr'; then
    echo "FAIL: SIMD/FPU instruction or register found in user image: $image" >&2
    "$objdump" -d "$image" | grep -Ein '\\b(xmm|ymm|zmm)[0-9]+|\\b(st|mm)[0-7]\\b|ldmxcsr|stmxcsr' >&2 || true
    exit 1
  fi
  echo "PASS: user image uses general-purpose registers only: $image"
done
