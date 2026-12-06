# SOSOS User ABI v1

**Status:** Experimental x86-64 ABI with a tested Ring 3 entry and INT 0x80 syscall path. It is not a stable public ABI and is not production-hardened.

## Address-space contract

- The portable range helpers accept user addresses from 0x0000000000010000 through 0x00007FFFFFFFFFFF.
- The current mapper is narrower: PML4 slot 0 / PDPT index 64, giving the actual mapped user window **0x1000000000–0x103FFFFFFFF (64–65 GiB)**. The wider helper range does not imply other addresses can be mapped.
- The low 64 KiB region is excluded. Non-empty buffers must be wholly in range and mapped in the active process.
- Kernel copy-in/copy-out walks the active process page tables and checks Present/User at every level; copy-to-user also requires a writable leaf.
- User mappings are 4 KiB pages with W^X: executable code is read-only, writable pages are NX.
- Process and page-table frames are managed below the 512 GiB bootstrap direct-map ceiling.

## Entry, scheduling, and return

- The kernel enters CPL3 with IRETQ using GDT selectors CS=0x2B and SS=0x33.
- The 64-bit TSS is loaded into TR. TSS.RSP0 is set to the current task's kernel stack before entering user mode.
- Each process task owns a PMM-backed two-page kernel stack with unmapped guard pages. The PIT scheduler switches CR3 and TSS.RSP0 between process tasks.
- A DPL3 interrupt gate at vector 0x80 provides syscall transport. SYSCALL/SYSRET MSRs are not configured.
- The interrupt frame preserves general-purpose registers and the privilege-transition frame.
- Initial user RFLAGS are 0x202. This is not a complete process-return policy.

## Syscall register ABI

| Register | Meaning |
|---|---|
| RAX | Syscall number; return value |
| RDI | Argument 0 |
| RSI | Argument 1 |
| RDX | Argument 2 |
| R10 | ProcessSpawnSos argc; timed IPC timeout ticks; SharedMap permissions; IpcReceiveFrom sender-PID output pointer |
| R8 | ProcessSpawnSos envp vector; IpcReceiveFrom timeout ticks |
| R9 | ProcessSpawnSos envc |
| RCX / R11 | Preserved by current INT 0x80 path; reserved as clobbered if SYSCALL is introduced |

| No. | Syscall | Arguments and behavior |
|---:|---|---|
| 0 | Exit | RDI=exit code; terminates the current process |
| 1 | Yield | Voluntarily yields the CPU to another ready task; returns when the caller is scheduled again |
| 2 | ConsoleWrite | RDI=buffer, RDX=length (1–128); writes to COM1 |
| 3 | IpcSend | RDI=endpoint, RSI=payload, RDX=length (0–64); blocks if the queue is full |
| 4 | IpcReceive | RDI=endpoint, RSI=output buffer, RDX=capacity (0–64); blocks if empty |
| 5 | WaitProcess | RDI=direct-child handle; blocks and returns its exit code |
| 6 | IpcTransfer | RDI=endpoint, RSI=target PID, RDX=rights subset; requires Transfer |
| 7 | ReapProcess | RDI=exited direct-child handle; releases it and returns its exit code |
| 8 | ProcessSpawn | RDI=image, RSI=size (1–4096); requires the caller's LaunchApps permission and spawns a child from a bounded raw image |
| 9 | IpcSendTimed | Same as IpcSend; R10=timeout in PIT ticks, -4 on expiry |
| 10 | IpcReceiveTimed | Same as IpcReceive; R10=timeout in PIT ticks, -4 on expiry |
| 11 | IpcCancel | RDI=endpoint, RSI=target PID; requires Cancel and returns -5 to the cancelled waiter |
| 12 | ProcessSpawnSos | Same arguments as before; requires LaunchApps. Child processes inherit the caller's kernel-enforced identity and permissions |
| 13 | EndpointCreate | RDI=initial rights; creates an endpoint owned by the caller and returns its generation-tagged handle |
| 14 | ProcessGetId | RDI=direct-child handle; returns its PID |
| 15 | ProcessStatus | RDI=direct-child handle, RSI=writable int64 exit-code pointer; returns 0 while running or 1 after exit |
| 16 | ConsoleRead | RDI=output buffer, RDX=capacity (1–128); polls COM1 and returns bytes read |
| 17 | ProcessList | RDI=PID output array, RSI=capacity (0–UINT32_MAX), RDX=writable copied-count pointer; requires ViewProcesses and lists direct children only. RAX returns total children, RDX receives the number copied; capacity zero is a count-only query. A short buffer returns a bounded partial list, not an error. |
| 18 | StorageGrant | RDI=direct-child handle; only the registered system supervisor may delegate raw block-storage access |
| 19 | BlockInfo | RDI=writable BlockInfo pointer; requires storage capability |
| 20 | BlockRead | RDI=LBA, RSI=writable 512-byte output buffer, RDX=1 sector; requires storage capability |
| 21 | BlockWrite | RDI=LBA, RSI=512-byte input buffer, RDX=1 sector; requires storage capability |
| 22 | BlockFlush | Flushes the storage device; requires storage capability |
| 23 | ProcessSelfId | Returns the current process ID |
| 24 | InputGrant | RDI=direct-child handle; only the registered system supervisor may delegate normalized keyboard and mouse-report access |
| 25 | KeyboardRead | RDI=output buffer, RSI=capacity (1–32); returns queued PS/2 or USB HID boot-keyboard scancodes only to an authorized process |
| 26 | IpcRevoke | RDI=endpoint, RSI=target PID; requires Transfer and revokes that process's grant on the endpoint |
| 27 | MouseRead | RDI=writable MouseReport pointer; returns 1 with one USB HID boot-mouse report, 0 when no report is ready; requires input capability |
| 28 | SharedCreate | RDI=page count (1–16384); creates an owner-scoped shared-memory object (bounded by the global 32768-page shared-memory quota) |
| 29 | SharedMap | RDI=shared handle, RSI=target PID (0=self), RDX=virtual base, R10=user/NX permissions; owner may map into self/direct child, or an explicitly granted recipient may map into itself |
| 30 | SharedRevoke | RDI=shared handle; only the owner may revoke it across all address spaces |
| 31 | DisplayGrant | RDI=direct-child handle; only the kernel-registered Init supervisor can delegate framebuffer presentation authority |
| 32 | DisplayInfo | RDI=writable DisplayInfo pointer; returns dimensions and pixel format; this metadata query is public |
| 33 | DisplayPresent | RDI=ARGB buffer, RSI=width, RDX=height, R10=stride in pixels; requires display authority and copies bounded chunks to the kernel-owned framebuffer |
| 34 | IpcReceiveFrom | RDI=endpoint, RSI=payload buffer, RDX=capacity, R10=writable sender-PID pointer, R8=timeout ticks; returns the kernel-authenticated sender PID |
| 35 | SharedInfo | RDI=shared handle, RSI=writable SharedInfo pointer; the owner or an explicitly granted recipient may query owner/page count before mapping (mapping_base=0), or inspect its mapped base after mapping |
| 36 | SharedGrant | RDI=shared handle, RSI=target PID; only the object owner may authorize one recipient to map the object into its own address space (bounded to eight outstanding grants) |
| 37 | ProcessAlive | RDI=target PID; requires a supervised Display/Input/FileSystem capability or the caller's ViewProcesses identity permission; returns 1 for a live process, 0 for an exited/unknown process |
| 38 | IdentitySet | RDI=direct-child handle, RSI=ProcessIdentity pointer; only Init may assign a non-root identity to its direct child |
| 39 | IdentityGet | RDI=target PID, RSI=writable ProcessIdentity pointer; a process may query itself and Init may query any process |
| 40 | PermissionCheck | RDI=target PID, RSI=one permission bit; only the FileSystem service, Init, or the target process itself may query it; returns 1/0 |
| 41 | DisplayPresentRect | RDI=full ARGB source buffer, RSI=x, RDX=y, R10=rectangle width, R8=height, R9=full-surface stride; requires Display authority and copies only the validated rectangle |
| 42 | EntropyGet | RDI=writable output, RSI=length (1–64); requires ManageUsers and returns hardware RDRAND bytes only; unsupported CPUs fail closed |
| 43 | IdentitySetUser | RDI=user ID, RSI=ProcessIdentity pointer; Init updates the identity of every live process belonging to that user, used for session lock and logout |
| 44 | SharedPin | RDI=shared handle; pins the caller's existing mapping while it is in use |
| 45 | SharedUnpin | RDI=shared handle; releases a pin held by the caller |
| 46 | ProcessSpawnSosSuspended | Same image/argv/envp arguments as ProcessSpawnSos; creates a direct child in Suspended state so the parent can install capabilities before execution |
| 47 | ProcessResume | RDI=direct-child handle; one-shot parent-authorized transition from launch-suspended to runnable after capability setup |
| 48 | ProcessTerminate | RDI=direct-child handle, RSI=signed exit code; parent-only termination of a non-current child followed by normal wait/reap cleanup |

Negative results are prototype-specific: -1 invalid arguments, -2 denied/unavailable, -3 user-memory fault, -4 timeout, and -5 cancelled. Other syscalls may return subsystem-specific errors.

## IPC and service protocols

- IPC endpoints use generation-tagged handles, eight queued messages per endpoint, and a 64-byte payload limit.
- The kernel derives sender PID from the current process; user-supplied PID values are never accepted as sender authority.
- Rights are Send, Receive, Transfer, and Cancel. Transfer is attenuating. IpcRevoke requires Transfer and removes the target's grant; a target blocked on that endpoint is woken and its resumed operation fails authorization.
- EndpointCreate grants the caller the requested initial rights. Initial grants to another process remain kernel/parent mediated; there is no general capability-object framework.
- Init launches Ring 3 FileSystem, Input, Console, and Display services. The kernel registers Init as the sole supervisor before its thread is scheduled; only that supervisor can delegate the display-present capability. A service receives a temporary Send grant on the manager endpoint for its Hello handshake; Init revokes that grant immediately after registration.
- FileSystem exposes bounded FAT32/VFS operations over IPC. The Input service decodes normalized Set-1 scancodes and publishes validated versioned keyboard/mouse events. Console receives the event endpoint, not hardware input authority, and keeps COM1 as fallback.

## Identity, authorization, and session syscalls

Process identities contain a user ID, group ID, role, and permission bitmask. Processes spawned by Init begin as an unprivileged guest; descendants inherit their parent's identity. Only the registered supervisor can assign an identity to a child or change every live process with a selected user ID. Process spawning requires LaunchApps, and process listing requires ViewProcesses. Storage, input, and display capabilities can only be delegated by the supervisor.

The Ring 3 FileSystem service uses the kernel-authenticated sender PID from IpcReceiveFrom. It checks read/write permissions for every request, binds open file handles to the opening PID, and rechecks sensitive-path permissions on each subsequent read/write. /ACCOUNTS.DB requires ManageUsers for both reads and writes. Account-database replacement uses a granted shared-memory buffer and the FAT32 whole-file replacement path rather than exposing raw storage to applications.

Init verifies credentials with the vendored Argon2id v1.3 implementation and a caller-owned 64 MiB scratch mapping. The graphical login client supports login, standard-account creation, session lock, password unlock, and logout. Session lock removes the user's permissions from all live processes with that user ID; logout converts those processes to the unprivileged guest identity. Account creation obtains a 16-byte salt only from RDRAND through EntropyGet; there is deliberately no timing/PIT/software-PRNG fallback. Systems without RDRAND cannot provision accounts on-device and must use the host-side CSPRNG provisioner.

DisplayPresentRect is the partial-transfer path used by the compositor after incremental damage-region composition. A full DisplayPresent remains available for initial/full-frame fallback.

## Scope and limitations

- x86-64 BIOS prototype only; no ARM64, RISC-V, or UEFI implementation.
- Process and address-space tables grow dynamically from initial capacities of four and eight; mapping records grow dynamically. The scheduler grows from 16 initial slots and is bounded by 16,384 guarded kernel-stack slots. IPC endpoint and grant tables grow from initial capacities of eight and 16; the per-process grant quota is 64, and each endpoint retains four sender and four receiver waiters.
- User mappings are restricted to the 64–65 GiB window; there is no general virtual-memory layout, demand paging, or COW. Shared memory is limited to bounded owner-scoped objects with explicit recipient grants and target-side mapping.
- ProcessSpawn is a legacy raw-image path. ProcessSpawnSos loads the fixed-layout x86-64 .sos v1 format, creates argv/envp and a minimal auxiliary vector, and starts at its declared entry point. Init can load a disk-backed .sos image through FileSystem IPC. There is no ELF, relocation, PIE, dynamic linker, or shared-library support.
- FAT32 is 8.3-only with bounded directory chains and limited write semantics. /tmp is a small volatile RAMFS. No journaling or power-loss recovery is provided.
- Keyboard support includes PS/2 IRQ1 and UHCI USB HID boot keyboards, normalized to a small US Set-1 ASCII subset. UHCI USB HID boot-mouse reports are transported over IPC, but the Console has no pointer UI. EHCI/xHCI, hot-plug, arbitrary HID reports, alternate layouts, Unicode, focus/window input, and generic interrupt delivery are not implemented. UHCI hub traversal is bounded to eight ports and one nested hub level.
- Synchronous CPL3 exceptions are contained in the tested path. Kernel faults, NMI, double fault, and machine check remain fatal.
- Single-core only: interrupt masking is not an SMP lock, TLB invalidation is local, and there is no remote shootdown or per-CPU syscall stack.

Do not treat this experimental ABI as a compatibility guarantee until the loader, process lifecycle, capability model, error policy, and security review are complete.

## Display and shared-memory capabilities

Syscalls 28–30 and 35–36 create, inspect, revoke, and share owner-scoped shared-memory objects. The owner can map directly into itself or a direct child; for other recipients it must issue a bounded grant, and the recipient must perform its own mapping. SharedInfo metadata preflight is limited to the owner and explicitly granted recipients, and reports a zero mapping base until the recipient maps the object. The recipient cannot forge or revoke the owner's object. Syscalls 31–33 delegate presentation authority from the kernel-registered supervisor, query public display metadata, and present an ARGB frame through bounded kernel-validated user copies. The physical framebuffer address is never mapped into user space. Syscall 34 provides authenticated IPC sender metadata so user-space services can bind requests to kernel-reported PIDs. Syscall 35 lets an owner or grantee preflight shared-object ownership and size before mapping; after mapping it reports the recipient's mapping base. Syscall 37 is restricted to the Display-capable process and supports bounded cleanup of abandoned client reservations and surfaces.
