# BIOS Bootloader Prototype and Firmware Handoff

## Current BIOS implementation

The x86-64 BIOS path consists of `boot/bios/stage1.S` and `boot/bios/stage2.S`.

1. Stage 1 is linked at `0x7C00`, is exactly 512 bytes, and ends with the `0xAA55` signature. It uses INT 13h Extensions (`AH=42h`) to load 32 sectors starting at LBA 1 to physical `0x8000`.
2. Stage 2 loads the flat kernel from LBA 33 to physical `0x10000`, using bounded 64-sector EDD reads. The current image builder limits the kernel payload to 512 KiB.
3. Stage 2 collects up to 32 E820 memory-map records at `0x6000`, enables A20, loads the GDT, enters protected mode, builds temporary page tables at `0x90000`, and identity maps the first GiB with 2 MiB pages.
4. It enables PAE/PSE, EFER.LME, and CR0.PG, enters 64-bit mode, copies the kernel to `0x100000`, clears its BSS, creates `BootInfoV1` at `0x5000`, and jumps to the kernel entry point with the handoff pointer in `RDI`.

The disk image has a fixed layout: LBA 0 = stage 1; LBAs 1–32 = stage-2 reservation; LBA 33 onward = kernel payload. The image is a raw BIOS disk image without a partition table.

## Handoff contract

See `kernel/include/sosos/boot_info.hpp` and `docs/DEVELOPMENT.md`. The BIOS path currently provides the firmware identifier, E820 map pointer/count, and kernel physical span. The kernel validates the header and verifies the temporary page-table chain before using the memory map.

## Limitations and safety boundaries

- This prototype requires BIOS INT 13h Extensions and a BIOS implementation of E820. It fails visibly on disk-read errors; incomplete E820 discovery is rejected by the kernel.
- The stage-2 reservation is fixed at 32 sectors. The image builder rejects larger stage-2 binaries.
- The kernel staging window is 512 KiB and begins at physical `0x10000`; larger images are rejected at build time.
- The temporary mapping is identity-mapped, writable, executable, and limited to the first GiB. It is a bring-up mapping only.
- The loader has not yet implemented checksums, cryptographic signatures, filesystem lookup, relocation, ACPI parsing, framebuffer discovery, or secure boot.
- UEFI is a separate future implementation. No UEFI support is claimed by this BIOS prototype.
- QEMU serial boot tests are required before claiming that the disk image boots. Static image checks alone do not establish bootability.
