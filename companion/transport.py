import asyncio
import glob
import json
import logging
from typing import Awaitable, Callable, Optional

import serial
from bleak import BleakClient, BleakScanner

NUS_SERVICE_UUID = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
NUS_RX_UUID = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
NUS_TX_UUID = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"
TARGET_BLE_NAME = "CYD-Productivity"

log = logging.getLogger("transport")
MessageCallback = Callable[[dict], Awaitable[None]]


class DualTransport:
    """Manages BLE (preferred) and USB Serial (fallback) NDJSON connections."""

    def __init__(self, on_message: MessageCallback, serial_port: Optional[str] = None, ble_only: bool = False, usb_only: bool = False) -> None:
        self._on_message = on_message
        self._serial_port_override = serial_port
        self._ble_only = ble_only
        self._usb_only = usb_only

        self._ble_client: Optional[BleakClient] = None
        self._ble_buf = ""
        self._serial: Optional[serial.Serial] = None
        self._serial_buf = ""
        self._send_lock = asyncio.Lock()

    @property
    def connected(self) -> bool:
        return self.ble_connected or self.usb_connected

    @property
    def ble_connected(self) -> bool:
        return self._ble_client is not None and self._ble_client.is_connected

    @property
    def usb_connected(self) -> bool:
        return self._serial is not None and self._serial.is_open

    async def send(self, payload: dict) -> bool:
        line = json.dumps(payload, separators=(",", ":")) + "\n"
        data = line.encode("utf-8")

        async with self._send_lock:
            if self.ble_connected and self._ble_client is not None:
                try:
                    chunk_size = 180
                    for i in range(0, len(data), chunk_size):
                        await self._ble_client.write_gatt_char(NUS_RX_UUID, data[i : i + chunk_size], response=False)
                        await asyncio.sleep(0.005)
                    return True
                except Exception as e:
                    log.warning("BLE write failed: %s", e)

            if self.usb_connected and self._serial is not None:
                try:
                    self._serial.write(data)
                    self._serial.flush()
                    return True
                except Exception as e:
                    log.warning("USB write failed: %s", e)
                    self._close_serial()
        return False

    async def run(self) -> None:
        tasks = []
        if not self._usb_only:
            tasks.append(asyncio.create_task(self._ble_loop()))
        if not self._ble_only:
            tasks.append(asyncio.create_task(self._serial_loop()))
        await asyncio.gather(*tasks)

    async def _dispatch_line(self, line: str, source: str = "") -> None:
        line = line.strip()
        if not line:
            return
        try:
            doc = json.loads(line)
            if not isinstance(doc, dict):
                return
            # Firmware broadcasts events on both links. Prefer BLE inbound too,
            # otherwise one tap can execute a macro or session action twice.
            if source == "usb" and self.ble_connected:
                return
            await self._on_message(doc)
        except json.JSONDecodeError:
            log.debug("Non-JSON line from CYD: %s", line)

    async def _ble_loop(self) -> None:
        while True:
            try:
                log.info("Scanning for BLE device '%s'...", TARGET_BLE_NAME)
                device = await BleakScanner.find_device_by_filter(
                    lambda d, ad: (d.name == TARGET_BLE_NAME) or (NUS_SERVICE_UUID.lower() in [u.lower() for u in (ad.service_uuids or [])]),
                    timeout=6.0,
                )
                if device is None:
                    await asyncio.sleep(2.0)
                    continue

                log.info("Connecting BLE to %s (%s)...", device.name, device.address)
                disconnected_evt = asyncio.Event()

                def on_disconnect(_client: BleakClient) -> None:
                    disconnected_evt.set()

                async with BleakClient(device, disconnected_callback=on_disconnect) as client:
                    self._ble_client = client
                    log.info("BLE connected!")

                    def on_notify(_sender: int, data: bytearray) -> None:
                        self._ble_buf += data.decode("utf-8", errors="ignore")
                        while "\n" in self._ble_buf:
                            line, self._ble_buf = self._ble_buf.split("\n", 1)
                            asyncio.get_running_loop().create_task(self._dispatch_line(line))

                    await client.start_notify(NUS_TX_UUID, on_notify)
                    await disconnected_evt.wait()
                    log.info("BLE disconnected.")
            except Exception as e:
                log.warning("BLE loop error: %s", e)
            finally:
                self._ble_client = None
                self._ble_buf = ""
            await asyncio.sleep(2.0)

    def _find_serial_port(self) -> Optional[str]:
        if self._serial_port_override:
            return self._serial_port_override
        ports = sorted(glob.glob("/dev/cu.usbserial-*") + glob.glob("/dev/cu.usbmodem*"))
        return ports[0] if ports else None

    def _close_serial(self) -> None:
        if self._serial is not None:
            try:
                self._serial.close()
            except Exception:
                pass
            self._serial = None
            self._serial_buf = ""

    async def _serial_loop(self) -> None:
        while True:
            if self._serial is None or not self._serial.is_open:
                port = self._find_serial_port()
                if port:
                    try:
                        self._serial = serial.Serial(port, 115200, timeout=0.05)
                        log.info("USB Serial connected on %s", port)
                    except Exception as e:
                        log.debug("USB Serial open failed (%s): %s", port, e)
                        self._serial = None
                        await asyncio.sleep(3.0)
                        continue
                else:
                    await asyncio.sleep(3.0)
                    continue

            try:
                waiting = self._serial.in_waiting
                if waiting > 0:
                    chunk = self._serial.read(waiting).decode("utf-8", errors="ignore")
                    self._serial_buf += chunk
                    while "\n" in self._serial_buf:
                        line, self._serial_buf = self._serial_buf.split("\n", 1)
                        await self._dispatch_line(line, source="usb")
                await asyncio.sleep(0.05)
            except Exception as e:
                log.warning("USB Serial read error: %s", e)
                self._close_serial()
                await asyncio.sleep(2.0)
