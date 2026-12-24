"""Read Codex plan limits through the installed official app-server.

No credentials are read by this app, no turns are started, and no reset/credit
actions are invoked. Network requests run off the BLE/USB polling loop.
"""
import copy
from datetime import datetime
import json
import math
import os
from pathlib import Path
import selectors
import shutil
import subprocess
import threading
import time


def _find_codex() -> str | None:
    candidates = [
        shutil.which("codex"),
        "/Applications/ChatGPT.app/Contents/Resources/codex-cli/CodexCLI.app/Contents/MacOS/codex",
        "/Applications/Codex.app/Contents/Resources/codex",
        "/opt/homebrew/bin/codex", "/usr/local/bin/codex",
        str(Path.home() / ".local/bin/codex"),
    ]
    return next((p for p in candidates if p and os.path.isfile(p) and os.access(p, os.X_OK)), None)


def fetch_limits(binary: str | None = None, timeout: float = 12) -> dict:
    binary = binary or _find_codex()
    if not binary:
        raise RuntimeError("codex_not_found")
    process = subprocess.Popen(
        [binary, "app-server"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL, bufsize=0,
    )
    selector = selectors.DefaultSelector()
    selector.register(process.stdout, selectors.EVENT_READ)
    buffer = b""
    deadline = time.monotonic() + timeout

    def send(message):
        process.stdin.write((json.dumps(message) + "\n").encode())
        process.stdin.flush()

    def receive(request_id):
        nonlocal buffer
        while time.monotonic() < deadline:
            while b"\n" in buffer:
                raw, buffer = buffer.split(b"\n", 1)
                try:
                    message = json.loads(raw)
                except (ValueError, UnicodeDecodeError):
                    continue
                if isinstance(message, dict) and message.get("id") == request_id:
                    if "error" in message:
                        raise RuntimeError("usage_unavailable")
                    result = message.get("result")
                    if not isinstance(result, dict):
                        raise RuntimeError("invalid_usage_response")
                    return result
            if selector.select(min(.2, max(0, deadline - time.monotonic()))):
                chunk = os.read(process.stdout.fileno(), 65536)
                if not chunk:
                    raise RuntimeError("codex_disconnected")
                buffer += chunk
                if len(buffer) > 1024 * 1024:
                    raise RuntimeError("invalid_usage_response")
        raise TimeoutError("usage_timeout")

    try:
        send({"id": 0, "method": "initialize", "params": {"clientInfo": {
            "name": "desktop_productivity", "title": "Desktop Productivity", "version": "0.3.0",
        }}})
        receive(0)
        send({"method": "initialized"})
        send({"id": 1, "method": "account/rateLimits/read"})
        return receive(1)
    finally:
        selector.close()
        process.stdin.close()
        process.terminate()
        try:
            process.wait(timeout=2)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
        process.stdout.close()


def normalize_limits(result: dict, now: int) -> dict:
    # Select only the Codex bucket; never display another product's allowance.
    buckets = result.get("rateLimitsByLimitId")
    raw = buckets.get("codex") if isinstance(buckets, dict) else None
    if raw is None:
        raw = result.get("rateLimits")
    if not isinstance(raw, dict) or raw.get("limitId") not in (None, "codex"):
        raise ValueError("No Codex allowance returned")

    def window(value):
        if not isinstance(value, dict):
            return None
        used, duration, reset = value.get("usedPercent"), value.get("windowDurationMins"), value.get("resetsAt")
        if type(used) not in (int, float) or not math.isfinite(used):
            return None
        if type(duration) is not int or duration <= 0:
            return None
        if reset is not None and (type(reset) is not int or reset <= 0):
            return None
        used = min(100, max(0, used))
        return {"used_percent": used, "remaining_percent": math.floor(100 - used),
                "window_minutes": duration, "resets_at": reset,
                "reset_label": datetime.fromtimestamp(reset).strftime("%b %d %H:%M") if reset else "Unknown"}

    primary, secondary = window(raw.get("primary")), window(raw.get("secondary"))
    if primary is None and secondary is None:
        raise ValueError("No valid allowance windows returned")
    return {"available": True, "stale": False, "status": "live", "as_of": now,
            "as_of_label": datetime.fromtimestamp(now).strftime("%H:%M"),
            "plan": raw.get("planType") if isinstance(raw.get("planType"), str) else None,
            "primary": primary, "secondary": secondary}


def usage_snapshot(value, now, failed=False):
    value = copy.deepcopy(value)
    value["stale"] = failed or now - value["as_of"] >= 120
    for key in ("primary", "secondary"):
        window = value[key]
        if window and window["resets_at"] is not None and now >= window["resets_at"]:
            window["remaining_percent"] = None
            value["stale"] = True
    value["status"] = "stale" if value["stale"] else "live"
    return value


class PlanUsageMonitor:
    def __init__(self, fetch=fetch_limits, clock=time.time, monotonic=time.monotonic):
        self._fetch, self._clock, self._monotonic = fetch, clock, monotonic
        self._lock = threading.Lock()
        self._cache = None
        self._attempted_at = None
        self._polling = False
        self._failed = False

    def _refresh(self):
        try:
            result = normalize_limits(self._fetch(), int(self._clock()))
            with self._lock:
                self._cache, self._failed = result, False
        except Exception:
            # Do not propagate upstream account/error text or credentials to UI.
            with self._lock:
                self._failed = True
        finally:
            with self._lock:
                self._polling = False

    def collect(self) -> dict:
        now = int(self._clock())
        tick = self._monotonic()
        with self._lock:
            if not self._polling and (self._attempted_at is None or tick - self._attempted_at >= 60):
                self._polling, self._attempted_at = True, tick
                threading.Thread(target=self._refresh, name="plan-usage", daemon=True).start()
            value = copy.deepcopy(self._cache)
            failed = self._failed
        if value is None:
            return {"available": False, "stale": False, "status": "unavailable" if failed else "loading",
                    "as_of": None, "plan": None, "primary": None, "secondary": None}
        return usage_snapshot(value, now, failed)
