#!/bin/sh
set -eu
log=${1:?usage: check_serial.sh serial.log}
for marker in \
  'SOSOS: BIOS bootloader entered x86_64 kernel' \
  'SOSOS: boot handoff and E820 map validated' \
  'SOSOS: PMM + bootstrap VMM self-test PASS' \
  'SOSOS: IDT + PIC + PIT initialized' \
  'SOSOS: cooperative scheduler self-test starting' \
  'SOSOS: PASS: timer IRQs observed' \
  'SOSOS: PASS: scheduler tasks completed' \
  'SOSOS: BOOT TEST COMPLETE'; do
  grep -F "$marker" "$log" >/dev/null || { echo "FAIL: missing serial marker: $marker" >&2; cat "$log" >&2; exit 1; }
done
echo 'PASS: QEMU serial boot, validated handoff, PMM, interrupt/timer, and scheduler markers observed'
