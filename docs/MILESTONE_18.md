# Milestone 18 — SOSOS System Infrastructure & Userland Foundation

**Target:** SOSOS v0.2 — Native System Environment  
**Base:** Milestone 17 merge commit `a5f103dd682c247e8ff124c1b73670c005d13db2`.

## Architecture contract

The kernel remains a mechanism layer. User-space services own policy and higher-level resource management. Service messages are versioned, bounded, and transported over endpoint IPC. The native executable remains the fixed-layout x86-64 `.sos` v1 format until a separately versioned format is designed.

## Implemented and QEMU-verified in this branch

- A bounded block-device contract with mandatory 512-byte sectors, overflow-safe LBA range validation, and separate read/write capability checks.
- An x86-64 ATA PIO LBA28 driver with bounded status polling, IDENTIFY, sector read/write, and flush operations.
- BIOS QEMU boot with an additional ATA disk. The kernel mounts its FAT32 superfloppy and loads `INIT.SOS` from the root directory; an embedded Init image remains the fallback if no usable disk image is present.
- FAT32 BPB/geometry validation, cluster-to-LBA conversion, FAT entry addressing, bounded cluster-chain traversal, and root-directory 8.3 file read/replacement primitives. A deterministic image builder creates the test volume. QEMU currently verifies the root-file read path, not crash-safe writes.
- A fixed-capacity RAMFS with directories, files, bounded names and file sizes, path resolution, create/list/stat/read/write/unlink, non-empty-directory protection, and a VFS operations adapter. The RAMFS/VFS pair now runs inside an independent Ring 3 FileSystem service and exposes bounded IPC operations for create/remove/stat/open/close/read/write/list with generation-checked file handles.
- A VFS mount table with longest-prefix routing, plus a bounded shell lexer, quoted arguments, path normalization, and a callback-based dispatcher for `help`, `ls`, `cd`, `cat`, `mkdir`, `write`, `run`, and `ps`. The Console is a running interactive Ring 3 serial shell; `ls`, `cd`, `cat`, `mkdir`, and `write` use the independent FileSystem service over IPC. `run` and `ps` are recognized but explicitly report that path-based executable loading and process enumeration are not exposed yet.
- A native user ABI wrapper, nonblocking COM1 read/write syscalls, versioned filesystem service protocol and client, endpoint-creation syscall with explicit rights, process-ID lookup, and wrappers for spawn, IPC, wait, reap, and child status.
- A Ring 3 Init/System Manager that creates separate request/reply endpoints, launches independent FileSystem and Console `.sos` services, delegates only the endpoint rights each service needs, validates each versioned Hello handshake, and remains resident as parent supervisor. A parent-only `ProcessStatus` syscall reports child liveness and exit status; the manager registers, reaps, and restarts both services within bounded restart budgets.
- A fixed-capacity user-space service registry with PID ownership, endpoint binding, state transitions, duplicate rejection, capacity limits, and owner-checked removal. Init registers the Console service after its validated Hello handshake and removes the registration before reaping/restarting it. A general multi-service manager remains pending.
- A host-tested ELF64-to-`.sos` v1 packer and regression tests for storage contracts, RAMFS/VFS, FAT32 root-file handling, service supervision, shell parsing/dispatch, and the service protocol.
- QEMU acceptance covering the Milestone 17 process/IPC/security regressions, the native `.sos` loader, ATA/FAT32 Init loading, Ring 3 Console startup, IPC handshake, wait, and reap. The serial log ends with `SOSOS: BOOT TEST COMPLETE`.

## Ring 3 execution constraints and fault fix

The first end-to-end boot exposed three related user-entry issues:

1. Clang emitted SSE instructions in user binaries even though the kernel does not enable or context-switch FPU/SIMD state. User C++ is now compiled with `-mgeneral-regs-only`, and CI checks the resulting ELF files for SIMD/FPU registers and instructions.
2. The user-entry trampoline did not preserve the kernel's callee-saved registers across arbitrary user execution or fault termination. It now saves/restores RBX, RBP, and R12–R15 around Ring 3 execution.
3. The trampoline's kernel stack frame must remain 16-byte aligned and its exit path must unwind the exact saved frame. The transition frame now uses an aligned 40-byte local area, with the exit stub restoring the matching saved-register layout.

This keeps the current user ABI within the kernel's implemented CPU-state support. SIMD/FPU use must not be enabled for user applications until XSAVE/FXSAVE policy and per-thread FPU state management are implemented and tested.

## Deliberate safety boundaries and remaining work

- FAT32 support is currently limited to validated volume geometry and bounded root-directory 8.3 file operations. Recursive directories, long file names, allocation/free-space management, journaling, and crash-safe update semantics are not implemented.
- Only the boot Init image is loaded from the FAT32 root in the QEMU path. Console is embedded in Init for this bring-up test. General path-based executable loading and a user-space executable/file service remain unfinished.
- RAMFS and VFS remain bounded prototypes; the Ring 3 FileSystem service currently uses an in-memory RAMFS mount, not the ATA/FAT32 volume. File service operations are IPC-accessible, but persistent disk-backed file handles and mounting FAT32 into the user-space VFS remain unfinished.
- The Console service now runs an interactive COM1 shell and routes `ls`, `cd`, `cat`, `mkdir`, and `write` through the independent FileSystem service; `help` and `ps` are available. `run` is parsed but not yet connected to a filesystem-backed `.sos` loader. Input is serial polling, not a PS/2/USB keyboard driver.
- Init now acts as a persistent Ring 3 System Manager for the FileSystem and Console services, using a fixed-capacity service registry, parent-authorized status polling, wait/reap, and bounded restart. A fault-injection test that proves actual service crash/restart behavior remains unfinished.
- The ATA write/flush path exists, but the current QEMU acceptance verifies device identification and sector reads; it does not yet qualify persistent FAT32 writes or recovery behavior.
- The native loader remains fixed-layout x86-64 `.sos` v1. There is no in-kernel ELF loader, relocation/PIE, dynamic linker, shared-library loader, or package manager.
- Fixed capacities, single-core execution, and local interrupt masking remain. There is no SMP-safe synchronization or remote TLB shootdown.
- UEFI, ACPI/APIC, PCI, USB, network stack, GUI/desktop, and Linux/Windows application compatibility remain outside this milestone.

## Acceptance

- Host tests validate bounds and malformed metadata before device I/O.
- Kernel and user-space builds retain freestanding constraints and W^X process loading.
- User ELF checks reject SIMD/FPU register usage until the kernel implements FPU context switching.
- QEMU BIOS acceptance preserves the Milestone 17 regression markers and verifies FAT32 Init loading, Ring 3 service startup, IPC handshake, process wait/reap, and the final boot-complete marker.
- Every service boundary validates message version, operation, and payload length.
