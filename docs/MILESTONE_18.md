# Milestone 18 — SOSOS System Infrastructure & Userland Foundation

**Target:** SOSOS v0.2 — Native System Environment  
**Base:** Milestone 17 merge commit `a5f103dd682c247e8ff124c1b73670c005d13db2`.

## Architecture contract

The kernel remains a mechanism layer. User-space services own policy and higher-level resource management. Service messages are versioned, bounded, and transported over the existing endpoint IPC. The native executable remains the fixed-layout x86-64 `.sos` v1 format until a separately versioned format is designed.

## Added foundations in this branch

- A bounded block-device contract with mandatory 512-byte sectors, overflow-safe LBA range validation, and separate read/write capability checks.
- A fixed-capacity RAM filesystem implementation with directories, files, bounded names and file sizes, path resolution, create/list/stat/read/write/unlink, and non-empty-directory protection.
- FAT32 BPB and geometry validation, cluster-to-LBA conversion, FAT entry addressing, and bounded cluster-chain primitives. This is a format/driver foundation, not yet a complete production FAT32 VFS mount implementation.
- A small native user ABI wrapper header for existing syscall numbers and a versioned service-message protocol.
- A bounded service-supervision state machine with explicit restart policy and retry limits.
- A shell command lexer with quoted arguments and path normalization primitives.
- Host regression tests for the storage contracts, RAMFS, service supervision, shell parsing, and service protocol.

## Deliberate safety boundaries

The ATA PIO transport, filesystem-backed executable loader, full recursive FAT32 directory operations, crash-safe FAT updates, user-space Init/System Manager execution, and end-to-end shell-to-service integration require separate integration and QEMU acceptance. No claim is made that the branch has a complete boot-to-shell environment until those paths are implemented and tested. Fixed-capacity RAMFS is a bring-up filesystem, not a persistent filesystem.

## Acceptance

- Host tests validate bounds and malformed metadata before any device I/O.
- Kernel builds retain freestanding constraints and W^X process loading.
- QEMU serial acceptance preserves all Milestone 17 regression markers.
- Every service boundary validates message version, operation, and payload length.
