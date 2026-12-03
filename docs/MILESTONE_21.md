# Milestone 21 — Core Desktop Foundation

**Status:** In progress — implementation foundations exist; final service integration and graphical login remain open.

## M21.1 — Framebuffer and display service
- [x] BootInfo v2 carries a validated VBE linear-framebuffer descriptor.
- [x] BIOS stage 2 enumerates VBE modes and requests a 32-bit direct-color linear framebuffer.
- [x] Kernel validates dimensions, pitch, physical bounds, and RGB masks before drawing.
- [x] Bounded kernel-owned bring-up renderer draws the initial SOSOS composition.
- [x] Host tests cover framebuffer validation, RGB packing, clipping, and malformed modes.
- [x] Bounded user-space Display Service model: generation-tagged handles, per-process surface ownership, bounded positioning/clipping, z-order, damage validation, owner revocation, and deterministic software composition.
- [x] Kernel-enforced owner-scoped shared-memory objects: bounded page allocation, generation-tagged handles, direct-child/self mapping, NX user mappings, owner-only revocation across all address spaces, and teardown on process exit.
- [ ] Replace the Display Service's raw pixel pointer model with those shared-memory mappings and map the validated physical framebuffer only into the privileged display service.
- [ ] Launch the Display Service as a supervised Ring 3 process, connect its shared surface to the framebuffer, and route input events to it.
- [x] QEMU graphical output capture and pixel-level assertions for the current kernel bring-up desktop (minimum 800x600, accent stripe, and background pixels).
- [x] QEMU Ring 3 parent/child shared-memory integration test: child writes to a kernel-granted shared page, unauthorized child revocation is denied, parent verifies data and revokes the mapping.

The Display Service model is not yet a privileged cross-process mapping implementation. The kernel now provides a separate owner-scoped shared-memory capability API; it is exercised by a QEMU parent/child test, but the Display Service has not yet been migrated to it. Composition currently redraws every visible surface in stable z-order; damage is tracked for clients but is not yet used for incremental repaint. IPC remains control-plane transport; pixel buffers use explicit shared-memory grants.

## M21.2 — UI framework and input abstraction
- [x] UI value types, theme primitives, widget kinds, event vocabulary, and deterministic flex layout.
- [x] Normalized pointer protocol for mouse, touch, and pen metadata.
- [x] Bounded software renderer with clipping, alpha blending, line drawing, and minimal ASCII glyph rasterization.
- [x] Fixed-capacity widget tree, hit testing, focus navigation, pointer capture, and dirty-state invalidation.
- [ ] Full text shaping, Unicode, BiDi/RTL/LTR, accessibility semantics, and font service.
- [x] Bounded host-tested input-routing policy: per-client bounds/z-order, focus-directed key delivery, pointer hit testing, drag capture, and client teardown.
- [x] Ring 3 Input service routes live keyboard and mouse events through the policy to the logical Console client over its existing IPC event channel.
- [ ] Multi-client registration/focus management and per-client IPC routing integrated with the Display Service.
- [ ] Generic HID, absolute touch, pen digitizer reports, and hot-plug.

Current hardware input remains PS/2 plus UHCI USB 1.1 boot keyboard/mouse. The live Ring 3 Input service uses one stable logical Console client; dynamic multi-client registration and Display Service integration are still open. Touch and pen support is protocol groundwork only.

## M21.3 — Accounts, sessions, and graphical login
- [x] Account record type with role and explicit permission-bitmask policy.
- [x] Session create/lock/unlock/end state machine with an external credential-verifier boundary.
- [ ] Persistent account database and integration with a reviewed password-hash verifier (e.g. a vetted Argon2id implementation); no custom password hash or plaintext credential storage.
- [ ] Kernel-enforced capability-backed authorization and per-user file/process isolation.
- [ ] Graphical login, session create/lock/logout, and multi-user lifecycle.
- [ ] Interactive desktop shell, cursor, application launch, and recovery.

## Security and performance requirements
- Software rendering is the required baseline; GPU acceleration is not claimed.
- Initial BIOS display target is at least 800x600. Applications use logical dimensions and scale-aware layout.
- No user process receives the physical framebuffer address.
- Surface mappings must be revocable, bounded, and owner-checked by the kernel before untrusted clients are enabled.
- Optional effects must be tiered for constrained hardware.

## Definition of done
M21 is complete only after shared-memory capability enforcement, Ring 3 Display Service integration, display/input routing, text/accessibility support, persistent account verification and authorization boundaries, graphical login/session lifecycle, and QEMU screenshot acceptance are implemented and tested. A host-side model test or static welcome screen does not complete the desktop milestone.
