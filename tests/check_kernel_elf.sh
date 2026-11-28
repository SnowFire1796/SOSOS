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
printf '%s\n' "$symbols" | grep -Eq '[[:space:]]gdt_load$'
printf '%s\n' "$program_headers" | grep -Eq 'LOAD'

for symbol in __text_start __text_end __rodata_start __rodata_end __data_start __data_end __bss_start __bss_end; do
    printf '%s\n' "$symbols" | grep -Eq "[[:space:]]$symbol\$" || {
        printf 'FAIL: missing linker section boundary %s\n' "$symbol" >&2
        exit 1
    }
    address=$(printf '%s\n' "$symbols" | awk -v name="$symbol" '$8 == name { print $2; exit }')
    [ -n "$address" ] || { printf 'FAIL: no address for %s\n' "$symbol" >&2; exit 1; }
    [ $((0x$address % 4096)) -eq 0 ] || {
        printf 'FAIL: linker boundary %s is not 4 KiB aligned (%s)\n' "$symbol" "$address" >&2
        exit 1
    }
done

entry=$(printf '%s\n' "$header" | awk '/Entry point address:/ { print $4 }')
[ -n "$entry" ]
[ "$entry" != "0x0" ]

undefined=$(printf '%s\n' "$symbols" | awk '$7 == "UND" && $8 != "" { print $8 }')
[ -z "$undefined" ] || { printf 'FAIL: undefined symbols: %s\n' "$undefined" >&2; exit 1; }

printf 'PASS: %s is an x86-64 ELF executable with aligned section boundaries, loadable segments, _start, kernel_main, gdt_load, and no undefined symbols (entry %s).\n' "$elf" "$entry"
