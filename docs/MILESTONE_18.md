# Milestone 18 — Native System Environment & Userland Foundation

**Target:** SOSOS v0.2 — Native System Environment  
**Base:** Milestone 17, followed by the merged M18 foundation PR.

## Architecture contract

The kernel provides mechanisms; Ring 3 services own filesystem namespace, file operations, service policy, and higher-level resource management. Service messages are versioned and bounded over endpoint IPC. The kernel exposes only capability-gated block-device operations to the FileSystem service. The boot path has one deliberate exception: the kernel's early boot loader reads `INIT.SOS` from the FAT32 volume before the user-space FileSystem service exists.

The native executable format remains fixed-layout x86-64 `.sos` v1. This milestone does not introduce an ELF runtime, dynamic linker, or package manager.

## Implemented and QEMU-verified

### Storage and VFS

- An x86-64 ATA PIO LBA28 driver with bounded polling, IDENTIFY, sector read/write, and cache flush when the device advertises support.
- A bounded 512-byte block-device contract with overflow-safe LBA validation. Ring 3 block-info/read/write/flush syscalls require a parent-delegated storage capability and transfer one sector per call.
- BIOS boot from a FAT32 superfloppy. The kernel validates volume geometry and loads `INIT.SOS` from the root directory; an embedded Init image remains the fallback if the disk is unavailable.
- The Ring 3 FileSystem service independently mounts the FAT32 volume through the block syscalls. FAT32 path operations execute in user space, not in kernel file-level syscalls.
- FileSystem startup is read-only with respect to the persistent FAT32 volume; mutations occur only through validated FileSystem IPC requests.
- The FileSystem service owns a VFS with longest-prefix routing:
  - `/` → persistent FAT32 volume.
  - `/tmp` → fixed-capacity volatile RAMFS.
- The FAT32 implementation supports validated geometry, bounded cluster-chain traversal, 8.3 names, nested directory lookup, stat/list, file and directory creation, range reads, bounded in-place writes, unlink, and empty-directory removal.
- A fixed-capacity RAMFS provides directories/files, bounded names and sizes, path resolution, create/list/stat/read/write/unlink, and non-empty-directory protection.
- FileSystem IPC provides create/remove/stat/open/close/read/write/list. File handles are generation-tagged; the generation seed changes with the service process identity, so handles from a previous service instance do not alias new handles.
- QEMU tests persistent FAT32 file operations and separately verifies longest-prefix routing to the volatile `/tmp` RAMFS mount.

### User-space services and supervision

- Ring 3 Init acts as the System Manager. It creates service endpoints, starts independent FileSystem and Console services, delegates attenuated endpoint rights, validates versioned Hello handshakes, registers services, checks child status, waits/reaps exited children, and applies bounded restart budgets.
- Init delegates raw block-device access only to the FileSystem child. The Console service is explicitly tested and denied direct block-device access; it reaches files only through FileSystem IPC.
- The FileSystem service is deliberately fault-injected in Ring 3. The kernel contains the user fault, the manager observes exit status `-14`, waits/reaps the process, restarts the service, and verifies that persistent FAT32 data remains accessible while the new `/tmp` RAMFS starts empty.
- The Console is an interactive COM1 serial shell with `help`, `ls`, `cd`, `cat`, `mkdir`, `write`, `run`, and `ps`.
- `run` reads a native `.sos` executable through FileSystem IPC, validates its bounded image size, spawns it in Ring 3, waits for completion, and reaps it. `ps` lists the Console's direct child PIDs.
- The FAT32 test image contains a small `SAMPLE.SOS`. Init reads it through the FileSystem service, executes it as a Ring 3 process, and verifies its successful exit. This exercises the same disk-backed loading path used by the shell's `run` command.

### ABI, executable format, and safety

- The native `.sos` v1 packer and kernel validator agree on a 64 KiB maximum image, bounded text, a 48 KiB read-only segment, a 32 KiB combined data/BSS segment, and 1–12 stack pages.
- W^X process loading, argv/envp stack construction, process spawn/wait/reap, parent-only status and process-list operations, endpoint capability transfer, IPC backpressure/timeouts/cancellation, and user-fault containment remain covered by regression tests.
- User C++ is compiled with `-mgeneral-regs-only`; SIMD/FPU state is not enabled or context-switched. The user-entry trampoline preserves the kernel's callee-saved registers and stack alignment.
- The kernel remains single-core and uses local interrupt masking; the implementation does not claim SMP-safe synchronization or remote TLB shootdown.

## Validation

The required CI workflow performs:

1. BIOS image build and symbol diagnostics.
2. Static image, ABI, FAT32, RAMFS/VFS, service-protocol, shell, and `.sos` packer tests.
3. QEMU BIOS boot with the Milestone 17 process/IPC/security regressions.
4. FAT32 Init loading, Ring 3 FileSystem/Console startup, delegated block I/O, FAT32 file operations, VFS `/tmp` RAMFS operations, FileSystem fault/reap/restart, disk-loaded `.sos` execution, Console storage isolation, process status/list, and the final `SOSOS: BOOT TEST COMPLETE` marker.

## Deliberate limits

- FAT32 supports 8.3 short names only; long file names, partition-table parsing, a general free-space manager, directory growth beyond the bounded existing cluster chains, journaling, and crash-consistent atomic updates are not implemented.
- FileSystem in-place writes are bounded to 512 bytes per file update. The Console's current `run` buffer is bounded to 4 KiB. These are explicit prototype limits, not claims of a general-purpose filesystem.
- The `/tmp` RAMFS is volatile, with 8 nodes and 256 bytes of file data per node. It is reset when the FileSystem service restarts.
- The QEMU restart test validates service-fault containment and service-level recovery; it does not qualify power-loss recovery or FAT32 crash consistency.
- The Console is serial-only. There is no PS/2 or USB keyboard driver, GUI, or desktop.
- The service images are embedded in Init for reliable bring-up. The FAT32 image also carries test executables; a general package manager and dynamic service discovery/installation workflow are not part of this milestone.
- There is no relocation/PIE, dynamic linker, shared-library loader, or package manager.
- UEFI, ACPI/APIC, PCI, USB, networking, Linux/Windows application compatibility, SMP synchronization, and remote TLB shootdown remain outside this milestone.

## Acceptance

- Host tests validate bounds and malformed metadata before device I/O.
- Kernel and user-space builds retain freestanding constraints and W^X process loading.
- User ELF checks reject SIMD/FPU register usage until the kernel implements FPU context switching.
- QEMU BIOS acceptance preserves the Milestone 17 regressions and verifies the complete native user-space bring-up path described above.
- Every service boundary validates message version, operation, and payload length.
