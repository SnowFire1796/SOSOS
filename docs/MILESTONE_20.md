# Milestone 20 — SOSOS System Defragmentation

**Status:** Merged to `main` via PR #21; merge commit `e5480c49b8ec1c875951cf0f3d664e114fb642bd`  
**Base:** Milestone 19, commit `f968c95fbcfe9e4c8e408f084d6c020007f09795`  
**Original working branch:** `milestone-20-system-defragmentation` (merged)

## Mission

Complete and integrate the subsystems whose implementation has already started in SOSOS. Remove accidental coupling, incomplete prototype behavior, unsafe resource handling, and arbitrary capacity ceilings where the current architecture can support a robust replacement. Preserve stable behavior and the existing public contracts unless a documented migration is necessary.

This milestone is an internal completion and integration pass. It is not a feature-expansion milestone.

## Hard scope boundary

A subsystem whose development has not started before M20 is **out of scope**. M20 must not create its first implementation, add scaffolding that effectively starts it, or pull it forward merely because another subsystem could eventually use it.

The following are explicitly excluded from M20:
- UEFI boot path (the existing BIOS boot path may be hardened; UEFI itself remains untouched).
- APIC, SMP, multicore scheduling, and inter-processor coordination.
- Networking of any kind: Ethernet, IP, TCP/UDP, DNS, DHCP, sockets, Wi-Fi, or Bluetooth.
- Graphics/display services, compositor, window manager, desktop shell, and GUI applications.
- New filesystem families or compatibility layers: ext4, NTFS, POSIX/Linux ABI, ELF loading, DEB, DOS, PE/Win32, and Windows compatibility.
- Installer, recovery environment, update framework, release signing, and hardware-compatibility expansion.

A future dependency may receive a documented interface boundary only when necessary to prevent today's implementation from blocking it. No future-phase implementation is permitted under that exception.

## In-scope inventory

Only code that already exists on the M19 base may be completed or refactored:
1. BIOS boot and boot-information handoff.
2. Physical memory management, page-table management, kernel heap, buddy allocator, and kernel stacks.
3. Interrupt/exception handling and the existing PIT timer path.
4. Kernel threads, round-robin scheduling, process lifecycle, address spaces, user-memory access, and syscall dispatch.
5. Existing IPC endpoints, grants, wait queues, timeout/cancellation, and capability checks.
6. Existing user-space service startup/supervision and service protocols.
7. Existing block-device and ATA PIO path.
8. Existing FAT32 and RAMFS implementations, VFS mount/file-handle routing, and filesystem service.
9. Existing PS/2 and UHCI USB 1.1 HID input path and the Ring 3 input service.
10. Existing native `.sos` v1 image validation/loading/build tooling, user runtime, init, console, and shell.
11. Existing build, static tests, QEMU acceptance tests, and technical documentation.

This inventory does not imply that every subsystem must be rewritten. A stable subsystem should remain unchanged unless an integration defect, correctness issue, or regression is demonstrated.

## Required engineering rules

- Audit implementation and call sites before changing a limit or contract.
- Distinguish intentional hardware/architecture constraints from accidental prototype ceilings.
- Prefer resource-backed or dynamically sized structures over fixed global slot ceilings when doing so is safe within the current kernel architecture.
- Do not claim unlimited capacity. Every resource must have a defined representational limit, allocation-failure behavior, and cleanup path.
- Preserve generation-based handle safety and validate ownership before releasing resources.
- Make partial initialization transactional: on failure, release every resource already acquired.
- Ensure failure paths do not leak pages, handles, grants, waiters, filesystem clusters, or device state.
- Keep writable user memory non-executable and preserve W^X.
- Validate all untrusted sizes, offsets, ranges, and arithmetic before accessing memory or devices.
- Avoid introducing heap allocation into interrupt-sensitive paths unless the allocator and locking model explicitly support it.
- Do not implement SMP assumptions in a single-core milestone. Keep synchronization contracts explicit and current single-core semantics correct.
- Keep BIOS/QEMU boot and existing M18/M19 behavior working.

## Completion criteria

M20 is complete only when:
1. Every in-scope subsystem has an implementation audit and a documented disposition: complete, corrected, or deliberately bounded with a technical reason.
2. Current-scope prototypes are completed to their declared contract; future-phase features remain unimplemented.
3. Artificial limits selected for removal have been replaced without introducing hidden limits elsewhere.
4. Resource ownership, lifecycle, error propagation, and exhaustion behavior are explicit and tested.
5. Unit tests cover boundary conditions, invalid input, exhaustion, reuse, and cleanup.
6. Integration and QEMU acceptance tests cover the existing boot-to-user-services path, including storage, input, and shell behavior.
7. Existing M19 behavior remains regression-free.
8. README, architecture, security, roadmap, and milestone documentation agree with the code.
9. CI passes on the final M20 branch head.

## Execution sequence

1. Establish a source-based subsystem inventory and baseline test status.
2. Fix foundational memory-management invariants before changing dependent process/address-space limits.
3. Complete process, thread, IPC, and capability lifecycle using the memory/resource primitives established above.
4. Audit and harden storage, VFS, FAT32, RAMFS, ATA, and filesystem-service error paths.
5. Audit and harden the existing input path and user-space service integration without adding new controller families or input classes.
6. Audit the native `.sos` v1 loader/tooling and existing user runtime; retain the v1 format and do not add ELF/dynamic linking.
7. Run full static and QEMU regression coverage, then reconcile documentation.

The order may be adjusted only when source-level dependencies require it. Each change must remain independently buildable and testable.

## M20 implementation audit and dispositions

The implementation pass now covers the following existing subsystems. This inventory records the current design bounds rather than claiming unlimited capacity.

| Existing subsystem | M20 disposition |
|---|---|
| BIOS boot / E820 | Hardened handoff validation; E820 map accepts up to 256 records. BIOS-only boot remains intentional; UEFI was not started. |
| Bootstrap paging / VMM | Expanded the existing identity/direct map to 512 GiB; retained 2 MiB bootstrap leaves and dynamic 4 KiB page-table operations, NX, W^X, and local TLB invalidation. |
| PMM / buddy / kernel heap | PMM bitmap covers 512 GiB. Buddy arena selects the largest available power-of-two aligned contiguous range up to 1 GiB, with a 4 MiB minimum fallback; state storage scales with arena size. Slab metadata is in-page, removing the separate fixed slab-descriptor ceiling. A single contiguous buddy arena remains a documented limitation. |
| Kernel stacks / scheduler | Task table grows from 16 initial slots; 16,384 slots are the architectural ceiling imposed by the reserved guarded stack virtual window. Generation handles and deferred stack reclamation are retained. |
| Process / address spaces | Process, address-space, and per-space mapping tables grow dynamically. User mappings remain in the existing 64–65 GiB window; physical/page-table allocations remain below the 512 GiB direct-map ceiling. |
| IPC / capabilities | Endpoint and grant tables grow dynamically from 8 and 16 initial records. Deliberate policy bounds remain: four grants per process, four sender and receiver waiters per endpoint, and eight 64-byte mailbox messages. |
| FAT32 / VFS | Existing FAT32 path supports arbitrary-offset multi-sector writes by building a replacement chain; zero-length offset writes are no-ops. VFS validates paths and caller buffers. FAT32 remains 8.3-only and has no journal or power-loss recovery. |
| PS/2 / UHCI HID | Existing PS/2 and UHCI USB 1.1 keyboard/mouse path retained and regression-tested. No new controller family, HID class, or hot-plug support was started. |
| Native `.sos` v1 / services | Existing fixed-layout loader, Ring 3 services, init, console, shell, and FileSystem path hardened; no ELF, relocation, dynamic linking, or package manager was added. |
| Build / tests / documentation | Added growth, boundary, cleanup, and zero-length-write coverage; reconciled architecture, boot, process/IPC, ABI, security, roadmap, and development documentation. |

The most recent verified QEMU run before the final documentation-only commits reached `SOSOS: BOOT TEST COMPLETE`, enumerated both QEMU USB HID devices, started Ring 3 services, exercised the shell, and forwarded a USB mouse report. M20 remains complete only while both push and pull-request CI checks are green on the latest branch head; any subsequent code change must pass the same gate again.

## Change control

M20 was merged to `main` through PR #21 after review and successful branch-head CI. The post-merge audit identified follow-up integrity defects; these are tracked separately in `docs/MILESTONE_20_1.md` and are not retroactively described as part of the original M20 merge. The original scope exclusions remain in force.


## Final acceptance checklist

- [x] Scheduler task-table growth retains generation-tagged handles and the 16,384-slot virtual-window bound.
- [x] Kernel-stack rollback and deferred reclamation preserve ownership records when unmap or PMM release fails; reclamation can retry without unmapping an already-removed page twice.
- [x] PMM bitmap metadata, buddy state, and arena allocation are bounded by the reported E820 map; the buddy arena falls back from the largest aligned range to the documented 4 MiB minimum.
- [x] Kernel-heap slab metadata is in-page; host tests cover class alignment, slab reclamation, double-free rejection, corrupted buddy tail metadata, fragmentation, exhaustion, and deterministic randomized allocation/free.
- [x] IPC endpoint/grant tables grow dynamically; QEMU exercises growth beyond the initial capacities and verifies cleanup. The four-grant, four-waiter-per-direction, and eight-message mailbox limits remain deliberate policy bounds.
- [x] CI builds the BIOS image, runs the complete static/unit suite, and boots the image in QEMU using `-machine pc,accel=tcg -cpu qemu64 -m 128M` with one virtual CPU and USB HID keyboard/mouse devices.
- [x] The latest branch-head CI run after the scheduler reclamation fix passed build, static/unit tests, and the QEMU acceptance test.
- [ ] Physical-machine smoke testing is not represented by CI and is not claimed by this milestone report. The 128 MiB QEMU run is the constrained-memory integration check; hardware-specific BIOS, chipset, USB, and RAM-map behavior still requires separate machine testing.
- [x] PR #21 was merged to `main`; the merge commit passed its own CI run.
- [ ] Physical-machine smoke testing remains outstanding and is not claimed by CI.

The allocator and scheduler limits are resource and architecture bounds, not guarantees that every machine can instantiate the maximum number of objects. Allocation may fail earlier when the E820 map, contiguous-range availability, or remaining buddy pages cannot satisfy a request; callers must preserve their existing state and report failure.
