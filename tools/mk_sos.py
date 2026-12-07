#!/usr/bin/env python3
"""Package a static ELF64 x86-64 executable into the native SOSOS .sos v1 format.

All allocated ELF sections are collected by their actual permission/type flags.
This is important for LLVM's large code model, which emits .ltext/.lrodata/
.ldata families instead of placing every byte in the conventional section.
"""
import argparse
import pathlib
import struct
import sys

HEADER = struct.Struct("<8sHHHHIIIIIIIIIIH6s")
MAGIC = b"SOSOS\0\0\0"
MAX_IMAGE = 262144
MAX_TEXT = 16 * 4096
MAX_RODATA = 35 * 4096
MAX_DATA_BSS = 16 * 4096
SHT_PROGBITS = 1
SHT_NOBITS = 8
SHF_WRITE = 1
SHF_ALLOC = 2
SHF_EXECINSTR = 4


def _span(data: bytes, sections: list[tuple], *, maximum_size: int,
          allow_nobits: bool = False):
    """Build a bounded contiguous virtual-address span without trusting ELF gaps."""
    if not sections:
        return 0, b""
    ordered = sorted(sections, key=lambda section: section[3])
    start = ordered[0][3]
    end = start
    output = bytearray()
    for section in ordered:
        kind, flags, address, offset, size = section[1], section[2], section[3], section[4], section[5]
        if size == 0:
            continue
        if address > 0xFFFFFFFFFFFFFFFF or size > 0xFFFFFFFFFFFFFFFF - address:
            raise ValueError("ELF section address range overflow")
        if address < end:
            raise ValueError("allocated ELF sections overlap")
        gap = address - end
        if len(output) > maximum_size or gap > maximum_size - len(output):
            raise ValueError("allocated ELF section span exceeds SOSOS v1 limits")
        span_size = len(output) + gap
        if size > maximum_size - span_size:
            raise ValueError("allocated ELF section span exceeds SOSOS v1 limits")
        output.extend(bytes(gap))
        if kind == SHT_NOBITS:
            if not allow_nobits:
                raise ValueError("unexpected NOBITS section in file-backed segment")
            output.extend(bytes(size))
        else:
            if kind != SHT_PROGBITS:
                raise ValueError("unsupported allocated ELF section type")
            if offset > len(data) or size > len(data) - offset:
                raise ValueError("allocated ELF section is outside the ELF file")
            output.extend(data[offset:offset + size])
        end = address + size
    return start, bytes(output)


def package(data: bytes, stack_pages: int = 2) -> bytes:
    if len(data) < 64 or data[:4] != b"\x7fELF":
        raise ValueError("input is not an ELF file")
    if data[4] != 2 or data[5] != 1 or data[6] != 1:
        raise ValueError("only current-version little-endian ELF64 is supported")
    if struct.unpack_from("<I", data, 20)[0] != 1:
        raise ValueError("invalid ELF header version")
    if struct.unpack_from("<H", data, 52)[0] != 64:
        raise ValueError("invalid ELF64 header size")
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
    if names_header[1] != 3:  # SHT_STRTAB
        raise ValueError("section-name table is not a string table")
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
        try:
            return names[offset:end].decode("ascii")
        except UnicodeDecodeError as error:
            raise ValueError("section names must be ASCII") from error

    text_sections = []
    rodata_sections = []
    data_sections = []
    bss_sections = []
    entry_is_executable = False

    for section in sections:
        name_offset, kind, flags, address, offset, size = section[:6]
        if flags & SHF_ALLOC == 0 or size == 0:
            continue
        if address > 0xFFFFFFFFFFFFFFFF or size > 0xFFFFFFFFFFFFFFFF - address:
            raise ValueError("ELF section address range overflow")
        name = section_name(name_offset)
        if flags & SHF_EXECINSTR:
            if flags & SHF_WRITE or kind != SHT_PROGBITS:
                raise ValueError(f"invalid executable section: {name}")
            text_sections.append(section)
            if address <= entry < address + size:
                entry_is_executable = True
        elif flags & SHF_WRITE:
            if kind == SHT_NOBITS:
                bss_sections.append(section)
            elif kind == SHT_PROGBITS:
                data_sections.append(section)
            else:
                raise ValueError(f"unsupported writable section type: {name}")
        else:
            if kind != SHT_PROGBITS:
                raise ValueError(f"unsupported read-only section type: {name}")
            rodata_sections.append(section)

    if not text_sections or not entry_is_executable:
        raise ValueError("ELF entry point must be inside an allocated executable section")
    if stack_pages < 1 or stack_pages > 12:
        raise ValueError("stack pages must be between 1 and 12")

    text_address, text = _span(data, text_sections, maximum_size=MAX_TEXT)
    _, rodata = _span(data, rodata_sections, maximum_size=MAX_RODATA)
    data_address, initialized = _span(data, data_sections, maximum_size=MAX_DATA_BSS)
    bss_address, bss = _span(data, bss_sections, maximum_size=MAX_DATA_BSS,
                             allow_nobits=True)

    if len(text) == 0 or len(text) > MAX_TEXT:
        raise ValueError("executable sections exceed SOSOS v1 text limits")
    if len(rodata) > MAX_RODATA:
        raise ValueError("read-only sections exceed SOSOS v1 limits")
    if len(initialized) + len(bss) > MAX_DATA_BSS:
        raise ValueError("writable sections exceed SOSOS v1 limits")
    if bss and data_sections:
        initialized_end = data_address + len(initialized)
        if bss_address < initialized_end:
            raise ValueError("BSS overlaps initialized writable data")
        # Preserve virtual-address gaps as zero-filled writable bytes so the
        # loader can place BSS immediately after the packaged data segment.
        gap = bss_address - initialized_end
        if len(initialized) + len(bss) > MAX_DATA_BSS or gap > MAX_DATA_BSS - len(initialized) - len(bss):
            raise ValueError("writable sections exceed SOSOS v1 limits")
        initialized += bytes(gap)
    if bss and not data_sections:
        data_address = bss_address

    cursor = HEADER.size
    text_offset = cursor
    cursor += len(text)
    rodata_offset = cursor if rodata else 0
    cursor += len(rodata)
    data_offset = cursor if initialized else 0
    cursor += len(initialized)
    if cursor > MAX_IMAGE:
        raise ValueError("packed image exceeds 256 KiB")

    header = HEADER.pack(MAGIC, 1, HEADER.size, 0x3E, 0, 1, cursor,
                         entry - text_address, text_offset, len(text),
                         rodata_offset, len(rodata), data_offset,
                         len(initialized), len(bss), stack_pages, b"\0" * 6)
    return header + text + rodata + initialized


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
