# User Processes, Syscalls, and IPC — x86-64 prototype

**Status:** Experimental single-core implementation. The current BIOS/QEMU acceptance path exercises sequential and concurrently scheduled Ring 3 workloads. This is not a stable public ABI or a production-ready process/security subsystem.

## Implemented process and address-space path

- The Address Space Manager creates fixed-capacity per-process PML4 roots and private user page-table branches.
- Each process root shares the kernel mappings through supervisor-only entries. PML4 slot 0 / PDPT index 1 is reserved for user mappings, so the actual mapped user window is **0x40000000–0x7FFFFFFF (1–2 GiB)**. The broader range helpers in user_abi.hpp do not widen the page-table mapper.
- User code, data, stack, and the test-only private page use 4 KiB pages. User code is read-only/executable; writable user pages are NX. Copy-in/copy-out walks the selected process tables and validates Present/User at every level; copy-to-user also requires a writable leaf.
- Physical frames and page-table frames used by process spaces are allocated below 1 GiB because the kernel currently accesses them through the bootstrap identity map.
- A process task owns a two-page PMM-backed kernel stack with unmapped guard pages. The PIT-driven round-robin scheduler preempts process tasks and switches the active CR3 and TSS.RSP0 for the incoming task. Each user-entry return context is stored on that task's kernel stack rather than in a global singleton.
- Current fixed capacities are: 4 process records, 8 address spaces, 16 scheduler threads, and 64 user mapping records per address space. These are bring-up limits, not resource-management policy.

## Syscall ABI v1

The kernel enters Ring 3 with IRETQ using CS=0x2B and SS=0x33. A DPL3 IDT gate at vector 0x80 dispatches the current syscall set. The kernel preserves the interrupt frame and validates user memory through the active process address space.

| RAX | Call | Arguments / behavior |
|---:|---|---|
| 0 | Exit | RDI is the process exit code; returns the process task to the kernel |
| 1 | Yield | Returns success; it does not currently force an immediate scheduler switch |
| 2 | ConsoleWrite | RDI=user buffer, RDX=length; length is 1–128 bytes; writes to COM1 |
| 3 | IpcSend | RDI=endpoint handle, RSI=user payload, RDX=length; maximum 64 bytes; non-blocking |
| 4 | IpcReceive | RDI=endpoint handle, RSI=writable user buffer, RDX=capacity; maximum 64 bytes; may block and retry after wakeup |

RAX carries the syscall number and return value. RDI, RSI, and RDX carry the first three arguments. R10, R8, and R9 are reserved for future arguments. The current transport is INT 0x80; SYSCALL/SYSRET MSRs are not configured.

The dispatcher uses negative errors: -1 invalid arguments, -2 denied/unavailable, -3 user-memory fault, -4 timeout, and -5 cancelled. The ABI includes bounded ProcessSpawn, parent-checked WaitProcess/ReapProcess, endpoint-right transfer, timed IPC send/receive, and Cancel-capability-gated waiter cancellation. Endpoint creation/grant setup remain kernel-managed; filesystem and networking syscalls do not exist.

## IPC model and lifecycle

- Endpoint handles encode a slot and generation. Reusing a closed endpoint increments its generation, so stale handles are rejected.
- The current kernel tables hold at most 4 endpoints, 8 grants, and 4 sender and 4 receiver waiters per endpoint.
- Each endpoint has a queue of 8 messages. Each message carries a kernel-assigned sender process ID, a 32-bit message ID, a 16-bit length, 16-bit flags, and up to 64 payload bytes. User code cannot supply the sender ID.
- The syscall dispatcher checks Send/Receive rights against the current process ID obtained from kernel state. The QEMU path verifies unauthorized Send/Receive attempts are rejected.
- IpcReceive first attempts a dequeue. If the queue is empty and the caller has Receive rights, the kernel registers a bounded waiter and blocks the current task. A successful send wakes one waiter, which resumes and retries the receive syscall.
- Revoking a grant removes the authorization and wakes a process waiting on that endpoint. Closing an endpoint wakes all registered waiters, clears its grants and queue, and advances the generation. Process cleanup removes its grants and waiter registrations.
- Send and Receive have blocking and timed variants. Timed calls accept PIT ticks in R10 and return -4 on expiry. A process with the endpoint Cancel right can cancel another process waiter, which wakes it with -5. Close/revoke wakes affected waiters; the resumed operation then fails authorization.
- Transfer delegates only a subset of the source process's existing endpoint rights. Cancel permits a process to cancel a target waiter on that endpoint. Initial endpoint grants remain kernel-managed; there is no general user-facing object-capability table.

## QEMU acceptance coverage

The boot serial test requires the sequential baseline and the concurrent scenario. The current test path:

1. Creates two distinct address spaces and verifies their code frames differ.
2. Runs a sender and receiver sequentially to verify the syscall and IPC baseline, peer-private-page isolation, payload integrity, and unauthorized rights rejection.
3. Spawns a second sender/receiver pair as independent scheduler tasks. Both execute bounded CPU work so PIT preemption is required; the receiver faults on the sender-only private page, blocks in IpcReceive, wakes after the sender sends, and exits.
4. Checks that multiple context switches occurred, both processes exited, the received payload matches, and the expected isolation fault was observed.
5. Injects an invalid-opcode UD2 process and verifies that it exits with status -14 while the kernel continues.
6. Fills the eight-message queue, blocks the ninth sender operation, and verifies that receive wakes the sender.
7. Runs a user parent that spawns a child, blocks in WaitProcess, observes the child's exit code, and reaps it.
8. Transfers a restricted Send right to another process and verifies the recipient cannot delegate beyond its granted rights.
9. Cancels a blocked receiver using a separate process holding the endpoint Cancel right.
10. Times out a blocked receive using PIT ticks and verifies the -4 return path.
11. Verifies grant revocation, endpoint close, stale-handle rejection, endpoint generation reuse, and process destruction.

The static suite also checks mailbox bounds and malformed message lengths, buddy split/coalesce, allocator exhaustion, fragmentation, heap ownership, and double-free rejection. test_memory_runs exercises contiguous-run alignment, fragmentation, impossible ranges, and hostile bounds. The QEMU serial assertions are the acceptance authority for the architecture-specific scheduling and fault paths.

## Explicit limitations

- Single CPU only. Critical sections use local interrupt masking, not SMP-safe locks; there is no remote TLB shootdown.
- Legacy PIC/PIT timer only; no APIC or per-CPU scheduler state.
- Fixed capacities listed above; no dynamically growing or small-object kernel heap.
- Process creation accepts a supplied in-memory code image of at most one 4 KiB page. There is no ELF or native .sos loader, arguments, environment, relocation, or dynamic linking.
- The user virtual mapping window is restricted to 1–2 GiB. The current direct-map assumption restricts process and page-table frames to below 1 GiB; the PMM tracks physical addresses below 4 GiB.
- No user-visible capability create/grant/delegate/transfer API, no endpoint ownership model, and no full object-capability subsystem.
- Blocking send/receive, timeout, and capability-authorized cancellation are implemented. Queue quotas/backpressure remain fixed and shared-memory IPC is not implemented.
- The tested synchronous CPL3 exception path terminates the process; the private-page regression probe is specially recovered. Kernel-mode faults, NMI, double fault, and machine check remain fatal. Nested-fault and asynchronous device-fault recovery are not implemented.
- The syscall ABI and process APIs are experimental and are not compatibility guarantees.

Do not use this prototype to run untrusted workloads.
