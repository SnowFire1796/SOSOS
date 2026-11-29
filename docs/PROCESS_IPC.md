# User Processes, Syscalls, and IPC — x86-64 prototype

## Implemented path

The current BIOS prototype now contains a first end-to-end user-mode path:

1. A fixed-capacity Address Space Manager creates a fresh PML4 root and PDPT for each address space.
2. Each root shares the kernel's supervisor-only low-canonical mapping and owns separate user page-table branches.
3. User code, data, stack, and optional private pages are allocated as 4 KiB frames below the current 1 GiB direct-map ceiling.
4. User pages are mapped with U/S set at every user page-table level. Kernel text/data leaves remain supervisor-only. Writable user pages are NX; executable user code is read-only.
5. The TSS RSP0 is changed to an aligned kernel stack pointer before IRETQ enters CPL3.
6. A DPL3 IDT gate at vector 0x80 dispatches Exit, Yield, ConsoleWrite, IpcSend, and IpcReceive.
7. Copy-in/copy-out walks the process page tables, checks Present/User at every level, and requires writable leaf permissions for copy-out.
8. IPC endpoints have generation-tagged handles, a bounded queue, kernel-assigned sender IDs, and per-process Send/Receive grants.
9. The QEMU boot test executes two different user address spaces: sender A sends five bytes; receiver B first attempts to read a page mapped only in A, receives a recoverable user-mode non-present page fault, then receives the message and exits.

## Isolation model in this increment

The current address-space implementation is intentionally narrow:

- PML4 slot 0 only; current user mapping range is restricted to PDPT indices 1..511 (1 GiB..512 GiB).
- Kernel mappings are shared from the bootstrap PDPT and remain supervisor-only at leaf/intermediate mappings. User mappings are allocated in separate PDPT branches.
- Physical frames and page-table frames are allocated below 1 GiB because the current kernel uses identity mapping as its direct-map access method.
- Address spaces have fixed capacities and own the mapped user frames and page-table pages they allocate.
- TLB invalidation is local and performed on active leaf protection changes. No SMP or remote shootdown exists.

## IPC model in this increment

- Endpoint handles include a generation field and slot index.
- A fixed grant table associates an endpoint with a process ID and a rights bitmask.
- The syscall dispatcher overwrites the sender field with the current kernel-tracked process ID.
- Payloads are limited to 64 bytes; each endpoint has a fixed queue of eight messages.
- Unauthorized Send and Receive attempts are rejected.
- Queue operations are non-blocking; a full queue or empty queue returns failure.

## Explicitly not complete

This is an end-to-end prototype, not 100% of the planned process/IPC subsystem. Remaining work includes:

- General process image loading, ELF/.sos executable support, arguments, environment, and dynamic linking.
- Process/thread relationship model, concurrent user scheduling, preemption between independent user processes, wait/exit/reap semantics, and robust resource cleanup.
- Per-process kernel stacks with guard pages and scheduler-integrated RSP0 for user threads.
- Address-space destruction under concurrency, mapping metadata ownership for arbitrary shared pages, demand paging, copy-on-write, and memory quotas.
- Complete syscall validation, ABI error model, syscall tracing, and a dedicated syscall entry stack.
- Capability object lifecycle, close/revoke/delegate/transfer semantics, endpoint ownership, blocking send/receive, wait queues, cancellation, timeouts, backpressure policy, and denial-of-service quotas.
- IPC fuzzing, hostile-input testing, fault-injection, SMP-safe synchronization, and security review.
- User-mode fault isolation and process termination/recovery rather than kernel panic for all unexpected faults.

## QEMU acceptance test

The boot serial test requires markers for:
- Address-space manager initialization.
- Creation of distinct address spaces with distinct code frames.
- Ring 3 sender invoking IpcSend and Exit.
- Ring 3 receiver faulting on the sender-only private page, recovering, then invoking IpcReceive and Exit.
- Kernel verification that the received bytes match the sender payload and unauthorized endpoint rights are denied.

A successful QEMU run demonstrates this narrow end-to-end path only; it does not imply completion of the remaining items above.

## Scheduler and memory-management v2 implementation boundary

User processes are represented by context-bearing scheduler tasks. Timer preemption restores the selected process address space and TSS.RSP0; each user-entry trampoline stores its kernel return context on that task's guarded stack instead of global singleton storage. Process roots share supervisor-only kernel page-table branches while reserving PDPT slot 1 for private user mappings. IPC supports bounded receiver wait registration, wakeup on send, endpoint close, per-process grant revocation, and grant/waiter cleanup on process destruction. The PMM adds aligned contiguous-page allocation and all-or-nothing contiguous free validation.

This remains a single-CPU prototype: synchronization is interrupt-masked, not SMP-safe. The PMM remains bitmap-based (not a buddy allocator or general heap). Blocking receive is implemented; blocking send, timeout, cancellation, capability delegation, shared-memory transfer, demand paging, and COW remain future work.

## Fault containment and adversarial acceptance

A synchronous exception raised while executing CPL3 code is converted into a process exit (exit status -14) instead of immediately panicking the kernel. The narrowly scoped private-page isolation probe remains recoverable and resumes after the expected instruction. The QEMU scenario includes a deliberately injected UD2 invalid-opcode fault and requires the faulting process to exit while the kernel and remaining scheduler continue.

Host tests exercise malformed message lengths, full/empty queue behavior, null receive destinations, contiguous-run alignment, impossible ranges, and deterministic hostile bounds sweeps. The QEMU test additionally checks receiver blocking/wakeup, unauthorized access, grant revocation, endpoint closure, stale-handle rejection, and endpoint-generation reuse.

This fault policy currently covers synchronous CPU exceptions routed through the common exception entry on a single CPU. It is not a complete fault-recovery framework: NMI, double fault, and machine check remain fatal; kernel-mode faults remain fatal; asynchronous device errors and nested-fault recovery are not implemented.
