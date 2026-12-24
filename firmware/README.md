# Device firmware

For the connected Hosyond / LCDWIKI ES3C28P ESP32-S3 board:

```sh
pio run -e es3c28p
pio run -e es3c28p -t upload --upload-port /dev/cu.usbmodem14401
```

Stop Desktop Productivity's companion and any other serial client before
uploading. Start the companion again after the device reboots. USB uses 115200
baud; the app can also discover `CYD-Productivity` over Bluetooth.

Firmware 1.5.0 uses the manufacturer's IPS initialization, explicit HSPI pins,
and a 16 MB partition layout. It reads an existing `tape-touch` affine
calibration from NVS without modifying it. Without a saved calibration, it uses
the board's default landscape mapping. The ES8311 codec plays the supplied
device sounds; the amplifier switches off after a short idle period. The original ESP32
resistive-touch board uses the separate `cyd` target with audio disabled.

Drawing is composed in a framebuffer before transfer to the LCD. The S3 target
enables its 8 MB OPI PSRAM for a 16-bit framebuffer; an 8-bit fallback supports
smaller memory configurations. Countdown ticks update only the timer digits,
header timer, and progress bar. Periodic agent snapshots do not repaint the
Pomodoro page.

Protocol checks after opening USB:

- Send `{"type":"ping"}` followed by a newline; expect `hello` with firmware
  `1.5.0` and board `ES3C28P-S3`.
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

## Battery readout (ES3C28P)

The header shows an estimated `~NN%` with a battery icon. Tap it to open the
power panel with the measured voltage and sensing limitations. GPIO9 reads the
manufacturer's 200k/200k divider using calibrated ADC millivolts. The firmware
averages 32 samples, smooths valid measurements, and samples every ten seconds.
The percentage is an approximate single-cell LiPo voltage curve, not a fuel gauge;
load, charging voltage, and cell characteristics affect accuracy. Out-of-range
readings display `--%`. A plausible voltage does not prove a battery is present.

The plug glyph means a USB **host** was detected from USB frame traffic. It does
not confirm VBUS from a wall charger, battery presence, or active charging.
The TP4054 charger's CHRG status is not wired to an ESP32 GPIO in the
[manufacturer schematic](https://www.lcdwiki.com/res/ES3C28P/2.8inch_ESP32-S3_Display_Schematic.pdf).
The power panel therefore labels charging status unavailable. Genuine charge
detection would require additional hardware sensing; it is never inferred from
rising voltage, a serial connection, or the plug glyph.

The original `cyd` board has no configured battery sensor and does not show this
readout. To check the voltage curve on the host:

```sh
c++ -std=c++17 -Isrc tests/battery_curve_test.cpp -o /tmp/desktop-productivity-battery-test
/tmp/desktop-productivity-battery-test
```

## Host sleep and transport recovery

USB telemetry is sent only after valid host traffic and while a complete frame
fits in the TX buffer. S3 USB writes use a zero wait timeout; a paused reader
causes telemetry to be dropped rather than blocking touch or the timer. Partial
transmissions are newline-resynchronized before subsequent frames. A silent
host expires after 15 seconds. The device continues running independently and
accepts a fresh state push when the companion resumes.

BLE receive framing uses fixed buffers and a four-message FreeRTOS queue rather
than allocating strings or growing a vector inside an application critical
section. Work per loop is bounded to two BLE messages, 512 USB bytes, and four
USB lines. Oversized input is discarded through its newline. Partial BLE input
is cleared on disconnect; partial USB input expires after two idle seconds.
Advertising restarts from the main loop, outside the disconnect callback.

`{"type":"get_transport"}` returns loop-gap, uptime, reset-reason, heap, and
dropped-frame diagnostics for hardware checks. Framing regression checks run on
the host:

```sh
c++ -std=c++17 -Isrc tests/line_framer_test.cpp -o /tmp/desktop-productivity-framing-test
/tmp/desktop-productivity-framing-test
```

Hardware backpressure regression check (companion stopped; pyserial available):

```sh
../companion/.venv/bin/python tests/hardware_transport_test.py --port /dev/cu.usbmodem14401
```

The test runs a short timer under USB output pressure without reading host
responses for 22 seconds, checks bounded loop gaps and recovery without reset,
and verifies oversized/partial input recovery. It restores the initial timer
paused. An optional `--restore <snapshot.json>` can restore a timer captured
before a firmware update. This simulates a stalled reader; a real Mac sleep/wake
cycle still needs a manual hardware check.

## Device sounds (ES3C28P, firmware 1.2.0)

User-supplied clips provide touch feedback, a two-second startup/wake cue,
timer start/resume, and distinct natural completions: ending 1 for focus,
ending 2 for short break, ending 3 for long break. Ending 4 is reserved.
Reset, skip, and restore do not play completion alerts. Host connection,
error toasts, and sound-setting confirmation also use the supplied cues.

Tap the battery header to open **POWER / SOUND**. Use minus/plus for 10%
volume steps and Mute/Unmute. Defaults to 40%; volume and mute persist across
restarts. Touch feedback uses 75% of the selected volume. Firmware 1.2.2
shortens the supplied touch clip to its existing 85 ms click/tail and boosts
that quiet source (12 dB from firmware 1.2.3). Accepted page buttons, changed tabs (including Home
card navigation), power-panel open/close, and sleep cancellation trigger it;
blank space and inactive buttons stay silent. Start/resume, sound-setting
confirmation, and sleep retain their higher-priority dedicated cues.

Audio streams embedded 16 kHz mono PCM from flash through the ES8311 codec
and I2S (MCLK 4, BCLK 5, WS 7, data 8; active-low amplifier enable 1).
A dedicated bounded worker leaves touch, BLE, USB and the timer responsive.
Higher-priority alerts replace feedback; touches do not build up behind them.
Firmware 1.2.3 gives the analog amplifier 200 ms to settle before the first
cue after idle and keeps it enabled for 1.5 seconds after playback, so short
clicks are not lost while waking it. This wait occurs only on the audio worker;
the screen and timer continue immediately. It shuts down after that idle period,
or when muted or sleeping. Driver failures
disable audio safely. The original CYD target builds with audio disabled.

On confirmed sleep, firmware 1.2.1 plays the supplied one-second `shutdown.mp3`
before turning off the display and Bluetooth. It respects saved mute/volume.
The timer is saved paused first; playback has a 1.5-second deadline so audio
failure cannot prevent sleep. Canceling the sleep prompt plays no shutdown cue.

Originals, conversions and their mapping are documented in
[assets/audio/README.md](assets/audio/README.md). Rebuild assets with
`python3 scripts/prepare_audio.py` (ffmpeg required); normal firmware builds
use the checked-in PCM files and need no decoder or filesystem upload.

With the companion stopped, check the real device with:

```sh
../companion/.venv/bin/python tests/hardware_audio_test.py --port /dev/cu.usbmodem14101
```

This checks playback progress, all three natural timer completions, mute,
and main-loop responsiveness, and restores the original timer paused and
sound settings. Speaker sound quality and loudness require a listening check.

## Codex plan allowance (firmware 1.3.0)

The Home card shows reported **5H LEFT** and **WK LEFT**, with sample time.
Tap the card to see each window's reset time above the two most recent local
sessions. These are account allowance percentages, separate from token counts.
The companion needs an installed, signed-in Codex/ChatGPT client and refreshes
limits in the background once a minute through its official app-server.
Unavailable data shows a waiting/login state; stale data is labeled STALE.
After two minutes without companion updates, the device marks its cache stale.
Expired windows sent by the companion show `--` until a fresh account read.
No audio cues are played for routine allowance updates.

Firmware 1.4.0 adds the same plan card and reset-time view for Claude. Claude
data comes from local status-line reports or its saved `/usage` cache, not
from Codex's polling API. Stale source data is explicitly labeled even while
the companion connection is healthy. The device never derives allowance
percentages from session token estimates.

## Daily timer plans (firmware 1.5.0)

The Mac app's Timer plan page supplies focus duration, six repeating break
durations, daily target and auto-plan mode. Default sequence: 25/5, 25/5,
25/15, 25/5, 25/5, 25/30, then repeat. Eight hours includes all breaks and
shortens the last focus to 20 minutes. Pauses freeze the active-time budget;
skips move forward without crediting skipped time. Stop ends a day, Reset
restarts it, and Start after a finished/stopped day begins a new one.
Standalone mode pauses at natural boundaries. Configuration applies only
while paused and is persisted immediately; reconnection never overwrites it.

Completion overlays persist until Dismiss. Sounds play immediately and at
15, 30 and 45 seconds, stopping after one minute or dismissal. The next phase
continues behind the overlay. A newer completion replaces an older alert.
Mute and volume still apply. Sleep cancels reminders and restores paused.

Versioned timer2 checkpoints contain configuration and progress. They are
saved on phase changes, play/pause changes, settings, sleep, and every minute
of an automatic plan. A restart restores paused at the last checkpoint.
Legacy timer checkpoints remain readable. The host-independent timer engine
handles delayed ticks and millis wrap, and clamps the last phase to the exact
remaining daily budget.

```sh
c++ -std=c++17 -Isrc tests/timer_engine_test.cpp -o /tmp/daily-timer-test
/tmp/daily-timer-test
../companion/.venv/bin/python tests/hardware_daily_timer_test.py --port /dev/cu.usbmodem14101
```

The host simulation runs the entire eight-hour sequence instantly. The real
device test uses near-boundary snapshots to exercise transitions and a full
minute of sound reminders, then restores the saved user timer paused.
