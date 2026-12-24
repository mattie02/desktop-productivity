import subprocess
from typing import Any


def handle_pomo_event(msg: dict[str, Any]) -> None:
    """Trigger macOS notification when a Pomodoro phase completes."""
    state = msg.get("state", "")
    completed = msg.get("completed", 0)
    if state == "done":
        title = "CYD Pomodoro"
        body = f"Timer phase complete! ({completed} focus sessions completed)"
        subprocess.Popen([
            "osascript",
            "-e",
            f'display notification "{body}" with title "{title}" sound name "Glass"',
        ])
