#!/usr/bin/env python3
import json
import socket
import sys
import time

socket_path, serial_path, screenshot_path = sys.argv[1:4]
deadline = time.monotonic() + 90.0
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
for key in ("h", "e", "l", "p"):
    command("send-key", {"keys": [{"type": "qcode", "data": key}], "hold-time": 400})
    time.sleep(0.45)

help_seen = False
for attempt in range(3):
    command("send-key", {"keys": [{"type": "qcode", "data": "ret"}], "hold-time": 500})
    deadline = time.monotonic() + 1.5
    while time.monotonic() < deadline:
        with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
            serial_text = stream.read()
            if "SOSOS: PASS: Input Service decoded and forwarded Enter" in serial_text and "help ls cd cat mkdir write run ps" in serial_text:
                help_seen = True
                break
        time.sleep(0.05)
    if help_seen:
        break
    time.sleep(0.2)
if not help_seen:
    raise SystemExit("FAIL: USB keyboard Enter did not execute the help command after retries")

def send_shell_line(value):
    qcodes = {" ": "spc", "/": "slash", ".": "dot"}
    shifted = {"|": "backslash", ">": "dot", "<": "comma"}
    for character in value:
        if character in shifted:
            command("send-key", {"keys": [{"type": "qcode", "data": "shift"},
                                           {"type": "qcode", "data": shifted[character]}],
                                 "hold-time": 120})
        else:
            command("send-key", {"keys": [{"type": "qcode", "data": qcodes.get(character, character)}],
                                 "hold-time": 120})
        time.sleep(0.16)
    command("send-key", {"keys": [{"type": "qcode", "data": "ret"}], "hold-time": 400})

def wait_serial_count(marker, expected_count, timeout=30):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
            if stream.read().count(marker) >= expected_count:
                return
        time.sleep(0.05)
    raise SystemExit(f"FAIL: shell integration marker not reached: {marker}")

# Exercise a real >4 KiB executable through STU and the CMD start alias.
run_marker = "SOSOS: PASS: disk-loaded sample application executed"
with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
    run_count = stream.read().count(run_marker)
send_shell_line("run /sample.sos")
wait_serial_count(run_marker, run_count + 1)
send_shell_line("cmd")
wait_serial_count("Switched to Command Shell (CSH)", 1)
send_shell_line("echo cshok")
wait_serial_count("cshok", 1)
send_shell_line("sh")
wait_serial_count("Switched to SOSOS Terminal Utility (STU)", 1)

# Exercise real FileSystem-backed copy/move in STU, then the native CMD aliases.
send_shell_line("write /tmp/qmpcopy.txt sososcopy")
send_shell_line("cp /tmp/qmpcopy.txt /tmp/qmpcopy2.txt")
wait_serial_count("SOSOS: PASS: FileSystem copy completed", 1)
send_shell_line("cat /tmp/qmpcopy2.txt")
wait_serial_count("sososcopy", 1)
send_shell_line("mv /tmp/qmpcopy2.txt /tmp/qmpcopy3.txt")
wait_serial_count("SOSOS: PASS: FileSystem move completed", 1)
send_shell_line("cat /tmp/qmpcopy3.txt")
wait_serial_count("sososcopy", 2)
send_shell_line("cmd")
wait_serial_count("Switched to Command Shell (CSH)", 2)
send_shell_line("copy /tmp/qmpcopy3.txt /tmp/qmpcopy4.txt")
wait_serial_count("SOSOS: PASS: FileSystem copy completed", 2)
send_shell_line("type /tmp/qmpcopy4.txt")
wait_serial_count("sososcopy", 4)
send_shell_line("sh")
wait_serial_count("Switched to SOSOS Terminal Utility (STU)", 2)

send_shell_line("grep sos /tmp/qmpcopy3.txt")
wait_serial_count("sososcopy", 5)
send_shell_line("wc /tmp/qmpcopy3.txt")
wait_serial_count("1 1 9", 1)

send_shell_line("echo qmpdata | wc")
wait_serial_count("1 1 8", 1)
send_shell_line("echo qmpdata > /tmp/qmpout.txt")
send_shell_line("cat < /tmp/qmpout.txt | wc")
wait_serial_count("1 1 8", 2)
send_shell_line("echo more >> /tmp/qmpout.txt")
send_shell_line("wc /tmp/qmpout.txt")
wait_serial_count("2 2 13", 1)

command("input-send-event", {"events": [
    {"type": "rel", "data": {"axis": "x", "value": 100}},
    {"type": "rel", "data": {"axis": "y", "value": 80}},
]})
deadline = time.monotonic() + 8.0
while time.monotonic() < deadline:
    with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
        if "SOSOS: PASS: Ring 3 input service forwarded USB mouse report" in stream.read():
            break
    time.sleep(0.05)
else:
    raise SystemExit("FAIL: QMP mouse motion did not reach the Ring 3 Input service")
command("input-send-event", {"events": [
    {"type": "rel", "data": {"axis": "x", "value": 60}},
    {"type": "rel", "data": {"axis": "y", "value": 50}},
]})
time.sleep(0.3)
command("input-send-event", {"events": [
    {"type": "btn", "data": {"down": True, "button": "left"}},
]})
time.sleep(0.2)
command("input-send-event", {"events": [
    {"type": "btn", "data": {"down": False, "button": "left"}},
]})
deadline = time.monotonic() + 8.0
while time.monotonic() < deadline:
    with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
        if "SOSOS: PASS: Input Service focused the dynamic Ring 3 client" in stream.read():
            break
    time.sleep(0.05)
else:
    raise SystemExit("FAIL: mouse click did not focus the registered application")
command("send-key", {"keys": [{"type": "qcode", "data": "z"}], "hold-time": 400})
deadline = time.monotonic() + 12.0
while time.monotonic() < deadline:
    with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
        if "SOSOS: PASS: focused keyboard event routed to dynamic Ring 3 application" in stream.read():
            break
    time.sleep(0.05)
else:
    raise SystemExit("FAIL: focused keyboard event was not delivered to the registered application")

def press(key):
    command("send-key", {"keys": [{"type": "qcode", "data": key}], "hold-time": 120})
    # Wait for the emulated key-up before pressing the next key.
    time.sleep(0.16)

def press_exclamation():
    command("send-key", {"keys": [
        {"type": "qcode", "data": "shift"},
        {"type": "qcode", "data": "1"},
    ], "hold-time": 120})
    time.sleep(0.16)

def type_text(value):
    for character in value:
        if character.isupper():
            command("send-key", {"keys": [
                {"type": "qcode", "data": "shift"},
                {"type": "qcode", "data": character.lower()},
            ], "hold-time": 120})
            time.sleep(0.16)
        else:
            press(character)

pointer_x, pointer_y = 160, 130
def click_at(x, y):
    global pointer_x, pointer_y
    dx, dy = x - pointer_x, y - pointer_y
    # USB HID mouse reports carry signed 8-bit deltas; split large moves so
    # coordinates cannot wrap or be clamped by the emulated device.
    while dx != 0 or dy != 0:
        step_x = max(-100, min(100, dx))
        step_y = max(-100, min(100, dy))
        events = []
        if step_x:
            events.append({"type": "rel", "data": {"axis": "x", "value": step_x}})
        if step_y:
            events.append({"type": "rel", "data": {"axis": "y", "value": step_y}})
        command("input-send-event", {"events": events})
        pointer_x += step_x
        pointer_y += step_y
        dx -= step_x
        dy -= step_y
        time.sleep(0.04)
    time.sleep(0.12)
    command("input-send-event", {"events": [
        {"type": "btn", "data": {"down": True, "button": "left"}},
    ]})
    time.sleep(0.08)
    command("input-send-event", {"events": [
        {"type": "btn", "data": {"down": False, "button": "left"}},
    ]})
    time.sleep(0.12)

def wait_marker(marker, expected_count=1, timeout=90):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
            if stream.read().count(marker) >= expected_count:
                return
        time.sleep(0.05)
    raise SystemExit(f"FAIL: missing QEMU marker: {marker} (count {expected_count})")

def press_until_marker(key, marker, expected_count, attempts=3):
    for attempt in range(attempts):
        press(key)
        try:
            wait_marker(marker, expected_count=expected_count, timeout=3)
            return
        except SystemExit:
            if attempt + 1 == attempts:
                raise
            # A shortcut can be lost while the freshly-created desktop is
            # reconciling its first focus; retry only after proving no ack.
            time.sleep(0.25)

# Remove the probe character, enter first-run enrollment, and create a unique
# administrator credential instead of relying on a universal built-in password.
press("backspace")
press("slash")
type_text("SOSOSUSR")
press("ret")
type_text("testadmin1")
press("ret")
wait_marker("SOSOS: PASS: first administrator enrolled and authenticated")
wait_marker("SOSOS: PASS: graphical login session authenticated")
wait_marker("SOSOS: PASS: graphical desktop shell activated")
wait_marker("SOSOS: PASS: independent File Manager Ring 3 window ready")
wait_marker("SOSOS: PASS: independent Settings Ring 3 window ready")
wait_marker("SOSOS: PASS: independent Task Manager Ring 3 window ready")
wait_marker("SOSOS: PASS: independent Text Editor Ring 3 window ready")
# The shell stays focused while applications open behind it. Verify shell controls.
press("slash")
press("s")
# The first key after the WM has opened its app windows can race the
# compositor's first focus reconciliation; retry the notification shortcut.
press("n")
time.sleep(0.25)
press("n")
press("2")
press("1")
press("slash")
# The WM exposes each app titlebar outside the shell surface. Exercise editor
# persistence, settings, and clean close of all four independent processes.
# Do not assume a mouse click has synchronously completed the WM focus round-trip:
# wait for a fresh focus acknowledgement before sending the first editor key.
focus_marker = "SOSOS: DEBUG: WM click focus: Text Editor"
with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
    prior_focus_count = stream.read().count(focus_marker)
click_at(120, 460)  # exposed Text Editor strip below all overlapping windows
wait_marker(focus_marker, expected_count=prior_focus_count + 1, timeout=12)
# Count existing acknowledgements so a stale marker from an earlier key
# cannot satisfy this interaction.
damage_marker = "SOSOS: DEBUG: Text Editor input rendered and damage acknowledged"
with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
    prior_damage_count = stream.read().count(damage_marker)
press("x")
# Wait for this exact input's render -> WM -> Display damage round-trip.
wait_marker(damage_marker, expected_count=prior_damage_count + 1, timeout=12)
with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
    prior_save_key_count = stream.read().count("SOSOS: DEBUG: Text Editor received s key")
# Reassert editor focus and allow its previous damage transaction to return
# to the receive loop before sending the save shortcut.
click_at(120, 460)  # exposed Text Editor strip; avoid the overlapping shell surface
time.sleep(0.25)
press("s")
wait_marker("SOSOS: DEBUG: Text Editor received s key",
            expected_count=prior_save_key_count + 1, timeout=12)
wait_marker("SOSOS: PASS: Text Editor saved its document through FileSystem IPC")
# Simulate an abnormal Ring 3 exit. Init must reap/restart the app and the new
# process must reload the last saved document through FileSystem IPC.
recovery_save_marker = "SOSOS: PASS: Window Manager persisted durable recovery checkpoint"
with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
    recovery_save_count = stream.read().count(recovery_save_marker)
press_exclamation()
wait_marker(recovery_save_marker, expected_count=recovery_save_count + 1, timeout=30)
wait_marker("SOSOS: PASS: crashed desktop app restarted in the active session")
wait_marker("SOSOS: PASS: independent Text Editor Ring 3 window ready", expected_count=2)
wait_marker("SOSOS: PASS: Text Editor restored saved document from FileSystem")
wait_marker("SOSOS: PASS: Window Manager restored application window checkpoint", timeout=30)
# Use the editor's non-overlapping exposed strip, then require a fresh
# application input -> render -> damage acknowledgement before sending close.
focus_marker = "SOSOS: DEBUG: WM click focus: Text Editor"
with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
    prior_focus_count = stream.read().count(focus_marker)
click_at(120, 460)
wait_marker(focus_marker, expected_count=prior_focus_count + 1, timeout=12)
with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
    prior_recovery_damage_count = stream.read().count(damage_marker)
press("x")
wait_marker(damage_marker, expected_count=prior_recovery_damage_count + 1, timeout=12)
press("q")
wait_marker("SOSOS: PASS: independent Text Editor closed cleanly")
click_at(700, 120)  # exposed Settings content above Task Manager and right of shell
wait_marker("SOSOS: DEBUG: WM click focus: Settings", timeout=12)
time.sleep(0.25)
press("t")
wait_marker("SOSOS: DEBUG: Settings received t key", timeout=12)
wait_marker("SOSOS: PASS: Settings theme change rendered in its independent window", timeout=12)
press("q")
wait_marker("SOSOS: PASS: independent Settings closed cleanly")
click_at(720, 220)  # wide exposed Task Manager strip to the right of the shell
wait_marker("SOSOS: DEBUG: WM click focus: Task Manager", timeout=12)
press("q")
wait_marker("SOSOS: PASS: independent Task Manager closed cleanly")
click_at(100, 90)  # exposed File Manager titlebar strip above the shell
wait_marker("SOSOS: DEBUG: WM click focus: File Manager", timeout=12)
press("q")
wait_marker("SOSOS: PASS: independent File Manager closed cleanly")
wait_marker("SOSOS: PASS: desktop application exited cleanly and remains closed", expected_count=4)

# Account creation is available from an authenticated administrator session only.
press("u")
type_text("testuser")
press("ret")
type_text("testpass1")
press("ret")
wait_marker("SOSOS: PASS: authenticated administrator created a standard account")

# Log out, then prove the newly-created account was persisted and can authenticate.
press("q")
wait_marker("SOSOS: PASS: graphical session logout completed")
wait_marker("SOSOS: PASS: desktop client returned to login screen after logout")
type_text("testuser")
press("ret")
type_text("testpass1")
press("ret")
wait_marker("SOSOS: DEBUG: graphical account credentials verified", expected_count=2)
wait_marker("SOSOS: PASS: graphical login session authenticated", expected_count=2)
wait_marker("SOSOS: PASS: graphical desktop shell activated", expected_count=2)
# The second login also launches four independent windows. Do not send shell
# shortcuts until all app-ready acknowledgements arrive and WM focus settles.
wait_marker("SOSOS: PASS: independent File Manager Ring 3 window ready", expected_count=2)
wait_marker("SOSOS: PASS: independent Settings Ring 3 window ready", expected_count=2)
wait_marker("SOSOS: PASS: independent Task Manager Ring 3 window ready", expected_count=2)
wait_marker("SOSOS: PASS: independent Text Editor Ring 3 window ready", expected_count=3)

# Quick Settings was left open during the first login, so close it once.
# Notifications were toggled open and closed during the first login; exercise
# both transitions again here so the final framebuffer proves a closed panel.
quick_marker = "SOSOS: PASS: Quick Settings panel toggle processed"
with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
    quick_count = stream.read().count(quick_marker)
press_until_marker("s", quick_marker, quick_count + 1)
notification_marker = "SOSOS: PASS: Notifications panel toggle processed"
with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
    notification_count = stream.read().count(notification_marker)
press_until_marker("n", notification_marker, notification_count + 1)
press_until_marker("n", notification_marker, notification_count + 2)
time.sleep(0.3)
command("screendump", {"filename": screenshot_path})
# First Q logs out; second Q exits the unauthenticated Window Manager process.
press("q")
wait_marker("SOSOS: PASS: graphical session logout completed", expected_count=2)
wait_marker("SOSOS: PASS: desktop client returned to login screen after logout", expected_count=2)
press("q")
deadline = time.monotonic() + 12.0
while time.monotonic() < deadline:
    with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
        if "SOSOS: PASS: dynamic client detached input/display surfaces and revoked shared memory" in stream.read():
            break
    time.sleep(0.05)
else:
    raise SystemExit("FAIL: dynamic client did not detach and revoke its shared-memory surface")
deadline = time.monotonic() + 12.0
while time.monotonic() < deadline:
    with open(serial_path, "r", encoding="utf-8", errors="replace") as stream:
        if "SOSOS: PASS: Init observed and reaped the Window Manager process" in stream.read():
            break
    time.sleep(0.05)
else:
    raise SystemExit("FAIL: Init did not reap the Window Manager process")
client.close()
print("PASS: QMP exercised shell input, click-to-focus, application key delivery, and clean client teardown")
