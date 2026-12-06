# SOSOS Security Audit — 2026-11-29

**Scope:** Review of main at 38705af682d9e501ed64b62a1847146064966aaf, followed by targeted single-CPU synchronization hardening on this branch. This is an engineering review, not a formal security certification.

## Executive result

SOSOS is an experimental single-core x86-64 microkernel prototype. It has real Ring 3 execution, per-process page-table roots, scheduled process contexts, guarded kernel stacks, and bounded IPC. It is not ready for hostile multi-user workloads, SMP, or production security claims.

## Findings

| Priority | Area | Finding | Disposition |
|---|---|---|---|
| High | PMM | Single-page allocation/free touched shared bitmaps and counters without preserving interrupt state. | Added interrupt-state-preserving guards to single-page allocate/free. CI validation required. |
| High | IPC | Endpoint queues, waiters, endpoint slots, and grants relied implicitly on syscall interrupt-gate context for serialization. | Added interrupt-state-preserving guards to all public IPC operations. This only protects one CPU. |
| High | Process lifecycle | Exited processes could retain IPC grants/waiter references until explicit destruction. | Added IPC cleanup at successful process-return boundary. |
| Medium | Capability model | Initial grants were kernel-managed and lacked transfer. | Added attenuating endpoint-right transfer and a Cancel right; general object handles and user grant administration remain open. |
| Medium | Resource exhaustion | Process/address-space/mapping/endpoint/grant/waiter capacities are fixed; no quotas exist. | Documented as a hard limitation. |
| Medium | Process lifecycle ABI | No user-visible process creation/wait/reap path existed. | Added bounded ProcessSpawn, parent-checked WaitProcess, and ReapProcess. Arguments, ELF loading, and supervision services remain open. |
| Medium | IPC semantics | Blocking send, timed waits, and cancellation were absent. | Added blocking send, PIT-timed send/receive, and Cancel-capability-gated waiter cancellation. Queue capacities remain fixed. |
| High | SMP | Interrupt masking is not an SMP lock; TLB invalidation is local. | Explicitly single-core only. |

## Current hard limits

- Process table: four slots; address-space table: eight slots; per-space mapping records: 64.
- Endpoint table: four slots; grant table: eight slots and at most three grants per process; sender and receiver waiters: four each per endpoint.
- IPC payload: 64 bytes; mailbox capacity: eight messages.
- Physical allocator: 4 GiB bitmap PMM plus a 4 MiB buddy-managed arena below 1 GiB. Page-table and kernel-stack single-page allocations use the buddy arena.
- The kernel heap has seven bounded slab classes (32–2048 bytes) backed by buddy pages, with a 64-page slab metadata limit; larger requests use page-granular buddy blocks. The arena does not grow dynamically.
- No demand paging, COW, shared-memory API, or per-process memory/CPU quotas. The per-process endpoint-grant quota is three; other process, address-space, heap, endpoint, waiter, and queue capacities are fixed limits.
- No ELF64 or native .sos loader. Process creation still accepts a small in-memory test image.
- Synchronous CPL3 faults are contained in the tested single-thread-per-process path. Kernel faults, NMI, double fault, and machine check remain fatal.

## Required release gates

1. SMP-safe locks and TLB shootdown, or an explicit single-core-only product target.
2. Complete capability object ownership, user-managed grants, object handles, and revocation semantics.
3. Extend process lifecycle with arguments/environment, executable loading, and supervision.
4. Memory, CPU, endpoint, and handle quotas.
5. Extend IPC testing with timed-send, timeout-race, cancellation-race, and adversarial queue exhaustion cases.
6. Sanitizer-enabled host tests and fuzzing for parsers.
7. Formal review of syscall entry, interrupt nesting, user-copy, and address-space lifetime rules.

The final PR head at this audit snapshot is validated by the successful GitHub Actions run recorded below for the BIOS x86-64 path only. This does not validate SMP safety, UEFI, real hardware, production readiness, or complete capability security.

## Follow-up implementation audit — 2026-11-30

The deeper review of the integrated Memory Manager v3 and Process/IPC branch found and corrected additional correctness issues:

| Priority | Area | Finding | Correction |
|---|---|---|---|
| High | Buddy allocator | A 4 MiB arena aligned to only 1 MiB could not form an absolute-address order-10 buddy block. | Align the arena to 1024 pages (4 MiB), and reject allocator regions whose base violates the declared maximum-order alignment. |
| Medium | Kernel heap | The original header size returned only 8-byte-aligned user pointers, and release validation used pointer subtraction across unrelated objects. | Make the header 16-byte aligned (32 bytes) and validate addresses using checked integer arithmetic. |
| Medium | Timer | PIT ticks were atomically incremented but read through a non-atomic access. | Use an atomic relaxed load for tick reads. |
| High | Process lifecycle | A timer interrupt could preempt between marking a scheduler task terminated and setting the process's finished flag, allowing the scheduler to reclaim its stack before lifecycle notification completed. | Make thread termination, process-finished publication, and waiter wakeup one interrupt-disabled transition. WaitProcess now waits for that finalization point. |
| Medium | Process identity | Process IDs could collide after 32-bit wrap, and children could retain a destroyed parent's PID. | Allocate IDs only when unused; reparent surviving children to kernel PID 0 when their parent is destroyed. |
| Medium | Acceptance diagnostics | A successful concurrent-process test emitted a misleading FAIL marker, while the serial checker did not reject FAIL markers. | Remove the false marker and make any kernel FAIL marker fail QEMU acceptance. |

Host coverage now explicitly checks maximum-order arena alignment, non-overlapping allocator metadata, slab metadata exhaustion/fallback, and 16-byte heap allocation alignment. Intermediate CI runs also caught and drove fixes for a stale heap-header identifier, an unused helper parameter, an unused generated-image size, and compiler-emitted hosted memset references in freestanding tests.

The follow-up allocator work adds seven fixed slab size classes, page sharing/reclamation, and large-allocation fallback. The remaining high-priority review work is broader adversarial testing of IPC timeout/cancellation races, queue exhaustion and receiver disappearance, plus sanitizer-backed host tests. The current single-core/fixed-capacity limitations remain unchanged.


## Slab allocator follow-up — 2026-11-30

A bounded small-object layer is now implemented on top of the buddy arena. The heap provides 32, 64, 128, 256, 512, 1024, and 2048-byte classes; each slab page has a validated page header and allocation bitmap, and a fully empty slab is returned to the buddy allocator. The heap tracks up to 64 slab pages without allocating metadata recursively. Requests above 2048 bytes retain page-granular buddy allocation and ownership-header validation. Host tests cover 130 small allocations across multiple slabs, all size classes, 16-byte alignment, invalid interior frees, double frees, and empty-slab reclamation. Dynamic arena growth and per-process quotas remain unimplemented.


## Final validation — 2026-11-30

- Final branch head at this audit snapshot: `bcce51fc9b3fca4aa26dfa247916e277f22d73b3`.
- GitHub Actions workflow run `#390` (run ID `46349093127`) completed successfully for that head.
- BIOS disk-image build: passed.
- Static image and host unit tests: passed.
- QEMU BIOS boot and serial acceptance: passed. Required markers covered buddy/heap and live slab allocation/accounting, address-space ownership/reclamation, concurrent Ring 3 processes, ProcessSpawn/WaitProcess/ReapProcess, orphan reparenting, blocking IPC, timed send and receive, capability attenuation/cancellation, and user-fault containment.
- The serial checker rejects any `SOSOS: FAIL` marker; the final run observed all required pass markers.
- PR #16 remains open and unmerged. The workflow validates the BIOS x86-64 path only; it does not validate UEFI, SMP, real hardware, or the explicitly listed unimplemented features.


## Documentation consistency review — 2026-11-30

- Updated the README syscall inventory to match the 12 syscall numbers in `user_abi.hpp` and the detailed `docs/USER_ABI.md` contract.
- Replaced the stale pre-CI validation warning with a precise statement that the recorded successful workflow covers only the BIOS x86-64 path.
- Updated the final-validation commit and workflow references to the branch head and run verified at this review snapshot. Future commits must update this record rather than treating it as validation of later code.


## M21 follow-up — 2026-12-05

The later M21 branch adds Ring 3 Display/Input/Font services, native SOS image loading, persistent accounts, and shared memory. The older capacity figures and syscall inventory above describe the 2026-11-29 snapshot and must not be read as current values.

### New controls reviewed

- Shared-memory pin/unpin records active readers by process ID. Owner revocation is rejected while any pin remains. Process exit cleanup drops that process's pins and grants; owner cleanup retries revocation if another process still holds a pin.
- QEMU acceptance exercises a child pin, denied owner revocation while pinned, child unpin/exit, and successful owner revocation afterward.
- Account password verification uses Argon2id with bounded caller-owned scratch memory. The persistent account database checksum is only accidental-corruption detection, not cryptographic authenticity. This remains a **High release blocker** for a physical-attacker threat model: offline modification of account roles/permissions followed by checksum recomputation is not prevented. Do not claim tamper-resistant account storage until a hardware-backed or otherwise independently protected root of trust (for example, verified boot plus a protected signing/MAC key) exists.
- Session locking now suspends account-owned scheduler tasks and preserves blocked/wakeup state. The supervisor-only session controller remains runnable to present the lock screen.
- The Font Service's shared glyph cache is mapped read-only by Display and pinned around each glyph read. Release messages return cache slots to the bounded allocator; a bounded owner-PID lease table is also swept for dead clients using a least-privilege ViewProcesses identity, and all outstanding references for an exited owner are reclaimed. Host tests cover atomic owner-wide release and QEMU verifies the Font Service's liveness permission.
- Login throttling uses bounded exponential scheduler-yield penalties tracked independently per account; unknown usernames share a bucket. This is in-memory and scheduling-based, not a persistent wall-clock lockout.

### Remaining release blockers

The project remains single-core and fixed-capacity. It has no SMP locks/TLB shootdown, memory/CPU quotas, signed executable chain, Secure Boot, robust FAT32 power-loss transactions, persistent/time-based login lockout policy, account recovery/reset, full Unicode UAX #9 data/conformance, full OpenType Arabic shaping, a general-purpose Unicode font stack, or screen-reader integration. Shared-memory pins protect lifetime but are not a general-purpose lock for mutable shared buffers. A formal security certification is not claimed.


## Root-cause and integration follow-up — 2026-12-06

A repository-wide integration review of the M21 code found that the first dynamic desktop-client failure was not an isolated Display protocol defect. Two lifecycle/scheduling contracts were incomplete:

- **Child capability handoff race (High):** ProcessSpawnSos made a child runnable before Init had transferred its IPC endpoints and supervisor-controlled resource capabilities. The new ProcessSpawnSosSuspended/ProcessResume pair keeps the child non-runnable through capability installation. Services, the dynamic desktop client, and the shared-memory capability test now use this ordering.
- **Child lifecycle cleanup:** Init now uses the parent-only ProcessTerminate syscall to terminate and reap failed or stuck services and desktop clients on every startup failure path. Parent exit reparents live children, terminates children that were never launched or are session-suspended, and schedules orphan cleanup through the kernel reaper; QEMU exercises both suspended and running child termination plus a launch-suspended orphan.
- **Yield semantics (High):** the Yield syscall previously returned success without scheduling another task. Polling IPC clients could exhaust their retry loops before a woken service received CPU time; heavy QEMU interrupt tracing only changed timing and masked the race. Yield now saves the current interrupt frame and performs a cooperative scheduler handoff without advancing PIT timeout ticks. The dynamic desktop attach/registration path is covered by the QMP integration test.

The same review found test/tooling issues and corrected them:

- Routine QEMU acceptance previously recorded every interrupt, producing a 1.38 GiB raw debug log in one successful run. Normal mode now records only guest errors and CPU resets; full interrupt tracing is opt-in via `QEMU_DEBUG=1`. The QEMU watchdog and initial boot wait were extended for slower TCG hosts.
- The ELF-to-`.sos` packer previously expanded virtual-address gaps before applying segment-size limits. A hostile ELF could therefore cause unbounded host-memory allocation. Section ranges, 64-bit address overflow, section-name encoding/type, and per-segment output bounds are now validated before allocation, with regression tests.
- The FAT32 image builder now rejects non-ASCII and case-folded duplicate 8.3 names, bounds image geometry to the supported image size, uses integer-only FAT sizing, and accepts the final valid cluster at the volume boundary. Regression tests cover the new input checks.

### Validation at this review snapshot

- GitHub Actions run `47640426514` completed successfully for commit `6ec76f8cde24e568bc0fd8bb3645b84c64400dbb`.
- Static image checks and 14 Python unit tests passed.
- QEMU TCG BIOS boot, USB HID keyboard input, USB mouse motion/click focus, dynamic Ring 3 keyboard delivery, desktop detach, shared-memory revocation, suspended/running child termination, launch-suspended orphan cleanup, and child reaping passed.
- QEMU framebuffer screenshot validation passed at 800×600.
- Normal `qemu-debug.log` size was 2.7 KiB rather than the previous 1.38 GiB.

This validates the CI QEMU configuration, not the user's local hardware, UEFI, SMP, or production security. Account-database authenticity, secure boot/signature trust, login throttling, and power-loss-safe FAT32 transactions remain explicit release blockers; they cannot be honestly marked complete without a protected trust anchor, policy design, and crash-consistency work.
