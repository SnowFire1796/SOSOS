# User Processes, Syscalls, and IPC — x86-64 prototype

**Status:** Experimental single-core implementation. The BIOS/QEMU acceptance path exercises concurrent Ring 3 tasks, process lifecycle syscalls, blocking and timed IPC, capability transfer/cancellation, and fault containment. This is not a stable public ABI or production security boundary.

## Process and address-space model

- The Address Space Manager creates a private PML4 root and PDPT for each process. Supervisor kernel mappings are synchronized from the canonical kernel root when switching address spaces.
- User mappings are currently restricted to PML4 slot 0 / PDPT index 64 (the 64–65 GiB virtual window). Physical and page-table frames are managed below the 512 GiB bootstrap direct-map ceiling.
- User code is read-only/executable; writable user pages are NX. User-copy routines validate user-range bounds, Present/User bits at each page-table level, and Write permission for copy-to-user.
- Address-space slots and per-space mapping records grow from small initial allocations as kernel-heap resources permit. Individual pages can be unmapped; empty page-table levels are reclaimed and the physical frame is returned to the PMM. Address-space destruction is resumable: successful leaf/table releases are detached from their parent entries and committed to the ownership ledger, while failed releases retain enough state for a later retry.
- Each process has a generation-tagged handle, process ID, private address space, exit status, parent ID, a four-entry child-waiter list, and one scheduler task. Process records grow dynamically; representational and physical-memory exhaustion are reported as creation failure.
- ProcessSpawn retains the bounded raw-image path used by early bring-up tests. ProcessSpawnSos validates the native x86-64 .sos v1 header, maps text/rodata/data+BSS with W^X permissions, creates the initial argc/argv/envp/auxv stack, and starts at the declared text-relative entry point. Init can load a disk-backed .sos image through the Ring 3 FileSystem service and pass the image to ProcessSpawnSos; the loader remains fixed-layout and x86-64-only.
- ProcessSpawnSosSuspended creates the child thread in the scheduler's Suspended state while the parent still holds the process-spawn critical section. The parent can then install endpoint grants and supervisor-only Storage/Input/Display capabilities before ProcessResume makes the child runnable. ProcessResume is parent-only, one-shot, and rejects non-launch-suspended children. Services, the dynamic desktop client, and the shared-memory capability test use this ordering to eliminate the spawn-before-grant race.
- WaitProcess is restricted to a child of the caller. It blocks the caller until the child exits and returns the exit code. ReapProcess releases the completed child and returns its exit code.
- If a parent is destroyed while a child remains alive, the child is reparented to kernel PID 0. User processes cannot inherit the destroyed parent's wait/reap authority. Launch-suspended and session-suspended children are terminated on parent exit; running children are reparented to kernel PID 0 and marked for kernel cleanup when they later exit.
- A task is marked finished before its parent is woken. Process completion is tracked independently of scheduler thread-slot reclamation, so the parent can safely reap after the scheduler recycles the task slot.
- Kernel stacks are allocated in the canonical kernel page-table root. When a task is spawned from a user process, kernel mappings are synchronized into the parent and child roots before returning to user mode.

## Syscall ABI

The syscall gate is INT 0x80. The current ABI includes:

| Number | Syscall | Purpose |
|---:|---|---|
| 0 | Exit | Terminate the current process with an exit code |
| 1 | Yield | Cooperatively switches to another runnable task and resumes when the caller is scheduled again |
| 2 | ConsoleWrite | Write a bounded user buffer to the serial console |
| 3 | IpcSend | Send a bounded message; blocks if the endpoint queue is full |
| 4 | IpcReceive | Receive a bounded message; blocks if the queue is empty |
| 5 | WaitProcess | Wait for an authorized child and return its exit code |
| 6 | IpcTransfer | Delegate a subset of the caller's existing endpoint rights |
| 7 | ReapProcess | Reap an exited child process |
| 8 | ProcessSpawn | Spawn a child from a bounded raw user image |
| 9 | IpcSendTimed | Timed send; R10 supplies a PIT-tick timeout |
| 10 | IpcReceiveTimed | Timed receive; R10 supplies a PIT-tick timeout |
| 11 | IpcCancel | Cancel a target process's waiter; requires the endpoint Cancel right |
| 12 | ProcessSpawnSos | Spawn a native .sos v1 image; RDI=image, RSI=size, RDX=argv vector, R10=argc, R8=envp vector, R9=envc |
| 13 | EndpointCreate | Create a generation-tagged endpoint owned by the caller with initial rights |
| 14 | ProcessGetId | Return the PID of a direct child |
| 15 | ProcessStatus | Query a direct child's exit state and exit code |
| 16 | ConsoleRead | Poll COM1 for bounded serial input |
| 17 | ProcessList | List direct child PIDs only; RDI=output, RSI=capacity, RDX=copied-count pointer. RAX returns total direct children; capacity zero performs a count-only query and a short buffer returns a partial list. |
| 18 | StorageGrant | Parent delegates block-storage access to a direct child |
| 19–22 | BlockInfo / BlockRead / BlockWrite / BlockFlush | Capability-checked one-sector block I/O |
| 23 | ProcessSelfId | Return the current process ID |
| 24 | InputGrant | Parent delegates raw keyboard access to a direct child |
| 25 | KeyboardRead | Read up to 32 queued Set-1 scancode bytes with InputRead authority |
| 26 | IpcRevoke | Revoke a target's endpoint grant; caller must hold Transfer |
| 27 | MouseRead | Read one UHCI USB HID boot-mouse report; requires delegated input capability |
| 28 | SharedCreate | Allocate an owner-scoped shared-memory object |
| 29 | SharedMap | Map an owned or explicitly granted shared object |
| 30 | SharedRevoke | Owner revokes an object and its mappings |
| 31 | DisplayGrant | Supervisor delegates framebuffer presentation authority |
| 32 | DisplayInfo | Query public framebuffer metadata |
| 33 | DisplayPresent | Present a bounded framebuffer image |
| 34 | IpcReceiveFrom | Receive IPC plus kernel-authenticated sender PID |
| 35 | SharedInfo | Query shared-object owner, page count, and mapping base |
| 36 | SharedGrant | Owner grants one recipient permission to map an object |
| 37 | ProcessAlive | Queries whether a process is live; requires Display/Input/FileSystem service capability or the caller's ViewProcesses identity permission |
| 38–40 | IdentitySet / IdentityGet / PermissionCheck | Kernel-enforced process identity and permission queries |
| 41 | DisplayPresentRect | Present a validated framebuffer rectangle |
| 42 | EntropyGet | Return hardware RDRAND bytes to an authorized caller |
| 43 | IdentitySetUser | Init updates all live processes for a user |
| 44 | SharedPin | Pin the caller's mapped shared object while using it |
| 45 | SharedUnpin | Release the caller's shared-object pin |
| 46 | ProcessSpawnSosSuspended | Create a native child in Suspended state for pre-run capability setup |
| 47 | ProcessResume | Parent-only one-shot transition from launch-suspended to runnable |
| 48 | ProcessTerminate | Parent-only termination of a non-current direct child with a caller-supplied exit status |

Negative results are prototype-specific: -1 invalid arguments, -2 denied/unavailable, -3 user-memory fault, -4 timeout, and -5 cancelled.

## IPC and capability model

- Endpoints use generation-tagged handles and bounded queues of eight messages. Each message has a 64-byte payload limit.
- The kernel derives the sender process ID from scheduler/process state; a user-supplied process ID is never accepted as authority.
- Rights are Send, Receive, Transfer, and Cancel. The kernel-managed grant table grows from 16 initial records; each process has a bounded policy quota of 64 grants.
- Transfer is attenuating: the recipient can receive only a subset of rights already held by the delegating process. A recipient without Transfer cannot delegate onward.
- Cancel allows a process holding that endpoint right to cancel a target process's blocked send or receive waiter. The target is woken and its syscall returns -5.
- Send and Receive have blocking and timed variants. Timed calls use PIT ticks in R10 and return -4 on expiry.
- Closing an endpoint invalidates its generation and wakes all registered waiters. Revoking a process grant also wakes its waiters; the resumed operation then fails authorization.
- Process exit removes grants and waiter registrations. EndpointCreate lets a process create an endpoint and select its initial rights. Initial grants to other processes remain parent/kernel mediated; there is no general capability-object or object-handle service.

## Fixed capacities and limitations

- Process and address-space tables grow dynamically from initial capacities of four and eight records. Per-address-space mapping records also grow dynamically. The scheduler task table grows from 16 initial slots and is bounded by the 16,384 guarded kernel-stack virtual slots.
- IPC endpoint and grant tables grow dynamically from initial capacities of eight and 16. The per-process grant quota is 64; sender and receiver waiters remain four each per endpoint.
- Message queue: 8 messages per endpoint, maximum payload 64 bytes.
- The Memory Manager chooses the largest available power-of-two aligned buddy arena up to 1 GiB, with a 4 MiB minimum fallback. Buddy state storage scales with arena size. The slab-backed kernel heap uses in-page slab metadata for 32–2048-byte classes and page-granular large allocations; it has no fixed slab-descriptor table.
- No per-process memory/CPU quotas, demand paging, or COW. Shared memory is a separate bounded owner-scoped API: the owner creates/revokes objects and explicitly grants a recipient, which maps the object into its own address space.
- Single CPU only. Local interrupt masking is not an SMP lock; TLB invalidation is local and there is no remote shootdown.
- Kernel faults, NMI, double fault, and machine check remain fatal. Only the tested synchronous CPL3 fault path is contained.

## QEMU acceptance coverage

The BIOS/QEMU test suite exercises:

1. Concurrent independent user processes with timer-driven preemption and separate CR3 roots.
2. Peer-private-page isolation and synchronous user fault containment.
3. Blocking receive/wakeup and payload integrity.
4. Filling the eight-message queue, blocking the ninth sender operation, and waking it when the receiver consumes a message.
5. A user parent spawning a child, blocking in WaitProcess, observing its exit code, and reaping it.
6. Attenuated Send-right transfer and rejection of onward delegation without Transfer.
7. Transfer-authorized grant revocation, rejection of unauthorized revocation, and failure of sends after revocation.
8. Cancellation of a blocked receiver by a separate process holding the endpoint Cancel right.
9. PIT-tick timeout of a blocked receive and the -4 return path.
10. Filling the mailbox and verifying timed-send backpressure timeout with the -4 return path.
11. A parent exiting before its child, followed by kernel reparenting and orphan reaping.
12. Endpoint closure, stale-generation rejection, endpoint generation reuse, process cleanup, and growth of endpoint/grant tables beyond their initial capacities.
13. User UD2 fault containment with expected exit status -14.
14. Native .sos v1 validation, RX/R/NX/RW/NX segment mappings, Ring 3 entry, initial argv/envp/auxv stack, and child cleanup.
15. ProcessSpawnSos syscall from a Ring 3 parent, including user argv/envp vectors, blocking WaitProcess, and ReapProcess.
16. PCI UHCI discovery, bounded USB hub enumeration, QEMU USB HID boot keyboard/mouse enumeration, and QMP keyboard plus mouse input reaching the Ring 3 Input service and Console shell.

Host tests additionally cover malformed messages, mailbox bounds, buddy split/coalesce, fragmentation/exhaustion, all slab classes, heap alignment/ownership, and double-free rejection. QEMU additionally stresses ten simultaneously live endpoints and 24 live grants across six processes, then verifies process cleanup. Address-space teardown validates page-table and mapped-frame ownership before release.

Passing these tests proves only the exercised paths. It does not establish a complete capability system, production security, a general executable ecosystem, relocation/dynamic linking, or SMP correctness.
