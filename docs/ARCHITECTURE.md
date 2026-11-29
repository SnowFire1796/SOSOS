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

- Kernel and core services: freestanding C++20 initially; newer standards may be adopted after toolchain support is verified.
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

The current PMM admits only complete pages covered by enabled usable E820 entries. It then reapplies every disabled, reserved, or unknown firmware range so that reserved entries win when firmware records overlap. BootInfo v1 and E820 records are validated before PMM initialization. Allocation uses a next-fit byte-oriented bitmap scan and tracks allocated pages separately to reject invalid and duplicate frees.

Before low-memory identity mappings are removed, the kernel replaces the loader's temporary GDT with a kernel-owned descriptor table in the kernel image. The table includes DPL3 code/data selectors and a runtime-populated 64-bit TSS descriptor. The kernel loads the task register, initializes RSP0, and assigns separate IST stacks to double fault, NMI, and machine-check gates. User entry now uses the DPL3 selectors through IRETQ; the scheduler selects a task-specific RSP0 before returning to user mode. The IDT and interrupt gates do not depend on a descriptor table stored in the bootloader's low-memory reservation.

The current x86-64 VMM now provides 4 KiB map, unmap, protection, and translation operations in the active bootstrap address space. It can split an existing 2 MiB identity mapping into 4 KiB entries, reclaims empty dynamically-created page-table levels, uses NX and CR0.WP, and rejects writable-executable mappings. The BIOS handoff enables NX before paging. Kernel text is read-only/executable, read-only data is NX, and writable data/BSS is NX. Most of the first MiB is unmapped after boot metadata has been consumed; the three bootstrap page-table pages remain identity-mapped.

The bootstrap kernel VMM retains its kernel root, while the Address Space Manager creates per-process PML4 roots with private user page-table branches. Each process root shares supervisor-only kernel mappings and reserves PML4 slot 0 / PDPT index 1 (the 1–2 GiB virtual window) for user pages; all other copied kernel branches have U/S cleared. User data and page-table frames remain below the first-GiB identity-map ceiling. User code is read-only/executable, writable user pages are NX, and copy-in/copy-out walks the selected process tables, checking Present/User at every level and Write for copy-to-user. The QEMU path verifies separate roots and private pages, then schedules two user-process tasks concurrently on the single CPU. Timer-driven task switches activate the incoming CR3 and TSS.RSP0; each user-entry return context is held on that task's guarded kernel stack. TLB invalidation is local to the current CPU, with no SMP shootdown. The process image is still a supplied in-memory code page, not an ELF or .sos executable loader. IST stacks remain static and do not yet have guard pages.

## 8. IPC and service model

Services communicate through versioned IPC interfaces. The current prototype has a bounded endpoint queue, generation-tagged endpoint handles, kernel-managed per-process Send/Receive grants, kernel-assigned sender IDs, receiver blocking/wakeup, grant revocation, endpoint closure, and process cleanup. A process ID alone is not authority: the syscall dispatcher obtains the current process ID from kernel state and checks the endpoint grant table. IpcSend remains non-blocking and fails when the queue is full; receiver waiters and queue sizes are fixed. Timeout, cancellation, blocking send, capability delegation/transfer, endpoint ownership policy, backpressure quotas, and a general object-capability table remain design and implementation work.

## 9. Storage and VFS

A Virtual File System (VFS) provides a common namespace and operations interface. Filesystem drivers are user-space services where feasible.

Planned filesystems:
- FAT32: initial removable-media and boot-media support.
- EXT4: subsequent compatibility target.
- NTFS: later compatibility target; write support must not be advertised until metadata handling, recovery behavior, and interoperability tests are adequate.

A native SOSOS filesystem may be evaluated separately; it is not required for the first bootable milestone.

## 10. Graphics and desktop

The graphical stack is a separate user-space subsystem: display and input drivers, compositor, window manager, shell, and native UI toolkit. Initial bring-up should use a simple framebuffer path before hardware-accelerated GPU drivers.

## 11. Networking

Networking is provided by isolated services and drivers. The target includes Ethernet, Wi-Fi, Bluetooth, TCP/IP, DNS, DHCP, and common Internet protocols. Hardware support depends on driver availability and firmware licensing. Networking must not be a prerequisite for booting or using the base system.

## 12. Native applications and packages

The native application ABI and .sos formats are defined in FORMATS.md. The package manager must validate metadata, dependencies, architecture, permissions, and signatures before installation.

## 13. Compatibility environments

POSIX, Linux ELF, Windows PE/Win32, DOS, shell scripts, batch scripts, and DEB package handling are separate compatibility workstreams. See COMPATIBILITY.md. A package archive is not itself an executable ABI.

## 14. Explicit non-goals for the first milestone

- Full Linux or Windows application compatibility.
- Full GPU acceleration.
- Wi-Fi and Bluetooth support for every chipset.
- NTFS write support.
- Production Secure Boot key-management infrastructure.
- All planned CPU architectures at once.

The first milestone is a reproducibly built, emulator-bootable x86-64 kernel with a documented boot path and basic diagnostics.

## Current x86-64 bring-up status (prototype)

The current BIOS image enters a freestanding kernel in long mode. The tested x86-64 prototype includes validated BootInfo/E820 handoff, bitmap PMM with aligned contiguous-run operations, a dynamic 4 KiB kernel VMM, NX/W^X permissions, local TLB invalidation, IDT/PIC/PIT handling, and a preemptive round-robin scheduler. The kernel-owned GDT/TSS provides DPL3 selectors, task-stack RSP0 switching, and dedicated IST routing for double fault, NMI, and machine check. A fixed-capacity Address Space Manager and process manager support isolated CPL3 processes, INT 0x80 syscalls, user-copy validation, scheduled concurrent user-process tasks, blocking IPC receive/wakeup, endpoint grant revocation/closure, and synchronous user-exception termination. These paths have QEMU acceptance assertions, but remain a single-core bring-up prototype rather than the full microkernel and user-space architecture described above.
