# Milestone 19 — PS/2 and USB HID Input Foundation

**Target:** SOSOS v0.3 — Native Input Foundation  
**Base:** Milestone 18 native user-space environment.

## Architecture contract

The kernel owns the hardware-facing interrupt and host-controller paths. PS/2 IRQ1 captures raw Set-1 scancodes into a bounded SPSC queue. The x86-64 PCI layer locates a UHCI USB 1.1 host controller, programs its DMA frame schedule, resets root ports, enumerates attached devices, and services USB HID boot-protocol keyboard and mouse interrupt endpoints.

The InputGrant capability is parent-only and authorizes the Ring 3 Input service to read normalized keyboard scancodes and mouse reports. The kernel does not expose raw port I/O or USB controller registers to Ring 3. USB HID boot-keyboard usages are normalized into Set-1 make/break bytes; the Input service performs the existing Set-1-to-ASCII decoding and publishes typed, versioned keyboard/mouse events over IPC.

The Ring 3 Console receives the event channel and retains COM1 serial input as a fallback. It has no direct keyboard or mouse hardware capability.

## Implemented

### PS/2 keyboard bridge

- IDT vector 33 is assigned to IRQ1 and PIC masks leave IRQ0/IRQ1 available.
- Bounded i8042 status polling, controller command-byte setup, IRQ1 enablement, and Set-1 translation enablement.
- IRQ1 handler reads the keyboard data port and appends raw scancodes to a 128-byte SPSC ring buffer.
- Ring overflow is bounded and counted; new bytes are dropped rather than overwriting unread input.
- The IRQ handler performs no decoding, allocation, IPC, or serial output.

### PCI UHCI USB host controller

- Scans PCI bus 0 functions for a class-code-matched UHCI (USB 1.1) host controller and enables I/O-space and bus mastering.
- Initializes the controller, frame list, root-port reset/enable sequence, and bounded control-transfer TD chains.
- Enumerates devices on the first two root ports and through a bounded, fixed-depth USB hub path; assigns USB addresses, reads device/configuration descriptors, configures hub power/reset, and selects HID boot-protocol keyboard or mouse interfaces with interrupt-IN endpoints.
- Uses endpoint-specific data toggles and a periodic frame schedule; keyboard and mouse share a conservative interval when both are present.
- Polls bounded boot reports through UHCI DMA descriptors. USB keyboard usages are converted into Set-1 make/break bytes; mouse buttons and relative X/Y deltas are exposed as bounded reports.
- The USB path is optional at boot. If no UHCI controller is found, the existing PS/2 and serial paths remain available.

### Capability-scoped user ABI

- InputGrant is parent-only and can grant input access only to a direct child process.
- KeyboardRead and MouseRead are rejected unless the current process has input authority.
- KeyboardRead returns at most 32 normalized scancode bytes per call; MouseRead copies one fixed-size mouse report.
- User buffers are copied through the existing page-table-checked Ring 3 copy path.
- A process without the capability receives -2 (denied), even if it supplies a valid output buffer.

### Ring 3 services and IPC

- Init embeds, launches, registers, supervises, and restarts the Input service under the existing bounded restart policy.
- Init delegates input access and only the Send right on the keyboard/mouse event endpoint to Input. After each service completes its Hello handshake, Init revokes the temporary manager-endpoint Send grant for that service.
- Input decodes Set-1 keys, Shift state, and Caps Lock state in user space; it also forwards mouse button and relative-motion events.
- The versioned IPC event protocol distinguishes Key and Mouse events and rejects malformed versions, reserved fields, invalid key bytes, and unsupported mouse button bits.
- Init delegates only Receive on the event endpoint to Console.
- Console consumes keyboard events for shell input, safely consumes mouse events without treating them as text, and retains COM1 serial input as a fallback.
- Console is denied direct KeyboardRead and MouseRead access.

## Validation

- Host tests cover Set-1 decoding and validation of versioned keyboard/mouse IPC events.
- Static ABI tests include MouseRead and the complete syscall range.
- Kernel runtime tests verify that unauthorized IPC grant revocation is rejected and revoked rights no longer work.
- QEMU acceptance attaches `usb-kbd` and `usb-mouse` through the emulated USB hub to the UHCI controller, requires both HID devices to enumerate, injects `help` + Enter specifically through the USB keyboard with QMP, injects relative motion through the USB mouse, and checks both service delivery and shell output in the serial log.
- The serial acceptance suite also requires the PS/2 bridge, USB host, capability-denial, process, IPC, storage, filesystem, and service-supervision regression markers.

## Deliberate limits

- USB support is currently UHCI (USB 1.1) only. EHCI handoff/driver support and xHCI (USB 3.x) are not implemented. Systems with UHCI companion controllers may support low/full-speed HID devices through those ports; this is not universal USB-controller support.
- Enumeration is limited to the first two root ports, up to eight downstream ports per hub, and one nested hub level. Hot-plug, suspend/resume, multiple keyboards/mice, composite-interface selection, and arbitrary HID report descriptors are not implemented.
- Only HID boot-protocol keyboards and mice are supported. Vendor-specific devices, game controllers, touchscreens, tablets, and non-boot HID layouts are outside scope.
- USB keyboard support is normalized to the existing US Set-1 decoder. The decoder exposes a limited ASCII key set; there are no alternate layouts, Unicode, dead keys, compose sequences, or user-configurable repeat policy.
- Mouse reports are transported over IPC, but the Console shell does not yet implement pointer interaction or a graphical focus/window system.
- The USB host path is polled and single-controller/single-core. It does not provide generic interrupt delivery, APIC routing, SMP synchronization, or device isolation comparable to a mature USB stack.
- The kernel DMA structures and endpoint tables are fixed-size. This is a bounded BIOS/QEMU prototype, not a production-ready USB stack.

## Acceptance

Milestone 19 is accepted when:
- PS/2 IRQ1 is installed and the controller initializes.
- A PCI UHCI controller initializes, enumerates the emulated USB hub, and QEMU enumerates both a USB HID boot keyboard and mouse behind it.
- Only a parent-authorized process can read normalized keyboard and mouse reports.
- The Input service starts in Ring 3 and publishes typed events over IPC.
- Console receives keyboard events, consumes mouse events safely, and is denied direct hardware input access.
- QMP-injected help + Enter through the USB keyboard reaches the Console shell and its output is observed.
- All existing M18 static and QEMU acceptance checks continue to pass.
