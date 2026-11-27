#!/bin/sh
set -eu

elf=${1:?usage: check_kernel_elf.sh <kernel.elf> [readelf]}
readelf_bin=${2:-readelf}

header=$("$readelf_bin" -h "$elf")
symbols=$("$readelf_bin" -sW "$elf")
program_headers=$("$readelf_bin" -l "$elf")

printf '%s\n' "$header" | grep -Eq 'Class:[[:space:]]+ELF64'
printf '%s\n' "$header" | grep -Eq 'Type:[[:space:]]+EXEC'
printf '%s\n' "$header" | grep -Eq 'Machine:[[:space:]]+Advanced Micro Devices X86-64'
printf '%s\n' "$symbols" | grep -Eq '[[:space:]]_start$'
printf '%s\n' "$symbols" | grep -Eq '[[:space:]]kernel_main$'
printf '%s\n' "$program_headers" | grep -Eq 'LOAD'

entry=$(printf '%s\n' "$header" | awk '/Entry point address:/ { print $4 }')
[ -n "$entry" ]
[ "$entry" != "0x0" ]

undefined=$(printf '%s\n' "$symbols" | awk '$7 == "UND" && $8 != "" { print $8 }')
[ -z "$undefined" ] || { printf 'FAIL: undefined symbols: %s\n' "$undefined" >&2; exit 1; }

printf 'PASS: %s is an x86-64 ELF executable with loadable segments, _start, kernel_main, and no undefined symbols (entry %s).\n' "$elf" "$entry"
