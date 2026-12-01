#!/bin/sh
set -eu
objdump=${1:-llvm-objdump}
shift
command -v "$objdump" >/dev/null 2>&1 || { echo "FAIL: objdump tool not found: $objdump" >&2; exit 127; }
if [ "$#" -eq 0 ]; then
  echo "usage: check_user_elf.sh [objdump] image.elf ..." >&2
  exit 2
fi
pattern='(xmm|ymm|zmm)[0-9]+|st\([0-7]\)|mm[0-7]|ldmxcsr|stmxcsr'
for image in "$@"; do
  [ -f "$image" ] || { echo "FAIL: missing user image: $image" >&2; exit 1; }
  if "$objdump" -d "$image" | grep -Eiq "$pattern"; then
    echo "FAIL: SIMD/FPU instruction or register found in user image: $image" >&2
    "$objdump" -d "$image" | grep -Ein "$pattern" >&2 || true
    exit 1
  fi
  echo "PASS: user image uses general-purpose registers only: $image"
done
