# SOSOS Custom Bootloader

**Decision:** SOSOS will use a custom bootloader. Third-party bootloaders may be used temporarily as development references or test tools, but they are not the product bootloader.

## Firmware targets

The first supported boot target is x86-64 with two independent entry paths:

- Legacy BIOS: a staged disk boot path constrained by BIOS interfaces and disk layout.
- UEFI: a native UEFI application in PE/COFF format, using UEFI protocols and memory services before leaving boot services.

Supporting BIOS and UEFI does not mean one binary can be used for both. The firmware-specific front ends converge on a common loader core and kernel handoff contract where practical.

## Responsibilities

1. Discover boot media and locate a kernel image.
2. Validate image metadata, architecture, version, and integrity.
3. Collect the firmware memory map and relevant hardware/boot information.
4. Load the kernel and required boot modules into safe memory regions.
5. Initialize the minimum display and serial diagnostics available.
6. Establish the documented boot information structure.
7. Transfer control to the kernel entry point under a defined CPU state.

## Security

- Validate all lengths, offsets, alignment, and address ranges before loading.
- Reject malformed or unsupported kernel images.
- Avoid trusting filesystem metadata or configuration data without bounds checks.
- Define a signed-image format and key-management model before production Secure Boot claims.
- Keep recovery behavior available if an update or kernel image is invalid.

UEFI Secure Boot integration is a later hardening milestone. A custom UEFI loader is not automatically trusted by Secure Boot; signing, trust enrollment, revocation, and key ownership must be designed explicitly.

## Kernel handoff contract

The handoff structure must be versioned and describe at least:
- Boot protocol version and firmware mode.
- Kernel physical load address and image bounds.
- Memory map and reserved regions.
- Framebuffer details, if available.
- ACPI tables or other platform description pointers, when available.
- Boot device identity and module list.
- Entropy seed, if a trustworthy source is available.

The kernel must validate the handoff structure again. It must not assume that a pointer or length supplied by the loader is valid.

## Testing

- QEMU BIOS and QEMU OVMF/UEFI boot tests.
- Missing disk, corrupt image, unsupported architecture, and insufficient-memory tests.
- Memory-map boundary and overlap tests.
- Repeated cold and warm boot tests.
- Physical hardware testing only after emulator behavior is stable.
