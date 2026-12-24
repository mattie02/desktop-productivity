#!/usr/bin/env python3
"""Check real playback, phase-specific endings, mute and timer responsiveness.

Stop the companion first. The timer and sound settings are restored in finally.
An optional pre-flash snapshot is restored paused. This verifies the audio
pipeline; a listener must still check speaker loudness and sound quality.
"""
import argparse
import json
from pathlib import Path
import time
import serial

parser = argparse.ArgumentParser()
parser.add_argument("--port", required=True)
parser.add_argument("--restore", type=Path)
args = parser.parse_args()

with serial.Serial(args.port, 115200, timeout=.1, write_timeout=3) as link:
    def send(message):
        link.write((json.dumps(message) + "\n").encode())

    def request(message, kind, predicate=lambda d: True, timeout=5):
        for _ in range(3):
            send(message)
            end = time.monotonic() + timeout
            while time.monotonic() < end:
                try:
                    d = json.loads(link.readline())
                except (ValueError, UnicodeDecodeError):
                    continue
                if isinstance(d, dict) and d.get("type") == kind and predicate(d):
                    return d
        raise AssertionError(f"No matching {kind}")

    def audio():
        return request({"type": "get_audio"}, "audio_status")

    def wait_cue(cue, before):
        end = time.monotonic() + 5
        while time.monotonic() < end:
            status = audio()
            assert status["supported"] and status["failures"] == 0, status
            if status["last_cue"] == cue and status["played"] > before and not status.get("busy", False):
                return status
            time.sleep(.1)
        raise AssertionError((cue, status))

    hello = request({"type": "ping"}, "hello")
    assert tuple(map(int, hello["fw"].split("."))) >= (1, 2, 0), hello
    initial = request({"type": "state"}, "pomo_status")
    saved = json.loads(args.restore.read_text()) if args.restore else initial
    settings = audio()
    assert settings["supported"], settings
    # Allow the startup/link cue to finish before lower-priority touch previews.
    time.sleep(2.2)
    try:
        request({"type": "set_audio", "volume": 40, "muted": False}, "audio_status")
        # Preview user-supplied clips; no effect on the saved timer.
        for cue in ("touch", "startup", "timer_start", "connected", "confirmation", "error", "shutdown"):
            before = audio()["played"]
            request({"type": "preview_audio", "cue": cue}, "audio_status")
            wait_cue(cue, before)
            print("PASS: played", cue, flush=True)

        for mode, cue in (("work", "focus_end"), ("short_break", "short_break_end"), ("long_break", "long_break_end")):
            request({"type": "pomo_sync", "cmd": "pause"}, "pomo_status", lambda p: not p["running"])
            fixture = {"mode": mode, "total": 1500, "remaining": 3, "completed": 2}
            request({"type": "pomo_sync", "cmd": "restore", "timer": fixture}, "pomo_status", lambda p: p["mode"] == mode and p["remaining"] == 3)
            before = audio()["played"]
            request({"type": "pomo_sync", "cmd": "start"}, "pomo_status", lambda p: p["running"])
            started = time.monotonic()
            # Poll transport during playback; this also exercises USB alongside I2S.
            while time.monotonic() - started < 3.3:
                request({"type": "get_transport"}, "transport_status")
                time.sleep(.1)
            state = request({"type": "state"}, "pomo_status", lambda p: not p["running"] and p["mode"] != mode)
            assert time.monotonic() - started < 4.5, state
            wait_cue(cue, before + 1)  # start clip plus ending clip finished
            print("PASS: natural", mode, "completion plays", cue, flush=True)

        request({"type": "set_audio", "muted": True}, "audio_status", lambda p: p["muted"])
        before = audio()["played"]
        request({"type": "preview_audio", "cue": "focus_end"}, "audio_status")
        time.sleep(.5)
        assert audio()["played"] == before
        diag = request({"type": "get_transport"}, "transport_status")
        assert diag["max_loop_gap_ms"] < 500, diag
        print("PASS: mute suppresses playback; max loop gap", diag["max_loop_gap_ms"], "ms", flush=True)
    finally:
        request({"type": "pomo_sync", "cmd": "pause"}, "pomo_status", lambda p: not p["running"])
        request({"type": "pomo_sync", "cmd": "restore", "timer": saved}, "pomo_status",
                lambda p: not p["running"] and all(p[k] == saved[k] for k in ("mode", "total", "remaining", "completed")))
        request({"type": "set_audio", "volume": settings["volume"], "muted": settings["muted"]}, "audio_status")
        print("Restored paused timer and original sound settings:", saved, flush=True)
