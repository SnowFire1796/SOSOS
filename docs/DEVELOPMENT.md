# SOSOS Development Environment

## Current implementation boundary

The repository now contains the first freestanding x86-64 kernel ELF build target. It is a kernel-entry prototype, **not a bootable disk image and not a completed bootloader**. The entry point assumes that a future SOSOS BIOS or UEFI loader has already entered 64-bit mode, established a usable address space, and passed a pointer to `BootInfoV1` in `RDI`.

The current kernel initializes COM1, validates the fixed-size version-1 boot-information header, reports the firmware identifier, and halts. It does not yet initialize paging, interrupts, a physical memory manager, or a scheduler.

## Required host tools

- Clang and Clang++ with x86-64 target support.
- LLVM LLD (`ld.lld`).
- GNU Make.
- POSIX shell and standard text utilities (`grep`, `awk`).
- `readelf` (GNU binutils or LLVM equivalent) for the ELF structural check.

A full cross GCC toolchain is not required for this first target. The build explicitly selects `x86_64-elf` and uses freestanding compiler flags to avoid host OS headers and runtime libraries.

## Build and verify

From the repository root:

```sh
make clean
make
make verify
```

The output is `build/sosos-kernel.elf`. The verification script checks that it is a 64-bit x86-64 ELF executable, has a non-zero entry point, and exports `_start` and `kernel_main`.

Tool names can be overridden, for example:

```sh
make CLANG=clang CLANGXX=clang++ LD_LLD=ld.lld READELF=readelf
```

## Boot-information ABI v1

`kernel/include/sosos/boot_info.hpp` defines a 24-byte header:

| Field | Type | Meaning |
|---|---|---|
| `magic` | `uint64_t` | `SOSOSBI1` magic value |
| `version` | `uint32_t` | Header version, currently 1 |
| `struct_size` | `uint32_t` | Total structure size in bytes |
| `firmware` | `uint32_t` enum | 1 = BIOS, 2 = UEFI |
| `reserved` | `uint32_t` | Must be zero for v1; reserved for compatible extension |

The loader must pass a valid, readable pointer in `RDI`; the kernel currently validates the header fields but does not yet have page-table or physical-memory metadata to independently validate the pointer's mapped range. The structure is a deliberately minimal bootstrap contract and will be extended only through explicit versioning and compatibility rules.

## Reproducibility and limitations

- The linker build ID is disabled and output paths are deterministic.
- Build products are ignored by Git and must not be committed.
- Compiler and linker versions should be recorded when publishing artifacts.
- `make verify` is a structural ELF test, not a boot test.
- QEMU boot testing is not available until a real BIOS/UEFI loader and disk-image target exist.
