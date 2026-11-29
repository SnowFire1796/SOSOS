# SOSOS Security Architecture

**Decision:** Security is a core architectural property, based on capabilities, isolation, sandboxing, and least privilege.

## 1. Threat model

The design assumes that:
- Applications may be buggy or malicious.
- Network input, removable media, package metadata, and filesystem contents are untrusted.
- User-space services and drivers may crash or be compromised.
- A process identifier, pathname, or guessed handle must never be sufficient authority.
- Kernel vulnerabilities have a high impact and must be minimized through a small privileged surface.

The initial threat model does not promise protection against every physical attack, malicious firmware, hardware implants, or all side-channel attacks.

## 2. Capability-based access

A capability is an unforgeable reference to a specific object or operation, with defined rights. Examples include:
- IPC endpoint access.
- Read or write access to a file or directory.
- Network socket creation or use.
- Device access.
- Shared-memory mapping.
- Process-management operations.

Capabilities must be explicitly granted, attenuated when delegated, and revocable according to documented object semantics. Names and numeric IDs are discovery mechanisms, not authority.

Capability enforcement is a future kernel milestone. The current prototype must not claim that page permissions alone provide a complete sandbox or object-capability security model.

## 3. Process isolation and memory permissions

The intended model requires:
- Separate user and kernel address spaces.
- Enforced page-level read, write, and execute permissions.
- Guarded stacks and validation of user pointers at kernel boundaries.
- Prevention of user processes mapping kernel memory or arbitrary physical devices.
- Explicit capability-controlled shared memory.
- Resource limits to prevent trivial memory, handle, IPC, and CPU exhaustion.

The current x86-64 bootstrap has a narrower, tested permission baseline:
- The BIOS path verifies CPU NX support and enables EFER.NXE before paging.
- The VMM sets CR0.WP, maps kernel text read-only/executable, maps read-only data non-executable, and maps writable data/BSS non-executable.
- Writable-executable requests through the dynamic mapping API are rejected.
- The first MiB is unmapped after the boot handoff and E820 data have been consumed, except for the three bootstrap page-table pages.
- Expected write-protection and NX instruction-fetch faults are tested through an explicitly armed recovery path. Unexpected page faults remain fatal.

These mechanisms do **not** yet provide process isolation. The current VMM operates on one bootstrap page-table root, has no Ring 3 transition or per-process address spaces, and invalidates TLB entries only on the current CPU. The remaining identity map covers the first GiB; it is supervisor-only, writable, and NX outside the kernel's protected sections. SMP TLB shootdown and cross-CPU page-table synchronization are not implemented.

## 4. Sandboxing and permissions

Applications receive only the permissions declared and granted by the user or system policy. The package manifest is a request, not an authorization. The security service evaluates it and issues restricted capabilities.

The package manager must not silently grant elevated access merely because a package is signed. Signatures establish publisher/integrity properties; they do not prove that software is safe.

## 5. Drivers and services

Drivers and high-level services should run in user space where feasible. A driver receives capabilities only for its assigned device resources, interrupts, and IPC endpoints. Device assignment and DMA isolation require IOMMU support where hardware provides it; without it, the security guarantees must be reduced and documented.

## 6. Secure boot and updates

The custom bootloader will eventually support verified boot through signed kernel and boot modules. Production deployment requires a documented trust root, key enrollment, revocation, recovery, and update rollback policy. UEFI Secure Boot support must not be claimed until these flows are implemented and tested.

Updates should be atomic or recoverable, with integrity verification and a rollback path.

## 7. C++ implementation risks

C++ does not automatically provide memory safety. The project must use:
- Strict bounds and lifetime discipline.
- Narrow interfaces and defensive parsing.
- Static analysis and compiler warnings.
- Fuzzing for binary formats, IPC messages, filesystems, and network parsers.
- Sanitizer-enabled host-side tests for portable components.
- Explicit control of exceptions, RTTI, allocation, and compiler-generated runtime dependencies in freestanding code.

## 8. Security release gates

No release may claim a security property based solely on design documents. Claims require implementation evidence, tests, and a published scope. Critical kernel and package parsing changes require review and regression tests.


## Current user-mode prototype boundary

The experimental x86-64 branch now enters CPL3 using IRETQ and routes initial calls through a DPL3 INT 0x80 gate. Per-process page-table roots share supervisor-only kernel mappings; user-copy checks validate user page-table permissions. A small kernel-managed grant table gates a bounded IPC queue. These mechanisms are not yet a complete security boundary: process scheduling is sequential in the QEMU self-test, IPC is non-blocking, capabilities cannot yet be revoked or transferred, and unexpected user faults still panic the kernel. No SMP or remote TLB shootdown is supported. Do not use this prototype for untrusted workloads.
