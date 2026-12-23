import asyncio
import unittest
from types import SimpleNamespace
from unittest.mock import AsyncMock, Mock, patch

import desktop_bridge
from transport import DualTransport


class DesktopTests(unittest.IsolatedAsyncioTestCase):
    async def test_both_connections_dispatch_a_button_once(self):
        callback = AsyncMock()
        transport = DualTransport(callback)
        transport._ble_client = SimpleNamespace(is_connected=True)
        action = '{"type":"action","target":"macro","cmd":"run","id":"0"}'
        await transport._dispatch_line(action)
        await transport._dispatch_line(action, source="usb")
        callback.assert_awaited_once()
        transport._ble_client = None
        await transport._dispatch_line(action, source="usb")
        self.assertEqual(callback.await_count, 2)

    async def test_serial_debug_and_nonobject_json_are_ignored(self):
        callback = AsyncMock()
        transport = DualTransport(callback)
        for line in ["[boot] ready", "[]", "null", "", "123"]:
            await transport._dispatch_line(line)
        callback.assert_not_awaited()

    async def test_desktop_updates_while_display_is_disconnected(self):
        daemon = object.__new__(desktop_bridge.DesktopDaemon)
        daemon.build_state_payload = Mock(return_value={"type": "state", "claude": {"active": 2}})
        daemon.transport = SimpleNamespace(connected=False, ble_connected=False, usb_connected=False, send=AsyncMock())
        with patch.object(desktop_bridge, "emit") as emit:
            await daemon.push_state()
        self.assertEqual(emit.call_args.args[0]["state"]["claude"]["active"], 2)
        daemon.transport.send.assert_not_awaited()

    async def test_collection_error_is_reported_without_stopping_bridge(self):
        daemon = object.__new__(desktop_bridge.DesktopDaemon)
        daemon.build_state_payload = Mock(side_effect=ValueError("Invalid macro configuration"))
        with patch.object(desktop_bridge, "emit") as emit, patch.object(desktop_bridge.log, "exception"):
            await daemon.push_state()
        self.assertEqual(emit.call_args.args[0]["event"], "error")

    async def test_parent_pipe_eof_stops_background_tasks(self):
        cancelled = asyncio.Event()

        async def background():
            try:
                await asyncio.Event().wait()
            finally:
                cancelled.set()

        daemon = SimpleNamespace(run=background, read_commands=AsyncMock())
        args = SimpleNamespace(port=None, mode="usb")
        with patch.object(desktop_bridge, "DesktopDaemon", return_value=daemon):
            await asyncio.wait_for(desktop_bridge.run(args), timeout=1)
        self.assertTrue(cancelled.is_set())


if __name__ == "__main__":
    unittest.main()
