"""NDJSON bridge used by the native Mac app (stdout is reserved for events)."""
import argparse
import asyncio
import json
import logging
import sys

from daemon import CompanionDaemon
from timer_settings import validate_plan

log = logging.getLogger("desktop")


def emit(event: dict) -> None:
    print(json.dumps(event, separators=(",", ":")), flush=True)


class DesktopDaemon(CompanionDaemon):
    async def push_state(self) -> None:
        try:
            payload = self.build_state_payload()
            emit({"event": "snapshot", "state": payload,
                  "ble": self.transport.ble_connected, "usb": self.transport.usb_connected})
            if self.transport.connected:
                await self.transport.send(payload)
        except Exception as exc:
            log.exception("Unable to update dashboard")
            emit({"event": "error", "message": str(exc)})

    async def on_message(self, msg: dict) -> None:
        if msg.get("type") in ("pomo_event", "pomo_status", "pomo_config_status", "hello"):
            emit({"event": "device", "message": msg})
        await super().on_message(msg)

    async def read_commands(self) -> None:
        reader = asyncio.StreamReader()
        protocol = asyncio.StreamReaderProtocol(reader)
        pipe, _ = await asyncio.get_running_loop().connect_read_pipe(lambda: protocol, sys.stdin)
        try:
            while line := await reader.readline():
                try:
                    command = json.loads(line)
                    if not isinstance(command, dict):
                        raise ValueError("Command must be a JSON object")
                    if command.get("type") == "refresh":
                        await self.push_state()
                    elif command.get("type") == "pomo_sync":
                        if not self.transport.connected:
                            raise ValueError("Connect your display to control its timer")
                        if command.get("cmd") not in {"start", "pause", "stop", "reset", "skip", "dismiss", "get"}:
                            raise ValueError("Unknown timer command")
                        await self.transport.send(command)
                    elif command.get("type") == "pomo_config":
                        config = validate_plan(command.get("config"))
                        if not self.transport.connected:
                            raise ValueError("Connect your display to apply the timer plan")
                        await self.transport.send({"type": "pomo_config", "config": config})
                    elif command.get("type") == "action":
                        await self.on_message(command)
                    else:
                        raise ValueError("Unknown desktop command")
                except Exception as exc:
                    emit({"event": "error", "message": str(exc)})
        finally:
            pipe.close()


async def run(args: argparse.Namespace) -> None:
    daemon = DesktopDaemon(args.port, args.mode == "ble", args.mode == "usb")
    tasks = [asyncio.create_task(daemon.run()), asyncio.create_task(daemon.read_commands())]
    try:
        done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
        for task in done:
            task.result()
    finally:
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--mode", choices=["auto", "ble", "usb"], default="auto")
    parser.add_argument("--port")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--claude-statusline", action="store_true")
    parser.add_argument("--install-claude-statusline", action="store_true")
    options = parser.parse_args()
    if options.claude_statusline:
        from plugins.claude_plan_usage import statusline_main
        statusline_main()
    elif options.install_claude_statusline:
        from plugins.claude_plan_usage import install_statusline
        command = [sys.executable]
        if not getattr(sys, "frozen", False):
            command.append(__file__)
        command.append("--claude-statusline")
        emit({"event": "claude_statusline_installed", "settings": install_statusline(command)})
    elif options.self_test:
        # Exercise bundled imports and data without accessing Bluetooth or user files.
        from pathlib import Path
        defaults = json.loads(Path(__file__).with_name("macros.default.json").read_text())
        emit({"event": "self_test", "macros": len(defaults), "python": sys.version.split()[0]})
    else:
        try:
            asyncio.run(run(options))
        except KeyboardInterrupt:
            pass
