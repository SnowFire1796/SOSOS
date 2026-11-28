#!/usr/bin/env python3
import pathlib, sys
stage1, stage2, kernel, output = map(pathlib.Path, sys.argv[1:])
a = stage1.read_bytes(); b = stage2.read_bytes(); c = kernel.read_bytes()
if len(a) != 512 or a[510:512] != b"\x55\xaa": raise SystemExit("stage1 must be exactly 512 bytes with 0xAA55 signature")
if len(b) > 32 * 512: raise SystemExit(f"stage2 too large: {len(b)} bytes (maximum 16384)")
if len(c) > 512 * 1024: raise SystemExit("kernel exceeds 512 KiB BIOS staging window")
image = a + b.ljust(32 * 512, b"\0") + c
image += b"\0" * ((-len(image)) % 512)
output.parent.mkdir(parents=True, exist_ok=True)
output.write_bytes(image)
print(f"image: {len(image)} bytes; stage2={len(b)} bytes; kernel={len(c)} bytes; kernel_lba=33")
