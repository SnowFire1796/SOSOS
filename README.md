# SOSOS

**SOSOS** is an independent operating-system project built around a custom microkernel, native application and package formats, a purpose-built desktop environment, and isolated compatibility environments.

> **Status:** Experimental x86-64 BIOS bootable prototype. The current image includes a freestanding kernel, validated BIOS/E820 handoff, bitmap-based physical-memory allocation, bootstrap page-table validation, exception/IRQ entry, PIT timer ticks, and a cooperative kernel-thread scheduler. It is not production-ready, and the UEFI path is not implemented.

SOSOS is not a Linux distribution and does not use the Linux or Windows kernel. Compatibility with software from other operating systems is intended to be provided by separate runtimes and ABI layers.

## Current prototype

- Custom BIOS stage 1 and stage 2 using INT 13h EDD reads.
- E820 memory-map discovery and a versioned kernel handoff structure, validated before PMM initialization.
- x86-64 long-mode entry with a temporary 1 GiB identity map.
- Freestanding C++20 kernel and Assembly interrupt/context-switch routines.
- Bitmap physical page allocator with reserved-range precedence and next-fit byte scanning.
- IDT exception handlers, legacy PIC remapping, and PIT timer IRQ.
- Cooperative round-robin kernel-thread scheduler.
- Host regression tests for boot metadata, E820 records, PMM range policy, and bitmap scanning; plus static image and QEMU serial boot tests.

The current scheduler is cooperative, not preemptive. The initial page map is permissive and must be replaced before user processes are introduced. No UEFI, user mode, capability enforcement, dynamic VMM, filesystems, networking, desktop, or Linux/Windows application compatibility is claimed.

## Build and test

Requirements: Clang/Clang++, LLVM LLD and `llvm-objcopy`, GNU Make, Python 3, GNU `readelf`, and QEMU `qemu-system-x86_64` for runtime boot testing.

```sh
make clean
make
make test-static
make test-qemu
# all tests:
make test
```

Output: `build/sosos.img` and `build/sosos-kernel.elf`. See [Development and Test Environment](docs/DEVELOPMENT.md) and [BIOS Bootloader](docs/BOOTLOADER.md) for image layout, ABI, test coverage, and limitations.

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
