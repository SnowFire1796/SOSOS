#!/usr/bin/env python3
import json
import socket
import sys
import time

socket_path, serial_path = sys.argv[1:3]
deadline = time.monotonic() + 20.0
while time.monotonic() < deadline:
    try:
        with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
            log = stream.read()
            if "SOSOS: PASS: USB HID boot keyboard enumerated" in log and "SOSOS: BOOT TEST COMPLETE" in log:
                break
    except FileNotFoundError:
        pass
    time.sleep(0.1)
else:
    raise SystemExit("FAIL: SOSOS did not enumerate the USB keyboard and reach the input-ready marker")

client = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
client.settimeout(3.0)
client.connect(socket_path)
reader = client.makefile("r", encoding="utf-8")
greeting = json.loads(reader.readline())
if "QMP" not in greeting:
    raise SystemExit("FAIL: invalid QMP greeting")

def command(execute, arguments=None):
    payload = {"execute": execute}
    if arguments is not None:
        payload["arguments"] = arguments
    client.sendall((json.dumps(payload) + "\r\n").encode())
    while True:
        response = json.loads(reader.readline())
        if "return" in response:
            return response["return"]
        if "error" in response:
            raise RuntimeError(response["error"])

command("qmp_capabilities")

def usb_key(qcode):
    event = {"type": "key", "data": {"key": {"type": "qcode", "data": qcode}, "down": True}}
    command("input-send-event", {"device": "usb-kbd", "events": [event]})
    time.sleep(0.06)
    event["data"]["down"] = False
    command("input-send-event", {"device": "usb-kbd", "events": [event]})
    time.sleep(0.12)

for key in ("h", "e", "l", "l", "p", "ret"):
    usb_key(key)
time.sleep(0.8)
client.close()
print("PASS: QMP injected help<Enter> through the emulated USB HID keyboard")
