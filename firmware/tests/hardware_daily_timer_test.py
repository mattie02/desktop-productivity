#!/usr/bin/env python3
"""Verify real phase transitions and a full minute of alert reminders.

Stop the companion first. Test snapshots advance the fixture close to a phase
boundary; the saved user timer/configuration is restored paused in finally.
The device will play the supplied completion clips during this test.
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
    def request(message, kind, predicate=lambda d: True):
        link.reset_input_buffer() # Drop unsolicited telemetry from older polls.
        link.write((json.dumps(message, separators=(",", ":")) + "\n").encode())
        end = time.monotonic() + 5
        while time.monotonic() < end:
            try:
                d = json.loads(link.readline())
            except (ValueError, UnicodeDecodeError):
                continue
            if isinstance(d, dict) and d.get("type") == kind and predicate(d):
                return d
        raise AssertionError("No matching " + kind)

    def timer():
        return request({"type": "pomo_sync", "cmd": "get"}, "pomo_status")

    def command(cmd):
        return request({"type": "pomo_sync", "cmd": cmd}, "pomo_status")

    def audio():
        return request({"type": "get_audio"}, "audio_status")

    def wait_for(predicate, timeout=6):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            current = timer()
            if predicate(current): return current
            time.sleep(.1)
        raise AssertionError(current)

    def wait_seconds(seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            timer() # Keep USB active, avoiding unrelated host-connection cues.
            time.sleep(min(.2, max(0, end - time.monotonic())))

    def idle_audio():
        end = time.monotonic() + 5
        while time.monotonic() < end:
            value = audio()
            if not value["busy"]: return value
            time.sleep(.1)
        raise AssertionError(value)

    initial = timer()
    saved = json.loads(args.restore.read_text()) if args.restore else initial
    settings = audio()
    assert settings["supported"], settings
    try:
        command("pause")
        config = {"focus": 120, "breaks": [60]*6, "day_seconds": 240, "daily": True}
        result = request({"type": "pomo_config", "config": config}, "pomo_config_status")
        assert result["accepted"], result
        request({"type": "set_audio", "volume": 40, "muted": False}, "audio_status")
        wait_seconds(2.5)

        def fixture(phase, elapsed, remaining, total, mode):
            command("pause")
            value = {"config": config, "phase": phase, "elapsed": elapsed, "remaining": remaining,
                     "total": total, "mode": mode, "completed": saved["completed"], "finished": False}
            return request({"type": "pomo_sync", "cmd": "restore", "timer": value}, "pomo_status",
                           lambda d: d["elapsed"] == elapsed and d["remaining"] == remaining)

        # Last break ends at elapsed 180; only 60 seconds remain of a 120s focus.
        fixture(1, 178, 2, 60, "short_break")
        command("start")
        phase = wait_for(lambda d: d["mode"] == "work" and d["running"] and d["alert"] == "short_break")
        assert phase["total"] == 60 and phase["elapsed"] >= 180, phase
        rejected = request({"type": "pomo_config", "config": config}, "pomo_config_status")
        assert not rejected["accepted"]
        command("dismiss")
        baseline = idle_audio()["played"]
        wait_seconds(16)
        assert audio()["played"] == baseline
        assert timer()["running"] and not timer()["alert"]
        print("PASS: auto transition, shortened final focus, active-plan guard, dismissal stops reminders", flush=True)

        fixture(2, 238, 2, 60, "work")
        command("start")
        done = wait_for(lambda d: d["finished"] and d["alert_day"])
        assert done["elapsed"] == 240 and done["remaining"] == 0 and not done["running"], done
        baseline = idle_audio()["played"]
        for age, reminders in ((19, 1), (34, 2), (49, 3), (62, 3)):
            deadline = time.monotonic() + 25
            while True:
                state = timer()
                assert state["alert"] == "work" and state["finished"], ("Alert changed during test", state)
                if state["alert_age"] >= min(age, 60): break
                assert time.monotonic() < deadline, ("Reminder clock stalled", state)
                wait_seconds(.25)
            if age == 62: wait_seconds(2)
            current = idle_audio()
            assert current["played"] == baseline + reminders, (age, current, baseline)
            assert current["failures"] == 0
            print("PASS: alert age", age, "seconds; extra reminders", reminders, flush=True)
        assert timer()["alert"] == "work" # notification persists after sounds stop
        assert not command("dismiss")["alert"]
        print("PASS: exact cutoff; immediate sound plus 15/30/45s repeats; stops at 60s; alert persists until dismissed", flush=True)
    finally:
        command("pause")
        command("dismiss")
        restored = request({"type": "pomo_sync", "cmd": "restore", "timer": saved}, "pomo_status",
                           lambda d: not d["running"] and all(d[k] == saved[k] for k in ("mode", "total", "remaining", "completed")))
        request({"type": "set_audio", "volume": settings["volume"], "muted": settings["muted"]}, "audio_status")
        print("Restored user timer and audio settings:", restored, flush=True)
