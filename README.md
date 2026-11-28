# SOSOS

**SOSOS** is an independent operating-system project built around a custom microkernel, native application and package formats, a purpose-built desktop environment, and isolated compatibility environments.

> **Status:** Experimental x86-64 BIOS bootable prototype. The current image includes a freestanding kernel, fail-closed BIOS/E820 handoff validation, bitmap physical-memory allocation, a dynamic 4 KiB virtual-memory manager, NX and W^X page permissions, page-fault recovery tests, interrupt/timer support, and a cooperative kernel-thread scheduler. It is not production-ready, and the UEFI path is not implemented.

SOSOS is not a Linux distribution and does not use the Linux or Windows kernel. Compatibility with software from other operating systems is intended to be provided by separate runtimes and ABI layers.

## Current prototype

- Custom BIOS stage 1 and stage 2 using INT 13h EDD reads.
- E820 discovery that rejects failed, malformed, undersized, or truncated memory maps; a versioned handoff is validated before PMM initialization.
- x86-64 long-mode entry with a temporary 1 GiB identity map and NX enabled.
- Freestanding C++20 kernel and Assembly interrupt/context-switch routines; the active GDT is relocated into kernel-owned memory before low identity mappings are removed.
- Bitmap physical page allocator with reserved-range precedence and next-fit byte scanning.
- Dynamic 4 KiB page mapping, unmapping, protection, and translation; 2 MiB pages can be split into 4 KiB tables.
- NX and supervisor write-protect enforcement; kernel text is read-only/executable, read-only data is NX, and writable data is NX.
- Page-fault diagnostics and QEMU runtime checks for write protection, NX instruction-fetch faults, executable mappings, and page-table reclamation.
- IDT exception handlers, legacy PIC remapping, PIT timer IRQ, and a cooperative round-robin kernel-thread scheduler.
- Host regression tests for boot metadata, E820 policy, bitmap scanning, VMM address/permission encoding, and large-page splitting; plus static image/ELF and QEMU serial boot tests.

The current VMM manages only the active bootstrap address space in the low canonical 512 GiB and maps physical addresses below 4 GiB; page-table frames must remain in the first 1 GiB direct map. TLB invalidation is local to the current CPU. There is no Ring 3, process/address-space isolation, capability enforcement, SMP shootdown, preemptive scheduler, UEFI loader, filesystem, networking, desktop, or Linux/Windows application compatibility.

## Build and test

Requirements: Clang/Clang++, LLVM LLD and llvm-objcopy, GNU Make, Python 3, GNU readelf, and QEMU qemu-system-x86_64 for runtime boot testing.

    make clean
    make
    make test-static
    make test-qemu
    # all tests:
    make test

Output: build/sosos.img and build/sosos-kernel.elf. See [Development and Test Environment](docs/DEVELOPMENT.md) and [BIOS Bootloader](docs/BOOTLOADER.md) for image layout, ABI, test coverage, and limitations.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Implementation roadmap](docs/ROADMAP.md)
- [Bootloader design](docs/BOOTLOADER.md)
- [Security model](docs/SECURITY.md)
- [Executable and package formats](docs/FORMATS.md)
- [Compatibility strategy](docs/COMPATIBILITY.md)
- [Release process](docs/RELEASES.md)
- [Development and test environment](docs/DEVELOPMENT.md)

## License

The project is intended to be fully open source. A repository-wide license must be selected and added before distributing source releases; until then, do not assume that a license has been granted.
