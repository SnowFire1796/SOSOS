#!/usr/bin/env python3
"""Create a small FAT32 superfloppy image containing named 8.3 files."""
import argparse
import math
import pathlib
import struct
import sys

SECTOR = 512
RESERVED = 32
FATS = 2
SECTORS_PER_CLUSTER = 1
TOTAL_SECTORS = 131072
EOC = 0x0FFFFFFF


def short_name(filename: str) -> bytes:
    if not filename.isascii():
        raise ValueError(f"filename must be ASCII: {filename!r}")
    parts = filename.upper().split(".")
    if len(parts) != 2 or not (1 <= len(parts[0]) <= 8) or not (1 <= len(parts[1]) <= 3):
        raise ValueError(f"not an 8.3 filename: {filename}")
    allowed = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_$~!#%&-{}()@'"
    if any(ch not in allowed for ch in parts[0] + parts[1]):
        raise ValueError(f"unsupported character in filename: {filename}")
    return parts[0].ljust(8).encode("ascii") + parts[1].ljust(3).encode("ascii")


def build_image(files: dict[str, bytes], total_sectors: int = TOTAL_SECTORS) -> bytes:
    if total_sectors < 70000 or total_sectors > TOTAL_SECTORS:
        raise ValueError(f"FAT32 image must contain 70000..{TOTAL_SECTORS} sectors")
    names = []
    seen_names = set()
    for filename, payload in files.items():
        name = short_name(filename)
        if name in seen_names:
            raise ValueError(f"duplicate FAT 8.3 filename: {filename}")
        seen_names.add(name)
        names.append((name, payload))
    if len(names) > 15:
        raise ValueError("root directory capacity is 15 files")
    fat_size = math.ceil((total_sectors + 2) * 4 / SECTOR)
    first_data = RESERVED + FATS * fat_size
    clusters = (total_sectors - first_data) // SECTORS_PER_CLUSTER
    if clusters < 65525 or clusters > 0x0FFFFFF5:
        raise ValueError("volume geometry is outside FAT32 cluster limits")

    image = bytearray(total_sectors * SECTOR)
    bpb = memoryview(image)[:SECTOR]
    bpb[0:3] = b"\xEB\x58\x90"
    bpb[3:11] = b"SOSOSFAT"
    struct.pack_into("<HBHBHHBHHHII", bpb, 11, SECTOR, SECTORS_PER_CLUSTER,
                     RESERVED, FATS, 0, 0, 0xF8, 0, 63, 255, 0, 0)
    struct.pack_into("<IIHHIHH", bpb, 32, total_sectors, fat_size, 0, 0, 2, 1, 6)
    bpb[64] = 0x80
    bpb[66] = 0x29
    struct.pack_into("<I", bpb, 67, 0x534F534F)
    bpb[71:82] = b"SOSOS VOL  "
    bpb[82:90] = b"FAT32   "
    bpb[510:512] = b"\x55\xAA"

    fat = bytearray(fat_size * SECTOR)
    struct.pack_into("<IIII", fat, 0, 0x0FFFFFF8, EOC, EOC, EOC)
    root_lba = first_data
    root = memoryview(image)[root_lba * SECTOR:(root_lba + 1) * SECTOR]
    next_cluster = 3
    for index, (name, data) in enumerate(names):
        needed_clusters = max(1, (len(data) + SECTOR - 1) // SECTOR)
        if next_cluster + needed_clusters > clusters + 2:
            raise ValueError("file payloads exceed volume capacity")
        allocated = list(range(next_cluster, next_cluster + needed_clusters))
        next_cluster += needed_clusters
        for i, cluster in enumerate(allocated):
            following = allocated[i + 1] if i + 1 < len(allocated) else EOC
            struct.pack_into("<I", fat, cluster * 4, following)
            start = (first_data + cluster - 2) * SECTOR
            chunk = data[i * SECTOR:(i + 1) * SECTOR]
            image[start:start + len(chunk)] = chunk
        entry = index * 32
        root[entry:entry + 11] = name
        root[entry + 11] = 0x20
        struct.pack_into("<H", root, entry + 20, allocated[0] >> 16)
        struct.pack_into("<H", root, entry + 26, allocated[0] & 0xFFFF)
        struct.pack_into("<I", root, entry + 28, len(data))

    for copy in range(FATS):
        start = (RESERVED + copy * fat_size) * SECTOR
        image[start:start + len(fat)] = fat
    return bytes(image)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--file", action="append", required=True, metavar="NAME=PATH")
    args = parser.parse_args()
    files = {}
    try:
        for item in args.file:
            name, path = item.split("=", 1)
            files[name] = pathlib.Path(path).read_bytes()
        image = build_image(files)
        args.output.write_bytes(image)
    except (OSError, ValueError) as error:
        print(f"mkfat32: error: {error}", file=sys.stderr)
        return 2
    print(f"created {args.output} ({len(image)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
