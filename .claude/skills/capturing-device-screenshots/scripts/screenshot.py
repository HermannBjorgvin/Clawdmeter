#!/usr/bin/env python3
"""Capture a Clawdmeter board's screen as a PNG, over USB or Bluetooth.

    screenshot.py [out.png] [--port PORT] [--timeout 15]
    screenshot.py [out.png] --ble [--app PATH]

Over USB it sends the `screenshot` serial command, reads the RGB565
framebuffer the firmware dumps (`SCREENSHOT_START w h bytes`, raw bytes,
`SCREENSHOT_END`) and writes a PNG sized to the panel. No dependencies beyond
pyserial (PlatformIO's Python has it: ~/.platformio/penv/bin/python). The port
defaults to the only /dev/ttyACM* or /dev/cu.usbmodem* present. Opening the
port doesn't reset the board.

With --ble, or when no board is on USB, it runs `clawdmeter screenshot`,
which asks the running Clawdmeter app to fetch the same picture over its
Bluetooth link (firmware and app with screenshots over Bluetooth). The app
binary is --app, else $CLAWDMETER_BIN, else `clawdmeter` on PATH, else the
macOS app bundle.

C6 boards can't take one either way: they have no PSRAM for the snapshot.
"""

import argparse
import glob
import os
import shutil
import struct
import subprocess
import sys
import time
import zlib

BAUD = 115200  # monitor_speed of every env in firmware/platformio.ini


MAC_APP = "/Applications/Clawdmeter.app/Contents/MacOS/clawdmeter"


def serial_ports():
    return sorted(glob.glob("/dev/ttyACM*") + glob.glob("/dev/cu.usbmodem*"))


def app_binary(explicit):
    for c in (explicit, os.environ.get("CLAWDMETER_BIN"), shutil.which("clawdmeter"), MAC_APP):
        if c and os.path.isfile(c):
            return c
    sys.exit("no clawdmeter binary found for --ble; pass --app or set CLAWDMETER_BIN")


def capture_ble(out, app, timeout):
    """`clawdmeter screenshot`: the running app fetches it over Bluetooth."""
    try:
        r = subprocess.run([app, "screenshot", out], capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        sys.exit(f"no screenshot over Bluetooth within {timeout:.0f}s")
    if r.returncode != 0:
        why = (r.stderr or r.stdout).strip()
        if "unknown option screenshot" in why:
            why = f"{app} predates screenshots over Bluetooth; pass --app with a newer build"
        sys.exit(f"Bluetooth: {why}")
    print(r.stdout.strip())


def read_frame(port, timeout):
    """(w, h, raw RGB565 bytes); log lines before the header are skipped."""
    deadline = time.monotonic() + timeout
    while True:
        if time.monotonic() > deadline:
            sys.exit(f"no SCREENSHOT_START within {timeout}s (is the firmware running?)")
        line = port.readline().decode("utf-8", errors="replace").strip()
        if line.startswith("SCREENSHOT_START"):
            _, w, h, size = line.split()
            w, h, size = int(w), int(h), int(size)
            break
        if line == "SCREENSHOT_UNSUPPORTED":
            sys.exit("this board can't take screenshots (no PSRAM: the C6 boards and the Sunton CYDs)")
        if line == "SCREENSHOT_ERR":
            sys.exit("the board failed to take the snapshot (out of PSRAM?)")
    data = bytearray()
    while len(data) < size:
        if time.monotonic() > deadline:
            sys.exit(f"timed out after {len(data)} of {size} bytes")
        data += port.read(min(4096, size - len(data)))
    return w, h, bytes(data)


def to_png(w, h, rgb565):
    """PNG bytes for little-endian RGB565 pixels, 8 bits per channel."""
    # 5/6-bit channel → 8 bits, replicating the high bits into the low ones.
    lut5 = bytes((v << 3) | (v >> 2) for v in range(32))
    lut6 = bytes((v << 2) | (v >> 4) for v in range(64))
    rows = bytearray()
    for y in range(h):
        rows.append(0)  # filter: none
        row = rgb565[y * w * 2:(y + 1) * w * 2]
        for i in range(0, len(row), 2):
            v = row[i] | (row[i + 1] << 8)
            rows += bytes((lut5[v >> 11], lut6[(v >> 5) & 63], lut5[v & 31]))

    def chunk(kind, body):
        return (struct.pack(">I", len(body)) + kind + body
                + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF))

    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(rows), 6))
            + chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out", nargs="?", default="screenshot.png")
    ap.add_argument("--port")
    ap.add_argument("--ble", action="store_true",
                    help="over Bluetooth, through the running Clawdmeter app (the default with no board on USB)")
    ap.add_argument("--app", help="the clawdmeter binary for --ble")
    ap.add_argument("--timeout", type=float, default=None,
                    help="seconds for the whole capture (default 15 over USB, where a 480x480 dump "
                         "takes ~4 s at 115200 baud; 100 over Bluetooth, past the app's own 90)")
    args = ap.parse_args()

    found = serial_ports()
    if args.ble or (not args.port and not found):
        if not args.ble:
            print("no board on USB; asking the Clawdmeter app over Bluetooth", file=sys.stderr)
        capture_ble(args.out, app_binary(args.app), args.timeout or 100.0)
        return
    if not args.port and len(found) > 1:
        sys.exit(f"several serial ports: {', '.join(found)}; pass --port")
    try:
        import serial
    except ImportError:
        sys.exit("pyserial missing: run with ~/.platformio/penv/bin/python, "
                 "or pip install pyserial")
    args.timeout = args.timeout or 15.0
    port_path = args.port or found[0]
    try:
        port = serial.Serial(port_path, BAUD, timeout=1)
    except serial.SerialException as e:
        sys.exit(f"cannot open {port_path}: {e} (is a serial monitor holding it?)")
    port.reset_input_buffer()
    port.write(b"screenshot\n")
    port.flush()
    w, h, raw = read_frame(port, args.timeout)
    port.close()

    with open(args.out, "wb") as f:
        f.write(to_png(w, h, raw))
    print(f"saved {args.out} ({w}x{h})")


if __name__ == "__main__":
    main()
