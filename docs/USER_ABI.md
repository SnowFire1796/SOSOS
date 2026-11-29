# SOSOS User ABI v1

**Status:** Contract and host-tested validation primitives only. No user-mode entry,
SYSCALL MSR setup, syscall dispatcher, or untrusted process execution is enabled.

## Purpose

This document freezes the initial x86-64 user/kernel calling convention before
Ring 3 is enabled. It is not a claim that user mode is implemented. Kernel code
must not treat a pointer as safe merely because it is canonical: the complete
range must be checked against the user window and the active process mapping.

## Address-space policy

- User virtual addresses are in the lower canonical range
  `0x0000000000010000..0x00007FFFFFFFFFFF`.
- The null/low 64 KiB region is intentionally excluded.
- A non-empty buffer must fit completely in that interval.
- Range validation uses subtraction after validating the start, avoiding
  `address + size` overflow.
- A zero-length range performs no access; null is accepted only for size zero.
- These helpers validate numerical bounds only. A future copy-in/copy-out
  implementation must also validate page presence, user permissions, mapping
  lifetime, and partial-page boundaries while preventing TOCTOU races.

## Syscall register ABI

| Register | Meaning |
|---|---|
| RAX | syscall number; return value |
| RDI | argument 0 |
| RSI | argument 1 |
| RDX | argument 2 |
| R10 | argument 3 |
| R8 | argument 4 |
| R9 | argument 5 |
| RCX | clobbered by SYSCALL/SYSRET |
| R11 | user RFLAGS snapshot; clobbered |

Version 1 reserves these numbers:

| Number | Name | Intended meaning |
|---:|---|---|
| 0 | Exit | terminate current process |
| 1 | Yield | voluntarily yield the CPU |
| 2 | ConsoleWrite | write a bounded byte range to the console service |

The numbers are identifiers, not enabled kernel services. Until process
isolation, validated privilege transitions, and dispatcher policy are complete,
all user-mode syscall execution remains disabled.

## Return-state policy

A return context must have both RIP and RSP inside the user address window.
RSP must be 16-byte aligned. The RFLAGS sanitizer preserves only arithmetic
condition flags, forces bit 1 and IF, and clears privileged or hazardous state
including IOPL, NT, TF, DF, RF, VM, AC, VIF, and VIP.

The final SYSRET path must additionally validate canonicality for the active
CPU mode, selectors, stack mapping and permissions, and the process address
space. A SYSRET-specific audit is required before enabling the instruction;
IRETQ may be preferable for exceptional or non-standard return contexts.

## Implementation boundary

The current kernel still has one bootstrap page-table root and no Ring 3 process
isolation. These helpers are pure policy/ABI primitives and host-tested; they
must not be wired to an entry path until separate address spaces, user-copy
routines, syscall MSR configuration, and QEMU privilege-boundary tests exist.
