#!/bin/sh
set -eu
log=${1:?usage: check_serial.sh serial.log}
if grep -F 'SOSOS: FAIL' "$log" >/dev/null; then
  echo 'FAIL: kernel reported a failure marker' >&2
  grep -F 'SOSOS: FAIL' "$log" >&2
  exit 1
fi
for marker in \
  'SOSOS: BIOS bootloader entered x86_64 kernel' \
  'SOSOS: boot handoff and E820 map validated' \
  'SOSOS: PMM self-test PASS' \
  'SOSOS: PASS: contiguous PMM allocation and all-or-nothing free validation' \
  'SOSOS: PASS: buddy allocator and kernel heap allocation/free' \
  'SOSOS: PASS: kernel slab allocation, alignment, reclamation, and PMM accounting' \
  'SOSOS: PASS: address-space mapping ownership, unmap, and reclamation' \
  'SOSOS: kernel GDT and TSS installed' \
  'SOSOS: PASS: TSS descriptor and TR validated' \
  'SOSOS: IDT initialized' \
  'SOSOS: PASS: PS/2 keyboard controller and IRQ1 input path initialized' \
  'SOSOS: PASS: PCI UHCI USB host controller initialized' \
  'SOSOS: PASS: USB HID boot keyboard enumerated' \
  'SOSOS: PASS: USB HID boot mouse enumerated' \
  'SOSOS: PASS: IDT IST assignments validated' \
  'SOSOS: PASS: per-thread kernel stacks, guard pages, and TSS.RSP0' \
  'SOSOS: PASS: dynamic thread create/suspend/resume/terminate' \
  'SOSOS: PASS: dynamic VMM map/unmap, W^X, NX and page-fault recovery' \
  'SOSOS: PASS: VBE framebuffer initialized and core desktop rendered' \
  'SOSOS: IDT + PIC + PIT initialized' \
  'SOSOS: preemptive scheduler self-test starting' \
  'SOSOS: PASS: timer IRQs observed' \
  'SOSOS: PASS: preemptive scheduler switched tasks' \
  'SOSOS: PASS: scheduler tasks completed' \
  'SOSOS: PASS: isolated address-space manager initialized' \
  'SOSOS: PASS: independent user address spaces created' \
  'SOSOS: PASS: Ring 3 sender executed syscall IPC_SEND and exited' \
  'SOSOS: PASS: Ring 3 receiver handled isolation page fault and IPC_RECEIVE' \
  'SOSOS: PASS: sequential capability-checked IPC baseline verified' \
  'SOSOS: PASS: concurrent Ring 3 process preemption and blocking IPC wakeup' \
  'SOSOS: PASS: blocking IPC send backpressure and wakeup' \
  'SOSOS: PASS: ProcessSpawn, blocking WaitProcess, and ReapProcess' \
  'SOSOS: PASS: launch-suspended orphan terminated and kernel reaped' \
  'SOSOS: PASS: attenuated capability transfer and per-process grant quota' \
  'SOSOS: PASS: transfer-authorized IPC grant revocation and denial' \
  'SOSOS: PASS: capability-authorized IPC wait cancellation' \
  'SOSOS: PASS: timed IPC receive timeout and wakeup' \
  'SOSOS: PASS: timed IPC send backpressure timeout' \
  'SOSOS: PASS: user exception fault isolated and process reaped' \
  'SOSOS: PASS: native .sos validation, W^X segments, Ring 3 entry, argv/envp stack, and reap' \
  'SOSOS: PASS: ProcessSpawnSos syscall, child argv/envp, WaitProcess, and ReapProcess' \
  'SOSOS: PASS: FAT32 INIT.SOS loaded from ATA PIO disk' \
  'SOSOS: PASS: Ring 3 console service started' \
  'SOSOS: PASS: Console denied direct storage access' \
  'SOSOS: PASS: Console denied direct keyboard access' \
  'SOSOS: PASS: Console denied direct mouse access' \
  'SOSOS: PASS: Ring 3 input service started with dynamic client registration and focus routing' \
  'SOSOS: PASS: Input Service decoded and forwarded Enter' \
  'SOSOS: PASS: Console received Enter through the Ring 3 Input Service' \
  'SOSOS: PASS: Ring 3 input service forwarded USB mouse report' \
  'SOSOS: PASS: Display-only process liveness capability initialized' \
  'SOSOS: PASS: independent Ring 3 Font Service registered with bounded glyph cache' \
  'SOSOS: PASS: Font Service process-liveness permission ready for crash-safe lease reclamation' \
  'SOSOS: PASS: Font Service served its first Unicode glyph request over IPC' \
  'SOSOS: PASS: Ring 3 Display Service initialized with dynamic shared-surface IPC' \
  'SOSOS: PASS: untrusted Ring 3 process denied display grant and presentation; display metadata remains public' \
  'SOSOS: PASS: untrusted process denied Display/Input service endpoint sends' \
  'SOSOS: PASS: Window Manager Display/Input capabilities are non-delegable' \
  'SOSOS: PASS: Window Manager registered its session surface with Display and Input services' \
  'SOSOS: PASS: persistent account database serialization and FAT32 storage' \
  'SOSOS: PASS: Argon2id verifier scratch reserved in isolated shared memory' \
  'SOSOS: PASS: dedicated Window Manager image loaded from FAT32' \
  'SOSOS: PASS: Display authenticated exclusive Window Manager capability from Init' \
  'SOSOS: PASS: Input authenticated exclusive Window Manager capability from Init' \
  'SOSOS: PASS: Init bound the dedicated Window Manager PID as the exclusive authority' \
  'SOSOS: PASS: independent File Manager Ring 3 window ready' \
  'SOSOS: PASS: independent Settings Ring 3 window ready' \
  'SOSOS: PASS: independent Task Manager Ring 3 window ready' \
  'SOSOS: PASS: independent Text Editor Ring 3 window ready' \
  'SOSOS: PASS: Text Editor saved its document through FileSystem IPC' \
  'SOSOS: PASS: crashed desktop app restarted in the active session' \
  'SOSOS: PASS: Text Editor restored saved document from FileSystem' \
  'SOSOS: PASS: independent Text Editor closed cleanly' \
  'SOSOS: PASS: Init launched dedicated Ring 3 Window Manager process' \
  'SOSOS: PASS: focused keyboard event routed to dynamic Ring 3 application' \
  'SOSOS: PASS: dynamic client detached input/display surfaces and revoked shared memory' \
  'SOSOS: PASS: Init observed and reaped the Window Manager process' \
  'SOSOS: PASS: temporary manager capability revoked after Hello' \
  'SOSOS: PASS: parent-only ProcessStatus reports live children and denies foreign handles' \
  'SOSOS: PASS: ProcessList count query, capacity growth, and parent-only PID filtering' \
  'SOSOS: PASS: Ring 3 filesystem service started' \
  'SOSOS: PASS: Ring 3 filesystem IPC create/open/read/write/list/remove' \
  'SOSOS: PASS: VFS longest-prefix /tmp RAMFS mount and file operations' \
  'SOSOS: PASS: FAT32 disk .sos load and Ring 3 execution' \
  'SOSOS: PASS: parent terminated suspended and running child processes and reaped both' \
  'SOSOS: PASS: disk-loaded sample application executed' \
  'SOSOS: PASS: FileSystem crash, reap, restart, and recovery' \
  'SOSOS: PASS: Ring 3 system manager registered filesystem, input, console, display, font, and Window Manager services' \
  'help ls cd cat mkdir write run ps' \
  'SOSOS: BOOT TEST COMPLETE'; do
  grep -F "$marker" "$log" >/dev/null || {
    echo "FAIL: missing serial marker: $marker" >&2
    cat "$log" >&2
    if [ -f build/qemu-debug.log ]; then
      echo '--- QEMU exception/reset trace (last 160 lines) ---' >&2
      tail -n 160 build/qemu-debug.log >&2
    fi
    exit 1
  }
done
echo 'PASS: QEMU BIOS boot, process/IPC/security, storage services, PS/2 and USB HID keyboard/mouse, Ring 3 input IPC, and native .sos loading markers observed'
