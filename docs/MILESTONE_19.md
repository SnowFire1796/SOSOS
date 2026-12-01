# Milestone 19 — PS/2 Keyboard and Isolated Input Service

**Target:** SOSOS v0.3 — Native Input Foundation  
**Base:** Milestone 18 native user-space environment.

## Architecture contract

The kernel owns only the minimum hardware-facing interrupt bridge. It initializes the legacy i8042-compatible PS/2 controller, receives IRQ1, reads raw Set-1 scancode bytes from the controller data port, and places them in a bounded single-producer/single-consumer ring buffer.

Raw scancode access is not a general device or I/O-port permission. The KeyboardRead syscall returns bytes from that queue only to a process whose parent explicitly delegated the InputRead capability through InputGrant. The kernel does not expose inb/outb to Ring 3.

The Ring 3 Input service owns scancode decoding and converts supported keys into versioned ASCII key events. It sends those events over an IPC endpoint. The Ring 3 Console receives the event channel and retains COM1 serial input as a fallback. The Console is not granted the raw keyboard capability.

## Implemented

### Kernel PS/2 interrupt bridge

- IDT vector 33 is assigned to IRQ1 and PIC masks leave IRQ0/IRQ1 available.
- Bounded i8042 status polling, controller command-byte setup, IRQ1 enablement, and Set-1 translation enablement.
- IRQ1 handler reads the keyboard data port and appends raw scancodes to a 128-byte SPSC ring buffer.
- Ring overflow is bounded and counted; new bytes are dropped rather than overwriting unread input.
- The IRQ handler performs no decoding, allocation, IPC, or serial output.
- IRQ1 is acknowledged through the master PIC after the hardware bridge runs.

### Capability-scoped user ABI

- InputGrant is parent-only and can grant input access only to a direct child process.
- KeyboardRead is rejected unless the current process has input authority.
- Reads are bounded to 32 bytes per syscall and copy data into Ring 3 through the existing page-table-checked user-copy path.
- A process without the capability receives -2 (denied), even if it supplies a valid output buffer.

### Ring 3 services

- Init embeds, launches, registers, supervises, and restarts the Input service under the existing bounded restart policy.
- Init delegates the input capability and only the Send right on the keyboard-event endpoint to Input. After each service completes its Hello handshake, Init revokes the temporary manager-endpoint Send grant for that service, keeping steady-state service authority minimal. The bounded per-process endpoint-grant quota is four for the additional event channel.
- Input decodes the supported Set-1 keys, Shift state, and Caps Lock state in user space.
- Versioned ASCII key events are sent through IPC. The event validator rejects malformed versions, reserved fields, and unsupported control bytes.
- Init delegates only Receive on the event endpoint to Console.
- Console polls the event endpoint and falls back to COM1 serial input. It has no direct keyboard capability.
- The Console shell can be driven by the emulated PS/2 keyboard without changing the existing serial workflow.

### Validation

- Host tests cover letters, digits, shifted symbols, Shift make/break, Caps Lock, extended-key filtering, Enter, Backspace, Tab, and malformed key events.
- Static ABI tests include the new syscall IDs.
- Kernel runtime tests verify that a process without Transfer cannot revoke another process's grant, a Transfer-capable holder can revoke it, and the revoked process can no longer send.
- Init revokes each service's temporary manager-endpoint Send grant after its Hello handshake; QEMU requires the revocation marker.
- User ELF checks include the Input service and retain the general-purpose-register-only constraint.
- QEMU acceptance boots the complete M18 environment, waits for the boot-complete marker, injects help followed by Enter through QMP, and requires the shell's help output in the serial log.
- Existing storage, process, IPC, capability, fault-containment, and service-supervision regression markers remain required.

## Deliberate limits

- This is a PS/2 keyboard path for the x86-64 BIOS/QEMU target, not a general HID subsystem.
- USB HID, USB keyboard support, mouse input, hot-plug discovery, and device enumeration are not implemented.
- The decoder supports the US Set-1 layout and a limited ASCII key set only; there are no layout switching, Unicode input, dead keys, compose sequences, or user-configurable repeat policy.
- Extended scan codes are ignored. Function keys, navigation keys, keypad modes, and multimedia keys are not exposed as key events.
- The kernel queue is fixed at 128 scancode bytes. Overflow drops new input and increments an internal counter.
- KeyboardRead is a non-blocking poll. Input service scheduling currently relies on the existing timer-driven scheduler and yield.
- The key-event protocol carries one ASCII character per IPC message. It is not yet a focus-aware window-system input protocol.
- The kernel bridge is a narrow hardware exception during bring-up; decoding and policy remain in Ring 3. This does not claim that a complete user-space PS/2 driver or generic interrupt-delivery framework exists.
- SMP synchronization, APIC routing, USB controllers, and non-x86 architecture ports remain out of scope.

## Acceptance

Milestone 19 is accepted when:
- IRQ1 is installed and the PS/2 controller initializes in QEMU.
- Only a parent-authorized process can read raw keyboard scancodes.
- The Input service starts in Ring 3 and registers with Init.
- Console receives key events through IPC and is denied raw keyboard access.
- QMP-injected help + Enter reaches the Console shell and its output is observed.
- All existing M18 static and QEMU acceptance checks continue to pass.
