import json
import os
import shutil
import subprocess
from typing import Any, Optional

from .base import Plugin


class MacrosPlugin(Plugin):
    name = "macro"

    def __init__(self, default_path: str) -> None:
        self._config_dir = os.path.expanduser("~/.config/cyd-productivity")
        self._config_path = os.path.join(self._config_dir, "macros.json")
        self._default_path = default_path
        self._macros: list[dict[str, Any]] = []
        self._last_mtime: float = 0.0
        self._ensure_config()
        self._reload_if_changed()

    def _ensure_config(self) -> None:
        os.makedirs(self._config_dir, exist_ok=True)
        if not os.path.exists(self._config_path) and os.path.exists(self._default_path):
            shutil.copyfile(self._default_path, self._config_path)

    def _reload_if_changed(self) -> None:
        try:
            mtime = os.path.getmtime(self._config_path)
            if mtime != self._last_mtime:
                with open(self._config_path, "r", encoding="utf-8") as f:
                    data = json.load(f)
                if isinstance(data, list):
                    self._macros = data[:8]
                    self._last_mtime = mtime
        except (OSError, json.JSONDecodeError):
            pass

    def collect(self) -> list[dict[str, Any]]:
        self._reload_if_changed()
        return [
            {
                "id": int(m.get("id", idx)),
                "label": str(m.get("label", f"Macro {idx}")),
                "color": str(m.get("color", "#3B82F6")),
            }
            for idx, m in enumerate(self._macros)
        ]

    def handle_action(self, cmd: str, item_id: str = "") -> Optional[dict[str, str]]:
        if cmd != "run":
            return None
        self._reload_if_changed()
        try:
            target_id = int(item_id)
        except ValueError:
            return {"title": "Macro", "body": f"Invalid macro id: {item_id}", "level": "error"}

        macro = next((m for m in self._macros if int(m.get("id", -1)) == target_id), None)
        if not macro:
            return {"title": "Macro", "body": f"Macro {target_id} not found", "level": "error"}

        mtype = macro.get("type", "shell")
        val = str(macro.get("value", ""))
        label = str(macro.get("label", "Macro"))

        try:
            if mtype == "shell":
                subprocess.Popen(val, shell=True)
            elif mtype == "app":
                subprocess.Popen(["open", "-a", val])
            elif mtype == "url":
                subprocess.Popen(["open", val])
            elif mtype == "shortcut":
                subprocess.Popen(["shortcuts", "run", val])
            elif mtype == "hotkey":
                mods = macro.get("modifiers", [])
                mod_map = {
                    "command": "command down",
                    "cmd": "command down",
                    "shift": "shift down",
                    "option": "option down",
                    "alt": "option down",
                    "control": "control down",
                    "ctrl": "control down",
                }
                mod_clauses = [mod_map[m.lower()] for m in mods if m.lower() in mod_map]
                using_str = f" using {{{', '.join(mod_clauses)}}}" if mod_clauses else ""
                if val.lower() == "space":
                    script = f'tell application "System Events" to key code 49{using_str}'
                else:
                    script = f'tell application "System Events" to keystroke "{val}"{using_str}'
                subprocess.Popen(["osascript", "-e", script])
            return {"title": "Macro", "body": f"Ran {label}", "level": "ok"}
        except Exception as e:
            return {"title": "Macro Error", "body": str(e)[:32], "level": "error"}
