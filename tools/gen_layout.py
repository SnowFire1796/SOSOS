#!/usr/bin/env python3
import pathlib, re, subprocess, sys

kernel = pathlib.Path(sys.argv[1])
elf = pathlib.Path(sys.argv[2])
size = kernel.stat().st_size
sectors = (size + 511) // 512
qwords = (size + 7) // 8
symbols = subprocess.check_output(["readelf", "-sW", str(elf)], text=True)

def symbol(name):
    for line in symbols.splitlines():
        if re.search(r"\b" + re.escape(name) + r"$", line):
            return int(line.split()[1], 16)
    raise SystemExit(f"missing linker symbol: {name}")

bss_start = symbol("__bss_start")
bss_end = symbol("__bss_end")
if size == 0 or sectors > 1024:
    raise SystemExit(f"kernel image size {size} is invalid or exceeds the 512 KiB BIOS staging limit")
if bss_start < 0x100000 or bss_end < bss_start or bss_end > 0x40000000:
    raise SystemExit("kernel BSS range is invalid for the initial 1 GiB identity map")
mem_size = bss_end - 0x100000
if mem_size == 0 or mem_size > 512 * 1024:
    raise SystemExit(f"kernel memory span including BSS is {mem_size} bytes; maximum is 512 KiB")

text = (f".equ KERNEL_BYTES, {size}\n"
        f".equ KERNEL_SECTORS, {sectors}\n"
        f".equ KERNEL_COPY_QWORDS, {qwords}\n"
        f".equ KERNEL_LBA, 33\n"
        f".equ KERNEL_BSS_START, {bss_start}\n"
        f".equ KERNEL_BSS_SIZE, {bss_end-bss_start}\n"
        f".equ KERNEL_MEMORY_SIZE, {mem_size}\n")
pathlib.Path(sys.argv[3]).write_text(text, encoding="ascii")
