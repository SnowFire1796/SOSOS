#!/bin/sh
set -eu
image=${1:?usage: check_image.sh image [readelf]}
readelf_bin=${2:-readelf}
[ "$(wc -c < "$image")" -ge 17408 ]
python3 - "$image" <<'PY'
import pathlib,sys
b=pathlib.Path(sys.argv[1]).read_bytes()
assert len(b) % 512 == 0, "disk image is not sector aligned"
assert len(b) >= 33*512, "disk image lacks stage2 reservation"
assert b[510:512] == b'\x55\xaa', "missing BIOS boot signature"
assert b[512:512+4] != b'\0'*4, "stage2 region is empty"
assert b[33*512:] != b'', "kernel payload is empty"
print(f"PASS: BIOS image layout ({len(b)//512} sectors), boot signature, stage2 and kernel payload")
PY
elf=${image%/*}/sosos-kernel.elf
"$readelf_bin" -h "$elf" | grep -Eq 'Class:[[:space:]]+ELF64'
"$readelf_bin" -h "$elf" | grep -Eq 'Machine:[[:space:]]+Advanced Micro Devices X86-64'
"$readelf_bin" -sW "$elf" | grep -Eq '[[:space:]]_start$'
"$readelf_bin" -sW "$elf" | grep -Eq '[[:space:]]__bss_start$'
"$readelf_bin" -sW "$elf" | grep -Eq '[[:space:]]__bss_end$'
undefined=$("$readelf_bin" -sW "$elf" | awk '$7 == "UND" && $8 != "" { print $8 }')
[ -z "$undefined" ] || { echo "FAIL: unresolved kernel symbols: $undefined" >&2; exit 1; }
echo "PASS: linked kernel ELF symbols and architecture"
