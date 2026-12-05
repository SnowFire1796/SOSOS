# SOSOS Architecture

**Status:** Accepted architectural baseline  
**Project type:** Independent operating system  
**Kernel model:** Microkernel  
**Primary implementation languages:** Freestanding C++ and architecture-specific Assembly

## 1. Architectural principles

1. SOSOS owns its kernel, boot chain, native ABI, system services, and desktop environment.
2. Linux and Windows are compatibility targets, not kernel dependencies.
3. Keep the privileged kernel small. Put policy-heavy services and most drivers in isolated user-space processes.
4. Use message-based IPC and explicit capabilities as the foundation for service communication and resource access.
5. Define hardware-independent interfaces and keep CPU-specific code behind architecture ports.
6. Prefer incremental, testable milestones over broad but unverified feature claims.
7. Treat compatibility as a set of independent runtimes, not as a property of a file extension.

## 2. System layers

    +-----------------------------------------------------------+
    |                  SOSOS Desktop Environment                |
    | Shell | Window Manager | Compositor | Native UI Toolkit  |
    +-----------------------------------------------------------+
    |                    Applications                           |
    | File Manager | Terminal | Settings | Store | Task Manager|
    +-----------------------------------------------------------+
    |                Application Runtime Layer                 |
    | SOS Loader | Shared Libraries | POSIX | Linux | Win32 | DOS|
    +-----------------------------------------------------------+
    |                    User-space Services                    |
    | VFS | Storage FS | Network | Audio | Input | Security     |
    | Device Drivers | Package Manager | Service Manager        |
    +-----------------------------------------------------------+
    |                 SOSOS Microkernel (privileged)            |
    | IPC | Scheduler | Address Spaces | Interrupts | Timers    |
    | Capability Enforcement | Minimal Memory Primitives        |
    +-----------------------------------------------------------+
    |             Architecture HAL / CPU Support                |
    | x86-64 first; x86, ARM64, RISC-V ports planned             |
    +-----------------------------------------------------------+
    |                         Hardware                          |
    +-----------------------------------------------------------+

The diagram is a logical view. The exact process boundaries and interfaces will be specified as implementations mature.

## 3. Microkernel responsibilities

The privileged kernel should provide mechanisms, not high-level policy:

- Thread and process primitives, scheduling, context switching.
- Virtual address spaces and controlled memory mapping.
- Interrupt and exception dispatch.
- Timer and clock primitives.
- Synchronous and asynchronous IPC primitives.
- Capability creation, transfer, validation, and revocation rules.
- Minimal boot-time memory and CPU initialization.
- A narrow interface for user-space drivers and services.

Filesystems, network protocols, audio policy, package management, desktop services, and most device drivers belong in user space.

A small amount of early hardware support may be needed during bootstrap (for example, a serial console and a boot storage path). Such code must have a documented plan for migration out of the kernel where practical.

## 4. Language and compilation model

- Kernel and core services: freestanding C++26, compiled with Clang/Clang++ 21 or newer; the required language mode is explicit in every C++ build and host-test target.
- CPU entry, interrupt stubs, context switching, and other ABI-sensitive routines: Assembly per architecture.
- No assumption that a hosted C++ standard library or an existing operating system is available.
- Exceptions, RTTI, global constructors, stack protection, and compiler runtime helpers must be explicitly controlled and supplied where needed.
- Use a cross-toolchain and a linker script for each target. Never build the kernel accidentally against host headers or host libraries.

## 5. Architecture ports

The first bring-up target is x86-64. The codebase must isolate:

- CPU initialization and privilege transitions.
- Page-table formats and TLB management.
- Interrupt controller and timer interfaces.
- Context-switch ABI.
- Boot protocol handoff.
- Atomic operations and cache-coherency assumptions.

Planned ports: x86 (32-bit), ARM64, and RISC-V 64-bit. These are design targets, not claims of current support.

## 6. Boot and firmware

A custom bootloader is required. It will provide separate firmware paths for legacy BIOS and UEFI while converging on a documented kernel handoff structure. See BOOTLOADER.md.

## 7. Memory and process model

- Physical memory manager (PMM) tracks usable and reserved physical regions.
- Virtual memory manager (VMM) creates isolated address spaces and enforces page permissions.
- User processes cannot access kernel memory or arbitrary device memory.
- Shared memory is explicit and capability-controlled.
- Kernel and user stacks, guard pages, and executable-memory policy must be defined.
- SMP support follows a stable single-core implementation.

The PMM admits only complete pages covered by enabled usable E820 entries and reapplies disabled/reserved/unknown ranges so reserved records win overlaps. BootInfo v1 and E820 records are validated before PMM initialization. A 512 GiB bitmap backs general and contiguous allocations. Its two 16 MiB bitmaps are placed in two independently selected contiguous usable physical extents, so they need not be adjacent; each bitmap still requires a 16 MiB contiguous range, and both extents are kept outside the user and guarded-kernel-stack virtual windows; this remains an explicit boot-time memory-map constraint. The buddy arena is selected from the largest available power-of-two aligned range up to 1 GiB, with a 4 MiB minimum fallback; its one-byte-per-page state array is allocated separately at the required size. The kernel heap layers seven 32–2048-byte slab classes over the buddy arena, stores slab metadata in each slab page, and uses buddy blocks for larger requests.

Before low-memory identity mappings are removed, the kernel replaces the loader's temporary GDT with a kernel-owned descriptor table in the kernel image. The table includes DPL3 code/data selectors and a runtime-populated 64-bit TSS descriptor. The kernel loads the task register, initializes RSP0, and assigns separate IST stacks to double fault, NMI, and machine-check gates. User entry uses the DPL3 selectors through IRETQ; the scheduler selects a task-specific RSP0 before returning to user mode. The IDT and interrupt gates therefore no longer depend on a descriptor table stored in the bootloader's low-memory reservation.

The BIOS bootstrap creates a 512 GiB identity map using 2 MiB leaves and enables NX before paging. The x86-64 VMM provides 4 KiB map, unmap, protection, and translation operations, can split 2 MiB leaves, reclaims empty dynamically-created page-table levels, uses NX and CR0.WP, and rejects writable-executable mappings. Kernel text is read-only/executable, read-only data is NX, and writable data/BSS is NX. Low identity mappings are removed after boot metadata has been consumed; the bootstrap page-table hierarchy remains available in the reserved high physical map.

The bootstrap kernel VMM remains the source of supervisor mappings, while the Address Space Manager creates private process roots. Each process root shares supervisor-only kernel mappings; actual user mappings are restricted to the existing 64–65 GiB virtual window (PML4 slot 0 / PDPT index 64). Physical and page-table frames are managed below the 512 GiB bootstrap direct-map ceiling. User code is read-only/executable, writable user pages are NX, and user copies validate page presence and U/S permissions. Address-space mappings can be unmapped with empty page-table reclamation. Address-space destruction is retryable after partial release failures and never drops a still-owned frame from its ledger. CR3 activation and TLB invalidation are local-CPU only. CPL3 entry uses IRETQ and TSS.RSP0. The INT 0x80 ABI includes ProcessSpawn, ProcessSpawnSos, WaitProcess, ReapProcess, blocking/timed IPC send/receive, attenuating endpoint-right transfer, transfer-authorized endpoint revocation, Cancel-capability-gated waiter cancellation, and parent-delegated InputGrant/KeyboardRead. The fixed-layout native SOS v1 loader maps W^X segments and builds argv/envp/auxv; disk-backed execution is routed through the Ring 3 FileSystem service. QEMU exercises concurrent user tasks, blocking-send backpressure, parent/child wait/reap, timeout/cancellation, service recovery, and user-fault containment. ELF, relocation/PIE, dynamic linking, shared libraries, a general capability-object service, and SMP support remain unimplemented. Kernel test threads use PMM-backed guarded stacks; IST stacks remain static without guard pages.

## 8. IPC and service model

Services communicate through versioned IPC interfaces. Endpoint and grant tables grow from initial allocations as resources permit. The implementation validates message lengths and generations, supports blocking/timed send and receive, cancellation, endpoint-right attenuation, and transfer-authorized grant revocation. Deliberate policy bounds remain: four grants per process, four sender and receiver waiters per endpoint, and eight queued messages of at most 64 bytes. Init starts and supervises Ring 3 FileSystem, Input, and Console services. Each service sends a versioned Hello message; Init revokes the temporary manager Send grant after registration. This remains a narrow capability mechanism, not a general object-capability framework.

## 9. Input and hardware-facing services

The M19 x86-64 BIOS prototype combines a narrow kernel PS/2 bridge with a PCI-discovered UHCI USB 1.1 host controller. UHCI performs bounded root-port and hub enumeration, powers/resets up to eight downstream ports per hub with one nested hub level, and selects HID boot-keyboard and boot-mouse interrupt-IN endpoints. Keyboard reports are normalized to Set-1 bytes; mouse button and relative-motion reports are exposed through capability-gated syscalls. The parent-delegated Input service performs keyboard decoding and publishes typed key/mouse events over IPC; Console receives only that event endpoint and has no raw hardware capability. This remains a bootstrap exception to the goal of user-space drivers: the kernel owns port-I/O, USB DMA scheduling, enumeration, and report polling, while decoding and event policy are in user space. EHCI/xHCI, hot-plug, arbitrary HID report descriptors, alternate layouts, Unicode, generic interrupt delivery, and pointer/window management are not implemented.

## 10. Storage and VFS

A Virtual File System (VFS) provides a common namespace and operations interface. Filesystem drivers are user-space services where feasible.

Planned filesystems:
- FAT32: initial removable-media and boot-media support.
- EXT4: subsequent compatibility target.
- NTFS: later compatibility target; write support must not be advertised until metadata handling, recovery behavior, and interoperability tests are adequate.

A native SOSOS filesystem may be evaluated separately; it is not required for the first bootable milestone.

## 11. Graphics and desktop

The graphical stack is a separate user-space subsystem: display and input drivers, compositor, window manager, shell, and native UI toolkit. Initial bring-up should use a simple framebuffer path before hardware-accelerated GPU drivers.

## 12. Networking

Networking is provided by isolated services and drivers. The target includes Ethernet, Wi-Fi, Bluetooth, TCP/IP, DNS, DHCP, and common Internet protocols. Hardware support depends on driver availability and firmware licensing. Networking must not be a prerequisite for booting or using the base system.

## 13. Native applications and packages

The native application ABI and .sos formats are defined in FORMATS.md. The package manager must validate metadata, dependencies, architecture, permissions, and signatures before installation.

## 14. Compatibility environments

POSIX, Linux ELF, Windows PE/Win32, DOS, shell scripts, batch scripts, and DEB package handling are separate compatibility workstreams. See COMPATIBILITY.md. A package archive is not itself an executable ABI.

## 15. Explicit non-goals for the first milestone

- Full Linux or Windows application compatibility.
- Full GPU acceleration.
- Wi-Fi and Bluetooth support for every chipset.
- NTFS write support.
- Production Secure Boot key-management infrastructure.
- All planned CPU architectures at once.

The first milestone is a reproducibly built, emulator-bootable x86-64 kernel with a documented boot path and basic diagnostics.

## Current x86-64 bring-up status (prototype)

The current BIOS image enters a freestanding kernel in long mode. The initial kernel includes a validated BootInfo/E820 handoff (up to 256 records), a 512 GiB bitmap physical page allocator, a resource-sized buddy arena and in-page-metadata kernel heap, a 512 GiB bootstrap identity map, a dynamic 4 KiB VMM, NX/W^X permissions, local TLB invalidation, recoverable expected page-fault tests, IDT exception/IRQ entry, PIC remapping, a PIT tick source, and a preemptive round-robin kernel-thread scheduler with a growable task table. The kernel-owned GDT includes future Ring 3 selectors, the TSS is loaded into TR, and IDT vectors for double fault, NMI, and machine check use dedicated IST stacks. The temporary identity map is now NX outside the first 2 MiB; the VMM splits that first region and applies section permissions before normal kernel execution continues. The current input bring-up additionally includes a PS/2 IRQ1 bridge and a PCI-discovered UHCI USB 1.1 host controller for HID boot keyboards and mice, including bounded enumeration through USB hubs; normalized input is delegated to the Ring 3 Input service over the capability-checked syscall/IPC path. EHCI/xHCI, hot-plug, and arbitrary HID report descriptors remain unsupported. These are experimental mechanisms with documented resource/policy bounds and single-core assumptions, not yet the complete microkernel interfaces described above.

## M21 graphics foundation status

The BIOS path now uses BootInfo v2 to report a VBE linear framebuffer. The kernel validates the 32-bit direct-color layout and physical range, then uses a bounded software renderer for the first graphical core-desktop bring-up screen. This early renderer is kernel-owned and is not the final microkernel service boundary. The target architecture remains a user-space Display Service, capability-mediated framebuffer access, shared surfaces, a compositor, and a separate window manager. The 64-byte IPC protocol is control-plane transport only; pixel data must move through explicitly granted shared memory.

The initial user-space UI API defines versioned value types, theme primitives, widget kinds, input event vocabulary, and deterministic flex layout. It is an API foundation, not yet a full retained-mode widget runtime. Normalized pointer event types cover mouse, touch, and pen at the protocol level; current hardware support remains limited to PS/2 and UHCI USB 1.1 boot keyboard/mouse. Touch, pen, generic HID, and hot-plug drivers are not implemented.
