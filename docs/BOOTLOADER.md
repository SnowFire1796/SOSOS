# BIOS Bootloader Prototype and Firmware Handoff

## Current BIOS implementation

The x86-64 BIOS path consists of boot/bios/stage1.S and boot/bios/stage2.S.

1. Stage 1 is linked at 0x7C00, is exactly 512 bytes, and ends with the 0xAA55 signature. It uses INT 13h Extensions (AH=42h) to load 32 sectors starting at LBA 1 to physical 0x8000.
2. Stage 2 loads the flat kernel from LBA 33 to physical 0x10000, using bounded 64-sector EDD reads. The image builder rejects a kernel payload larger than 512 KiB.
3. Stage 2 collects up to 170 E820 memory-map records at 0x6000. The 24-byte records occupy at most [0x6000, 0x6ff0), keeping the controller and mode-information buffers at 0x7000 and 0x7100 disjoint. Firmware maps requiring more than 170 records are rejected rather than allowed to overwrite VBE data. It fails closed if a BIOS call reports carry, returns an invalid SMAP signature, reports fewer than 20 bytes, or leaves a continuation token after the 256-record limit. An empty map is rejected.
4. Stage 2 verifies CPUID extended-leaf support and both the NX (EDX bit 20) and Long Mode (EDX bit 29) features before enabling paging. A CPU missing either feature is rejected with a BIOS diagnostic.
5. Stage 2 enables A20, loads the GDT, enters protected mode, builds temporary page tables at 0x90000, and identity maps 512 GiB with 2 MiB pages. The first 2 MiB is temporarily executable so the kernel can enter; all subsequent 2 MiB regions are writable and NX.
6. It enables PAE/PSE, EFER.LME and EFER.NXE, sets CR0.PG, enters 64-bit mode, copies the kernel to 0x100000, clears its BSS, creates BootInfoV2 at 0x5000, and jumps to the kernel entry point with the handoff pointer in RDI.
7. The stage-2 GDT is provisional. Early in kernel startup, SOSOS loads a kernel-owned GDT from its own image before installing the IDT and before the VMM removes low-memory identity mappings.

The kernel-owned GDT preserves the bootstrap selector layout (0x18 for 64-bit code and 0x20 for data), adds DPL3 code/data selectors, and reserves a 16-byte descriptor for the 64-bit TSS. The kernel populates that descriptor, loads TR, and installs RSP0 plus IST1/IST2/IST3 stacks for double fault, NMI, and machine check before loading the IDT. The IDT uses those IST indices for vectors 8, 2, and 18. Exception delivery therefore does not depend on the stage-2 GDT remaining identity-mapped.

The kernel image payload and its BSS-inclusive physical memory span are each bounded by the 512 KiB BIOS staging contract. The image-layout generator rejects a memory span that exceeds this limit before producing stage-2 constants.

The disk image has a fixed layout: LBA 0 = stage 1; LBAs 1–32 = stage-2 reservation; LBA 33 onward = kernel payload. The image is a raw BIOS disk image without a partition table.

## Handoff contract

See kernel/include/sosos/boot_info.hpp and docs/DEVELOPMENT.md. The BIOS path currently provides the firmware identifier, E820 map pointer/count, kernel physical span, and validated VBE linear-framebuffer descriptor. BootInfo v2 is 88 bytes; the framebuffer fields begin at offset 56. The kernel validates the header, fixed physical addresses, size limits, every E820 record, and the temporary page-table chain before initializing PMM or VMM.

## Limitations and safety boundaries

- This prototype requires BIOS INT 13h Extensions, a BIOS implementation of E820, and CPU NX support. It fails visibly on disk-read, memory-map, or NX-feature errors.
- The stage-2 reservation is fixed at 32 sectors. The image builder rejects larger stage-2 binaries.
- The kernel staging window is 512 KiB and begins at physical 0x10000; larger images are rejected at build time.
- The temporary mapping is identity-mapped across 512 GiB using 512 page-directory pages in the reserved [2 MiB, 4 MiB) region. The kernel VMM splits large pages as needed, applies W^X permissions to kernel sections, and removes low-memory identity mappings after boot metadata has been consumed.
- The loader now performs bounded VBE mode enumeration for a 32-bit direct-color linear framebuffer (at least 800x600). It has not yet implemented checksums, cryptographic signatures, filesystem lookup, relocation, ACPI parsing, or secure boot.
- UEFI is a separate future implementation. No UEFI support is claimed by this BIOS prototype.
- QEMU serial boot tests are required before claiming that the disk image boots. Static image checks alone do not establish bootability.

## M21 framebuffer handoff

Before switching to protected mode, stage 2 queries the VBE controller, scans at most 256 mode identifiers, validates the mode attributes, 32-bit direct-color memory model, dimensions, pitch, and linear-framebuffer physical base, then requests the selected mode with the linear-framebuffer flag. BootInfo v2 publishes the physical base, pitch, dimensions, bpp, and RGB mask positions. The kernel rejects malformed descriptors before touching the framebuffer. The current path is BIOS/VBE-only; UEFI GOP is not implemented.
