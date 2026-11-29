# SOSOS

**SOSOS** is an independent operating-system project built around a custom microkernel, native application and package formats, a purpose-built desktop environment, and isolated compatibility environments.

> **Status:** Experimental x86-64 BIOS bootable prototype. The current image includes a freestanding kernel, fail-closed BIOS/E820 handoff validation, bitmap physical-memory allocation, a dynamic 4 KiB virtual-memory manager, NX and W^X page permissions, page-fault recovery tests, interrupt/timer support, a preemptive round-robin kernel-thread scheduler, a loaded x86-64 TSS with dedicated IST exception stacks, PMM-backed guarded kernel stacks with scheduler-selected TSS.RSP0, and a fixed-capacity thread manager with generation-tagged handles and dynamic create/terminate/suspend/resume operations. The versioned user ABI v1 contract and host-tested address/return-state validators are specified, but Ring 3 entry and syscall dispatch remain disabled. It is not production-ready, and the UEFI path is not implemented.

SOSOS is not a Linux distribution and does not use the Linux or Windows kernel. Compatibility with software from other operating systems is intended to be provided by separate runtimes and ABI layers.

## Current prototype

- Custom BIOS stage 1 and stage 2 using INT 13h EDD reads.
- E820 discovery that rejects failed, malformed, undersized, or truncated memory maps; a versioned handoff is validated before PMM initialization.
- x86-64 long-mode entry with a temporary 1 GiB identity map and NX enabled.
- Freestanding C++20 kernel and Assembly interrupt/context-switch routines.
- Bitmap physical page allocator with reserved-range precedence and next-fit byte scanning.
- Dynamic 4 KiB page mapping, unmapping, protection, and translation; 2 MiB pages can be split into 4 KiB tables.
- NX and supervisor write-protect enforcement; kernel text is read-only/executable, read-only data is NX, and writable data is NX.
- Page-fault diagnostics and QEMU runtime checks for write protection, NX instruction-fetch faults, executable mappings, and page-table reclamation.
- IDT exception handlers, legacy PIC remapping, PIT timer IRQ, and a preemptive round-robin kernel-thread scheduler.
- Kernel-owned GDT with reserved Ring 3 selectors, a loaded 64-bit TSS, per-thread RSP0 selection, dedicated IST stacks for double fault, NMI, and machine check, and PMM-backed two-page kernel stacks with unmapped guard pages; descriptor/TR, stack mappings, guard faults, and IDT routing are checked at boot.
- Fixed-capacity thread manager with generation-tagged handles, dynamic creation, termination, suspension, resumption, stale-handle rejection, and deferred stack reclamation.
- Versioned x86-64 user ABI v1 contract: syscall register assignments, stable initial syscall identifiers, user-address range checks, overflow-safe buffer validation, and sanitized user return flags. These are policy primitives only; no syscall entry or Ring 3 execution is enabled.
- Host regression tests for boot metadata, E820 policy, bitmap scanning, VMM address/permission encoding, large-page splitting, interrupt-frame layout, TSS descriptor encoding, guarded kernel-stack virtual layout, thread handles, and user ABI validation.

The current VMM manages only the active bootstrap address space in the low canonical 512 GiB and maps physical addresses below 4 GiB; page-table frames must remain in the first 1 GiB direct map. TLB invalidation is local to the current CPU. There is no Ring 3, process/address-space isolation, capability enforcement, SMP shootdown, UEFI loader, filesystem, networking, desktop, or Linux/Windows application compatibility. TSS.RSP0 is initialized to the bootstrap stack and switched to the incoming kernel test thread during scheduling. The thread table has a fixed capacity of 16 and uses a single-core interrupt-disable critical section; it is not an SMP-safe synchronization primitive. The user ABI v1 header does not enable syscall execution and its range helpers do not replace page-table permission or lifetime checks.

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
- [User ABI v1](docs/USER_ABI.md)
- [Executable and package formats](docs/FORMATS.md)
- [Compatibility strategy](docs/COMPATIBILITY.md)
- [Release process](docs/RELEASES.md)
- [Development and test environment](docs/DEVELOPMENT.md)

## License

The project is intended to be fully open source. A repository-wide license must be selected and added before distributing source releases; until then, do not assume that a license has been granted.
