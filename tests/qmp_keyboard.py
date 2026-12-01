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
def current_prompt_input():
    with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
        log = stream.read()
    marker = "SOSOS: BOOT TEST COMPLETE"
    position = log.rfind(marker)
    if position < 0:
        return ""
    tail = log[position + len(marker):].lstrip("\r\n")
    return tail.split("\n", 1)[0].rstrip("\r")

prefix = ""
for key in ("h", "e", "l", "p"):
    prefix += key
    command("send-key", {"keys": [{"type": "qcode", "data": key}], "hold-time": 250})
    deadline = time.monotonic() + 2.0
    while time.monotonic() < deadline and not current_prompt_input().endswith(prefix):
        time.sleep(0.05)
    if not current_prompt_input().endswith(prefix):
        raise SystemExit(f"FAIL: USB keyboard did not deliver key sequence {prefix!r}")
    time.sleep(0.3)

command("send-key", {"keys": [{"type": "qcode", "data": "ret"}], "hold-time": 250})
deadline = time.monotonic() + 3.0
while time.monotonic() < deadline:
    with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
        if "help ls cd cat mkdir write run ps" in stream.read():
            break
    time.sleep(0.05)
else:
    raise SystemExit("FAIL: USB keyboard Enter did not execute the help command")

command("input-send-event", {"events": [
    {"type": "rel", "data": {"axis": "x", "value": 18}},
    {"type": "rel", "data": {"axis": "y", "value": -9}},
]})
deadline = time.monotonic() + 3.0
while time.monotonic() < deadline:
    with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
        if "SOSOS: PASS: Ring 3 input service forwarded USB mouse report" in stream.read():
            break
    time.sleep(0.05)
else:
    raise SystemExit("FAIL: QMP mouse motion did not reach the Ring 3 Input service")
time.sleep(0.3)
client.close()
print("PASS: QMP injected help<Enter> through USB keyboard and relative motion through USB mouse")
