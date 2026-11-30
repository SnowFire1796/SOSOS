# SOSOS User ABI v1

**Status:** Experimental x86-64 ABI with a tested Ring 3 entry and INT 0x80 syscall path. It is not a stable public ABI and is not production-hardened.

## Address-space contract

- The portable range helpers accept user addresses from 0x0000000000010000 through 0x00007FFFFFFFFFFF and use overflow-safe range validation.
- The current x86-64 page-table mapper is narrower: PML4 slot 0 / PDPT index 1 only, giving the actual mapped user window **0x40000000–0x7FFFFFFF (1–2 GiB)**. The helper's wider numeric range is not evidence that other addresses can be mapped.
- The low 64 KiB region is excluded.
- Non-empty buffers must fit wholly inside the helper range and must also be mapped in the selected process address space.
- Kernel copy-in/copy-out walks the active process page tables and checks Present/User at every level. Copy-to-user additionally requires a writable leaf.
- User mappings are 4 KiB pages and enforce W^X: writable mappings are NX; executable user code is read-only.
- Process and page-table frames are currently allocated below the first-GiB identity-map ceiling.

## Entry, scheduling, and return

- The kernel enters CPL3 with IRETQ using GDT selectors CS=0x2B and SS=0x33.
- The 64-bit TSS is loaded into TR. TSS.RSP0 is set to the current task's kernel entry stack before entering user mode.
- Each process task owns a PMM-backed two-page kernel stack with unmapped guard pages. The PIT-driven scheduler switches the selected CR3 and TSS.RSP0 when it preempts between process tasks.
- A DPL3 interrupt gate at vector 0x80 provides the syscall transport. The prototype does not configure SYSCALL/SYSRET MSRs.
- The interrupt frame preserves general-purpose registers and the CPU privilege-transition frame. User-mode tasks resume through the saved IRETQ frame.
- Initial user RFLAGS are set to 0x202. The ABI header also provides a conservative RFLAGS sanitizer helper; this does not make the ABI a complete process-return policy.

## Syscall register ABI

| Register | Meaning |
|---|---|
| RAX | syscall number; return value |
| RDI | argument 0 |
| RSI | argument 1 |
| RDX | argument 2 |
| R10 | argc for ProcessSpawnSos; timeout ticks for timed IPC calls; otherwise reserved |
| R8 | environment-vector pointer for ProcessSpawnSos; otherwise reserved |
| R9 | environment count for ProcessSpawnSos; otherwise reserved |
| RCX / R11 | preserved by the current INT 0x80 interrupt-frame path; reserved as clobbered if a future SYSCALL transport is introduced |

| Number | Name | Current behavior |
|---:|---|---|
| 0 | Exit | RDI is the process exit code; returns from the user entry to its kernel task |
| 1 | Yield | Returns success but does not currently force an immediate scheduler switch |
| 2 | ConsoleWrite | RDI=user buffer, RDX=length; copies 1–128 bytes and writes to COM1 |
| 3 | IpcSend | RDI=endpoint handle, RSI=user payload, RDX=length; sends up to 64 bytes and blocks when the queue is full |
| 4 | IpcReceive | RDI=endpoint handle, RSI=writable user buffer, RDX=capacity; receives up to 64 bytes and blocks when empty |
| 5 | WaitProcess | RDI=child process handle; blocks until the child exits and returns its exit code |
| 6 | IpcTransfer | RDI=endpoint, RSI=target process ID, RDX=subset of caller rights; attenuating transfer requires Transfer |
| 7 | ReapProcess | RDI=exited child handle; destroys the child and returns its exit code |
| 8 | ProcessSpawn | RDI=user image pointer, RSI=image size (1–4096 bytes); creates a child and returns its handle |
| 9 | IpcSendTimed | Same as IpcSend; R10 is the timeout in PIT ticks, returning -4 on expiry |
| 10 | IpcReceiveTimed | Same as IpcReceive; R10 is the timeout in PIT ticks, returning -4 on expiry |
| 11 | IpcCancel | RDI=endpoint, RSI=target process ID; requires Cancel right and returns -5 to the cancelled waiter |
| 12 | ProcessSpawnSos | RDI=image, RSI=image size (64–65536), RDX=argv pointer vector, R10=argc, R8=envp pointer vector, R9=envc; returns a child handle. Each vector has at most eight user string pointers; each NUL-terminated string is at most 127 bytes. |
| 13 | EndpointCreate | RDI=initial endpoint rights; returns a process-owned endpoint handle or a negative error. |
| 14 | ProcessGetId | RDI=child process handle; returns the child PID only when the caller is its parent. |
| 15 | ProcessStatus | RDI=child process handle, RSI=writable user pointer to int64 exit code; returns 0 while running or 1 after exit, and writes the exit code after exit. Parent-only.

The dispatcher uses -1 for invalid arguments, -2 for denied/unavailable operations, -3 for user-memory faults, -4 for timeout, and -5 for cancellation. These values are prototype-specific, not a standardized error namespace.

## IPC message ABI

The current message contains a kernel-assigned sender process ID, a 32-bit message ID, a 16-bit payload length, 16-bit flags, and up to 64 payload bytes. User code supplies the endpoint handle, buffer pointer, and length; the dispatcher assigns the sender field from the kernel's current-process state. Endpoint grants are checked against that same kernel-tracked process ID.

## Scope and limitations

- x86-64 BIOS prototype only; no ARM64 or RISC-V ABI implementation and no UEFI boot path.
- The process and address-space managers use fixed-capacity tables. The current process test manager holds at most four process records; the address-space manager holds eight roots; the scheduler has sixteen thread slots.
- Legacy ProcessSpawn still accepts a raw in-memory code image of at most one 4 KiB page for compatibility with the bring-up tests. ProcessSpawnSos additionally loads the experimental native .sos v1 format from an in-memory image, constructs argv/envp and a minimal auxiliary vector, and starts the program at its declared entry offset.
- User mappings are restricted to the 1–2 GiB virtual window; there is no general virtual-memory layout or demand paging.
- ProcessSpawn copies a bounded raw code image into a child. ProcessSpawnSos validates and loads the fixed-layout x86-64 .sos v1 format. WaitProcess blocks until an authorized child exits; ReapProcess releases the completed child and returns its exit code. There is no ELF loader, relocation, PIE, dynamic linking, or filesystem-backed executable loader. ConsoleRead is a polling COM1 primitive; it is not a keyboard driver. EndpointCreate and attenuating IpcTransfer are implemented, but the capability model remains a narrow prototype; there is no networking.
- IPC has fixed-capacity endpoint/grant/waiter tables and queues. Send and Receive have blocking and timed variants; timed calls use R10 PIT ticks and return -4 on expiry. IpcCancel requires the endpoint Cancel right and returns -5 to the cancelled waiter. IpcTransfer delegates only a subset of the caller's existing rights.
- The current grant table is a narrow kernel-managed endpoint-right mechanism, not a general user-visible object-capability model. Initial grants are kernel-managed; transfer is attenuating and cancellation is capability-gated.
- Synchronous CPL3 exceptions are converted into process exit in the tested path; the deliberately armed private-page probe is recovered in place. Kernel-mode faults, NMI, double fault, and machine check remain fatal.
- There is no SMP synchronization, remote TLB shootdown, per-CPU syscall stack, syscall tracing, or SYSCALL/SYSRET transport.

Do not treat this prototype ABI as a compatibility guarantee until the loader, process lifecycle, capability model, error policy, and security review are complete.
