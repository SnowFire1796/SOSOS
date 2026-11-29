# SOSOS User ABI v1

**Status:** Initial x86-64 Ring 3 execution and interrupt-gate syscall path are implemented in the experimental BIOS prototype. This is not a stable public ABI and is not production-hardened.

## Address-space contract

- User virtual addresses follow the v1 numeric window: 0x0000000000010000..0x00007FFFFFFFFFFF.
- The current x86-64 bootstrap implementation additionally limits mapped user pages to PML4 slot 0 and PDPT indices 1..511 (the 1 GiB..512 GiB region).
- The null/low 64 KiB region is excluded.
- Non-empty buffers must fit wholly inside the user range. Validation uses subtraction to avoid addition overflow.
- Numeric range validation is not sufficient by itself. The kernel copy routines also walk the selected process page tables and require Present + User at every level; copy-to-user additionally requires a writable leaf.
- User mappings are 4 KiB pages and enforce W^X: writable mappings must be NX.

## Entry and return

- The initial x86-64 implementation enters CPL3 with IRETQ, using GDT selectors CS=0x2B and SS=0x33.
- The kernel TSS RSP0 is set to an aligned kernel stack pointer before the transition.
- A DPL3 interrupt gate at vector 0x80 provides the first syscall transport. This path intentionally uses INT 0x80; it does not configure the SYSCALL/SYSRET MSRs.
- The interrupt frame preserves the general-purpose registers and the CPU privilege-transition frame. Syscall return uses the validated kernel interrupt-return path.
- User RFLAGS are initialized conservatively to 0x202; the standalone sanitizer retains arithmetic condition flags, forces bit 1 and IF, and strips privileged/hazardous flags.

## Syscall register ABI

| Register | Meaning |
|---|---|
| RAX | syscall number; return value |
| RDI | argument 0 |
| RSI | argument 1 |
| RDX | argument 2 |
| R10 | argument 3 (reserved for future calls) |
| R8 | argument 4 (reserved) |
| R9 | argument 5 (reserved) |
| RCX / R11 | preserved by the current INT 0x80 transport; reserved as clobbered for a future SYSCALL transport |

| Number | Name | Current behavior |
|---:|---|---|
| 0 | Exit | Returns from the current test process to the kernel |
| 1 | Yield | Returns success; no process scheduler yield yet |
| 2 | ConsoleWrite | Copies a bounded user buffer and writes it to the serial console |
| 3 | IpcSend | Sends a bounded message through a granted endpoint |
| 4 | IpcReceive | Receives a queued message into a validated writable user buffer |

Return values use zero or a positive byte count for success and negative values for errors. The current dispatcher has a deliberately small fixed set of calls.

## IPC message ABI

The initial message contains a kernel-assigned sender process ID, a 32-bit message ID, 16-bit payload length, 16-bit flags, and up to 64 payload bytes. User code supplies only endpoint handle, buffer pointer, and length; it cannot forge the sender field.

## Scope and limitations

The implementation is an early bring-up path, not a stable or secure ABI release:

- x86-64 only; no ARM64 or RISC-V ABI implementation.
- The Address Space Manager uses a fixed-capacity table, one shared supervisor-only kernel mapping region, and user mappings in the low canonical PML4 slot.
- Process creation currently loads a supplied in-memory code page; there is no ELF or native .sos loader.
- The current runtime self-test runs two isolated processes sequentially. General concurrent user-process scheduling is not implemented.
- Syscalls use INT 0x80; there is no SYSCALL MSR setup, per-CPU entry stack, SMP support, or syscall tracing.
- IPC is bounded and non-blocking. There is no wait queue, timeout, cancellation, endpoint close, capability transfer, delegation, or revocation API yet.
- The current capability grants are kernel-managed fixed records, not a complete user-visible capability object model.
- Copy-in/copy-out validates page presence and user/write permissions, but process lifetime races and SMP concurrency are outside the current single-core model.
- User page faults are fatal except for the one explicitly armed isolation regression test.

Do not treat this prototype ABI as a compatibility guarantee until versioning, loader semantics, process scheduling, resource cleanup, security review, and broader QEMU tests are complete.
