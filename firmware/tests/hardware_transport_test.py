#!/usr/bin/env python3
"""Exercise USB backpressure without putting the Mac to sleep or running macros.

Close the companion first. The test briefly runs a timer, then restores the
provided snapshot (or the initial device timer) paused, even if a check fails.
"""
import argparse
import json
from pathlib import Path
import time

import serial

parser = argparse.ArgumentParser()
parser.add_argument("--port", default="/dev/cu.usbmodem14401")
parser.add_argument("--restore", type=Path)
args = parser.parse_args()

with serial.Serial(args.port, 115200, timeout=0.1, write_timeout=15) as link:
    def send(message):
        link.write((json.dumps(message, separators=(",", ":")) + "\n").encode())

    def receive(kind, predicate=lambda message: True, timeout=5):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            raw = link.readline()
            if any(marker in raw for marker in (b"Guru Meditation", b"panic", b"stack overflow")):
                raise AssertionError(raw.decode(errors="replace"))
            try:
                message = json.loads(raw)
            except (ValueError, UnicodeDecodeError):
                continue
            if isinstance(message, dict) and message.get("type") == kind and predicate(message):
                return message
        raise AssertionError("No matching " + kind + " response")

    def request(message, response, predicate=lambda value: True):
        for _ in range(3):
            send(message)
            try:
                return receive(response, predicate, timeout=3)
            except AssertionError as error:
                if not str(error).startswith("No matching "):
                    raise
        raise AssertionError("Device did not recover for " + response)

    hello = request({"type": "ping"}, "hello")
    assert tuple(map(int, hello["fw"].split("."))) >= (1, 1, 2), hello
    initial = request({"type": "state"}, "pomo_status")
    saved = json.loads(args.restore.read_text()) if args.restore else initial
    try:
        request({"type": "pomo_sync", "cmd": "pause"}, "pomo_status", lambda p: not p["running"])
        fixture = {"mode": "work", "total": 1500, "remaining": 120, "completed": 0}
        request({"type": "pomo_sync", "cmd": "restore", "timer": fixture}, "pomo_status", lambda p: p["remaining"] == 120)
        baseline = request({"type": "get_transport"}, "transport_status")
        started = request({"type": "pomo_sync", "cmd": "start"}, "pomo_status", lambda p: p["running"])
        started_at = time.monotonic()

        # Saturate output while deliberately not consuming serial responses.
        # USB stays attached and enumerated, as with host-side backpressure.
        print("Holding the USB reader silent while generating response pressure...", flush=True)
        query = b'{"type":"get_battery"}\n'
        link.write(query * 2500)
        # An open macOS tty can keep draining USB into kernel buffers even if
        # Python does not read. Close the reader too, leaving USB attached.
        link.close()
        time.sleep(22)
        link.open()
        link.reset_input_buffer()
        diagnostics = request({"type": "get_transport"}, "transport_status")
        current = request({"type": "state"}, "pomo_status", lambda p: p["running"])
        elapsed = time.monotonic() - started_at
        counted = started["remaining"] - current["remaining"]
        assert abs(counted - elapsed) <= 3, (counted, elapsed)
        assert diagnostics["uptime_ms"] > baseline["uptime_ms"] + 20000
        assert diagnostics["reset_reason"] == baseline["reset_reason"]
        assert diagnostics["max_loop_gap_ms"] < 500, diagnostics
        print("PASS: timer advanced", counted, "seconds during", round(elapsed, 1), "seconds of host backpressure", flush=True)
        print("PASS: recovered without reset; maximum loop gap", diagnostics["max_loop_gap_ms"], "ms; dropped USB frames", diagnostics["usb_tx_dropped"], flush=True)
        if diagnostics["usb_tx_dropped"] == baseline["usb_tx_dropped"]:
            print("NOTE: host did not saturate the device TX buffer; a real sleep/suspend test is still required.", flush=True)

        link.write(b"x" * 4200 + b'{"type":"pomo_sync","cmd":"reset"}\n')
        recovered = request({"type": "get_transport"}, "transport_status")
        assert recovered["oversized_frames"] > diagnostics["oversized_frames"]
        request({"type": "state"}, "pomo_status", lambda p: p["running"])
        print("PASS: oversized input discarded without executing its command suffix", flush=True)

        link.write(b'{"type":"')
        time.sleep(2.3)
        send({"type": "get_transport"})
        receive("transport_status", timeout=3)
        print("PASS: partial input expires and the next complete message works", flush=True)
    finally:
        request({"type": "pomo_sync", "cmd": "pause"}, "pomo_status", lambda p: not p["running"])
        request({"type": "pomo_sync", "cmd": "restore", "timer": saved}, "pomo_status",
                lambda p: not p["running"] and all(p[key] == saved[key] for key in ("mode", "total", "remaining", "completed")))
        print("Restored paused timer:", saved["remaining"], "seconds;", saved["completed"], "completed cycles", flush=True)
