import html
import os
import signal
import sqlite3
import subprocess
from datetime import datetime
from typing import Any, Optional

import psutil

from .base import Plugin
from .plan_usage import PlanUsageMonitor


def _find_codex_pids() -> list[tuple[int, str]]:
    results = []
    for proc in psutil.process_iter(["pid", "name", "cmdline", "cwd"]):
        try:
            cmdline = proc.info.get("cmdline") or []
            name = (proc.info.get("name") or "").lower()
            cmd_str = " ".join(cmdline).lower()
            if "chatgpt.app" in cmd_str or "sparkle" in cmd_str or "app-server" in cmdline:
                continue
            if name == "codex" or (cmdline and os.path.basename(cmdline[0]) == "codex"):
                results.append((proc.info["pid"], proc.info.get("cwd") or ""))
        except (psutil.NoSuchProcess, psutil.AccessDenied):
            continue
    return results


class CodexMonitor(Plugin):
    name = "codex"

    def __init__(self) -> None:
        self._db_path = os.path.expanduser("~/.codex/state_5.sqlite")
        self._last_pids: dict[str, int] = {}
        self._plan_usage = PlanUsageMonitor()

    def collect(self) -> dict[str, Any]:
        pids = _find_codex_pids()
        pid_by_cwd = {os.path.basename(cwd): pid for pid, cwd in pids if cwd}

        sessions = []
        tokens_today = 0
        self._last_pids.clear()

        if os.path.exists(self._db_path):
            try:
                con = sqlite3.connect(f"file:{self._db_path}?mode=ro", uri=True, timeout=1.0)
                con.row_factory = sqlite3.Row
                today_start = int(datetime.now().replace(hour=0, minute=0, second=0, microsecond=0).timestamp())

                row_sum = con.execute(
                    "SELECT COALESCE(SUM(tokens_used), 0) AS total FROM threads WHERE updated_at >= ?",
                    (today_start,),
                ).fetchone()
                if row_sum:
                    tokens_today = int(row_sum["total"] or 0)

                rows = con.execute(
                    """
                    SELECT id, title, cwd, tokens_used, model, updated_at
                    FROM threads
                    WHERE archived = 0
                    ORDER BY updated_at DESC
                    LIMIT 4
                    """
                ).fetchall()
                con.close()

                for r in rows:
                    sid = str(r["id"])[:8]
                    cwd_name = os.path.basename(r["cwd"] or "") or "codex"
                    title = html.unescape(r["title"] or cwd_name).replace("\n", " ").strip()
                    pid = pid_by_cwd.get(cwd_name, 0)
                    status = "active" if pid else "idle"
                    if pid:
                        self._last_pids[sid] = pid

                    sessions.append({
                        "id": sid,
                        "name": title[:18],
                        "status": status,
                        "tokens": int(r["tokens_used"] or 0),
                        "pid": pid,
                        "model": str(r["model"] or ""),
                    })
            except sqlite3.Error:
                pass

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
            return {"title": "Codex", "body": f"Focused {item_id or 'terminal'}", "level": "info"}
        if cmd == "stop":
            pid = self._last_pids.get(item_id)
            if pid:
                try:
                    os.kill(pid, signal.SIGINT)
                    return {"title": "Codex", "body": f"Sent interrupt to {item_id}", "level": "warn"}
                except OSError as e:
                    return {"title": "Codex", "body": str(e), "level": "error"}
            return {"title": "Codex", "body": "No active CLI PID", "level": "warn"}
        if cmd == "new":
            subprocess.Popen([
                "osascript",
                "-e", 'tell application "Terminal" to do script "codex"',
                "-e", 'tell application "Terminal" to activate',
            ])
            return {"title": "Codex", "body": "Started new session", "level": "ok"}
        return None
