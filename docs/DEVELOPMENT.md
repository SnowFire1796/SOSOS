# SOSOS Development and Test Environment

## Implemented prototype boundary

The repository contains an experimental, BIOS-bootable x86-64 image and a small freestanding kernel. The BIOS path uses a 512-byte boot sector, a second-stage loader, INT 13h EDD disk reads, INT 15h E820 memory-map discovery, CPUID NX verification, A20 enablement, a temporary GDT, and 4-level paging. It identity maps 512 GiB with 2 MiB pages, initially leaving only the first 2 MiB executable, enables EFER.NXE, enters long mode, and passes a versioned BootInfoV1 structure in RDI. E820 failures, malformed records, and a truncated 256-entry map are rejected. Both the flat kernel payload and the BSS-inclusive memory span are limited to 512 KiB.

The kernel currently provides:

- COM1 serial diagnostics and fatal CPU-exception reporting, including page-fault address, error code, and saved instruction pointer.
- A bounded PS/2 keyboard IRQ1 bridge, parent-delegated raw-scancode read syscall, and Ring 3 Input service with a host-tested US Set-1 decoder. The Console consumes validated key events over IPC and keeps serial input as a fallback.
- Physical memory tracking up to 512 GiB using a bitmap initialized from usable E820 ranges, with bootstrap/kernel regions reserved. Usable ranges admit only fully covered pages; reserved, disabled, and unknown E820 ranges take precedence over overlapping usable records. The PMM selects the largest available power-of-two aligned buddy arena up to 1 GiB, falling back to 4 MiB when necessary; its state metadata is separately allocated and sized to the arena. The buddy allocator provides power-of-two page blocks and coalescing. A kernel heap adds seven 32–2048-byte slab classes with in-page metadata and page reclamation, and uses page-granular buddy blocks for larger requests.
- Next-fit physical page allocation with byte-oriented bitmap scanning, plus an allocation bitmap that rejects invalid and duplicate frees.
- Strict validation of the BIOS handoff address, version, structure size, firmware type, reserved fields, kernel span, E820 map address/count, and every E820 record before PMM initialization.
- A dynamic 4 KiB VMM for the active bootstrap address space: map, unmap, protect, and translate operations; 2 MiB-to-4 KiB splitting; empty dynamically-created page-table reclamation; and local INVLPG invalidation.
- NX and supervisor write-protect enforcement. Kernel text is read-only/executable, read-only data is non-executable, writable data/BSS is non-executable, and writable-executable requests through the mapping API are rejected. The first MiB is unmapped after boot metadata is consumed, except for the three bootstrap page-table pages.
- A page-fault path that saves/restores the full general-purpose register context and can recover only explicitly armed self-test faults; unexpected faults are fatal.
- A kernel-owned GDT installed before low-memory identity mappings are removed, with reserved DPL3 selectors and a runtime-populated 64-bit TSS loaded into TR. RSP0 initially points to the bootstrap stack; IST1/IST2/IST3 use dedicated static stacks for double fault, NMI, and machine check.
- A 256-entry IDT routes vectors 8, 2, and 18 through the corresponding TSS IST stacks. Runtime checks validate the TSS descriptor/TR and the IDT IST assignments; the critical exception paths are configured but are not deliberately fault-injected by the current boot test.
- Legacy PIC remapping and PIT IRQ0 at a requested frequency.
- A preemptive, round-robin kernel-thread scheduler driven by PIT IRQ0. A growable thread manager supports dynamic creation, termination, suspension, resumption, state queries, generation-tagged handles, stale-handle rejection, and deferred reclamation of terminated thread stacks only after execution has moved to another stack. Its 16,384-slot representational ceiling is derived from the reserved guarded kernel-stack virtual window. Every thread owns two PMM-backed stack pages in a dedicated high virtual slot, with an unmapped guard page on both sides. The scheduler updates TSS.RSP0 before switching to the incoming thread; bootstrap execution restores the bootstrap stack top. QEMU runtime tests probe all four initial guard pages and exercise the dynamic thread lifecycle API. The interrupt stub saves all general-purpose registers and the complete long-mode SS:RSP return frame into a documented ABI structure; the scheduler switches saved interrupt frames and resumes tasks with IRETQ. The kernel is compiled with `-mgeneral-regs-only`, so FPU/SIMD task-state switching is not yet required or provided.
- Growable Address Space Manager and process tables support isolated CPL3 processes, ProcessSpawn/ProcessSpawnSos/ProcessSpawnSosSuspended/ProcessResume/ProcessTerminate/WaitProcess/ReapProcess, a bounded user-image copy path, per-process CR3 switching, and process-exit cleanup. Capability-bearing services and desktop clients are launched suspended until the parent has installed their IPC and resource grants. The QEMU path covers concurrent processes, blocking-send backpressure, timed send/receive, parent-child wait/reap and orphan reparenting, attenuated capability transfer, authorized cancellation, and synchronous user-fault termination.
- Runtime self-checks for PMM/buddy/heap allocation and reclamation, address-space unmap, dynamic mapping and unmapping, W^X rejection, supervisor write-protect faults, NX instruction-fetch faults, timer delivery, scheduler lifecycle, and process/IPC behavior.
- Host-executable tests for boot handoff/E820 validation, PMM range arithmetic, E820 overlap policy, bounded bitmap scanning, buddy split/coalesce, fragmentation and exhaustion, slab-class sharing/reclamation, metadata-cap fallback, 16-byte heap alignment, ownership and double-free rejection, VMM/address-space ownership helpers, process/thread handles, IPC mailbox bounds, interrupt-frame layout, and TSS descriptor encoding.

This is a bring-up prototype, not a production-ready microkernel. The Address Space Manager provides separate roots and a 64–65 GiB user window; the bootstrap direct map and PMM cover physical addresses below 512 GiB. TLB invalidation is local to the current CPU. Process, address-space, mapping, scheduler-task, IPC-endpoint, and grant tables grow dynamically from initial capacities, subject to physical memory and representational limits. The scheduler has 16,384 guarded stack slots derived from its reserved virtual window. ProcessSpawn accepts a bounded raw in-memory image; ProcessSpawnSos validates and loads the fixed-layout native `.sos` v1 format, including W^X segments and an argc/argv/envp/auxv initial stack. Init can read a disk-backed `.sos` image through FileSystem IPC and launch it as a Ring 3 child. The ABI has no ELF loader, relocations, PIE, dynamic linker, shared libraries, demand paging, or COW. A bounded owner-created shared-memory capability API supports explicit grants and recipient-side mapping for the Display Service; it is not a general-purpose shared-memory transport. IPC endpoint/grant tables grow dynamically, while the per-process grant quota (64), four sender/receiver waiters per endpoint, and eight-message mailbox remain deliberate bounds. Endpoint creation is available to user space, but initial grant administration remains kernel-managed; delegated rights can be attenuated and revoked by an authorized holder. There is no general capability-object framework, per-process memory/CPU quota policy, SMP TLB shootdown, UEFI loader, APIC timer, or scheduler priorities. Kernel critical sections use local interrupt masking and are not an SMP-safe synchronization primitive. Thread stacks have unmapped guard pages, while IST stacks remain static and do not yet have guard pages. The BIOS loader supports up to 256 E820 records and a 512 KiB maximum kernel staging window.

## Required host tools

- Clang/Clang++ 21 or newer with C++20 support and x86-64/i386 integrated assembler targets.
- LLVM LLD and llvm-objcopy.
- GNU Make, Python 3, GNU readelf, POSIX shell utilities.
- QEMU qemu-system-x86_64 for an actual BIOS boot test.

## Build and tests

The Makefile defaults to `CXX_STD=c++20` for kernel, user-space, host utilities, and host regression tests. The CI job pins LLVM/Clang 21 so the selected language mode is supported consistently.

    make clean
    make
    make test-static
    make test-qemu
    # or run both suites:
    make test

The image is build/sosos.img; the kernel ELF is build/sosos-kernel.elf. make test-static validates image layout, the BIOS signature, ELF architecture/segments/symbols, boot handoff/E820 validation, PMM range arithmetic, bitmap scanning, VMM paging helpers, interrupt-frame ABI layout, TSS descriptor encoding, and image-builder edge cases. make test-qemu boots the raw disk image under QEMU TCG, waits for the Ring 3 services to reach the boot-complete marker, injects help + Enter through the QEMU monitor/QMP USB HID keyboard path, verifies shell output, then injects mouse motion/clicks and checks dynamic Ring 3 focus, keyboard delivery, surface detach, and shared-memory teardown. It also requires PMM/buddy/heap, address-space unmap, concurrent process scheduling, process spawn/wait/reap, orphan reparenting, blocking-send backpressure, timed send/receive, capability transfer/cancellation, user-fault containment, input-service registration, and Console input-isolation markers.

If QEMU is unavailable, the image can still be built and statically checked, but **no runtime boot claim can be made**. Install QEMU on Debian/Ubuntu with sudo apt-get install qemu-system-x86.

## BIOS image layout

| LBA range | Contents |
|---|---|
| 0 | 512-byte BIOS stage 1, ending in signature 0xAA55 |
| 1–32 | Fixed 16 KiB stage-2 reservation (stage 2 is padded) |
| 33 onward | Flat kernel image, sector padded |

Stage 2 loads the kernel to physical 0x10000, copies it to its linked address 0x100000, clears the linked BSS, and jumps to _start. The kernel's BSS-inclusive physical reservation is embedded in the handoff structure.

## Boot information ABI v1

kernel/include/sosos/boot_info.hpp defines a 56-byte structure. The BIOS loader places it at physical 0x5000 and passes its address in RDI.

| Offset | Field | Meaning |
|---:|---|---|
| 0 | magic | SOSOSBI1 magic |
| 8 | version | 1 |
| 12 | struct_size | 56 bytes |
| 16 | firmware | 1 = BIOS; 2 reserved for UEFI path |
| 20 | reserved | Must be zero |
| 24 | memory_map_address | Physical address of E820 array (0x6000 for BIOS) |
| 32 | memory_map_count | Number of 24-byte E820 records, maximum 256 |
| 36 | reserved2 | Must be zero |
| 40 | kernel_physical_base | 0x100000 |
| 48 | kernel_size | Reserved kernel memory span including BSS; maximum 512 KiB |
| 52 | reserved3 | Must be zero |

The BIOS loader stores E820 records as 24-byte entries. Before PMM initialization, the kernel validates the handoff pointer and fixed ABI fields, bounds the map count, and rejects zero-length, zero-type, or overflowing E820 records. The E820 array remains at 0x6000 and is bounded to 256 records (6 KiB), ending below the 0x8000 stage-2 reservation. The bootstrap identity map covers the full 512 GiB direct-map window.

## Current VMM contract

The kernel installs its own GDT in the kernel image before VMM initialization. This is required because the CPU reads the selected code-segment descriptor from the active GDT when delivering an interrupt or exception; leaving the GDT in the bootloader's low-memory area would make page-fault delivery fail after that area is unmapped. The GDT reserves DPL3 selectors and a 64-bit TSS descriptor. The kernel loads TR, sets the bootstrap RSP0, and provides separate IST stacks for double fault, NMI, and machine check; the IDT assigns those stacks to vectors 8, 2, and 18. The IDT and all interrupt entry code remain in kernel-owned memory.

The current VMM uses the bootloader's PML4 at 0x90000, PDPT at 0x91000, and 512 page-directory pages in the reserved [2 MiB, 4 MiB) region. It manages page-aligned virtual addresses and physical frames below 512 GiB. Page-table frames are allocated from the 512 GiB bootstrap direct map.

The permission argument accepts only Writable, User, Global, and NoExecute bits. Present is implicit. Writable mappings must also be NoExecute; writable-executable requests are rejected. A page-table walk can split a 2 MiB PDE into 512 4 KiB PTEs while preserving the large-page cache and access flags. Empty page tables created by the VMM are reclaimed on unmap. The kernel's text, read-only data, writable data, and BSS section boundaries come from the linker script.

This implementation has one active address space and uses local INVLPG only. It disables local interrupts while mutating page tables, but has no SMP lock or cross-CPU TLB shootdown. User page-table bits are prepared by the mapping API, but no Ring 3 transition or process isolation is implemented. Page faults are not demand-paged; only the self-test's explicitly armed write/NX faults may return to the interrupted instruction stream.

## Reproducibility

The image builder is deterministic for identical toolchain output. Build artifacts live under build/ and are ignored by Git. Record Clang, LLD, and QEMU versions when publishing test results. A successful ELF/image build is not equivalent to a successful emulator boot; only the serial-marker QEMU test demonstrates the latter. Normal QEMU runs keep `qemu-debug.log` bounded by recording guest errors and CPU resets only. Use `make test-qemu QEMU_DEBUG=1` to enable full interrupt tracing when diagnosing a failure; that verbose log can grow very large and should not be enabled during routine tests, especially on low-free-space systems. The QEMU acceptance test also requires a working local QMP UNIX socket. It attaches an emulated UHCI USB HID keyboard and mouse, injects a keyboard sequence specifically through the USB keyboard, and checks the resulting Console shell output. The QMP driver uses a bounded hold interval so each press and release is observed by the USB interrupt-polling schedule, verifies the `help` command output, then injects relative mouse motion and waits for the Ring 3 Input service's mouse-report marker.
