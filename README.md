# SOSOS

**Created by Abolfazl Noorazary.**  
**Open-source software licensed under the MIT License.**
**SOSOS** is an independent operating-system project built around a custom microkernel, native application and package formats, a purpose-built desktop environment, and isolated compatibility environments.

> **Status:** Experimental x86-64 BIOS-bootable prototype. Milestones 18–21 bring up a Ring 3 System Manager, FileSystem, Input, Console, and Display services. M21 adds a shared-memory multi-client software compositor with incremental damage repaint, owner-controlled cross-process mappings, focus-aware per-client input routing, direct development desktop startup without an interactive login flow, strict UTF-8/PSF2 font parsing with bounded RTL/LTR directional runs, and accessibility metadata. A QEMU-launched Ring 3 application registers a surface, receives mouse focus, and receives keyboard events. These remain deliberately bounded prototype mechanisms, not a production-ready OS; UEFI is not implemented.

SOSOS is not a Linux distribution and does not use the Linux or Windows kernel. Compatibility with software from other operating systems is intended to be provided by separate runtimes and ABI layers.

## Current prototype

- Custom BIOS stage 1 and stage 2 using INT 13h EDD reads.
- E820 discovery that rejects failed, malformed, undersized, or truncated memory maps; a versioned handoff is validated before PMM initialization.
- x86-64 long-mode entry with a temporary 512 GiB identity map and NX enabled.
- Freestanding C++20 kernel and user-space code, with Assembly interrupt/context-switch routines.
- Hybrid PMM: a 512 GiB physical bitmap allocator backed by two independently selected 16 MiB usable extents plus a power-of-two buddy arena sized from the largest available aligned contiguous range (up to 1 GiB, with a 4 MiB minimum fallback). Buddy state metadata is separately allocated according to arena size. The kernel heap uses in-page slab metadata for 32–2048-byte classes and buddy-backed large allocations; it has no fixed slab-descriptor table.
- Dynamic 4 KiB page mapping, unmapping, protection, and translation; 2 MiB pages can be split into 4 KiB tables.
- NX and supervisor write-protect enforcement; kernel text is read-only/executable, read-only data is NX, and writable data is NX.
- Page-fault diagnostics and QEMU runtime checks for write protection, NX instruction-fetch faults, executable mappings, and page-table reclamation.
- IDT exception handlers, legacy PIC remapping, PIT timer IRQ, and a preemptive round-robin kernel-thread scheduler with cooperative syscall Yield.
- Kernel-owned GDT with reserved Ring 3 selectors, a loaded 64-bit TSS, per-thread RSP0 selection, dedicated IST stacks for double fault, NMI, and machine check, and PMM-backed two-page kernel stacks with unmapped guard pages; descriptor/TR, stack mappings, guard faults, and IDT routing are checked at boot.
- Growable thread table with generation-tagged handles, dynamic creation, termination, suspension, resumption, stale-handle rejection, and deferred stack reclamation. The 16,384-slot ceiling is derived from the reserved 1 GiB guarded kernel-stack virtual window.
- Versioned x86-64 user ABI v1 with CPL3 entry, INT 0x80 syscalls for process lifecycle, IPC, input, shared-memory capabilities, display presentation, authenticated IPC sender metadata, and page-table-checked copy-in/copy-out.
- Growable process and address-space tables, growable per-address-space mapping records, resumable address-space teardown, and a growable scheduler task table bounded by the guarded kernel-stack window. The PIT-driven scheduler switches CR3 and TSS.RSP0 while preempting separate Ring 3 workloads; the Yield syscall also performs an immediate cooperative handoff.
- Growable IPC endpoint and grant tables with generation-tagged handles, Send/Receive/Transfer/Cancel rights, blocking and timed send/receive, authorized cancellation, attenuated transfer, grant revocation, endpoint closure, and process cleanup. Deliberate policy bounds remain: 64 grants per process, four sender and receiver waiters per endpoint, and eight queued 64-byte messages.
- User ProcessSpawn, ProcessSpawnSos, WaitProcess, ReapProcess, and dynamically sized ProcessList syscalls with parent-child checks and generation-tagged process handles. ProcessSpawnSos validates the native x86-64 `.sos` v1 image, maps W^X text/rodata/data+BSS regions, builds argc/argv/envp/auxv on the user stack, and enters at the declared entry point.
- Race-free capability handoff for child startup: ProcessSpawnSosSuspended keeps a new child non-runnable until the parent has delegated its IPC endpoints and supervisor-controlled resource capabilities; ProcessResume releases it only after setup.
- Per-address-space mapping limits and deterministic unmap/page-table reclamation.
- Synchronous CPL3 exception containment: the QEMU test injects UD2, expects exit status -14, and verifies the process can be reaped.
- ATA PIO IDENTIFY and sector I/O, FAT32 root-directory `INIT.SOS` loading for the boot path, and capability-checked one-sector block I/O syscalls delegated only to the Ring 3 FileSystem service.
- A Ring 3 FileSystem service mounting persistent FAT32 at `/` and volatile RAMFS at `/tmp` through a longest-prefix VFS; IPC supports create/remove/stat/open/close/read/write/list with generation-tagged handles.
- A Ring 3 Init/System Manager that launches, registers, monitors, reaps, and boundedly restarts FileSystem, Input, Console, and Display services. QEMU fault-injects a FileSystem user fault and verifies recovery.
- A Ring 3 Display Service with a bounded 32-client shared-memory surface registry, per-owner handles, z-order, positioning, clipping, alpha composition, full-surface damage, detach, and stale mapping cleanup, including periodic reclamation of abandoned reservations after client exit. Client-owned shared-memory pages are granted by the owner and mapped into the compositor by the recipient; the physical framebuffer remains kernel-only.
- A Ring 3 Input Service with authenticated sender-PID IPC registration, per-client event endpoints, z-order hit-testing, click-to-focus, pointer capture, key routing, and automatic removal when a client's event endpoint closes. QEMU boots a separate application process, maps its own surface into Display, registers with Input, clicks it, and verifies focused keyboard delivery.
- - An interactive COM1 Console shell with `help`, `ls`, `cd`, `cat`, `mkdir`, `write`, `run`, and `ps`; `run` loads a `.sos` file through FileSystem IPC and executes it as a Ring 3 child. The Console receives normalized PS/2 and USB HID keyboard events over IPC and retains serial input as a fallback.
- A minimal x86-64 PS/2 IRQ1 bridge with a bounded scancode queue, a parent-delegated InputRead capability, and a Ring 3 Input service that decodes supported US Set-1 keys into versioned ASCII IPC events.
- User C++ binaries are restricted to general-purpose registers until FPU/SIMD context switching is implemented; the user-entry trampoline preserves kernel callee-saved registers and stack alignment.
- Host regression tests for boot metadata, E820 policy, bitmap scanning and contiguous runs, VMM address/permission encoding, large-page splitting, interrupt-frame layout, TSS descriptor encoding, guarded kernel-stack layout, thread/process handles, IPC mailbox behavior, user ABI validation, native `.sos` header validation, storage, VFS, FAT32, shell components, and Set-1 keyboard decoding/input-event validation.

The bootstrap VMM retains a kernel page-table root; the Address Space Manager creates separate process roots that share supervisor-only kernel mappings. User mappings occupy the existing 64–65 GiB virtual window; guarded kernel stacks occupy a separate 511–512 GiB window. The bootstrap identity map and PMM cover physical addresses below 512 GiB. Process, address-space, mapping, scheduler-task, IPC-endpoint, and grant tables grow from small initial allocations; scheduler tasks remain bounded by 16,384 guarded stack slots, and each process retains a 64-grant policy quota. Per-endpoint wait queues remain four senders and four receivers, and mailboxes retain eight messages of at most 64 bytes. TLB invalidation is local to the current CPU. IpcSend and IpcReceive support blocking and timed variants; IPC wait cancellation requires a Cancel capability. Endpoint-right delegation is attenuating but remains a narrow grant mechanism, not a general object-capability system. FAT32 remains 8.3-only with bounded directory chains and no journaling or power-loss recovery; `/tmp` is a volatile RAMFS. `.sos` remains fixed-layout v1 with no relocation/PIE/dynamic linking, shared libraries, or package manager. There is no SMP synchronization or remote TLB shootdown, UEFI loader, network stack, concurrent multi-user isolation, or Linux/Windows application compatibility. The current development build uses a temporary built-in system identity and starts the desktop directly. Interactive login, account management, credential storage, session lock, and logout are intentionally deferred until the rest of the operating system is complete. The M21 compositor is an experimental desktop foundation, not a finished desktop shell. Keyboard input supports PS/2 and UHCI USB HID boot keyboards normalized to a small US ASCII Set-1 mapping. UHCI USB HID boot-mouse reports are transported over IPC, but the Console has no pointer UI. EHCI/xHCI, hot-plug, suspend/resume, arbitrary HID reports, alternate layouts, full UAX #9 BiDi, Arabic shaping, grapheme-cluster layout, a production font service, generic HID, and hot-plug remain unimplemented. Touch and pen hardware are deferred. UHCI hub enumeration is bounded to eight ports and one nested hub level. The FAT32 path loads the boot Init image from a root-directory 8.3 entry and supports multi-sector offset writes; RAMFS/VFS and shell components remain bring-up foundations rather than a complete user-facing storage environment. Synchronous CPL3 exceptions are converted to process exit in the tested path, but kernel faults, NMI, double fault, and machine check remain fatal. Kernel critical sections use local interrupt masking and are not SMP-safe.

## Build and test

Requirements: Clang/Clang++ 21 or newer with C++20 support, LLVM LLD and llvm-objcopy, GNU Make, Python 3, GNU readelf, and QEMU qemu-system-x86_64 for runtime boot testing.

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
- [Process, syscall, and IPC prototype](docs/PROCESS_IPC.md)
- [Executable and package formats](docs/FORMATS.md)
- [Native `.sos` v1 format](docs/FORMATS.md#current-native-sos-executable-prototype-format-v1)
- [Compatibility strategy](docs/COMPATIBILITY.md)
- [Release process](docs/RELEASES.md)
- [Development and test environment](docs/DEVELOPMENT.md)
- [Milestone 18 implementation and limits](docs/MILESTONE_18.md)
- [Milestone 19 PS/2 and USB HID input service](docs/MILESTONE_19.md)
- [Milestone 20 system integration](docs/MILESTONE_20.md)
- [Milestone 20.1 integration integrity follow-up](docs/MILESTONE_20_1.md)
- [Milestone 21 desktop foundation](docs/MILESTONE_21.md)

## License

The original SOSOS project code and documentation in this repository are released under the **MIT License**. You are free to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the project, subject to the conditions in the [`LICENSE`](LICENSE) file.

Copyright (c) 2026 Abolfazl Noorazary.

Third-party components and assets retain their respective licenses and notices. In particular, the Amiri font and its related integration files under `third_party/amiri/` are governed by the license files provided in that directory. The MIT License for SOSOS does not replace or override those third-party terms.
