# User Process and IPC: implementation boundary

This increment adds host-testable policy primitives after User ABI v1. It does not claim a working user-process runtime.

## Added
- Overflow-safe user virtual-range and page-mapping descriptor validation.
- Mapping-overlap detection for an address-space metadata layer.
- Generation-tagged process handles with invalid/stale encoding rejection.
- A bounded fixed-capacity message mailbox with payload-length validation and explicit Send/Receive right bits.
- Host unit tests for these contracts.

## Not implemented
These helpers are not a hardware-backed Address Space Manager: they do not allocate/install page tables or switch CR3. They do not create Ring 3 processes. The mailbox is a deterministic queue primitive, not a kernel endpoint registry, blocking IPC implementation, or cross-process copyin/copyout path. Rights bits are policy helpers only; no capability table currently enforces them.

Required before claiming operational user processes and IPC:
1. Per-process PML4 roots with supervisor-only kernel mappings and user-only lower-half mappings.
2. Safe page-table ownership, destruction, partial-allocation rollback, and TLB invalidation.
3. User page allocation, stack/image setup, and validated user-copy routines.
4. GDT/TSS privilege transition, user interrupt return frames, and scheduler support for Ring 3 contexts.
5. Syscall entry/dispatch, per-CPU kernel entry stack, and MSR configuration.
6. Process lifecycle integrated with threads, address spaces, and resource cleanup.
7. Kernel-owned endpoints, generation-safe endpoint handles, enforced capabilities, queue synchronization, blocking/wakeup, cancellation, and timeout semantics.
8. QEMU tests proving two isolated Ring 3 processes exchange messages and cannot access each other's memory or unauthorized endpoints.

These host-side primitives are an architectural foundation only. No Ring 3, syscall execution, process isolation, or operational IPC claim is made.
