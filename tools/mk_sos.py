#!/usr/bin/env python3
"""Package a small, static ELF64 x86-64 executable into SOSOS .sos v1."""
import argparse
import pathlib
import struct
import sys

HEADER = struct.Struct("<8sHHHHIIIIIIIIIIH6s")
MAGIC = b"SOSOS\0\0\0"
MAX_IMAGE = 65536
MAX_TEXT = 16 * 4096
MAX_RODATA = 12 * 4096
MAX_DATA_BSS = 8 * 4096
SHT_NOBITS = 8
SHF_WRITE = 1
SHF_ALLOC = 2
SHF_EXECINSTR = 4


def package(data: bytes, stack_pages: int = 2) -> bytes:
    if len(data) < 64 or data[:4] != b"\x7fELF":
        raise ValueError("input is not an ELF file")
    if data[4] != 2 or data[5] != 1:
        raise ValueError("only little-endian ELF64 is supported")
    elf_type, machine = struct.unpack_from("<HH", data, 16)
    if elf_type != 2:
        raise ValueError("only static ELF executables are supported")
    if machine != 62:
        raise ValueError("ELF machine must be x86-64")
    entry = struct.unpack_from("<Q", data, 24)[0]
    shoff = struct.unpack_from("<Q", data, 40)[0]
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 58)
    if shentsize != 64 or shnum == 0 or shstrndx >= shnum:
        raise ValueError("invalid or missing ELF section table")
    if shoff > len(data) or shnum > (len(data) - shoff) // shentsize:
        raise ValueError("section table is out of file bounds")
    sections = [struct.unpack_from("<IIQQQQIIQQ", data, shoff + i * shentsize)
                for i in range(shnum)]
    names_header = sections[shstrndx]
    names_off, names_size = names_header[4], names_header[5]
    if names_off > len(data) or names_size > len(data) - names_off:
        raise ValueError("section-name string table is out of bounds")
    names = data[names_off:names_off + names_size]

    def section_name(offset: int) -> str:
        if offset >= len(names):
            raise ValueError("invalid section name offset")
        end = names.find(b"\0", offset)
        if end < 0:
            raise ValueError("unterminated section name")
        return names[offset:end].decode("ascii")

    found = {}
    for section in sections:
        name = section_name(section[0])
        if name in (".text", ".rodata", ".data", ".bss"):
            if name in found:
                raise ValueError(f"duplicate {name} section")
            found[name] = section
    if ".text" not in found:
        raise ValueError("ELF must contain a .text section")
    text = found[".text"]
    if (text[2] & (SHF_ALLOC | SHF_EXECINSTR)) != (SHF_ALLOC | SHF_EXECINSTR) or text[2] & SHF_WRITE:
        raise ValueError(".text must be allocated, executable, and read-only")
    text_addr, text_size = text[3], text[5]
    if text[4] > len(data) or text_size > len(data) - text[4]:
        raise ValueError(".text is outside the ELF file")
    if text_size == 0 or text_size > MAX_TEXT or entry < text_addr or entry - text_addr >= text_size:
        raise ValueError("invalid .text size or entry point")

    def contents(name: str, required_flags: int, forbidden_flags: int) -> tuple[bytes, int]:
        section = found.get(name)
        if section is None:
            return b"", 0
        flags, offset, size, kind = section[2], section[4], section[5], section[1]
        if (flags & required_flags) != required_flags or flags & forbidden_flags:
            raise ValueError(f"invalid flags on {name}")
        if kind == SHT_NOBITS:
            if name != ".bss":
                raise ValueError(f"{name} cannot be NOBITS")
            return b"", size
        if offset > len(data) or size > len(data) - offset:
            raise ValueError(f"{name} is outside the ELF file")
        return data[offset:offset + size], 0

    rodata, _ = contents(".rodata", SHF_ALLOC, SHF_WRITE | SHF_EXECINSTR)
    initialized, _ = contents(".data", SHF_ALLOC | SHF_WRITE, SHF_EXECINSTR)
    _, bss_size = contents(".bss", SHF_ALLOC | SHF_WRITE, SHF_EXECINSTR)
    if len(rodata) > MAX_RODATA or len(initialized) + bss_size > MAX_DATA_BSS:
        raise ValueError("read-only or writable data exceeds SOSOS v1 limits")
    if stack_pages < 1 or stack_pages > 12:
        raise ValueError("stack pages must be between 1 and 12")

    cursor = HEADER.size
    text_offset = cursor
    cursor += len(data[text[4]:text[4] + text_size])
    rodata_offset = cursor if rodata else 0
    cursor += len(rodata)
    data_offset = cursor if initialized else 0
    cursor += len(initialized)
    if cursor > MAX_IMAGE:
        raise ValueError("packed image exceeds 64 KiB")
    header = HEADER.pack(MAGIC, 1, HEADER.size, 0x3E, 0, 1, cursor,
                         entry - text_addr, text_offset, text_size,
                         rodata_offset, len(rodata), data_offset,
                         len(initialized), bss_size, stack_pages, b"\0" * 6)
    return header + data[text[4]:text[4] + text_size] + rodata + initialized


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=pathlib.Path)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--stack-pages", type=int, default=2)
    args = parser.parse_args()
    try:
        result = package(args.input.read_bytes(), args.stack_pages)
        args.output.write_bytes(result)
    except (OSError, ValueError, struct.error) as error:
        print(f"mk_sos: error: {error}", file=sys.stderr)
        return 2
    print(f"created {args.output} ({len(result)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
