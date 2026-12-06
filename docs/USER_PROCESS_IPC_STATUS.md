# User Process and IPC implementation status

**Current status:** Experimental x86-64 end-to-end process and IPC path, validated by the BIOS/QEMU CI acceptance suite. This is not a production-ready or fully general process subsystem.

## Implemented and exercised

- Separate PML4 roots and supervisor-only shared kernel mappings.
- Private user mappings in the supported 64–65 GiB virtual window.
- W^X user-page policy, user-copy validation, and explicit address-space unmap/page-table reclamation.
- Process-owned code, data, stack, and optional private page frames.
- CR3/TSS.RSP0 switching between preemptively scheduled Ring 3 processes.
- Per-task guarded kernel stacks; process-spawn stack allocation occurs through the shared kernel root and synchronizes kernel mappings into process roots.
- User syscalls: Exit, Yield, ConsoleWrite, IpcSend, IpcReceive, WaitProcess, IpcTransfer, ReapProcess, ProcessSpawn, ProcessSpawnSos, ProcessSpawnSosSuspended, ProcessResume, IpcSendTimed, IpcReceiveTimed, and IpcCancel.
- Parent-checked child wait/reap and bounded user-image ProcessSpawn (maximum one 4 KiB page).
- Generation-tagged process and endpoint handles.
- Atomic capability handoff for services and dynamic applications: launch-suspended child creation, parent-side endpoint/resource delegation, and parent-authorized resume.
- IPC Send/Receive/Transfer/Cancel rights, attenuating endpoint-right delegation, revocation, endpoint close, and process-exit cleanup.
- Blocking send and receive with scheduler wait/wakeup.
- PIT-tick timed send/receive, returning -4 on timeout.
- Cancel-capability-gated waiter cancellation, returning -5 to the cancelled task.
- Bounded 64-byte messages, eight-entry queues, four sender and four receiver waiters per endpoint.
- QEMU acceptance for concurrent process scheduling, blocking-send backpressure, parent/child spawn-wait-reap, orphan reparenting, capability attenuation, cancellation, timed send/receive, endpoint lifecycle, dynamic endpoint/grant-table growth and cleanup, native `.sos` execution, and user-fault containment.

## Current architectural limits

- x86-64 BIOS only; no UEFI or other CPU architecture.
- User mappings are limited to 64–65 GiB; physical/page-table frames are managed below the 512 GiB bootstrap direct-map ceiling.
- Process and address-space tables grow dynamically from initial capacities of four and eight. Per-address-space mapping records also grow dynamically. The scheduler task table grows from 16 initial slots and is bounded by the 16,384 guarded kernel-stack virtual slots.
- IPC endpoint and grant tables grow dynamically from initial capacities of eight and 16. The deliberate per-process grant quota is 64; sender and receiver waiters remain four each per endpoint; mailboxes retain eight messages.
- ProcessSpawn accepts a bounded raw in-memory image. ProcessSpawnSos validates and loads the fixed-layout native `.sos` v1 format with W^X segments and an argv/envp/auxv initial stack. ELF loading, relocations, PIE, shared libraries, and dynamic linking remain unimplemented.
- Initial endpoint creation and grant administration remain kernel-managed; there is no general object-capability table or user grant-creation API.
- The PMM selects the largest available power-of-two aligned buddy arena up to 1 GiB, with a 4 MiB minimum fallback. Buddy state storage scales with arena size. The kernel heap uses in-page slab metadata for seven 32–2048-byte classes plus page-granular large allocations; it has no fixed slab-descriptor table.
- No per-process memory/CPU quotas, demand paging, COW, or general resource-accounting policy. A bounded owner-scoped shared-memory capability API is implemented for explicit recipient mappings and the Ring 3 Display Service; it is not a generic shared-memory message transport.
- Single CPU only. Local interrupt masking is not SMP-safe; no remote TLB shootdown or APIC/SMP scheduler.
- Kernel faults, NMI, double fault, and machine check remain fatal. Only the tested synchronous CPL3 fault path is contained.

## Remaining work

1. ELF64 loading, relocations/PIE, shared libraries, and dynamic linking; the fixed-layout native `.sos` v1 loader and initial arguments/environment are implemented.
2. General capability object handles, endpoint ownership, and user-space grant management.
3. Per-process memory/CPU quotas, demand paging, COW, and general-purpose shared-memory transport beyond the current owner-scoped capability API.
4. General-purpose shared-memory channels, per-process resource accounting, and stronger backpressure/denial-of-service policy.
5. SMP-safe locks, per-CPU entry stacks, and remote TLB shootdown.
6. Broader fuzzing, sanitizer-backed host tests, and formal security review.

Passing QEMU acceptance proves these tested paths only; it does not mean the planned process and IPC subsystems are complete.
