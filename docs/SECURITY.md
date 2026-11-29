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

The prototype now has a narrow kernel-managed IPC grant table: endpoint handles are generation-tagged, Send/Receive rights are checked against the kernel-tracked current process ID, and the test path exercises grant revocation and endpoint closure. This is not a general object-capability system. The Transfer right is reserved in the current enum but capability delegation/transfer is not implemented; grants are established by kernel-side test setup rather than a user-facing capability-management API. Do not equate this limited IPC authorization with complete capability enforcement or a general sandbox.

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

The x86-64 prototype now creates separate process PML4 roots and enters CPL3 with IRETQ. Process roots share supervisor-only kernel mappings while reserving PML4 slot 0 / PDPT index 1 (the 1–2 GiB virtual window) for private user mappings. User-copy routines walk the selected page tables and check Present/User at every level; copy-to-user also requires a writable leaf. Writable user pages are NX and executable user code is read-only. The preemptive scheduler switches CR3 and TSS.RSP0 between process tasks, each of which has a PMM-backed guarded kernel stack. The QEMU test checks a receiver's failed access to a sender-private page and verifies that the fault is contained. This is still a narrow, fixed-capacity test implementation, not a complete security boundary: user mappings are confined to one PDPT slot, physical and page-table frames are below the first-GiB direct-map ceiling, TLB invalidation is local, and SMP shootdown/cross-CPU synchronization are absent. The first-GiB bootstrap identity map remains supervisor-only, writable, and NX outside the kernel's protected sections.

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

The BIOS/QEMU prototype now exercises preemptively scheduled user-process tasks, per-process CR3 roots, TSS.RSP0 switching, page-table-checked user copies, a DPL3 INT 0x80 syscall gate, and bounded IPC. The receiver can block on an empty endpoint and wake after a sender enqueues a message. Send/Receive grants can be revoked; endpoint close invalidates its generation and wakes registered waiters; process destruction removes its grants and waiter registrations. Synchronous CPL3 exceptions are converted into process exit (the QEMU UD2 test expects status -14), while the deliberately armed peer-private-page probe is recovered in-place.

The remaining security gaps are substantial: no SMP-safe locks or remote TLB shootdown, fixed-capacity process/address-space/endpoint/grant/waiter tables, no general user-facing capability creation/delegation/transfer, no blocking send/timeouts/cancellation or resource quotas, and no general executable loader. Kernel-mode faults, NMI, double fault, and machine check remain fatal; nested-fault recovery and asynchronous device-fault isolation are absent. The prototype is not suitable for untrusted workloads.
