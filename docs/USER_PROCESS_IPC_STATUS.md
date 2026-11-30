# User Process and IPC implementation status

**Current status:** Experimental x86-64 end-to-end process and IPC path, validated by the BIOS/QEMU CI acceptance suite. This is not a production-ready or fully general process subsystem.

## Implemented and exercised

- Separate PML4 roots and supervisor-only shared kernel mappings.
- Private user mappings in the supported 1–2 GiB virtual window.
- W^X user-page policy, user-copy validation, and explicit address-space unmap/page-table reclamation.
- Process-owned code, data, stack, and optional private page frames.
- CR3/TSS.RSP0 switching between preemptively scheduled Ring 3 processes.
- Per-task guarded kernel stacks; process-spawn stack allocation occurs through the shared kernel root and synchronizes kernel mappings into process roots.
- User syscalls: Exit, Yield, ConsoleWrite, IpcSend, IpcReceive, WaitProcess, IpcTransfer, ReapProcess, ProcessSpawn, IpcSendTimed, IpcReceiveTimed, and IpcCancel.
- Parent-checked child wait/reap and bounded user-image ProcessSpawn (maximum one 4 KiB page).
- Generation-tagged process and endpoint handles.
- IPC Send/Receive/Transfer/Cancel rights, attenuating endpoint-right delegation, revocation, endpoint close, and process-exit cleanup.
- Blocking send and receive with scheduler wait/wakeup.
- PIT-tick timed send/receive, returning -4 on timeout.
- Cancel-capability-gated waiter cancellation, returning -5 to the cancelled task.
- Bounded 64-byte messages, eight-entry queues, four sender and four receiver waiters per endpoint.
- QEMU acceptance for concurrent process scheduling, blocking-send backpressure, parent/child spawn-wait-reap, orphan reparenting, capability attenuation, cancellation, timed send/receive, endpoint lifecycle, and user-fault containment.

## Current architectural limits

- x86-64 BIOS only; no UEFI or other CPU architecture.
- User mappings are limited to 1–2 GiB; physical/page-table frames are below 1 GiB.
- Process table: 4 records; address-space table: 8 roots; scheduler: 16 threads; 64 user mapping records per address space.
- Endpoint table: 4; grant table: 8 globally and 3 per process; 4 sender and 4 receiver waiters per endpoint; 8 messages per queue.
- ProcessSpawn accepts a raw in-memory image only. No ELF/.sos loader, relocations, arguments, environment, or dynamic linker.
- Initial endpoint creation and grant administration remain kernel-managed; there is no general object-capability table or user grant-creation API.
- The 4 MiB buddy arena is fixed-size. The kernel heap has seven bounded slab classes (32–2048 bytes) plus page-granular large allocations; slab metadata is capped at 64 pages and the arena does not grow dynamically.
- No per-process memory/CPU quotas, demand paging, COW, shared-memory IPC, or general resource-accounting policy.
- Single CPU only. Local interrupt masking is not SMP-safe; no remote TLB shootdown or APIC/SMP scheduler.
- Kernel faults, NMI, double fault, and machine check remain fatal. Only the tested synchronous CPL3 fault path is contained.

## Remaining work

1. ELF64 and native .sos loaders, relocation, shared libraries, and arguments/environment.
2. General capability object handles, endpoint ownership, and user-space grant management.
3. Per-process resource quotas, dynamic buddy arenas, demand paging, and COW.
4. Shared-memory IPC and stronger backpressure/denial-of-service policy.
5. SMP-safe locks, per-CPU entry stacks, and remote TLB shootdown.
6. Broader fuzzing, sanitizer-backed host tests, and formal security review.

Passing QEMU acceptance proves these tested paths only; it does not mean the planned process and IPC subsystems are complete.
