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
- An initial page-granular kernel heap is backed by buddy blocks. It is not a slab allocator, does not grow the arena, and is not yet a general small-object allocator.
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

Changes on this branch are not validated until CI passes. Do not claim SMP safety, production readiness, or complete capability security.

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

Host coverage now explicitly checks maximum-order arena alignment and 16-byte heap allocation alignment. CI on the final branch head remains the required validation gate; a previous run caught a compile error in the heap pointer-hardening patch, which was corrected before the next run.

The remaining high-priority review work is broader adversarial testing of IPC timeout/cancellation races, queue exhaustion and receiver disappearance, plus sanitizer-backed host tests. The current single-core/fixed-capacity limitations remain unchanged.
