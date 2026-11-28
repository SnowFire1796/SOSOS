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

```text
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
```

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

A custom bootloader is required. It will provide separate firmware paths for legacy BIOS and UEFI while converging on a documented kernel handoff structure. See [BOOTLOADER.md](BOOTLOADER.md).

## 7. Memory and process model

- Physical memory manager (PMM) tracks usable and reserved physical regions.
- Virtual memory manager (VMM) creates isolated address spaces and enforces page permissions.
- User processes cannot access kernel memory or arbitrary device memory.
- Shared memory is explicit and capability-controlled.
- Kernel and user stacks, guard pages, and executable-memory policy must be defined.
- SMP support follows a stable single-core implementation.

The current PMM admits only complete pages covered by enabled usable E820 entries. It then reapplies every disabled, reserved, or unknown firmware range so that reserved entries win when firmware records overlap. BootInfo v1 and E820 records are validated before PMM initialization. Allocation uses a next-fit byte-oriented bitmap scan and tracks allocated pages separately to reject invalid and duplicate frees. These mechanisms harden physical-memory discovery and allocation; they do not yet provide dynamic virtual mappings, isolated address spaces, or per-page access permissions.

## 8. IPC and service model

Services communicate through versioned IPC interfaces. The design must address message validation, endpoint ownership, cancellation, timeouts, backpressure, and denial-of-service limits. Passing a handle or capability must be explicit; possession of a process identifier alone must not grant access.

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

The native application ABI and `.sos` formats are defined in [FORMATS.md](FORMATS.md). The package manager must validate metadata, dependencies, architecture, permissions, and signatures before installation.

## 13. Compatibility environments

POSIX, Linux ELF, Windows PE/Win32, DOS, shell scripts, batch scripts, and DEB package handling are separate compatibility workstreams. See [COMPATIBILITY.md](COMPATIBILITY.md). A package archive is not itself an executable ABI.

## 14. Explicit non-goals for the first milestone

- Full Linux or Windows application compatibility.
- Full GPU acceleration.
- Wi-Fi and Bluetooth support for every chipset.
- NTFS write support.
- Production Secure Boot key-management infrastructure.
- All planned CPU architectures at once.

The first milestone is a reproducibly built, emulator-bootable x86-64 kernel with a documented boot path and basic diagnostics.

## Current x86-64 bring-up status (prototype)

The current BIOS image enters a freestanding kernel in long mode. The initial kernel includes validated BootInfo/E820 handoff, a bitmap-based physical page allocator, validation of the temporary 1 GiB identity map, IDT exception/IRQ entry, PIC remapping, a PIT tick source, and a cooperative kernel-thread scheduler. The PIT is currently a clock/tick source only; context switches occur at explicit `scheduler_yield()` points. These are initial bootstrap mechanisms, not yet the complete microkernel interfaces described above. The temporary page map is permissive and must be replaced with a permission-aware VMM before untrusted code or user processes are introduced.
