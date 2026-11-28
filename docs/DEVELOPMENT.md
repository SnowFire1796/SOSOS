# SOSOS Development and Test Environment

## Implemented prototype boundary

The repository contains an experimental, BIOS-bootable x86-64 image and a small freestanding kernel. The BIOS path uses a 512-byte boot sector, a second-stage loader, INT 13h EDD disk reads, INT 15h E820 memory-map discovery, A20 enablement, a temporary GDT, and 4-level paging with 2 MiB identity-mapped pages for the first GiB. It enters long mode and passes a versioned `BootInfoV1` structure in `RDI`.

The kernel currently provides:

- COM1 serial diagnostics and fatal CPU-exception reporting.
- Physical page allocation using a fixed 4 GiB bitmap, initialized from usable E820 ranges and with bootstrap/kernel regions reserved. Usable ranges admit only fully covered pages; reserved, disabled, and unknown E820 ranges take precedence over overlapping usable records.
- Next-fit physical page allocation with byte-oriented bitmap scanning, plus an allocation bitmap that rejects invalid and duplicate frees.
- Strict validation of the BIOS handoff address, version, structure size, firmware type, reserved fields, kernel span, E820 map address/count, and every E820 record before PMM initialization.
- Validation of the bootloader's initial 1 GiB identity mapping.
- A 256-entry IDT, exception stubs, legacy PIC remapping, and PIT IRQ0 at a requested frequency.
- A cooperative, round-robin kernel-thread scheduler using an x86-64 context-switch routine. PIT interrupts count ticks; they do not preemptively switch tasks.
- Runtime self-checks for PMM allocation/free behavior, initial page-table layout, timer delivery, and two scheduler tasks.
- Host-executable tests for boot handoff/E820 validation, PMM range arithmetic, E820 overlap policy, and bounded bitmap scanning.

This is a bring-up prototype, not a production-ready microkernel. It has no user mode, process isolation, capability system, dynamic page-table manager, SMP, storage filesystem, UEFI loader, or preemptive scheduler. The BIOS loader uses a fixed 32-sector stage-2 reservation and a 512 KiB maximum kernel staging window. The initial page tables identity-map the first GiB with writable, executable 2 MiB pages; this is temporary bootstrap policy, not the final security model.

## Required host tools

- Clang/Clang++ with x86-64 and i386 integrated assembler targets.
- LLVM LLD and `llvm-objcopy`.
- GNU Make, Python 3, GNU `readelf`, POSIX shell utilities.
- QEMU `qemu-system-x86_64` for an actual BIOS boot test.

## Build and tests

```sh
make clean
make
make test-static
make test-qemu
# or run both suites:
make test
```

The image is `build/sosos.img`; the kernel ELF is `build/sosos-kernel.elf`. `make test-static` validates image layout, the BIOS signature, ELF architecture and symbols, boot handoff/E820 validation, PMM range arithmetic, bitmap scanning, and image-builder edge cases. `make test-qemu` boots the raw disk image under QEMU TCG, captures COM1 output, and requires the kernel's PMM, VMM, timer, and scheduler success markers.

If QEMU is unavailable, the image can still be built and statically checked, but **no runtime boot claim can be made**. Install QEMU on Debian/Ubuntu with `sudo apt-get install qemu-system-x86`.

## BIOS image layout

| LBA range | Contents |
|---|---|
| 0 | 512-byte BIOS stage 1, ending in signature `0xAA55` |
| 1–32 | Fixed 16 KiB stage-2 reservation (stage 2 is padded) |
| 33 onward | Flat kernel image, sector padded |

Stage 2 loads the kernel to physical `0x10000`, copies it to its linked address `0x100000`, clears the linked BSS, and jumps to `_start`. The kernel's BSS-inclusive physical reservation is embedded in the handoff structure.

## Boot information ABI v1

`kernel/include/sosos/boot_info.hpp` defines a 56-byte structure. The BIOS loader places it at physical `0x5000` and passes its address in `RDI`.

| Offset | Field | Meaning |
|---:|---|---|
| 0 | `magic` | `SOSOSBI1` magic |
| 8 | `version` | 1 |
| 12 | `struct_size` | 56 bytes |
| 16 | `firmware` | 1 = BIOS; 2 reserved for UEFI path |
| 20 | `reserved` | Must be zero |
| 24 | `memory_map_address` | Physical address of E820 array (`0x6000` for BIOS) |
| 32 | `memory_map_count` | Number of 24-byte E820 records, maximum 32 |
| 36 | `reserved2` | Must be zero |
| 40 | `kernel_physical_base` | `0x100000` |
| 48 | `kernel_size` | Reserved kernel memory span including BSS |
| 52 | `reserved3` | Must be zero |

The BIOS loader stores E820 records as 24-byte entries. Before PMM initialization, the kernel validates the handoff pointer and fixed ABI fields, bounds the map count, and rejects zero-length, unknown-zero-type, or overflowing E820 records. The E820 array remains at `0x6000`; the first-GiB identity map is the bootstrap mapping assumption used to read it.

## Reproducibility

The image builder is deterministic for identical toolchain output. Build artifacts live under `build/` and are ignored by Git. Record Clang, LLD, and QEMU versions when publishing test results. A successful ELF/image build is not equivalent to a successful emulator boot; only the serial-marker QEMU test demonstrates the latter.
