#!/usr/bin/env python3
import sys


def token(data, offset):
    size = len(data)
    while offset < size:
        if data[offset] in b" \t\r\n":
            offset += 1
        elif data[offset] == ord("#"):
            newline = data.find(b"\n", offset)
            if newline < 0:
                raise ValueError("unterminated PPM comment")
            offset = newline + 1
        else:
            break
    start = offset
    while offset < size and data[offset] not in b" \t\r\n#":
        offset += 1
    if start == offset:
        raise ValueError("missing PPM header token")
    return data[start:offset], offset


def read_ppm(path):
    with open(path, "rb") as stream:
        data = stream.read()
    magic, offset = token(data, 0)
    width, offset = token(data, offset)
    height, offset = token(data, offset)
    maximum, offset = token(data, offset)
    if magic != b"P6" or maximum != b"255":
        raise ValueError("expected an 8-bit binary PPM (P6)")
    if offset >= len(data) or data[offset] not in b" \t\r\n":
        raise ValueError("missing PPM pixel-data separator")
    if data[offset:offset + 2] == b"\r\n":
        offset += 2
    else:
        offset += 1
    w, h = int(width), int(height)
    pixels = data[offset:]
    if w < 800 or h < 600 or len(pixels) != w * h * 3:
        raise ValueError(f"invalid framebuffer screenshot dimensions/data: {w}x{h}")
    return w, h, pixels


def pixel(width, pixels, x, y):
    offset = (y * width + x) * 3
    return tuple(pixels[offset:offset + 3])


def close(actual, expected, tolerance=4):
    return all(abs(a - e) <= tolerance for a, e in zip(actual, expected))


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: check_screenshot.py <screenshot.ppm>")
    width, height, pixels = read_ppm(sys.argv[1])
    accent = pixel(width, pixels, 1, 1)
    background = pixel(width, pixels, 10, 50)
    client_surface = pixel(width, pixels, 150, 120)
    notification_corner = pixel(width, pixels, 152, 122)
    quick_settings_corner = pixel(width, pixels, 470, 122)
    if not close(accent, (116, 151, 255)):
        raise SystemExit(f"FAIL: desktop accent stripe pixel mismatch: {accent}")
    if not close(background, (20, 25, 38)):
        raise SystemExit(f"FAIL: desktop background pixel mismatch: {background}")
    if not close(client_surface, (17, 24, 39)):
        raise SystemExit(f"FAIL: dynamic Ring 3 desktop shell surface pixel mismatch: {client_surface}")
    if not close(notification_corner, (17, 24, 39)):
        raise SystemExit(f"FAIL: notification overlay remained open in clean desktop screenshot: {notification_corner}")
    if not close(quick_settings_corner, (17, 24, 39)):
        raise SystemExit(f"FAIL: Quick Settings overlay remained open in clean desktop screenshot: {quick_settings_corner}")
    print(f"PASS: QEMU framebuffer screenshot {width}x{height}; desktop surface, clean overlays, and background pixels verified")


if __name__ == "__main__":
    main()
