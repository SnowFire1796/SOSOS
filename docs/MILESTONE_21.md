# Milestone 21 — Core Desktop Foundation

**Status:** In progress — Display/Input integration, an independent Ring 3 Font Service with a bounded Amiri16 glyph cache, accessibility event queue, Argon2id-backed graphical login, and scheduler-enforced session lock are implemented. Full Unicode conformance, screen-reader integration, concurrent sessions, account recovery, and security release gates remain open.

## M21.1 — Framebuffer and display service
- [x] BootInfo v2 carries a validated VBE linear-framebuffer descriptor.
- [x] BIOS stage 2 enumerates VBE modes and requests a 32-bit direct-color linear framebuffer.
- [x] Kernel validates dimensions, pitch, physical bounds, and RGB masks before drawing.
- [x] Bounded kernel-owned bring-up renderer draws the initial SOSOS composition.
- [x] Host tests cover framebuffer validation, RGB packing, clipping, and malformed modes.
- [x] Bounded user-space Display Service model: generation-tagged handles, per-process surface ownership, bounded positioning/clipping, z-order, damage validation, owner revocation, and deterministic software composition.
- [x] Kernel-enforced owner-scoped shared-memory objects: bounded page allocation, generation-tagged handles, owner-to-child mapping plus explicit target-side grants for other processes, NX user mappings, owner-only revocation across all address spaces, metadata preflight for owners/grantees, stale-grant cleanup on process exit, and teardown on process exit.
- [x] Live Ring 3 Display Service uses bounded shared-memory canvas/window surfaces; surface pointers are derived from its own mapped objects, never supplied by an untrusted client.
- [x] Kernel-mediated full-frame and rectangle presentation syscalls validate the delegated Display capability, dimensions, stride, source range, and copy bounded pixels to the kernel-owned framebuffer; physical framebuffer memory is never mapped into user space.
- [x] Display Service consumes clipped damage rectangles from the compositor and transfers only those rectangles, retaining full-frame presentation as an initial/overflow fallback.
- [x] Init supervises a Ring 3 Display Service, delegates its display capability, and requires a successful present before its Hello handshake.
- [x] Dynamic client-owned shared surfaces: clients reserve bounded mapping slots, grant their shared-memory object to the Display Service, and the compositor maps it into its own address space. Owners can attach, move, request full-surface damage, and detach; owner exit revokes mappings and the compositor removes stale surfaces before composition; a Display-only liveness query periodically reclaims abandoned reservations even when no further client message arrives.
- [x] QEMU screenshot acceptance checks the Ring 3 Display Service and dynamic application surface (minimum 800x600, accent stripe, background, and a client title-bar pixel), paired with a serial marker emitted only after the present syscall succeeds.
- [x] QEMU Ring 3 parent/child shared-memory integration test: child writes to a kernel-granted shared page, unauthorized child revocation is denied, parent verifies data and revokes the mapping.

The supervised Display Service owns a shared-memory desktop canvas and supports up to 32 dynamically registered client surfaces. A client reserves a compositor slot, receives a bounded virtual mapping address, grants its shared-memory object to the Display Service, and the compositor maps it into its own address space before attaching it. The server verifies the mapping through SharedInfo before dereferencing it. Move, damage, and detach requests are owner-checked. The kernel retains the physical framebuffer mapping and accepts only delegated presentation calls. Composition uses a bounded 64-region damage queue; damaged rectangles are cleared and recomposed in stable z-order, with a safe full-frame fallback on queue overflow. Incremental composition and rectangle-based framebuffer transfer are both active; the full-frame path remains the fallback for initial composition and damage-queue overflow.

## M21.2 — UI framework and input abstraction
- [x] UI value types, theme primitives, widget kinds, event vocabulary, and deterministic flex layout.
- [x] Normalized pointer protocol for mouse, touch, and pen metadata.
- [x] Bounded software renderer with clipping, alpha blending, line drawing, and minimal ASCII glyph rasterization.
- [x] Fixed-capacity widget tree, hit testing, focus navigation, pointer capture, and dirty-state invalidation.
- [x] Strict UTF-8 scalar decoding, Unicode scalar validation, PSF2 bitmap-font parsing with Unicode cmap lookup, bounded RTL/LTR directional-run reordering, and a font-backed UTF-8 renderer.
- [x] Accessibility roles, accessible names/descriptions, state flags, and a validated semantic snapshot API for UI widgets.
- [x] Unicode 17.0.0 DerivedBidiClass data (including @missing defaults), full Bidi_Paired_Bracket table, and full Bidi_Mirroring_Glyph table, generated into allocation-free binary-search tables. N0 paired-bracket resolution is implemented for bounded paragraph input, alongside embeddings/overrides, isolates, weak/neutral resolution, implicit levels, whitespace reset, visual reordering, and Unicode 17 extended grapheme-cluster preservation using GB3–GB13/GB999, Indic conjunct GB9c, and emoji ZWJ GB11. All 766 official Unicode 17.0.0 GraphemeBreakTest vectors are included in and pass the host static test suite. Full UAX #9 conformance remains open pending isolating-run-sequence edge cases and the complete BidiTest/BidiCharacterTest suites; two official BidiCharacterTest bracket vectors (LTR and RTL paragraphs) are covered.
- [x] Dedicated supervised Ring 3 Font Service with a bounded 32-slot Amiri16 glyph cache, wrap-safe request IDs, duplicate slots for concurrently pinned client glyphs, timed blocking IPC, and Display-side ASCII emergency fallback. Full Unicode glyph coverage, general PSF2/TTF loading, Unicode font fallback chains, scalable rasterization, and shaping integration remain open.
- [x] Accessibility event queue for focus changes, metadata/state changes, activation, and announcements. Cross-process subscription, supervised Accessibility Service, screen-reader output, speech synthesis, and keyboard-only audit remain open.
- [x] Bounded host-tested input-routing policy: per-client bounds/z-order, focus-directed key delivery, pointer hit testing, drag capture, and client teardown.
- [x] Ring 3 Input service routes live keyboard and mouse events through the policy to the logical Console client over its existing IPC event channel.
- [x] Multi-client registration/focus management and per-client IPC routing: each application registers its bounds, z-order, and event endpoint with the Input Service; pointer hit-testing, click-to-focus, capture, key routing, and stale endpoint cleanup are live.
- [ ] Generic HID, absolute touch, pen digitizer reports, and hot-plug.

Current hardware input remains PS/2 plus UHCI USB 1.1 boot keyboard/mouse. The Input Service handles a logical Console client and dynamically registered application clients. QEMU acceptance launches a real Ring 3 application, registers its display and input surfaces, clicks it to focus, and verifies a subsequent keyboard event reaches that process. Touch, pen, generic HID, and hot-plug remain intentionally deferred.

## M21.3 — Accounts, sessions, and graphical login
- [x] Account record type with role and explicit permission-bitmask policy.
- [x] Session create/lock/unlock/end state machine with an external credential-verifier boundary.
- [x] Versioned, bounded persistent account database at `/ACCOUNTS.DB`, stored through the Ring 3 FileSystem service with a non-cryptographic checksum for accidental-corruption detection only, account uniqueness checks, bounded Argon2id PHC syntax/cost validation (8–64 MiB, 1–6 iterations, 1–4 lanes), and a host-tested external credential-verifier callback boundary.
- [x] Vetted Argon2 reference implementation (20190702, Argon2id v1.3) is vendored under its upstream license; the live Init verifier and account-creation path use caller-owned 24 MiB scratch memory, one lane, constant-time digest comparison, and explicit wiping. The host provisioner uses Argon2id v1.3 (24 MiB, 3 passes, one lane).
- [x] End-to-end Argon2id verification is integrated into the graphical login service; passwords are never stored in plaintext.
- [x] Interactive standard-account creation is exposed from an authenticated administrator session, requires the ManageUsers permission, uses a 16-byte salt from a kernel RDRAND-only entropy syscall, Argon2id PHC generation, and a shared-memory FAT32 whole-file replacement transaction. It fails closed when RDRAND is unavailable; older hardware must use the host CSPRNG provisioner.
- [x] Fresh images without a supplied `ACCOUNTS.DB` seed the `SOSOSUSR` bootstrap administrator (Argon2id verifier only) and a disabled guest account. Uppercase ASCII usernames are preserved end-to-end.
- [x] QEMU acceptance authenticates the bootstrap administrator, creates a standard account from the logged-in administrator session, logs out, and authenticates the newly persisted account.
- [x] Kernel-owned process identities and permission checks enforce LaunchApps/ViewProcesses, supervisor-only raw storage/input/display delegation, per-user filesystem read/write authorization, PID-owned open handles, and sensitive account-database access checks.
- [x] Graphical login, a basic post-authentication desktop landing surface, session creation, password unlock, lock, and logout are integrated. The landing surface exposes keyboard actions for administrator-only standard-account creation, lock, and logout. Lock suspends ordinary live tasks for the session UID while retaining the trusted lock-screen controller; logout changes former session processes to the reserved guest identity with zero permissions. Concurrent independent user sessions are not implemented.
- [x] Task suspension during session lock, including preservation/restoration of Ready/Blocked state and wakeups arriving during suspension; trusted lock-screen controller remains schedulable with zero user permissions.
- [x] Host-side offline password reset authorized by an enabled, unlocked administrator with ManageUsers; Argon2id verification and rehashing, hidden confirmation prompts, CSPRNG salt, atomic database replacement, and clearing the target lock flag.
- [ ] Concurrent multi-user sessions, recovery when administrator credentials are lost, on-device password reset, and a full account-administration UI (the current UI supports creation of standard accounts only).
- [ ] Cryptographic authentication of `/ACCOUNTS.DB`; the current FNV-1a checksum is not tamper-resistant. This remains blocked on a verified-boot trust root and protected signing/authentication key design.
- [ ] Full interactive desktop shell, cursor management, application launch lifecycle, account recovery, and recovery UI.


### Offline account provisioning
Build the host-side provisioner with `make account-provisioner`, then create an account database using an interactive hidden-password prompt and the host OS CSPRNG:
`build/account-provisioner <username> <admin|standard|guest> build/ACCOUNTS.DB`
Embed it in the FAT32 image with `make ACCOUNT_DB=build/ACCOUNTS.DB`. The provisioner uses Argon2id v1.3 (24 MiB, 3 passes, one lane) and never accepts a password on the command line. An administrator can reset an existing account with `build/account-provisioner reset <admin-user> <target-user> build/ACCOUNTS.DB`; the tool verifies the administrator's current password, prompts twice for the new password, and atomically replaces the database. It clears the target's locked flag but preserves the enabled/disabled state. This is not a recovery path if all administrator credentials are lost. The boot-time FileSystem path validates the supplied database. On-device account creation is available only when the CPU exposes RDRAND; there is no weak fallback.

## Security and performance requirements
- Software rendering is the required baseline; GPU acceleration is not claimed.
- Initial BIOS display target is at least 800x600. Applications use logical dimensions and scale-aware layout.
- No user process receives the physical framebuffer address.
- Surface mappings must be revocable, bounded, and owner-checked by the kernel before untrusted clients are enabled.
- Optional effects must be tiered for constrained hardware.

## Definition of done
M21 is complete only after shared-memory capability enforcement, Ring 3 Display Service integration, display/input routing, text/accessibility support, persistent account verification and authorization boundaries, graphical login/session lifecycle, and QEMU screenshot acceptance are implemented and tested. A host-side model test or static welcome screen does not complete the desktop milestone.


### First-boot administrator enrollment

A fresh FAT32 image does not contain a built-in administrator account or a universal password. If no `/ACCOUNTS.DB` is supplied, Init creates a factory database containing exactly one disabled `guest` record. That state enables one-time local administrator enrollment.

At the login screen, press `/` to enter account setup, enter the desired administrator username, press Enter to move to the password field, then enter a password of at least 8 bytes. Init creates the account with the Administrator role and all currently defined permissions, using kernel-provided RDRAND entropy for the Argon2id salt, persists the verifier, and starts the first session. Enrollment is accepted only for the exact factory database state; merely having no enabled administrator in an existing database does not reopen enrollment.

After the first administrator is enrolled, standard-account creation requires an active administrator session with `ManageUsers`. The legacy `SOSOSUSR` account is removed during migration only when its verifier matches the old public bootstrap verifier. Systems without RDRAND must use the host-side account provisioner with the host OS CSPRNG. The provisioner requires the initial account to have the Administrator role and asks for password confirmation; it rejects a Standard or Guest account as the sole initial account because that would leave the installation without an administrator. New passwords are 8–128 bytes.
