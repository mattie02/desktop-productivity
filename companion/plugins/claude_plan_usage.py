"""Consume Claude Code's documented status-line limits and its local /usage cache.

No credential/keychain access, direct account requests, or model probes.
"""
from datetime import datetime
import json
import hashlib
import math
import os
from pathlib import Path
import shlex
import sys
import tempfile
import time

from .plan_usage import usage_snapshot


def _read_json(path):
    if path.stat().st_size > 4 * 1024 * 1024:
        raise ValueError("Oversized usage file")
    with path.open() as stream:
        data = json.load(stream)
    if not isinstance(data, dict):
        raise ValueError("Invalid usage file")
    return data


def _reset_epoch(value):
    if value is None:
        return None
    if type(value) is int and value > 0:
        return value
    if isinstance(value, str):
        date = datetime.fromisoformat(value.replace("Z", "+00:00"))
        if date.tzinfo is not None:
            return int(date.timestamp())
    raise ValueError("Invalid reset timestamp")


def normalize_claude(raw, as_of, source):
    if not isinstance(raw, dict) or type(as_of) is not int or as_of <= 0:
        raise ValueError("Invalid Claude report")
    def window(key, minutes):
        item = raw.get(key)
        if not isinstance(item, dict):
            return None
        used = item.get("used_percentage")
        if used is None:
            used = item.get("utilization_precise")
        if used is None:
            used = item.get("utilization")
        if type(used) not in (int, float) or not math.isfinite(used):
            return None
        reset = _reset_epoch(item.get("resets_at"))
        used = max(0, min(100, used))
        return {"used_percent": used, "remaining_percent": math.floor(100 - used),
                "window_minutes": minutes, "resets_at": reset,
                "reset_label": datetime.fromtimestamp(reset).strftime("%b %d %H:%M") if reset else "Unknown"}
    primary, secondary = window("five_hour", 300), window("seven_day", 10080)
    if primary is None and secondary is None:
        raise ValueError("No Claude plan windows")
    return {"available": True, "stale": False, "status": "live", "source": source,
            "as_of": as_of, "as_of_label": datetime.fromtimestamp(as_of).strftime("%H:%M"),
            "plan": None, "primary": primary, "secondary": secondary}


def _atomic_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    name = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", dir=path.parent, prefix=".usage-", delete=False) as stream:
            name = stream.name
            json.dump(value, stream, indent=2)
            stream.write("\n")
        os.replace(name, path)
    finally:
        if name and os.path.exists(name):
            os.unlink(name)


class ClaudePlanUsageMonitor:
    def __init__(self, home=None, clock=time.time):
        self.home = Path(home) if home else Path.home()
        self.clock = clock

    def collect(self):
        now = int(self.clock())
        candidates = []
        try:
            config = _read_json(self.home / ".claude.json")
            account = config.get("oauthAccount", {}).get("accountUuid")
            if not isinstance(account, str) or not account:
                raise ValueError("Claude sign-in required")
            cached = config.get("cachedUsageUtilization", {})
            if isinstance(cached, dict) and cached.get("accountUuid") == account:
                stamp = cached.get("fetchedAtMs")
                if type(stamp) is int:
                    try:
                        candidates.append(normalize_claude(cached.get("utilization"), stamp // 1000, "claude_cache"))
                    except (ValueError, OverflowError, OSError):
                        pass
            try:
                snapshot = _read_json(self.home / ".config/cyd-productivity/claude-usage.json")
                if snapshot.get("account_uuid") == account:
                    candidates.append(normalize_claude(snapshot.get("rate_limits"), snapshot.get("as_of"), "claude_statusline"))
            except (OSError, ValueError, OverflowError):
                pass
        except (OSError, ValueError, TypeError, AttributeError):
            pass
        candidates = [value for value in candidates if value["as_of"] <= now + 60]
        if not candidates:
            return {"available": False, "stale": False, "status": "unavailable", "as_of": None,
                    "plan": None, "primary": None, "secondary": None, "source": "claude"}
        return usage_snapshot(max(candidates, key=lambda value: value["as_of"]), now)


def capture_statusline(data, home=None, now=None):
    home = Path(home) if home else Path.home()
    now = int(time.time()) if now is None else now
    value = normalize_claude(data.get("rate_limits"), now, "claude_statusline")
    account = _read_json(home / ".claude.json").get("oauthAccount", {}).get("accountUuid")
    if not isinstance(account, str) or not account:
        raise ValueError("Claude sign-in required")
    # Whitelist only numeric usage windows; discard all other status-line data.
    limits = {}
    for key, field in (("five_hour", "primary"), ("seven_day", "secondary")):
        if value[field] is not None:
            limits[key] = {"used_percentage": value[field]["used_percent"], "resets_at": value[field]["resets_at"]}
    marker = hashlib.sha256(json.dumps([data.get("session_id"),
        (data.get("cost") or {}).get("total_api_duration_ms"),
        (data.get("context_window") or {}).get("total_output_tokens")]).encode()).hexdigest()
    target = home / ".config/cyd-productivity/claude-usage.json"
    try:
        old = _read_json(target)
        if old.get("account_uuid") == account and old.get("rate_limits") == limits and old.get("response_marker") == marker:
            now = old["as_of"] # A UI redraw is not a fresh API response.
    except (OSError, ValueError, KeyError):
        pass
    _atomic_json(target, {"as_of": now, "account_uuid": account, "rate_limits": limits, "response_marker": marker})
    return " | ".join(f"{label} {value[key]['remaining_percent']}% left" for key, label in (("primary", "5h"), ("secondary", "Week")) if value[key])


def statusline_main():
    try:
        raw = sys.stdin.buffer.read(1024 * 1024 + 1)
        if len(raw) > 1024 * 1024:
            raise ValueError("Oversized status-line input")
        print(capture_statusline(json.loads(raw)))
    except Exception:
        # A missing first-response feed must not interrupt Claude or erase cache.
        print("Claude Code")


def install_statusline(command, home=None):
    home = Path(home) if home else Path.home()
    path = home / ".claude/settings.json"
    config = _read_json(path) if path.exists() else {}
    previous = config.get("statusLine")
    if previous is not None and (not isinstance(previous, dict) or not isinstance(previous.get("command"), str) or "--claude-statusline" not in previous["command"]):
        raise ValueError("An existing custom status line is configured; it was left unchanged")
    desired = {"type": "command", "command": shlex.join(command)}
    if previous == desired:
        return str(path)
    if path.exists():
        _atomic_json(path.with_name(f"settings.before-productivity-{time.time_ns()}.json"), config)
    config["statusLine"] = desired
    _atomic_json(path, config)
    return str(path)
