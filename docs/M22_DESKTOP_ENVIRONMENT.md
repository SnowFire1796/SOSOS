# M22 Desktop Environment

**Status:** Active development on `feat/desktop-environment`. This milestone is not complete. The current no-login branch starts the desktop directly with a temporary built-in system identity; interactive authentication and account/session management are deferred until the OS feature set is complete.

## Objective

Replace the current single-surface desktop landing screen with a real, independently testable desktop environment. Keep the microkernel small: window policy, shell policy, applications, and composition remain in Ring 3. The privileged kernel provides only memory, process, scheduling, IPC, input-device, and framebuffer mechanisms.

## Existing foundations

- Ring 3 Display Service accepts bounded shared-memory surfaces, composes them by z-order, tracks damage, and presents framebuffer regions.
- Ring 3 Input Service decodes keyboard and mouse reports, tracks pointer position, hit-tests registered clients, and routes keyboard events to the focused client.
- The desktop protocol already supports Display Reserve/Attach/Move/Damage/Detach and Input Register/Unregister.
- The Font Service provides a bounded glyph cache; Unicode text code includes UTF-8 decoding, Arabic presentation shaping, grapheme handling, and a bounded Unicode bidirectional implementation.
- The UI runtime provides a bounded widget tree, hit testing, focus navigation, and accessibility event records.
- Init supervises the system services and launches a dedicated FAT32-bundled Ring 3 Window Manager. The WM process now runs the production `Dispatcher` event loop, adopts the shell surface, authenticates independent clients, allocates their shared-memory surfaces through the Display IPC backend, routes input, and reaps dead clients. Live resize remains fail-closed because the shared-buffer replacement/unmap protocol is not implemented.

## Architecture target

The desktop is a set of cooperating Ring 3 components:

1. **Window Manager / Desktop Shell** — owns window identity, ownership checks, focus, stacking order, decorations, move/resize policy, minimize/maximize/restore, close requests, workspace state, panel, launcher, and task switching.
2. **Display Service / Compositor** — owns presentation and composition of client surfaces. It must not trust a client-provided window title, geometry, or z-order as authorization.
3. **Input Service** — owns hardware input, pointer capture, focus routing, keyboard shortcuts, and delivery to the active window. A client must not be able to steal focus by registering a higher z-order.
4. **Native UI Toolkit** — retained widget tree, layout, clipping, event propagation, text input, buttons, menus, lists, scroll views, dialogs, accessibility metadata, and theme metrics.
5. **Applications** — independently spawned and supervised processes. Initial native applications: Terminal, File Manager, Settings, Task Manager, and a basic text editor.
6. **Init / System Manager** — starts and supervises desktop services and applications under the temporary development system identity, and reaps failed or exited processes.

Shared-memory pixel buffers remain the data plane. IPC carries bounded control messages only. The compositor must validate owner PID, handle generation, buffer extent, stride, dimensions, and surface lifetime before mapping or pinning a client buffer.

## Implementation stages

### M22-A — Window policy core

- Fixed-capacity window table with generation-checked handles.
- Per-window process ownership and unique surface identity.
- Focus and stable z-order management.
- Hit testing for client area, title bar, close control, and resize borders.
- Pointer-driven move and resize with screen and minimum-size constraints.
- Safe display-mode reconciliation and per-owner UTF-8 title updates (including Persian/Arabic text).
- Owner-wide teardown for process exit, including focus and pointer capture cleanup.
- Minimize, maximize, restore, visibility, and close-request state.
- Host regression tests for lifecycle, stale handles, unauthorized operations, overlap, geometry, owner teardown, display changes, and capacity.

### M22-B — Compositor and input integration

- Init starts the FAT32-bundled WM executable, grants it Send rights to Display/Input and a Receive right to the WM-client endpoint, and binds its PID to both services through Init-only endpoints. The live WM event loop now instantiates the host-tested `Dispatcher` with a production Display IPC backend. Display/Input authenticate the kernel-reported Init sender; application window requests are authenticated by kernel-reported sender PID and session-bound registration.

- Make the Window Manager the sole authority for window geometry, stacking, and focus.
- Route pointer down/move/up with capture to the active window.
- Route keyboard input only to the focused application.
- Reconcile Display surfaces and Window Manager records on client exit or service restart.
- Reject stale handles, duplicate registrations, unauthorized moves, and focus/z-order spoofing.
- Preserve damage tracking and avoid full-screen redraws for ordinary window movement.

### M22-C — Real desktop shell

- Desktop background and icons.
- Top/bottom panel, application launcher, task buttons, clock, and system status area.
- Window decorations with minimize, maximize/restore, and close controls.
- Alt+Tab task switcher, keyboard navigation, context menus, and notification surface.

### M22-D — Native UI toolkit

- Parent-relative layout, clipping, invalidation, and deterministic paint order.
- Event capture/bubble semantics and pointer capture.
- Buttons, labels, text fields, checkboxes, lists, scroll views, menus, dialogs, and progress indicators.
- UTF-8 text entry, cursor movement, selection, and bounded clipboard interface.
- Keyboard-only navigation and accessibility event delivery.
- Theme tokens, DPI/display scaling, and consistent window metrics.

### M22-E — Core applications

- Terminal with scrollback and process lifecycle controls.
- File Manager using FileSystem IPC; no direct disk capability.
- Settings for display and session preferences.
- Task Manager using parent-authorized process metadata.
- Basic text editor with bounded file operations.
- Each application runs as an independent process and receives only the capabilities it needs.

### M22-F — Reliability and polish

- Service crash cleanup and restart behavior for surfaces, windows, and input registrations.
- Memory-pressure policy and bounded allocations.
- Application process and window cleanup on exit or service failure.
- Multi-window QEMU interaction tests and screenshot assertions.
- Accessibility, keyboard navigation, malformed IPC, and adversarial ownership tests.
- Performance tests at supported framebuffer sizes.

## Acceptance criteria

M22 is not complete until a clean CI build and QEMU run demonstrate all of the following:

- Boot enters a usable desktop shell directly, without an authentication or login screen.
- At least two independent applications can run simultaneously in separate windows.
- Windows can be focused, moved, resized, minimized, maximized, restored, and closed using mouse and keyboard.
- The taskbar/task switcher reflects actual process/window lifecycle.
- Keyboard input is delivered only to the focused application; pointer capture works during drag/resize.
- A crashed application cannot leave an orphaned window, pinned surface, or stale input registration.
- File Manager and Terminal operate through user-space FileSystem IPC with no direct storage capability.
- Tests cover stale handles, forged owner IDs, focus theft, z-order spoofing, malformed dimensions/strides, buffer lifetime, and service restart.
- Low-memory operation is measured and documented; the desktop must not assume a modern GPU or hardware acceleration.

## Current implementation checkpoint

M22-A has a bounded policy core in `user/include/sosos/window_manager.hpp`. M22-B now runs the production `Dispatcher` and Display IPC backend inside the dedicated Ring 3 WM process. The dispatcher owns authenticated client registration, window lifecycle, focus, input routing, damage, movement, and dead-client cleanup. Init launches four separate Ring 3 GUI clients; File Manager and Text Editor use per-client FileSystem reply endpoints to avoid cross-consumption on a shared response queue. Live resize remains fail-closed until shared-buffer replacement is implemented. The application feature sets and full desktop chrome are still minimal.

## Explicit non-claims

- This work does not provide GPU acceleration, a general font rasterizer, touch/pen hardware support, multiple independent user sessions, or Linux/Windows GUI compatibility.
- The existing Unicode bidi and Arabic shaping code is a bounded implementation, not a claim of full UAX #9 or OpenType shaping conformance.
- A successful QEMU test does not establish physical-hardware compatibility or production security certification.


## Additional bounded desktop models

The branch now also contains host-testable policy/state models in
`user/include/sosos/desktop_environment.hpp`:

- Runtime theme presets and validated theme/accent revisions.
- Bounded display topology with primary-display selection and hot-unplug bookkeeping.
- Bounded widget placement and visibility state.
- Notification ring buffer with priority, unread tracking, dismissal, and
  sensitive-content redaction while locked.
- Quick Settings bitset for user-facing toggles.
- File Manager tab/navigation/view state with bounded absolute paths.
- App catalogue with bounded case-insensitive launcher substring search.

`user/include/sosos/desktop_chrome.hpp` provides a software-rendered window
frame/titlebar and standard minimize, maximize/restore, and close glyphs.
These are reusable rendering primitives, not yet wired to the live compositor.

Host regression targets `test-desktop-environment` and `test-desktop-chrome`
are part of `test-static`.

## Service-owned stacking hardening

The Display and Input service IPC paths no longer accept application-selected
stacking priority. Display assigns an order only when a reserved surface is
successfully attached; a client's later Move request changes geometry only. Input assigns
an order when a process registers and releases it on unregister or failed
event delivery. The bounded `service::StackingOrder` allocator keeps the
sequence deterministic and fails closed at integer exhaustion rather than
renumbering live backend records without an atomic synchronization step.

This closes a concrete focus/occlusion weakness in the current client-owned
registration protocol: an application cannot request an arbitrarily high
z-order to place itself above existing surfaces or win pointer hit-testing.
It is an interim hardening measure, not the final WM authority protocol. A
a client-facing WM request protocol and live per-window dispatcher are still required before independent applications
can ask the WM to focus, stack, move, or resize one another's windows.

The allocator has a host regression test and is included in `test-static`.

## Honest integration boundary

The Display Service already performs Ring 3 software composition and damage
tracking; the Input Service already registers clients and routes focus. The
current desktop client owns the shell surface and starts directly in desktop mode; no login or credential UI is present.
The new desktop policy models and chrome painter do not yet create a privileged
multi-window authority, independent application processes, or a full interactive
shell. Those require a new trusted control protocol and Init capability wiring;
client-owned Display Move requests must not be repurposed as privileged WM
operations. This boundary is intentional until sender identity, surface ownership,
focus authority, and crash cleanup are covered by end-to-end tests.


## Shell rendering prototype

`user/include/sosos/desktop_shell_view.hpp` adds a bounded software-rendered
shell view over the policy models: wallpaper/background, configurable panel
placement, pinned-app affordances, workspace label, widget cards, launcher
overlay, Quick Settings and notification panel. It is intentionally a renderer
entry point rather than an input/event loop or a claim that the current boot
session has switched to this shell. Its host test is
`test-desktop-shell-view`, included in `test-static`.


The desktop client enters the software-rendered shell directly at boot. The initial desktop populates a small app catalogue, pinned entries, sample Clock/CPU/Memory widget cards, and a welcome notification. Keyboard controls include `/` for launcher, `S` Quick Settings, `N` notifications, `1`-`8` workspace selection, and `D` theme switching. `Q` closes the shell client; account creation, lock, login, and logout controls are not part of this build. The shell remains a single registered client surface alongside independent Ring 3 application windows.


## Dual terminal command profiles (initial compatibility layer)

The Ring 3 console now exposes two selectable command profiles:

- STU (SOSOS Terminal Utility): selected by default; enter `cmd` to switch to CSH.
- CSH (Command Shell): a Windows Command Prompt-inspired command vocabulary; enter `sh` or `bash` to return to STU.

The command adapter maps a growing, deliberately bounded subset onto the existing capability-restricted FileSystem and process operations. In addition to the aliases below, both profiles support session variables and bounded `source` scripts:

| CSH command | SOSOS operation |
| --- | --- |
| `dir` | directory listing |
| `cd` | change working directory |
| `type` | display a file |
| `md`, `mkdir` | create directory |
| `copy` | copy a file to a new path |
| `move` | copy a file then remove the source |
| `findstr` | case-insensitive text search in a file |
| `del`, `erase`, `rd`, `rmdir` | remove a file/path (subject to FileSystem policy) |
| `tasklist`, `ps` | process listing |
| `start`, `run` | launch a SOS executable |
| `wc` | print line, word, and byte counts | 
| `help`, `?` | built-in help |

STU currently exposes `ls`, `cd`, `cat`, `mkdir`, `cp`, `mv`, `rm`, `grep`, `wc`, `ps`, `run`, `write`, `touch`, and `help`. Both profiles use the same normalized VFS paths and capability-restricted FileSystem IPC; they do not emulate Windows drive letters. File copy is bounded and chunked through FileSystem IPC. Move is implemented as copy followed by source removal; if source removal fails, the destination copy is retained and the command reports failure rather than deleting the source bytes. The profile parser preserves argument text and rejects unknown verbs rather than silently interpreting them as another operation. Regression coverage is in `tests/test_terminal_profiles.cpp` (`make test-terminal-profiles`), included in `test-static`.

**Compatibility boundary:** these are command-profile adapters, not complete Windows CMD or GNU Bash implementations. Session variables, `$NAME`/`${NAME}`/`%NAME%` expansion, bounded `source` scripts, file copy/move, text search, word/line/byte counts, up to four pipeline stages, input redirection, output overwrite (`>`), and append (`>>`) are implemented. Pipeline and redirected text is bounded to 2 KiB per command. Guest/service clients can write only beneath the volatile `/tmp` mount; persistent paths still require the user's `WriteFiles` permission. Windows drive-letter path semantics, batch-file semantics, globbing, command substitution, loops/functions, job control, process groups, POSIX process semantics, terminal control sequences, and many native commands remain unimplemented. Both profiles execute through the same SOSOS user-space service APIs and VFS namespace. Regression coverage is in `tests/test_shell_runtime.cpp`, `tests/test_terminal_profiles.cpp`, and `tests/qmp_keyboard.py`. The names CSH and STU are SOSOS product names; no Microsoft or GNU source code is copied.


## Session-bound Window Manager authority policy

`user/include/sosos/window_manager_authority.hpp` now defines a bounded, host-testable
authorization policy for the future WM control endpoint. A manager instance is bound
to one process ID and one authenticated session ID/generation; rebinding an active
authority is rejected. Manager-only operations require the bound sender and matching
session tuple. Application registration is performed by that manager, and application
requests are accepted only when the kernel-reported IPC sender PID matches the claimed
client PID and that PID is registered in the same session. Per-client live-window
accounting is bounded, and process-exit/unregister/revoke paths clear the records.

The header also defines a versioned, bounded control request shape and validates
operation-specific fields before dispatch. The host regression test
`test-window-manager-authority` covers manager spoofing, session-generation mismatch,
client PID spoofing, duplicate registration, quota enforcement, stale client cleanup,
malformed requests, and authority revocation.

**Integration boundary:** this is the authorization policy and wire contract, not yet
the production Window Manager service. Init now creates separate bind-only IPC endpoints for Display and Input, transfers
only their receive rights to those services, and sends a one-time authority binding that
contains the desktop-session process PID and session generation. Both services verify
the kernel-reported Init sender during binding and reject subsequent control requests
unless the sender PID matches the bound Window Manager authority. The FAT32-bundled dedicated Window Manager process announces itself as service ID 11 and is
registered in Init's service registry; Init rebinds the authority when either service
is restarted. A host test covers
malformed bindings, wrong service/session data, invalid manager IDs, and forged binder
PIDs.

**Current integration:** the dedicated WM executable runs the production
multi-window dispatcher. Init launches four independent Ring 3 clients; each
authenticates through its process PID and session tuple, registers a separate
surface, receives routed input, and can close independently. QEMU exercises their
creation, editor FileSystem IPC, settings theme changes, process teardown, and
abnormal Text Editor restart. The dispatcher still rejects live resize until the
shared-buffer replacement protocol is complete.


## Independent Ring 3 desktop applications (minimal feature set)

`user/include/sosos/desktop_apps.hpp` adds bounded host-testable cores for three of the planned applications:

- Task Manager snapshots process metadata transactionally, rejects duplicate or malformed process records, selects processes by PID plus generation (to prevent PID-reuse mistakes), and routes termination through an injected privileged operation.
- Text Editor provides a fixed 8 KiB UTF-8 buffer, rejects malformed/overlong UTF-8 and embedded NUL, performs code-point-aware backspace, and uses injected file read/write operations. Failed writes preserve the dirty state.
- Settings supports validated theme previews, persistence through an injected callback, and rollback to the last committed theme.

These cores are now hosted by separate Ring 3 app processes. File Manager and Text Editor receive only FileSystem IPC capabilities; Task Manager receives process-view permission and bounded process metadata; Settings runs independently with a local theme preview. Their feature sets remain intentionally minimal and are not yet complete desktop applications. The regression test is `test-desktop-apps`, included in `test-static`.

## Window Manager IPC authority envelope

The WM control envelope carries the generic service header first, followed by session ID and generation, and is packed to keep the full control header at 32 bytes. This keeps current create/title/window requests within the existing 64-byte IPC transport. Header validation is shared with the generic service protocol; malformed service IDs, operation IDs, request IDs, payload lengths, and session metadata are rejected. The authority model also prevents unregistering clients while they still own windows and authenticates process-exit cleanup as a WM-originated action.

A bounded IPC dispatcher now exists in `user/include/sosos/window_manager_dispatcher.hpp`. It validates authenticated client registration, session-bound requests, per-client window quotas, ownership on every window operation, and routes focused input/close events to the registered client's event endpoint. It connects the existing policy/runtime through injected surface, compositor, event, and reply backends. Its host regression test is `test-window-manager-dispatcher`, included in `test-static`.

**Production integration:** the FAT32-bundled WM executable now instantiates this dispatcher in its event loop. Init provisions a shared client-control endpoint, launches four independent GUI clients, and transfers only the required endpoint capabilities. The production backend allocates/attaches/damages/detaches surfaces and raises focused surfaces through an authenticated Display operation. Live resize is explicitly disabled until a safe buffer replacement and unmap lifecycle exists.


## Persistent Window Manager crash/reboot recovery

The recovery journal is now connected to the live Ring 3 Window Manager and
FileSystem IPC rather than remaining a codec-only prototype.

- Each built-in desktop app has a stable application key (File Manager 1,
  Settings 2, Task Manager 3, Text Editor 4) and its own journal file
  (\`/WM1.JRN\` through \`/WM4.JRN\`).
- Init grants the trusted WM a FileSystem request capability and read/write
  plus protected-system-file permission. The WM creates a private response
  endpoint for FileSystem IPC. Standard users cannot modify or delete the
  journal files.
- The WM captures bounded window geometry, minimum size, creation flags,
  visibility, and minimized/maximized state when a window is created or its
  state/geometry changes, and again before dead-client teardown.
- Checkpoints are serialized with the versioned little-endian format and
  CRC-32, then written through FileSystem \`ReplaceShared\`. Clean client
  unregister stores an empty checkpoint so a deliberately closed app is not
  resurrected.
- When the same app is launched again, the WM loads its journal, allocates a
  fresh Display surface, restores the saved placement/state, and refreshes the
  checkpoint using the new surface identity. Old surface IDs are never reused.

Validation:
- \`test-window-manager-dispatcher\` simulates a fresh WM instance with the
  same persistent storage and verifies that a move saved before teardown is
  restored by the new instance.
- The QEMU interaction test injects an abnormal Text Editor exit, requires a
  successful durable checkpoint write, and requires the restarted process to
  restore its window checkpoint as well as reload the last committed
  \`/NOTES.TXT\` document through FileSystem IPC.
- Static image/unit tests and the x86_64 BIOS QEMU end-to-end job passed on
  commit \`64b9f1e\`.

Current boundary: the built-in desktop apps use one stable journal key and one
primary window each. Unsaved editor buffer contents are not checkpointed;
only the last file committed through FileSystem is recovered. QEMU validates
the disk-backed write/read path and process-crash restart; a separate physical
power-loss test is not claimed. CRC-32 detects accidental corruption, not
malicious tampering.


## CSH / STU filesystem command additions

The shared shell runtime routes `rm`, `rmdir`, and `touch` through the FileSystem client. CSH accepts `del`, `erase`, `rd`, `rmdir`, `cls`, and `ver`; STU exposes `clear`, `true`, and `false`. Both profiles now parse bounded command lists with `;`, `&&`, and `||`, including quoted and escaped separators. `touch` creates a missing regular file and succeeds without modifying an existing regular file.

The shared shell runtime now supports session variables through \`set\`, \`unset\`, \`env\`/\`export\`, expansion using \`$NAME\`, \`\${NAME}\`, and \`%NAME%\` (single-quoted text is not expanded), plus \`source\`/\`.\` for bounded scripts read through FileSystem IPC. Script execution is capped at 2 KiB per file, 127 characters per line, and four nested source levels.

The runtime also exposes `cp`/`copy` and `mv`/`move`; these are implemented through bounded, chunked FileSystem IPC rather than direct block access. This remains a practical SOSOS shell subset, not full Microsoft CMD or GNU Bash compatibility. Pipelines are bounded to four stages and 2 KiB of intermediate text; `<`, `>`, and `>>` use the capability-restricted FileSystem IPC interface. Globbing, command substitution, loops/functions, job control, process groups, terminal control sequences, batch-file semantics, and many native built-ins are not implemented. The profile names are compatibility-inspired vocabularies, not claims of complete behavioral equivalence.

## Persistent recovery image codec (incremental)

`user/include/sosos/window_recovery.hpp` now defines a bounded, versioned,
little-endian recovery image format with explicit field encoding, CRC-32
integrity checking, strict geometry/flag/title validation, and storage
callbacks. Loading is transactional: malformed, truncated, unsupported-version,
or checksum-invalid images do not replace the current in-memory journal.
The image format is capped at `RecoveryJournal::kImageCapacity` bytes and
does not serialize compiler-dependent structure padding.

Host coverage in `tests/test_window_recovery.cpp` exercises round-trip
persistence through a fake storage provider, corruption detection, truncation,
and preservation of the prior journal after failed loads.

**Runtime integration:** the production Window Manager selects a separate journal
file for each registered desktop application and reads/writes it through its
private FileSystem IPC endpoint. Checkpoints are persisted with the FileSystem
`ReplaceShared` operation on window creation, geometry/state transitions, and
before dead-client teardown. On application restart, the WM loads the journal,
allocates a fresh compositor surface, and restores the last checkpointed window
state; clean unregister clears that application's journal. The four journal
files are protected system files. Host tests create a fresh Dispatcher over the
same backing store and restore a moved window; the QEMU scenario forces an
abnormal Text Editor exit and checks both durable checkpoint persistence and
successful restoration. A physical power-loss test is not claimed. CRC-32
detects accidental corruption; it is not an authenticity mechanism.

## Routed pointer synchronization and initial window placement

The Input Service is authoritative for the absolute pointer position. Every
`RoutedEvent` carries that position alongside the relative hardware delta;
the Window Manager must consume the routed coordinates rather than replaying
the delta from its own startup-time pointer origin. This matters when the WM
registers after the pointer has already moved. The dispatcher regression test
covers a deliberately mismatched local origin, and the QEMU scenario exercises
click-to-focus after desktop startup and after an application restart.

The initial Settings window is kept inside the 800×600 desktop at the
upper-right edge (x=660, y=70, width=140), exposing its content above the
Task Manager and to the right of the desktop shell. The QEMU interaction test
uses visible, non-occluded coordinates for Settings, Task Manager, File Manager,
and Text Editor.
