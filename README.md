# SOSOS

**SOSOS** is an independent, open-source operating-system project built around a custom microkernel, a native application and package format, a purpose-built desktop environment, and carefully isolated compatibility environments.

SOSOS is not a Linux distribution and does not use the Windows or Linux kernel. Compatibility with software from other operating systems is provided by separate user-space runtimes and ABI layers.

> **Project status:** Early kernel-entry prototype and architecture baseline. The repository does not yet contain a bootloader or a bootable disk image; no bootability or production-readiness claim is made.

## Design goals

- Independent kernel and system services.
- Custom bootloader supporting legacy BIOS and UEFI.
- C++20-or-newer freestanding implementation with architecture-specific Assembly.
- Initial execution target: x86-64; architecture boundaries designed for x86, ARM64, and RISC-V.
- Capability-oriented security, process isolation, and sandboxing.
- Native `.sos` executable and package formats.
- Custom desktop environment and native application framework.
- FAT32, EXT4, and NTFS support, introduced incrementally.
- POSIX, Linux, Windows, DOS, and script compatibility as separate projects with explicit scope.
- Ethernet, Wi-Fi, Bluetooth, and Internet support through independent services and drivers.
- Nightly, Alpha, Beta, and Stable release channels.

## Current implementation

- Freestanding x86-64 kernel ELF entry prototype.
- Versioned 24-byte bootstrap handoff header.
- COM1 serial diagnostics and defensive header-field checks.
- Clang/LLD Makefile build and ELF structure verification.
- GitHub Actions build-and-verify workflow.

The kernel entry assumes a future loader has already entered 64-bit mode and passed a valid handoff pointer in `RDI`. Paging, memory management, interrupt handling, scheduling, user space, and the custom BIOS/UEFI bootloader are not implemented yet.

## Build and verify

Requirements: Clang/Clang++, LLVM LLD, GNU Make, and `readelf`.

```sh
make clean
make
make verify
```

See [Development Environment](docs/DEVELOPMENT.md) for toolchain details, the handoff ABI, and current limitations.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Implementation roadmap](docs/ROADMAP.md)
- [Bootloader design](docs/BOOTLOADER.md)
- [Security model](docs/SECURITY.md)
- [Executable and package formats](docs/FORMATS.md)
- [Compatibility strategy](docs/COMPATIBILITY.md)
- [Release process](docs/RELEASES.md)
- [Development environment](docs/DEVELOPMENT.md)

## License

The project is intended to be fully open source. A repository-wide license must be selected and added before distributing source releases; until then, do not assume that a license has been granted.
