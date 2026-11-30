import importlib.util
import pathlib
import struct
import unittest

SPEC = importlib.util.spec_from_file_location(
    "mk_sos", pathlib.Path(__file__).parents[1] / "tools" / "mk_sos.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def make_elf(rodata_size=2):
    names = b"\0.text\0.rodata\0.data\0.bss\0.shstrtab\0"
    name_offsets = {name: names.index(name.encode()) for name in
                    (".text", ".rodata", ".data", ".bss", ".shstrtab")}
    payload = b"\x90\x90\xC3"
    text_offset = 64
    ro_offset = text_offset + len(payload)
    data_offset = ro_offset + rodata_size
    names_offset = data_offset + 2
    shoff = (names_offset + len(names) + 7) & ~7
    sections = [(0, 0, 0, 0, 0, 0, 0, 0, 0, 0)]
    sections.extend([
        (name_offsets[".text"], 1, 6, 0x400000, text_offset, len(payload), 0, 0, 16, 0),
        (name_offsets[".rodata"], 1, 2, 0x401000, ro_offset, rodata_size, 0, 0, 1, 0),
        (name_offsets[".data"], 1, 3, 0x402000, data_offset, 2, 0, 0, 1, 0),
        (name_offsets[".bss"], 8, 3, 0x403000, 0, 4, 0, 0, 1, 0),
        (name_offsets[".shstrtab"], 3, 0, 0, names_offset, len(names), 0, 0, 1, 0),
    ])
    header = bytearray(64)
    header[:16] = b"\x7fELF" + bytes([2, 1, 1, 0]) + bytes(8)
    struct.pack_into("<HHIQQQIHHHHHH", header, 16, 2, 62, 1, 0x400000,
                     0, shoff, 0, 64, 0, 0, 64, len(sections), 5)
    body = bytearray(header)
    body.extend(bytes(max(0, text_offset - len(body))))
    body.extend(payload + (b"R" * rodata_size) + b"DA" + names)
    body.extend(bytes(shoff - len(body)))
    for section in sections:
        body.extend(struct.pack("<IIQQQQIIQQ", *section))
    return bytes(body)


class SosPackTests(unittest.TestCase):
    def test_packs_expected_header_and_segments(self):
        image = MODULE.package(make_elf())
        fields = MODULE.HEADER.unpack_from(image)
        self.assertEqual(fields[0], MODULE.MAGIC)
        self.assertEqual(fields[2], 64)
        self.assertEqual(fields[3], 0x3E)
        self.assertEqual(fields[4], 0)
        self.assertEqual(fields[6], len(image))
        self.assertEqual(fields[7], 0)
        self.assertEqual(fields[11], 2)
        self.assertEqual(fields[14], 4)
        self.assertEqual(fields[15], 2)

    def test_rodata_limit_matches_kernel_abi(self):
        image = MODULE.package(make_elf(40 * 1024))
        self.assertLessEqual(len(image), MODULE.MAX_IMAGE)
        with self.assertRaises(ValueError):
            MODULE.package(make_elf(MODULE.MAX_RODATA + 1))

    def test_rejects_non_elf_and_bad_stack(self):
        with self.assertRaises(ValueError):
            MODULE.package(b"not elf")
        self.assertEqual(MODULE.HEADER.unpack_from(MODULE.package(make_elf(), 12))[15], 12)
        with self.assertRaises(ValueError):
            MODULE.package(make_elf(), 13)


if __name__ == "__main__":
    unittest.main()
