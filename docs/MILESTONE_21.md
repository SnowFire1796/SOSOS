# Milestone 21 — Core Desktop Foundation

**Status:** In progress. Implemented foundations are separated from planned desktop capabilities.
**Branch:** `milestone-21-core-desktop`
**Base:** M20.1 main head `ce3736b234bd6d97002fd278a05d28f6ed44e241`

## M21.1 — BIOS framebuffer and software-rendering foundation
- [x] BootInfo v2 carries a validated linear-framebuffer description.
- [x] BIOS stage 2 enumerates VBE modes and requests a 32-bit direct-color linear framebuffer (minimum 800x600).
- [x] Kernel validates dimensions, pitch, physical bounds, and RGB masks before drawing.
- [x] Bounded software renderer draws the initial SOSOS core-desktop composition.
- [x] Host tests cover framebuffer validation, RGB packing, clipping, and malformed modes.
- [ ] User-space Display Service, capability-mediated framebuffer mapping, and shared surfaces.
- [ ] QEMU screenshot acceptance and physical-machine smoke test.

The initial renderer is a kernel-owned bring-up path, not the final service boundary. The 64-byte IPC protocol is control-plane transport only; pixels must use explicitly granted shared memory.

## M21.2 — UI framework and input abstraction
- [x] UI value types, theme primitives, widget kinds, event vocabulary, and deterministic flex layout foundation.
- [x] Normalized pointer protocol includes mouse, touchscreen, and pen metadata.
- [x] Bounded software surface renderer with clipping, alpha blending, line drawing, and a minimal ASCII glyph rasterizer.\n- [x] Account permission policy and session lifecycle model (credential verification remains external).\n- [x] Fixed-capacity widget tree, z-order hit testing, focus navigation, pointer capture, and dirty-state invalidation.\n- [ ] Full text shaping, accessibility semantics, and display-service renderer backend.
- [ ] Generic HID, absolute touch, pen digitizer reports, hot-plug, and input routing.
- [ ] Unicode, shaping, BiDi, RTL/LTR, and keyboard layouts.

Current hardware input remains PS/2 plus UHCI USB 1.1 boot keyboard/mouse. Touch and pen are protocol groundwork only.

## M21.3 — Session, accounts, and desktop shell
- [x] Initial versioned-in-source account record and role/permission policy model.\n- [x] Session create/lock/unlock/end state machine.
- [ ] Persistent account database, reviewed password hashing, and credential verifier integration; no custom hash or plaintext credential storage.
- [ ] Kernel-enforced capability-backed authorization and per-user file/process isolation.
- [ ] Graphical login, session create/lock/logout, and multi-user lifecycle.
- [ ] Interactive shell, cursor, application launch, and recovery.

## Performance and display policy
- Software rendering is the required baseline; GPU acceleration is not claimed.
- Initial BIOS display target is at least 800x600. Applications must use logical dimensions and scale-aware layout.
- VBE is only the current BIOS provider; future GOP/native providers must populate the same display descriptor.
- Optional effects must be tiered for constrained hardware.
- Device cache policy and revocable display capabilities are required before production service status.

## Definition of done
M21 is complete only after display discovery/recovery, composition, input routing, UI lifecycle, interactive shell, account/session boundaries, and graphical login are implemented and tested in QEMU. A static welcome screen is not a complete desktop.
