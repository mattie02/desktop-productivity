<img src="assets/icon.svg" width="64" height="64" alt="">

# CYD Productivity

A modular, expandable productivity dashboard for the **ESP32 Cheap Yellow Display (`ESP32-2432S028R`, 2.8" 320x240)** paired with a **macOS Companion Daemon** over **BLE (Bluetooth Low Energy)** with automatic **USB Serial** fallback.

## Features

- **Device Sleep**: Hold BOOT for two seconds, release it, and confirm Sleep.
  The display and Bluetooth switch off; press BOOT to wake with the timer paused.

- **Home Dashboard**: Live overview of active Claude & Codex sessions, daily token counts, mini Pomodoro timer, and quick sync/macro shortcuts.
- **Claude & Codex Session Managers**: Tracks local CLI sessions (`~/.claude`, `~/.codex`), token usage, and active status, with one-tap **Go** (focus terminal), **Stop** (send `SIGINT`), **+New** (launch session), and **Sync**.
- **Pomodoro Timer**: Standalone or Mac-synced 25m Work / 5m Break / 15m Long Break timer with progress bar, completed counter, RGB LED alerts, and macOS desktop notifications.
- **Customizable Macro Pad**: 8 configurable buttons (2x4 grid) supporting shell commands, macOS hotkeys, app launching, URLs, and macOS Shortcuts.

## Quick Start

For the native Intel Mac app and DMG build, see [macos/README.md](macos/README.md).
The app bundles the companion runtime and provides a dashboard, macro editor,
connection settings, and menu bar controls.

### 1. Flash the ESP32 CYD Firmware
```bash
cd firmware
pio run -t upload
```

For the Hosyond / LCDWIKI **ES3C28P ESP32-S3** capacitive-touch board, select its
environment explicitly:

```bash
cd firmware
pio run -e es3c28p -t upload --upload-port /dev/cu.usbmodem14401
```

Close companion apps and serial monitors before uploading. The S3 firmware uses
the board's IPS initialization and reuses an existing `tape-touch` calibration
when available. A normal upload preserves the NVS partition. The speaker remains
muted; this firmware currently uses RGB alerts.

### 2. Run the Mac Companion
```bash
cd companion
uv sync
uv run python daemon.py
```
The companion automatically scans for `CYD-Productivity` over Bluetooth (BLE) and falls back to `/dev/cu.usbserial-*` if connected via USB.

Optional flags:
- `--ble-only` — connect over BLE only
- `--usb-only` — connect over USB Serial only
- `--port /dev/cu.usbserial-1430` — specify serial port

### 3. Customize Macro Buttons
On first run, the companion creates `~/.config/cyd-productivity/macros.json` from [macros.default.json](companion/macros.default.json). Edit it anytime — changes hot-reload to the CYD automatically!

Supported macro `type` values:
- `"shell"` — run any shell command or script
- `"hotkey"` — send keystroke (`"value": "4", "modifiers": ["command", "shift"]`)
- `"app"` — open/focus a macOS app (`"value": "Terminal"`)
- `"url"` — open a URL in default browser
- `"shortcut"` — run a macOS Shortcut by name

## Expanding with New Features

1. **Firmware**: Subclass `Page` in `firmware/src/pages/` and register it in `pages[]` in `firmware/src/main.cpp`.
2. **Mac Companion**: Subclass `Plugin` in `companion/plugins/`, implement `collect()` and `handle_action()`, and register it in `companion/daemon.py`.
3. **Protocol**: See [PROTOCOL.md](PROTOCOL.md) for the NDJSON message specification.
