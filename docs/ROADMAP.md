# SOSOS Implementation Roadmap

**Status:** Planned sequence; dates are intentionally not promised.  
**Rule:** A phase advances only when its exit criteria are demonstrated.

## Phase 0 — Repository and engineering foundation

Deliverables:
- Architecture, security, boot, format, compatibility, and release specifications.
- Repository layout and contribution conventions.
- Cross-compiler/toolchain documentation.
- Reproducible build scripts and pinned tool versions.
- QEMU run scripts and serial-log capture.
- Continuous integration for formatting, static checks, builds, and tests.

Exit criteria:
- A clean checkout can reproduce the same build artifacts in a documented environment.
- CI can build the smallest target and preserve logs on failure.

## Phase 1 — Custom bootloader

Targets: x86-64 BIOS and x86-64 UEFI, implemented as distinct firmware paths.

Deliverables:
- BIOS stage(s) with a defined disk-loading strategy.
- UEFI application using the UEFI Boot Services before exiting boot services.
- Disk and memory-map discovery sufficient to load the kernel.
- Kernel image validation and a stable handoff structure.
- Serial and framebuffer diagnostics where available.
- Fail-closed E820 enumeration, bounded record validation, and CPU NX capability detection on the BIOS path.

Exit criteria:
- Both BIOS and UEFI paths load the same minimal kernel in QEMU.
- Invalid images and missing storage fail safely with useful diagnostics.
- The handoff contract is documented and tested.

## Phase 2 — Minimal x86-64 microkernel

Deliverables:
- CPU and descriptor-table initialization.
- Exception and interrupt handling.
- Physical and virtual memory foundations.
- Kernel allocator and guarded stacks.
- Timer and basic scheduler.
- User/kernel privilege separation.
- Serial console and panic diagnostics.
- Dynamic 4 KiB page mapping/protection, NX/W^X enforcement, large-page splitting, and page-fault diagnostics.

Exit criteria:
- Boots repeatedly in QEMU without unexplained faults.
- Memory mappings and privilege boundaries pass focused tests.
- Timer interrupts and context switches are observable and testable.

## Phase 3 — Processes, IPC, and capability security

An experimental x86-64 process/IPC path is implemented and exercised by the QEMU BIOS acceptance test: separate address-space roots, CPL3 entry, an INT 0x80 syscall dispatcher, page-table-checked user copies, preemptively scheduled user-process tasks, blocking IPC receive/wakeup, endpoint close, grant revocation, process cleanup, and synchronous CPL3 exception containment. This is meaningful Phase 3 progress, but it is not a complete process or capability subsystem.

Remaining deliverables:
- ELF and native .sos image loading, arguments, environment, relocation, and dynamic linking.
- User-visible process wait/reap and supervision APIs; broader lifecycle and resource ownership beyond the current fixed test manager.
- Blocking send, timeout, cancellation, queue backpressure policy, quotas, and IPC denial-of-service controls.
- A general capability object model, safe delegation/transfer, endpoint ownership, and user-space capability-management interfaces. Current Send/Receive grants and revoke/close operations are narrow kernel prototype mechanisms.
- Minimal service manager and init process, including service restart policy.
- Resource limits, audit events, broader fault recovery, SMP-safe synchronization, and remote TLB shootdown.

Exit criteria:
- QEMU tests demonstrate that unprivileged processes cannot access the tested supervisor and peer-private pages through the current mapping/copy paths.
- Unauthorized endpoint Send/Receive operations, revoked grants, closed endpoints, and stale endpoint generations are rejected in the current adversarial test path.
- Concurrent user-process tasks are preemptively scheduled, a receiver blocks and wakes on send, and terminated test processes are reaped safely.
- A service can fail and restart without requiring a kernel reboot, where its dependencies permit; this remains unimplemented.

## Phase 4 — User-space drivers and core services

Deliverables:
- Driver-hosting model and device discovery.
- Interrupt delivery to authorized drivers.
- Block-device service.
- VFS and FAT32 support.
- Console, keyboard, and basic input services.
- Clock, logging, and configuration services.

Exit criteria:
- User-space storage and input services operate through documented IPC.
- FAT32 tests cover normal operations and malformed media.
- Driver failure is isolated as far as the hardware and interrupt model allow.

## Phase 5 — Native executable and package ecosystem

Deliverables:
- Versioned SOS executable format.
- SOS package container and manifest schema.
- Loader, relocation rules, architecture validation, and ABI versioning.
- Shared-library format and dependency resolver.
- Package manager with install, update, remove, verify, and rollback strategy.
- Signing and trust policy.

Exit criteria:
- Native applications can launch as isolated processes.
- Invalid, malformed, wrong-architecture, or unauthorized packages are rejected.
- Independent and shared-library application models both work.

## Phase 6 — Networking and system security

Deliverables:
- Network device abstraction and Ethernet driver path.
- TCP/IP, UDP, DNS, DHCP, and socket API.
- Wi-Fi framework and selected chipset drivers.
- Bluetooth host stack and selected adapters.
- Sandboxing, per-service policy, and security audit facilities.

Exit criteria:
- Network services run outside the kernel and use explicit capabilities.
- Protocol tests and fuzz tests cover parsers and packet handling.
- Hardware compatibility claims list tested chipsets only.

## Phase 7 — Graphics and desktop environment

Deliverables:
- Framebuffer and display service.
- Input event service.
- Compositor and window manager.
- Native UI toolkit and desktop shell.
- File Manager, Terminal, Settings, Task Manager, Store, Notification Center, Control Center.

Exit criteria:
- A user can boot into a graphical desktop in QEMU.
- Applications are independently launched, managed, and terminated.
- Accessibility, keyboard navigation, scaling, and low-memory behavior receive tests.

## Phase 8 — Filesystem expansion and compatibility

Order:
1. EXT4 read support, then carefully tested write support.
2. NTFS read support, then write support only after interoperability and recovery testing.
3. POSIX API and runtime.
4. Linux ELF loader and Linux syscall compatibility.
5. DEB archive parsing and package translation.
6. SH interpreter.
7. DOS environment and DOS executable support.
8. BAT/CMD interpreters.
9. Windows PE loader and Win32 compatibility services.

Exit criteria:
- Each compatibility target has a published supported-feature matrix and test suite.
- Unsupported syscalls, APIs, and file features fail predictably.
- No compatibility layer is allowed to bypass SOSOS capability policy.

## Phase 9 — Release hardening

Deliverables:
- Installer and recovery environment.
- Update mechanism with rollback.
- Signed release artifacts and reproducible release builds.
- Hardware compatibility list.
- Security response and vulnerability disclosure process.
- Performance, reliability, and upgrade testing.

Exit criteria:
- Beta criteria are met before Stable is considered.
- Stable releases receive regression, installation, upgrade, and recovery testing.

## Parallel work and dependency rules

Documentation, tooling, format specifications, and test harnesses can proceed in parallel. Hardware-dependent work must respect dependencies: user-space drivers require stable IPC and interrupt delivery; desktop applications require a working graphics and process model; compatibility runtimes require stable native process, memory, filesystem, and security interfaces.

## Definition of done

A feature is done only when:
- Its interface and security model are documented.
- It builds with the intended cross-toolchain.
- Automated tests or a reproducible manual test procedure exist.
- Failure cases are handled.
- Its limitations are documented.
- It has been tested in QEMU and, when relevant, on listed physical hardware.

## Current implementation checkpoint

- **Phase 0:** Makefile build, flat BIOS image assembly, static image checks, Python image-layout tests, and QEMU serial-test harness are implemented. CI installs QEMU and runs the boot test; tool versions are not yet pinned.
- **Phase 1:** An experimental x86-64 BIOS stage 1/2 path performs EDD loading, fail-closed E820 discovery, NX capability detection, A20 enablement, long-mode transition, and a versioned handoff. Runtime QEMU evidence is required before Phase 1 exit criteria are met; UEFI is not implemented.
- **Phase 2:** Bitmap PMM, a fixed 4 MiB buddy-managed arena, a page-granular kernel heap, validated bootstrap page tables, dynamic 4 KiB mapping/protection, 2 MiB splitting, NX/W^X policy, controlled page-fault recovery, IDT/PIC/PIT, preemptive round-robin kernel-thread scheduling, a loaded x86-64 TSS, dedicated IST routing, PMM-backed guarded thread stacks, and scheduler-integrated TSS.RSP0 are implemented and covered by the BIOS/QEMU acceptance path. The thread manager has generation-tagged handles, dynamic create/terminate/suspend/resume, stale-handle rejection, and deferred stack reclamation. The core single-CPU bring-up is established; UEFI, APIC, SMP, and guarded IST stacks remain open.
- **Phase 3:** Partial x86-64 process/IPC implementation is present. Separate address spaces and CPL3 entry are connected to the preemptive scheduler with CR3/TSS.RSP0 switching. The QEMU path covers two concurrent user-process tasks, blocking receive/wakeup, endpoint close, Send/Receive grant revocation, stale-generation rejection, synchronous user-fault termination, and process cleanup. IPC and process tables remain fixed-capacity; only a 1–2 GiB user virtual window is mapped; executable loading, general capability delegation/transfer, blocking send, timeouts/cancellation, service management, resource quotas, and SMP support remain incomplete.


## Concurrent User Processes & Memory Manager v2

Implemented on the current main checkpoint: context-bearing scheduler tasks for user processes; per-task guarded kernel stacks; CR3 and TSS.RSP0 switching; a fixed-capacity process manager; blocking receiver registration and wakeup; endpoint close and generation invalidation; Send/Receive grant revocation; process grant/waiter cleanup; synchronous CPL3 exception-to-exit handling; and aligned contiguous PMM allocation with all-or-nothing free validation. The acceptance suite requires both the sequential IPC baseline and a concurrent two-process scenario, validates payload delivery and context switches, checks a recoverable peer-private-page fault, injects UD2 and verifies exit status -14, and checks endpoint lifecycle/revocation. The single-core model, fixed capacities, no ELF/.sos loader, no blocking send/timeouts/cancellation, no capability delegation, the buddy arena is fixed-size, the heap is page-granular without slab classes, and per-process memory quotas, demand paging/COW, and complete fault containment remain explicit limits.


## Memory Manager v3 — initial allocator integration

The working implementation slice introduces a host-tested buddy allocator with split/coalesce behavior, bounded allocation, fragmentation/exhaustion tests, and a page-granular heap with ownership-header validation. The BIOS kernel carves a fixed 4 MiB aligned arena below the 1 GiB identity-map ceiling, stores allocator state in a separately reserved page, routes single-page PMM allocations through the buddy arena, and exposes heap allocate/free APIs. QEMU boot acceptance checks buddy initialization, a multi-page heap allocation, data writes, successful free, double-free rejection, and free-page accounting.

Remaining Memory Manager v3 work: dynamically sized arenas, a slab/small-object layer, general metadata and fragmentation stress under the live kernel, memory quotas per process, allocation-failure injection, and complete Address Space Manager accounting/unmap semantics. This initial integration is not a claim that the full memory subsystem is complete.
