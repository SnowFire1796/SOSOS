# Milestone 21 — Core Desktop Foundation

**Status:** In progress — implementation foundations exist; final service integration and graphical login remain open.

## M21.1 — Framebuffer and display service
- [x] BootInfo v2 carries a validated VBE linear-framebuffer descriptor.
- [x] BIOS stage 2 enumerates VBE modes and requests a 32-bit direct-color linear framebuffer.
- [x] Kernel validates dimensions, pitch, physical bounds, and RGB masks before drawing.
- [x] Bounded kernel-owned bring-up renderer draws the initial SOSOS composition.
- [x] Host tests cover framebuffer validation, RGB packing, clipping, and malformed modes.
- [x] Bounded user-space Display Service model: generation-tagged handles, per-process surface ownership, bounded positioning/clipping, z-order, damage validation, owner revocation, and deterministic software composition.
- [x] Kernel-enforced owner-scoped shared-memory objects: bounded page allocation, generation-tagged handles, owner-to-child mapping plus explicit target-side grants for other processes, NX user mappings, owner-only revocation across all address spaces, and teardown on process exit.
- [x] Live Ring 3 Display Service uses bounded shared-memory canvas/window surfaces; surface pointers are derived from its own mapped objects, never supplied by an untrusted client.
- [x] Kernel-mediated presentation syscall validates the delegated Display capability, dimensions, stride, user range, and copies each row to the kernel-owned framebuffer; physical framebuffer memory is never mapped into user space.
- [x] Init supervises a Ring 3 Display Service, delegates its display capability, and requires a successful present before its Hello handshake.
- [x] Dynamic client-owned shared surfaces: clients reserve bounded mapping slots, grant their shared-memory object to the Display Service, and the compositor maps it into its own address space. Owners can attach, move, request full-surface damage, and detach; owner exit revokes mappings and the compositor removes stale surfaces before composition; a Display-only liveness query periodically reclaims abandoned reservations even when no further client message arrives.
- [x] QEMU screenshot acceptance checks the Ring 3 Display Service and dynamic application surface (minimum 800x600, accent stripe, background, and a client title-bar pixel), paired with a serial marker emitted only after the present syscall succeeds.
- [x] QEMU Ring 3 parent/child shared-memory integration test: child writes to a kernel-granted shared page, unauthorized child revocation is denied, parent verifies data and revokes the mapping.

The supervised Display Service owns a shared-memory desktop canvas and supports up to 32 dynamically registered client surfaces. A client reserves a compositor slot, receives a bounded virtual mapping address, grants its shared-memory object to the Display Service, and the compositor maps it into its own address space before attaching it. The server verifies the mapping through SharedInfo before dereferencing it. Move, damage, and detach requests are owner-checked. The kernel retains the physical framebuffer mapping and accepts only delegated presentation calls. Composition uses a bounded 64-region damage queue; damaged rectangles are cleared and recomposed in stable z-order, with a safe full-frame fallback on queue overflow. The framebuffer presentation syscall still copies the full frame.

## M21.2 — UI framework and input abstraction
- [x] UI value types, theme primitives, widget kinds, event vocabulary, and deterministic flex layout.
- [x] Normalized pointer protocol for mouse, touch, and pen metadata.
- [x] Bounded software renderer with clipping, alpha blending, line drawing, and minimal ASCII glyph rasterization.
- [x] Fixed-capacity widget tree, hit testing, focus navigation, pointer capture, and dirty-state invalidation.
- [x] Strict UTF-8 scalar decoding, Unicode scalar validation, PSF2 bitmap-font parsing with Unicode cmap lookup, bounded RTL/LTR directional-run reordering, and a font-backed UTF-8 renderer.
- [x] Accessibility roles, accessible names/descriptions, state flags, and a validated semantic snapshot API for UI widgets.
- [ ] Full UAX #9 BiDi embeddings/isolates, Arabic joining/shaping, grapheme-cluster layout, and a bundled production-quality Unicode font asset.
- [x] Bounded host-tested input-routing policy: per-client bounds/z-order, focus-directed key delivery, pointer hit testing, drag capture, and client teardown.
- [x] Ring 3 Input service routes live keyboard and mouse events through the policy to the logical Console client over its existing IPC event channel.
- [x] Multi-client registration/focus management and per-client IPC routing: each application registers its bounds, z-order, and event endpoint with the Input Service; pointer hit-testing, click-to-focus, capture, key routing, and stale endpoint cleanup are live.
- [ ] Generic HID, absolute touch, pen digitizer reports, and hot-plug.

Current hardware input remains PS/2 plus UHCI USB 1.1 boot keyboard/mouse. The Input Service handles a logical Console client and dynamically registered application clients. QEMU acceptance launches a real Ring 3 application, registers its display and input surfaces, clicks it to focus, and verifies a subsequent keyboard event reaches that process. Touch, pen, generic HID, and hot-plug remain intentionally deferred.

## M21.3 — Accounts, sessions, and graphical login
- [x] Account record type with role and explicit permission-bitmask policy.
- [x] Session create/lock/unlock/end state machine with an external credential-verifier boundary.
- [x] Versioned, bounded persistent account database at `/ACCOUNTS.DB`, stored through the Ring 3 FileSystem service with corruption detection, account uniqueness checks, bounded Argon2id PHC syntax/cost validation (8–64 MiB, 1–6 iterations, 1–4 lanes), and a host-tested external credential-verifier callback boundary.
- [x] Vetted Argon2 reference implementation (20190702, Argon2id v1.3) is vendored under its upstream license; PHC verification uses caller-owned bounded scratch memory, one lane, an 8 MiB memory profile, constant-time digest comparison, and explicit wiping. RFC-compatible known-vector, mismatch, capacity, and wipe tests run in CI.
- [ ] Secure salt generation, interactive credential provisioning, and end-to-end use of the verifier in a login service; no custom password hash or plaintext password storage.
- [ ] Kernel-enforced capability-backed authorization and per-user file/process isolation.
- [ ] Graphical login, session create/lock/logout, and multi-user lifecycle.
- [ ] Interactive desktop shell, cursor, application launch, and recovery.


### Offline account provisioning
Build the host-side provisioner with `make account-provisioner`, then create an account database using an interactive hidden-password prompt and the host OS CSPRNG:
`build/account-provisioner <username> <admin|standard|guest> build/ACCOUNTS.DB`
Embed it in the FAT32 image with `make ACCOUNT_DB=build/ACCOUNTS.DB`. The provisioner uses Argon2id v1.3 (64 MiB, 3 passes, one lane) and never accepts a password on the command line. The boot-time FileSystem smoke test validates and opens the supplied database.

## Security and performance requirements
- Software rendering is the required baseline; GPU acceleration is not claimed.
- Initial BIOS display target is at least 800x600. Applications use logical dimensions and scale-aware layout.
- No user process receives the physical framebuffer address.
- Surface mappings must be revocable, bounded, and owner-checked by the kernel before untrusted clients are enabled.
- Optional effects must be tiered for constrained hardware.

## Definition of done
M21 is complete only after shared-memory capability enforcement, Ring 3 Display Service integration, display/input routing, text/accessibility support, persistent account verification and authorization boundaries, graphical login/session lifecycle, and QEMU screenshot acceptance are implemented and tested. A host-side model test or static welcome screen does not complete the desktop milestone.
