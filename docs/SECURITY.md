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

The current M21 branch now stores a kernel-owned identity on each process: user ID, group ID, role, and a bounded permission bitmask. Processes created by the registered Init supervisor start with an unprivileged guest identity; child processes inherit their parent's identity. Only Init can assign a direct child's identity or update all live processes belonging to a user. ProcessSpawn/ProcessSpawnSos require LaunchApps, ProcessList requires ViewProcesses, and raw storage, input, and display capability delegation is supervisor-only.

The Ring 3 FileSystem service obtains sender PIDs from the kernel's authenticated IPC receive path. It checks read/write permissions for each request, binds every open handle to its owning PID, and rechecks both the base operation permission and any sensitive-path permission on every read/write. The account verifier database requires ManageUsers for stat/open/read/create/remove/write and cannot be replaced through ordinary file writes. Its replacement path accepts only a supervisor-granted shared-memory object, verifies the owner PID and exact page count, maps it read-only, and calls the FAT32 whole-file replacement operation.

This is a meaningful authorization boundary, not a general discretionary-access-control system: there are no per-file ACLs, groups beyond the primary group ID, policy editor, multi-session process namespaces, or cryptographic executable signatures. File-system path normalization and FAT32 semantics still require adversarial review.

## 4.2 Authentication, entropy, and session lifecycle

The FileSystem grants LaunchApps-only clients write access only to canonical descendants of the volatile `/tmp` mount. Path normalization is checked before the exception, so `..` traversal cannot turn a temporary path into a persistent or protected system path. Persistent files still require `WriteFiles`, and account/system files retain their stronger permission checks.

The graphical login path uses the vendored upstream Argon2id v1.3 implementation for actual password verification. New passwords must contain 8–128 bytes. The verifier operates on caller-owned bounded scratch memory; passwords are copied through a bounded shared-memory request, wiped in the Init copy, and the shared object is revoked after the response. A fresh installation has no built-in administrator credential: its factory database contains only a disabled guest record, and the first administrator must enroll a password through the local login screen. The enrollment gate accepts only that exact one-record factory state; it is not enabled merely because an existing administrator account is missing. A legacy account matching the old public SOSOSUSR bootstrap verifier is removed during migration rather than recreated. The graphical client supports login, standard-account creation, session lock, password unlock, and logout. Lock removes permissions from every live process with the user's UID and suspends non-session-control tasks through the scheduler; unlock restores the authenticated identity and resumes those tasks. Logout changes those processes to the reserved guest identity with zero permissions. Session state is held by Init and is not persisted across reboot.

On-device account creation obtains its 16-byte salt only through the kernel EntropyGet syscall, which checks CPUID for RDRAND, uses bounded retries and a continuous-output repetition check, and fails closed if the hardware source is unavailable. No PIT timing, timestamps, or software PRNG fallback is used. Older CPUs without RDRAND cannot create accounts on-device and must use the host-side account provisioner with the host OS CSPRNG. This does not constitute a complete entropy subsystem or a hardware-independent provisioning path. There is no password recovery, persistent failed-login lockout, MFA, or secure-boot enrollment. Failed logins receive a bounded in-memory exponential delay; it resets on reboot and is not a durable rate-limit boundary.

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

### Account database integrity limitation

The current `/ACCOUNTS.DB` trailer uses FNV-1a only to detect accidental corruption. It is not a cryptographic authenticator: an attacker able to modify the storage can alter account roles or permissions and recompute the checksum. Argon2id protects password verifiers against offline password guessing; it does not authenticate the database metadata. Until a verified-boot trust root and a signed or keyed database-authentication design with protected key material are implemented, local account-database integrity must be treated as an unresolved security release blocker. Do not describe the current checksum as tamper protection.
