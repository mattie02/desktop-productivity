import glob
import json
import os
import signal
import subprocess
import time
from datetime import datetime
from typing import Any, Optional

import psutil

from .base import Plugin
from .claude_plan_usage import ClaudePlanUsageMonitor


def _find_claude_pids() -> list[tuple[int, str]]:
    """Return list of (pid, cwd) for running Claude CLI processes."""
    results = []
    for proc in psutil.process_iter(["pid", "name", "cmdline", "cwd"]):
        try:
            cmdline = proc.info.get("cmdline") or []
            name = (proc.info.get("name") or "").lower()
            cmd_str = " ".join(cmdline).lower()
            # Match CLI `claude` processes, skip Electron renderer/helper processes
            if "claude.app" in cmd_str:
                continue
            if name == "claude" or (cmdline and os.path.basename(cmdline[0]) == "claude"):
                results.append((proc.info["pid"], proc.info.get("cwd") or ""))
        except (psutil.NoSuchProcess, psutil.AccessDenied):
            continue
    return results


def _tail_usage_and_status(filepath: str) -> tuple[int, str]:
    """Read tail of a Claude .jsonl transcript to estimate tokens and status."""
    tokens = 0
    status = "idle"
    try:
        size = os.path.getsize(filepath)
        read_bytes = min(size, 65536)
        with open(filepath, "rb") as f:
            if size > read_bytes:
                f.seek(size - read_bytes)
            chunk = f.read().decode("utf-8", errors="ignore")
        lines = chunk.splitlines()
        if size > read_bytes and lines:
            lines = lines[1:]  # drop partial first line

        last_type = ""
        for line in lines:
            if not line.strip():
                continue
            try:
                obj = json.loads(line)
            except json.JSONDecodeError:
                continue
            last_type = obj.get("type", "")
            msg = obj.get("message") or {}
            usage = msg.get("usage") or obj.get("usage") or {}
            if isinstance(usage, dict):
                tokens += int(usage.get("input_tokens", 0) or 0)
                tokens += int(usage.get("output_tokens", 0) or 0)
                tokens += int(usage.get("cache_read_input_tokens", 0) or 0)

        mtime = os.path.getmtime(filepath)
        age = time.time() - mtime
        if age < 15:
            status = "active"
        elif age < 120 and last_type == "assistant":
            status = "waiting"
    except OSError:
        pass
    return tokens, status


class ClaudeMonitor(Plugin):
    name = "claude"

    def __init__(self) -> None:
        self._projects_dir = os.path.expanduser("~/.claude/projects")
        self._last_pids: dict[str, int] = {}
        self._plan_usage = ClaudePlanUsageMonitor()

    def collect(self) -> dict[str, Any]:
        pids = _find_claude_pids()
        pid_by_dir = {os.path.basename(cwd): pid for pid, cwd in pids if cwd}

        files = glob.glob(os.path.join(self._projects_dir, "*", "*.jsonl"))
        files.sort(key=os.path.getmtime, reverse=True)

        today_start = datetime.now().replace(hour=0, minute=0, second=0, microsecond=0).timestamp()
        tokens_today = 0
        sessions = []
        self._last_pids.clear()

        for f in files[:6]:
            mtime = os.path.getmtime(f)
            proj_folder = os.path.basename(os.path.dirname(f))
            # Folder names look like -Users-name-PhpstormProjects-mbase-tenant
            short_name = proj_folder.split("-")[-1] if "-" in proj_folder else proj_folder
            if len(short_name) < 3 and "-" in proj_folder:
                parts = [p for p in proj_folder.split("-") if p]
                short_name = "-".join(parts[-2:]) if len(parts) >= 2 else proj_folder

            sess_id = os.path.splitext(os.path.basename(f))[0][:8]
            tok, status = _tail_usage_and_status(f)
            if mtime >= today_start:
                tokens_today += tok

            pid = pid_by_dir.get(short_name, 0)
            if pid:
                status = "active"
                self._last_pids[sess_id] = pid

            if len(sessions) < 4:
                sessions.append({
                    "id": sess_id,
                    "name": short_name[:18],
                    "status": status,
                    "tokens": tok,
                    "pid": pid,
                })

        active_count = max(len(pids), sum(1 for s in sessions if s["status"] == "active"))
        return {
            "active": active_count,
            "tokens_today": tokens_today,
            "sessions": sessions,
            "usage": self._plan_usage.collect(),
        }

    def handle_action(self, cmd: str, item_id: str = "") -> Optional[dict[str, str]]:
        if cmd == "focus":
            subprocess.Popen(["osascript", "-e", 'tell application "Terminal" to activate'])
            return {"title": "Claude", "body": f"Focused {item_id or 'terminal'}", "level": "info"}
        if cmd == "stop":
            pid = self._last_pids.get(item_id)
            if pid:
                try:
                    os.kill(pid, signal.SIGINT)
                    return {"title": "Claude", "body": f"Sent interrupt to {item_id}", "level": "warn"}
                except OSError as e:
                    return {"title": "Claude", "body": str(e), "level": "error"}
            return {"title": "Claude", "body": "No active CLI PID", "level": "warn"}
        if cmd == "new":
            subprocess.Popen([
                "osascript",
                "-e", 'tell application "Terminal" to do script "claude"',
                "-e", 'tell application "Terminal" to activate',
            ])
            return {"title": "Claude", "body": "Started new session", "level": "ok"}
        return None
