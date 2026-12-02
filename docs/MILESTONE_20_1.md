# Milestone 20.1 — Integration Integrity and Failure-Path Hardening

**Status:** Implementation complete; push and pull-request CI passed on the current head; awaiting merge.  
**Pull request:** [#22 — M20.1 Integration Integrity](https://github.com/SnowFire1796/SOSOS/pull/22)  
**Base:** M20 merge commit `e5480c49b8ec1c875951cf0f3d664e114fb642bd`  
**Branch:** `milestone-20-1-integration-integrity`  
**Scope:** Correctness fixes and evidence for the existing M20 architecture. No UEFI, SMP, networking, graphics, new filesystem, or compatibility subsystem is introduced.

## Why this follow-up exists

A post-merge source audit found that several M20 claims were ahead of the actual code:

- Address-space teardown discarded PMM release failures and could lose ownership information after a partial release.
- The ProcessList syscall retained a four-entry kernel stack buffer even though the process table had become dynamic.
- E820 documentation still said 32 records although the BIOS stage 2 accepts 256.
- The README and milestone/PR records did not consistently reflect the merged state.
- PMM metadata placement required a contiguous 32 MiB usable range, but this important boot-time constraint was not explicit in the architecture summary.

## Implemented corrections

### 1. Retryable address-space teardown

`address_space_destroy` now has an explicit `destroying` state and uses the ownership ledger as a progress record.

- The active address space is switched to the kernel root before any owned frame is reclaimed.
- Each user leaf mapping is detached before its frame is returned to PMM.
- The mapping's physical-frame ownership token is cleared only after PMM confirms the release.
- If release fails, the previous PTE is restored and the ownership record remains intact.
- Empty PT pages are detached from their PDE before release; a failed release restores the PDE.
- The user PD is detached from the PDPT before release; a failed release restores the PDPT entry.
- The per-address-space PDPT and root are released in order, with parent references restored on failure.
- The slot remains generation-valid but unavailable to normal operations while teardown is incomplete. A later destroy call can resume from the retained ownership state.
- Process-owned address spaces are marked before publication and are never reclaimed by the orphan-address-space sweep. Process records retain a cleanup-pending state after teardown failure; parent-owned records remain retryable through ReapProcess, while unpublished/orphaned records are retried by the process manager.
- Mapping metadata is released last; the slot is recycled and its generation advanced only after all owned resources have been released.

The shared `resource_detail::release_owned` helper clears an ownership token only after a successful release. A host test injects a failed release followed by a successful retry. QEMU acceptance exercises normal process/address-space destruction through repeated child spawn, exit, wait, and reap.

This does not claim an SMP teardown protocol. The existing single-core/local-TLB assumptions remain in force.

### 2. ProcessList no longer has a hidden four-child ceiling

The syscall now allocates kernel scratch space according to the smaller of the caller's requested capacity and the current number of direct children. It does not allocate the full user-requested capacity when that would be unnecessary.

ABI v1 semantics are now explicit:

- RDI: user PID output buffer.
- RSI: output capacity, from zero through `UINT32_MAX`.
- RDX: writable pointer receiving the number of entries copied.
- RAX: total number of direct children observed.
- Capacity zero is a count-only query.
- A short buffer receives a bounded prefix and is not treated as an error.

The enumeration logic is isolated in `process_list.hpp` and host-tested for zero-capacity queries, short buffers, full buffers, and parent isolation.

QEMU acceptance starts five additional children alongside the three existing services, forcing the process table beyond its original initial capacity. It verifies count-only, partial-capacity, and eight-entry enumeration, validates that only direct-child PIDs are returned, then waits for and reaps all five children.

### 3. PMM bitmap placement across fragmented E820 maps

The two 16 MiB PMM bitmaps are now located independently. The second search excludes the first allocation, and both searches honor enabled usable E820 records while skipping reserved, disabled, and unknown overlaps. The allocator also excludes the 64–65 GiB user window and 511–512 GiB guarded-kernel-stack window so the metadata remains addressable under process page tables. The PMM no longer requires a single 32 MiB contiguous region. A host test uses a fragmented map with a reserved overlap and verifies that the two 16 MiB extents are independently selected.

Each bitmap still requires a contiguous 16 MiB extent. Fully page-scattered backing remains future allocator work.

### 4. Documentation and repository-state reconciliation

- BIOS boot documentation now says 256 E820 records, matching `boot/bios/stage2.S`.
- User ABI and Process/IPC documentation describe the actual ProcessList capacity and count-query behavior.
- Architecture documentation records retryable teardown and the PMM metadata placement constraint.
- README now identifies M20 as part of the current prototype and links to the M20/M20.1 records.
- M20's record now identifies PR #21 as merged and points to this follow-up for post-merge corrections.

## Explicitly retained limitations

These are not silently reclassified as completed features:

- PMM now finds two independent 16 MiB contiguous usable extents for its bitmaps, which removes the previous single-32-MiB-run requirement. Each bitmap still needs its own 16 MiB contiguous extent; page-scattered bitmap backing or a virtual metadata mapping remains future allocator work.
- The buddy allocator still uses one contiguous arena.
- Address-space teardown is single-core and uses local TLB behavior; no remote shootdown or SMP-safe reclamation is claimed.
- The kernel does not yet expose deterministic PMM fault injection for every live-kernel teardown stage. The release-token primitive is failure-injection tested on the host; full teardown is exercised in QEMU under normal PMM operation.
- Physical BIOS/chipset/USB/RAM-map smoke testing remains outstanding.
- Demand paging, COW, process memory/CPU quotas, generic capability objects, UEFI, APIC/SMP, networking, GUI, package management, and compatibility runtimes remain outside M20/M20.1.

## Acceptance checklist

- [x] Address-space destruction retains ownership after failed leaf/table releases and supports retry.
- [x] Failed release does not clear the resource ownership token.
- [x] Host test covers failed release, retained token, successful retry, and zero-token no-op.
- [x] ProcessList has no fixed four-child kernel buffer.
- [x] ProcessList count-only and bounded-copy semantics are tested.
- [x] QEMU acceptance covers more than four direct children and process-table growth.
- [x] PMM bitmap placement uses two independent 16 MiB extents and is host-tested against fragmented E820 records.
- [x] E820 documentation matches the 256-record bootloader limit.
- [x] README, architecture, ABI, Process/IPC, and milestone records describe the same implementation.
- [x] Final branch-head static, BIOS image, and QEMU acceptance CI passed on the push and pull-request runs for the current PR head.
- [ ] Physical-machine smoke test is separate from CI and remains outstanding.

