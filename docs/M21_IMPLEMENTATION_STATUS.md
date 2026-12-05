# M21 implementation status

This document tracks the implementation state of the M21 display, text, session, and security work. A successful QEMU run validates only the BIOS x86-64 configuration under the documented emulator profile; it is not a security certification or real-hardware validation.

## Implemented in the current branch

- Ring 3 Display Service with bounded multi-client shared surfaces, z-order composition, damage tracking, clipping, alpha blending, and supervised framebuffer presentation.
- Shared-memory capability grant, read-only client mappings, owner revocation, per-process pin/unpin accounting, and rejection of owner revocation while any pin remains.
- QEMU smoke coverage in which a child pins a shared object, the owner attempts and is denied revocation, the child unpins/exits, and the owner then revokes successfully.
- Independent Ring 3 Font Service with a bounded 32-slot glyph cache. It uses Amiri16 bitmap data (262 glyph records, 4-bpp antialiasing) and returns glyph metrics plus shared-memory offsets over IPC. Display maps the cache read-only, pins it during glyph reads, and sends a release operation after rendering. The recipient-side pin path now uses the successful live mapping as durable authorization after a one-shot grant is consumed; a QEMU regression verifies recipient map/pin, revoke denial while pinned, unpin, and teardown.
- Contextual Arabic presentation-form selection for the bundled Arabic/Persian joining table, lam-alef ligature handling, preservation of combining marks around lam-alef, and support for tatweel/ZWJ joining behavior.
- Unicode 17.0.0 DerivedBidiClass ranges (including @missing defaults), complete 128-entry paired-bracket data, complete 428-entry Bidi_Mirroring_Glyph data, bounded binary-search lookup, and N0 paired-bracket resolution. The bidi core also handles explicit embeddings/overrides, isolate initiators/PDI/FSI, common weak/neutral resolution, implicit levels, paragraph whitespace reset, visual run reordering, paragraph base direction from Unicode bidi classes, N0 bracket pairing, and extended grapheme-cluster preservation using Unicode 17 Grapheme_Cluster_Break, Indic_Conjunct_Break, and Extended_Pictographic tables (GB3–GB13/GB999).
- UI accessibility event queue with bounded storage and events for focus changes, metadata/state changes, button activation, and announcements.
- Session lock now suspends live tasks belonging to the locked account. The scheduler preserves Ready/Blocked state, records wakeups that arrive during suspension, and restores blocked tasks correctly on unlock. The trusted lock-screen controller has a supervisor-only internal role and remains schedulable with zero user permissions.
- Process and scheduler self-tests cover suspension, blocked-task restoration, wakeup during suspension, and termination.
- Native SOS image packed-size limit raised to 256 KiB, with a 128 KiB read-only segment limit, to accommodate the larger supervised Init image.

## Known limitations — not complete

- The BiDi implementation is still a bounded core, not a complete implementation of Unicode UAX #9. Unicode 17 bidi-property, paired-bracket, and mirroring data plus N0 are now present, but isolating-run-sequence processing and all paragraph/line edge cases are not complete, and the complete Unicode BidiTest/BidiCharacterTest suites have not yet been run; two official BidiCharacterTest bracket vectors (LTR and RTL paragraphs) are covered. All 766 official Unicode 17.0.0 GraphemeBreakTest.txt vectors are now run by the host test suite and pass in CI; remaining work is integration and broader edge-case review.
- Arabic shaping is not a complete OpenType/Unicode shaping engine. The current joining table and presentation-form substitution do not implement full GSUB/GPOS, complete mark attachment/stacking, all Arabic-script extensions, or every shaping exception.
- Amiri16 is a compact bundled font subset, not a complete Unicode font. The Font Service now uses monotonic wrap-safe request IDs, ignores stale replies, and can allocate duplicate cache slots when another client holds a glyph. It still does not implement a general PSF2/TTF font loader, font fallback chains across multiple faces, glyph rasterization from scalable fonts, or shaping itself. The caller must supply shaped codepoints.
- Accessibility events are available through the UI runtime queue, but there is not yet a supervised Accessibility Service, cross-process event subscription protocol, screen-reader output, speech synthesis, or full keyboard-only accessibility audit.
- The host-side provisioner supports administrator-authenticated password reset with a fresh Argon2id verifier and atomic database replacement. There is still no recovery path when all administrator credentials are lost, no on-device password reset UI, no concurrent independent user sessions, no persistent failed-login lockout policy, and no full account-administration UI.
- Shared-memory pinning protects object lifetime against revoke/unmap while pinned; the live mapping record is the durable proof of access after a one-shot grant is consumed by mapping. It is not a general reader/writer lock for mutable glyph-cache slots. Font Service uses explicit per-slot references and release messages; concurrent clients do not share a slot while it is pinned by another client. A process crash can still leave a cache reference outstanding until service restart.
- The security review remains open for failed-login throttling, cryptographic authenticity of ACCOUNTS.DB (its checksum is not a MAC/signature), signed SOS images, Secure Boot, power-loss-safe FAT32 transactions, resource quotas, SMP synchronization/TLB shootdown, sanitizer-backed fuzzing, and formal syscall/user-copy/address-space lifetime review.
- Generic HID hot-plug remains deferred. Touch and pen support are out of scope for this milestone.

## Validation policy

Do not describe M21 as complete until the outstanding items above are either implemented and tested or explicitly removed from the milestone's acceptance criteria. No physical-hardware testing is claimed; the user's development hardware is not part of CI.
