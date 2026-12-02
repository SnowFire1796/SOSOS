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

An experimental x86-64 process/IPC path is implemented and exercised by QEMU BIOS acceptance: separate address-space roots, CPL3 entry, page-table-checked user copies, preemptively scheduled tasks, ProcessSpawn/WaitProcess/ReapProcess, blocking and timed IPC send/receive, Cancel-capability-gated cancellation, attenuating endpoint-right transfer, endpoint close/revocation, process cleanup, and synchronous CPL3 exception containment. This remains a bounded prototype.

Remaining deliverables:
- ELF loading, relocations, PIE, dynamic linking, and shared-library resolution. The fixed-layout native .sos v1 loader and argv/envp/auxv stack are present; Ring 3 Init can load a disk-backed image through FileSystem IPC and spawn it. The executable ABI remains x86-64-only and fixed-layout.
- Richer parent/child supervision and resource ownership beyond the fixed process manager.
- Queue backpressure policy, per-process memory/CPU quotas, IPC denial-of-service controls, and timed-send/cancellation race hardening.
- A general capability object model, endpoint ownership, user-space grant creation/management, and object handles. Current Send/Receive/Transfer/Cancel grants remain narrow prototype mechanisms.
- General service discovery, dependency ordering, resource ownership, health policy, and restart coordination beyond the bounded Init/FileSystem/Input/Console prototype.
- Resource limits, audit events, broader fault recovery, SMP-safe synchronization, and remote TLB shootdown.

Exit criteria:
- QEMU tests demonstrate that unprivileged processes cannot access the tested supervisor and peer-private pages through the current mapping/copy paths.
- Unauthorized endpoint Send/Receive operations, revoked grants, closed endpoints, and stale endpoint generations are rejected in the current adversarial test path.
- Concurrent user-process tasks are preemptively scheduled, a receiver blocks and wakes on send, and terminated test processes are reaped safely.
- M18 QEMU acceptance demonstrates FileSystem user-fault containment, reap, and bounded restart without a kernel reboot. Dependency-aware recovery across arbitrary services and shared resources remains future work.

## Phase 4 — User-space drivers and core services

The M18 storage/VFS/Console foundation and the M19 PS/2 input path are implemented and QEMU-verified on the x86-64 BIOS target. IRQ1 is handled by a narrow kernel bridge that queues raw Set-1 bytes; a parent-delegated capability exposes bounded reads only to the Ring 3 Input service, which decodes key events and sends them to Console over IPC. This is not yet a general driver-hosting or interrupt-delivery framework.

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

The fixed-layout x86-64 `.sos` v1 executable prototype is now implemented and tested. This phase continues with the broader executable/package ecosystem.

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
- **Phase 1:** An experimental x86-64 BIOS stage 1/2 path performs EDD loading, fail-closed E820 discovery (up to 256 records), NX capability detection, A20 enablement, long-mode transition, and a versioned handoff. The bootstrap path establishes a 512 GiB identity map. UEFI is not implemented.
- **Phase 2:** A 512 GiB bitmap PMM, a buddy arena selected from the largest available power-of-two aligned range (up to 1 GiB, with a 4 MiB minimum fallback), an in-page-metadata slab heap (32–2048-byte classes) with buddy-backed large allocations, validated 512 GiB bootstrap page tables, dynamic 4 KiB mapping/protection, 2 MiB splitting, NX/W^X policy, controlled page-fault recovery, IDT/PIC/PIT, preemptive round-robin kernel-thread scheduling, a loaded x86-64 TSS, dedicated IST routing, PMM-backed guarded thread stacks, and scheduler-integrated TSS.RSP0 are implemented and covered by BIOS/QEMU acceptance. The thread table grows from 16 initial slots and is bounded by the 16,384-slot guarded stack window. UEFI, APIC, SMP, and guarded IST stacks remain open.
- **Phase 3:** Growable x86-64 process and address-space tables, growable mapping records, a scheduler task table bounded by the guarded stack window, growable IPC endpoint/grant tables, and the fixed-layout native `.sos` v1 loader are present. The loader validates a packed 64-byte header, x86-64 machine and ABI identifiers, segment bounds and overlap, and stack limits; maps text/rodata/data+BSS with W^X permissions; builds an aligned argc/argv/envp/auxv initial stack; and enters Ring 3 at the declared text-relative entry point. The Ring 3 FileSystem service can load disk-backed `.sos` images. QEMU covers concurrent processes, process spawn/wait/reap, blocking send/receive, attenuating capability transfer, authorized cancellation, timed send/receive, endpoint close/revocation, stale-generation rejection, dynamic endpoint/grant growth and cleanup, native image execution, and user-fault containment. Deliberate bounds remain: four grants per process, four sender/receiver waiters per endpoint, eight messages per mailbox, and 16,384 scheduler stack slots. ELF, relocation, PIE, dynamic linking, general capability object management, per-process memory/CPU quotas, and SMP support remain incomplete.


- **Phase 4:** M18 provides Ring 3 FileSystem/Console services, FAT32/RAMFS VFS routing, delegated block I/O, and bounded service supervision. M19 adds the PS/2 IRQ1 bridge, 128-byte raw-scancode queue, PCI UHCI USB 1.1 host, bounded USB hub enumeration, HID boot keyboard/mouse reports, parent-delegated input capability, Ring 3 Input service, typed keyboard/mouse IPC events, Console serial fallback, and QMP-driven keyboard and mouse acceptance. EHCI/xHCI, hot-plug, arbitrary HID reports, alternate layouts, generic interrupt delivery, and clock/logging/configuration services remain open.

## Concurrent User Processes & Memory Manager v2

Merged in M20 (PR #21): context-bearing user-process tasks; guarded per-task kernel stacks; CR3/TSS.RSP0 switching; growable process/address-space/mapping tables; ProcessSpawn/ProcessSpawnSos/WaitProcess/ReapProcess; blocking/timed IPC send/receive; attenuating capability transfer; Cancel-capability-gated cancellation; growable endpoint/grant tables; endpoint lifecycle and cleanup; address-space unmap/reclamation; a 512 GiB bitmap PMM; a resource-sized buddy arena; and an in-page-metadata slab heap. QEMU acceptance validates concurrent scheduling, blocking send, timed send and receive, parent/child lifecycle including orphan reparenting, cancellation, capability attenuation, endpoint/grant-table growth, native `.sos` execution, and fault containment. Deliberate limits include the single-core model, 16,384 guarded scheduler slots, four grants per process, four senders/receivers per endpoint, eight messages per mailbox, no general capability object service, no per-process quotas, no demand paging/COW, and incomplete kernel-fault containment.


## Memory Manager v3 — initial allocator integration

The working implementation includes a host-tested buddy allocator with split/coalesce, bounded allocation, fragmentation/exhaustion coverage, and an in-page-metadata slab-backed heap. Seven small-object classes (32, 64, 128, 256, 512, 1024, and 2048 bytes) share buddy-backed pages; empty slabs return their pages to the buddy allocator. Larger allocations use page-granular buddy blocks with ownership headers. The BIOS kernel selects the largest available power-of-two aligned arena up to 1 GiB (4 MiB minimum), allocates a state array sized to the arena, routes single-page PMM allocations through the buddy arena, and exposes heap allocate/free APIs. Host tests cover class selection, sharing, 16-byte alignment, slab reclamation, and double-free rejection; QEMU acceptance checks buddy initialization, multi-page heap allocation, data writes, successful free, and free-page accounting.

Remaining Memory Manager v3 work: multiple discontiguous buddy arenas, per-process memory quotas, allocation-failure injection and live-kernel fragmentation stress, ownership verification across every mapping mutation/failure path, and sanitizer-backed allocator testing. M20.1 adds resumable address-space teardown that retains per-resource ownership across release failures; a host-injected failure/retry test covers the ownership token primitive, while QEMU exercises normal process destruction. The PMM now places its two 16 MiB bitmaps in separate usable extents, so a single 32 MiB contiguous run is no longer required. Each bitmap still requires its own 16 MiB contiguous extent; both allocations exclude the user and guarded-kernel-stack virtual windows. Page-scattered backing remains open. CPU quotas, demand paging, and COW remain later work. This is still a bounded allocator prototype, not a complete memory subsystem.
