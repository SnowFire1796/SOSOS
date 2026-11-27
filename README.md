# SOSOS

**SOSOS** is an independent, open-source operating-system project built around a custom microkernel, a native application and package format, a purpose-built desktop environment, and carefully isolated compatibility environments.

SOSOS is not a Linux distribution and does not use the Windows or Linux kernel. Compatibility with software from other operating systems is provided by separate user-space runtimes and ABI layers.

> **Project status:** Architecture and roadmap definition. The repository is being established; no claim of a bootable or production-ready operating system is made yet.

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

## Current priorities

1. Establish reproducible cross-compilation and emulator-based development.
2. Build and test the custom BIOS/UEFI boot path.
3. Bring up a minimal x86-64 kernel.
4. Implement memory management, scheduling, IPC, and capability primitives.
5. Move essential services and drivers into isolated user space.
6. Define and implement the native executable and package formats.
7. Add storage, networking, graphics, and desktop services.
8. Add compatibility environments only after the native platform is stable.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Implementation roadmap](docs/ROADMAP.md)
- [Bootloader design](docs/BOOTLOADER.md)
- [Security model](docs/SECURITY.md)
- [Executable and package formats](docs/FORMATS.md)
- [Compatibility strategy](docs/COMPATIBILITY.md)
- [Release process](docs/RELEASES.md)

## Build and test philosophy

All early development must be testable in QEMU before requiring physical hardware. Changes to boot, memory management, IPC, and security must include focused tests or documented manual test procedures. A feature is not considered complete merely because it compiles.

## License

The project is intended to be fully open source. A repository-wide license must be selected and added before distributing source releases; until then, do not assume that a license has been granted.
