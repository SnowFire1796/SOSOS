# User Process and IPC implementation status

**Current status:** Experimental x86-64 end-to-end bring-up path. The code now exercises independent address spaces, CPL3 entry, INT 0x80 syscalls, user-copy validation, and a bounded capability-checked IPC message path in QEMU.

## Implemented and exercised

- Separate PML4 roots and PDPTs for process address spaces.
- Shared kernel mapping branch with supervisor-only kernel leaves.
- Private user 4 KiB mappings in the supported low-canonical region.
- W^X user page policy: executable code is read-only; writable user pages are NX.
- Process-owned user code, data, stack, and optional private page frames.
- CR3 activation and restoration to the bootstrap kernel root.
- CPL3 entry through IRETQ with TSS.RSP0 configured for the transition.
- DPL3 INT 0x80 syscall gate and dispatcher for Exit, Yield, ConsoleWrite, IpcSend, and IpcReceive.
- Copy-in/copy-out checks against the process page tables; copy-out requires writable user pages.
- Fixed-capacity process and endpoint records with generation-tagged handles.
- Per-process Send/Receive grants and kernel-assigned message sender IDs.
- Bounded 64-byte messages and eight-entry endpoint queue.
- QEMU scenario with concurrently scheduled isolated processes, sender-to-receiver delivery, unauthorized-rights rejection, and recovery from a deliberate read of a sender-only page.

## Current architectural limits

- x86-64 BIOS path only; no UEFI or other CPU architecture.
- User mappings currently restricted to PML4 slot 0 and PDPT indices 1..511 (1 GiB..512 GiB).
- Physical and page-table frames remain below 1 GiB and rely on the bootstrap identity map.
- Process creation accepts an in-memory code page; no ELF or native .sos loader, relocations, arguments, environment, or dynamic linker.
- The QEMU test runs processes sequentially. Process wait/join/reap semantics and a complete user-visible lifecycle ABI are not implemented.
- The test runtime uses the caller's kernel stack as the temporary RSP0 stack; dedicated per-process guarded kernel stacks are still required.
- IPC is bounded. Blocking receive/wakeup is implemented; full queues still fail immediately.
- No blocking send, timeout, cancellation, capability transfer/delegation, or quotas; endpoint close, blocking receive/wakeup, and grant revocation are implemented.
- No SMP, per-CPU syscall entry stack, remote TLB shootdown, or SMP-safe synchronization.
- Unexpected user faults still panic the kernel; only the explicitly armed isolation regression fault is recovered.

## Required next work

1. Integrate user tasks with the preemptive scheduler and allocate guarded kernel stacks per process/thread.
2. Introduce a real process lifecycle and resource cleanup model, including kill/reap and fault isolation.
3. Implement a general executable loader and versioned native image ABI.
4. Complete capability object lifecycle, endpoint ownership, close/revoke/transfer, and blocking IPC semantics.
5. Add adversarial tests, fuzzing, fault injection, resource quotas, and a security review.
6. Add SMP-safe locks, per-CPU entry stacks, and TLB shootdown before claiming multiprocessor support.

Passing the QEMU test proves this narrow execution path only. It does not mean the planned process and IPC subsystems are 100% complete.
