# Device firmware

For the connected Hosyond / LCDWIKI ES3C28P ESP32-S3 board:

```sh
pio run -e es3c28p
pio run -e es3c28p -t upload --upload-port /dev/cu.usbmodem14401
```

Stop Desktop Productivity's companion and any other serial client before
uploading. Start the companion again after the device reboots. USB uses 115200
baud; the app can also discover `CYD-Productivity` over Bluetooth.

Firmware 1.1.0 uses the manufacturer's IPS initialization, explicit HSPI pins,
and a 16 MB partition layout. It reads an existing `tape-touch` affine
calibration from NVS without modifying it. Without a saved calibration, it uses
the board's default landscape mapping. The existing speaker amplifier stays
muted. The original ESP32 resistive-touch board uses the separate `cyd` target.

Drawing is composed in a framebuffer before transfer to the LCD. The S3 target
enables its 8 MB OPI PSRAM for a 16-bit framebuffer; an 8-bit fallback supports
smaller memory configurations. Countdown ticks update only the timer digits,
header timer, and progress bar. Periodic agent snapshots do not repaint the
Pomodoro page.

Protocol checks after opening USB:

- Send `{"type":"ping"}` followed by a newline; expect `hello` with firmware
  `1.1.0` and board `ES3C28P-S3`.
- Send a dashboard `state` update; expect `state_ack` with the accepted session
  and macro counts. This proves application communication beyond opening a port.

The pre-update TAPE flash backup is stored locally at
`.backups/tape-before-desktop-productivity.bin` and excluded from Git because it
contains device configuration. It is a full 16 MB image, including the old
firmware and settings. To restore it, stop the companion and write that image
at flash offset `0` with Espressif's `esptool` for `esp32s3`, then reset the board.
Do not use a full-chip erase when preserving the saved calibration.

## Sleep and wake

Hold the device's BOOT button for two seconds to open the sleep confirmation.
Release BOOT, then tap Sleep. Tap Cancel to return to the current page. A held
touch cannot accidentally confirm the prompt; confirmation requires a fresh tap.
Sleep cannot be requested remotely by the companion.

The device saves the timer to an atomic NVS checkpoint, pauses it, stops BLE,
switches the LCD/backlight off, mutes the speaker amplifier, and holds touch in
reset before entering ESP32 deep sleep. A failed save or wake-source setup
keeps the device awake. GPIO hold states keep those outputs off during sleep.
Press and release BOOT to wake; the last sleep checkpoint restores paused.
The wake press must be released before a new long press is recognized.

This is deep sleep rather than a battery disconnect. The charger and other
board components can still draw current, and USB can continue supplying power.
Actual sleep current and battery life have not been measured. Full electrical
power-off requires a physical power switch.
