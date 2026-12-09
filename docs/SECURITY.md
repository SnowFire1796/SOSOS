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

The prototype has a narrow kernel-managed IPC grant table: endpoint handles are generation-tagged, Send/Receive/Transfer/Cancel rights are checked against the kernel-tracked current process ID, transfer attenuates delegated rights, and cancellation requires the Cancel right. User syscalls expose attenuating transfer, transfer-authorized grant revocation, and Cancel-capability-gated waiter cancellation. Endpoint creation and initial grant administration remain kernel-managed; this is not yet a general object-capability system.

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

The x86-64 prototype now creates separate process PML4 roots and enters CPL3 with IRETQ. Process roots share supervisor-only kernel mappings while reserving PML4 slot 0 / PDPT index 64 (the 64–65 GiB virtual window) for private user mappings. User-copy routines walk the selected page tables and check Present/User at every level; copy-to-user also requires a writable leaf. Writable user pages are NX and executable user code is read-only. The experimental `.sos` v1 loader validates a bounded 64-byte header, x86-64/ABI identifiers, reserved fields, file ranges, segment overlap, entry bounds, and stack limits before mapping. It loads text as read-only/executable, read-only data as read-only/NX, and data/BSS/stack as writable/NX; newly allocated pages are zero-filled. The parser is covered by host boundary tests and the QEMU path exercises successful loading and execution. The FileSystem service can load disk-backed `.sos` images, but the loader does not yet include a cryptographic integrity/signature check, relocation, PIE, or fuzzing, so it is not a trust boundary for arbitrary downloaded executables. The preemptive scheduler switches CR3 and TSS.RSP0 between process tasks, each of which has a PMM-backed guarded kernel stack. The QEMU test checks a receiver's failed access to a sender-private page and verifies that the fault is contained. This is still a narrow prototype, not a complete security boundary: user mappings are confined to one PDPT slot, physical and page-table frames are below the 512 GiB direct-map ceiling, TLB invalidation is local, and SMP shootdown/cross-CPU synchronization are absent. The bootstrap identity map is supervisor-only, writable, and NX outside the kernel's protected sections.

## 4. Sandboxing and permissions

Applications receive only the permissions declared and granted by the user or system policy. The package manifest is a request, not an authorization. The security service evaluates it and issues restricted capabilities.

The package manager must not silently grant elevated access merely because a package is signed. Signatures establish publisher/integrity properties; they do not prove that software is safe.

## 4.1 Kernel-enforced process identity and filesystem authorization

The kernel stores a kernel-owned identity on each process: user ID, group ID, role, and a bounded permission bitmask. In the current no-login development build, Init assigns a temporary built-in system identity with broad development permissions to the Window Manager and desktop applications; child processes inherit their parent's identity. Only Init can assign a direct child's identity. This identity is intentionally privileged and is not an authenticated user account or a production security boundary.

The Ring 3 FileSystem service obtains sender PIDs from the kernel's authenticated IPC receive path. It checks permissions for each request, binds every open handle to its owning PID, and rechecks operation permissions on every read/write. Raw storage, input, and display capability delegation remains supervisor-only. There is no account verifier database, account-management path, per-user filesystem namespace, or user login in this branch.

This is a process-capability boundary, not a multi-user security model: there are no per-file ACLs, authenticated user accounts, policy editor, multi-user process namespaces, or cryptographic executable signatures. File-system path normalization and FAT32 semantics still require adversarial review.

## 4.2 Temporary system identity and boot trust

The current development build has no graphical login, password verifier, account database, account provisioner, session lock, or logout flow. Init assigns a temporary built-in system identity so the Window Manager and desktop applications can start immediately. That identity is privileged, is not backed by user authentication, and must not be treated as a security boundary between people or untrusted workloads. The OS is not production-ready for multi-user or hostile workloads.

The kernel's entropy interface and hardware random-source checks may be useful to future security features, but they do not provide authentication in this build. A future login implementation must be designed and reviewed as a separate milestone after the desktop and core OS feature set is complete.

## 5. Drivers and services

Drivers and high-level services should run in user space where feasible. A driver receives capabilities only for its assigned device resources, interrupts, and IPC endpoints. The current PS/2 input prototype keeps only the IRQ1/data-port bridge in the kernel; raw scancode reads are exposed through a parent-delegated InputRead capability, and decoding/event publication happen in the Ring 3 Input service. Console receives only the key-event endpoint, not raw keyboard authority. Init also revokes the one-shot service-manager endpoint grant immediately after each successful Hello handshake. Device assignment and DMA isolation require IOMMU support where hardware provides it; without it, the security guarantees must be reduced and documented.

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


## Current implementation boundary

The prototype now has concurrent Ring 3 processes, separate page-table roots, ProcessSpawn/WaitProcess/ReapProcess, blocking and timed IPC send/receive, capability-authorized cancellation, attenuated endpoint-right transfer, endpoint close/revocation, and user-fault containment. It remains single-CPU with growable resource tables, a buddy arena selected from available aligned physical memory (up to 1 GiB, with a 4 MiB minimum fallback), and an in-page-metadata slab heap with seven 32–2048-byte size classes; larger requests use page-granular buddy blocks. There is no demand paging, COW, per-process memory/CPU quota, or general object-capability service. A narrow shared-memory API uses owner-created objects, explicit recipient grants, target-side mapping, and owner revocation; it is not a general capability-object framework. Native `.sos` v1 loading is an experimental fixed-layout x86-64 path with fixed virtual regions; the Ring 3 FileSystem service can load disk-backed images. Relocation, cryptographic signature verification, and PIE remain unimplemented. Endpoint grants are limited to 64 per process; the global grant table grows dynamically from an initial capacity of 16 records. Input is a narrow PS/2 plus UHCI USB HID boot-keyboard/mouse prototype. USB enumeration, DMA descriptors, and report polling are kernel-owned and fixed-capacity; only delegated Input service processes can read normalized keyboard or mouse reports. EHCI/xHCI, hot-plug, arbitrary HID report descriptors, generic device isolation, and a production USB security model are not implemented. Hub traversal is fixed-capacity (eight ports per hub, one nested hub level) and does not monitor hot-plug or isolate individual devices.

Do not use this prototype for untrusted workloads; rights semantics, process supervision, identity changes, shared-memory revocation, FAT32 replacement failure paths, and timeout/cancellation races still need adversarial review.

### Authentication is intentionally absent

No account database or password verifier is shipped in the current branch. The temporary built-in system identity is privileged and must not be represented as authenticated user separation. A future login subsystem requires a separate threat model, protected boot trust root, credential storage design, and security review.
