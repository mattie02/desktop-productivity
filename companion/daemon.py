import argparse
import asyncio
import logging
import os
from datetime import datetime
from typing import Any

from plugins.claude_monitor import ClaudeMonitor
from plugins.codex_monitor import CodexMonitor
from plugins.macros import MacrosPlugin
from plugins.pomodoro import handle_pomo_event
from transport import DualTransport

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(name)s: %(message)s",
    datefmt="%H:%M:%S",
)
log = logging.getLogger("daemon")


class CompanionDaemon:
    def __init__(self, serial_port: str | None = None, ble_only: bool = False, usb_only: bool = False) -> None:
        base_dir = os.path.dirname(os.path.abspath(__file__))
        self.claude = ClaudeMonitor()
        self.codex = CodexMonitor()
        self.macros = MacrosPlugin(os.path.join(base_dir, "macros.default.json"))
        self.plugins = {
            "claude": self.claude,
            "codex": self.codex,
            "macro": self.macros,
        }
        self.transport = DualTransport(
            on_message=self.on_message,
            serial_port=serial_port,
            ble_only=ble_only,
            usb_only=usb_only,
        )

    def build_state_payload(self) -> dict[str, Any]:
        return {
            "type": "state",
            "time": datetime.now().strftime("%H:%M"),
            "claude": self.claude.collect(),
            "codex": self.codex.collect(),
            "macros": self.macros.collect(),
        }

    async def push_state(self) -> None:
        if self.transport.connected:
            payload = self.build_state_payload()
            await self.transport.send(payload)

    async def on_message(self, msg: dict[str, Any]) -> None:
        mtype = msg.get("type", "")
        if mtype == "hello":
            log.info("CYD hello: fw=%s board=%s", msg.get("fw"), msg.get("board"))
            await self.push_state()
        elif mtype == "pomo_event":
            log.info("Pomo event: %s", msg)
            handle_pomo_event(msg)
        elif mtype == "action":
            target = msg.get("target", "")
            cmd = msg.get("cmd", "")
            item_id = str(msg.get("id", ""))
            log.info("Action: target=%s cmd=%s id=%s", target, cmd, item_id)

            if target == "system" and cmd == "refresh":
                await self.push_state()
                return

            plugin = self.plugins.get(target)
            if plugin:
                toast = plugin.handle_action(cmd, item_id)
                if toast:
                    await self.transport.send({"type": "toast", **toast})
                await self.push_state()

    async def _poll_loop(self) -> None:
        while True:
            await self.push_state()
            await asyncio.sleep(3.0)

    async def run(self) -> None:
        await asyncio.gather(
            self.transport.run(),
            self._poll_loop(),
        )


def main() -> None:
    parser = argparse.ArgumentParser(description="CYD Productivity Mac Companion")
    parser.add_argument("--port", help="Override USB serial port (e.g. /dev/cu.usbserial-1430)")
    parser.add_argument("--ble-only", action="store_true", help="Use BLE only")
    parser.add_argument("--usb-only", action="store_true", help="Use USB Serial only")
    args = parser.parse_args()

    daemon = CompanionDaemon(serial_port=args.port, ble_only=args.ble_only, usb_only=args.usb_only)
    try:
        asyncio.run(daemon.run())
    except KeyboardInterrupt:
        log.info("Shutting down.")


if __name__ == "__main__":
    main()
