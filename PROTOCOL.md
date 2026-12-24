# CYD Productivity Protocol (v1)

Transport-agnostic **newline-delimited JSON (NDJSON)** over:
- **BLE GATT** (Device name: `CYD-Productivity`, Nordic UART Service `6E400001-B5A3-F393-E0A9-E50E24DCCA9E`, RX `...0002`, TX `...0003`)
- **USB Serial** (`115200` baud on `/dev/cu.usbserial-*`)

All messages are single-line UTF-8 JSON objects terminated by `\n`.

## Mac -> CYD (`type`)

### `state` (periodic or on-demand full/partial state push)
```json
{
  "type": "state",
  "time": "22:40",
  "claude": {
    "active": 1,
    "tokens_today": 142500,
    "sessions": [
      {"id": "edee0c58", "name": "mbase-tenant", "status": "active", "tokens": 84200, "pid": 12345}
    ]
  },
  "codex": {
    "active": 0,
    "tokens_today": 58400,
    "sessions": [
      {"id": "019a...", "name": "cyd-prod", "status": "idle", "tokens": 12300, "model": "gpt-5.4"}
    ]
  },
  "macros": [
    {"id": 0, "label": "Terminal", "color": "#3B82F6"},
    {"id": 1, "label": "New Claude", "color": "#D97706"}
  ]
}
```

### `toast` (transient alert banner + optional RGB flash)
```json
{"type": "toast", "title": "Claude", "body": "Session ready", "level": "info"}
```

### `pomo_sync` (optional Mac-initiated Pomodoro control)
```json
{"type": "pomo_sync", "cmd": "start|pause|reset|skip"}
```

Firmware 1.1.2 also accepts a maintenance-only `cmd:"restore"` with a `timer`
object containing `mode`, `total`, `remaining`, and `completed`. A snapshot is
validated and can only replace a paused timer; it always restores paused. The
installer/hardware tests use this to preserve a session through a firmware update.

### `ping` (firmware 1.0.1+)
```json
{"type":"ping"}
```
Requests a `hello` response to verify the attached firmware after opening USB.

## CYD -> Mac (`type`)

### `transport_status` (firmware 1.1.2+)
Send `{"type":"get_transport"}` for a diagnostic snapshot: `fw`, `uptime_ms`,
`max_loop_gap_ms`, `usb_tx_dropped`, `ble_tx_dropped`, `ble_rx_dropped`,
`oversized_frames`, `reset_reason`, `free_heap`, and `min_free_heap`.
Dropped telemetry under backpressure is expected; recovery uses the next full
state update rather than replaying a backlog. A silent host is considered
inactive after 15 seconds even if the physical Bluetooth link remains open.

### `battery_status` (firmware 1.1.1+)
Send `{"type":"get_battery"}` to request the latest sampled battery state.
```json
{"type":"battery_status","supported":true,"volts":4.02,"percent":78,"estimated":true,"charging":null,"usb_host_detected":true}
```
`percent` is null for an invalid reading. Voltage cannot establish battery
presence. Charging is null because the board's charger status is not connected
to a GPIO. USB host detection does not establish active charging or detect a
wall charger. Unsupported boards report `supported:false` and a null percentage.

### `state_ack` (firmware 1.0.1+)
Sent after the device accepts a `state` update. An open USB port alone does not
confirm protocol compatibility; this response confirms that an update was parsed.
```json
{"type":"state_ack","fw":"1.0.1","board":"ES3C28P-S3","claude_sessions":4,"codex_sessions":4,"macros":8}
```

### `hello` (sent on connect / startup)
```json
{"type": "hello", "fw": "1.0.0", "board": "ESP32-2432S028R"}
```

### `action` (user tapped a button on CYD)
```json
{"type": "action", "target": "claude|codex|macro|system", "cmd": "focus|stop|new|run|refresh", "id": "edee0c58"}
```

### `pomo_event` (Pomodoro state change on CYD)
```json
{"type": "pomo_event", "state": "work|break|paused|done", "remaining": 1500, "completed": 2}
```

### `pomo_status` (firmware 1.1.0+, authoritative timer telemetry)
Emitted when mode, running status, remaining time, duration, or completed count
changes, and after the device accepts a host state update. It is not a completion
notification and should not trigger desktop alerts.
```json
{"type":"pomo_status","mode":"work","running":true,"remaining":1499,"total":1500,"completed":0}
```
Mode is `work`, `short_break`, or `long_break`. The companion displays this state;
it does not run an independent countdown or overwrite it on reconnect.

### Audio controls and diagnostics (firmware 1.2.0+)

Host requests:
```json
{"type":"get_audio"}
{"type":"set_audio","volume":40,"muted":false}
{"type":"preview_audio","cue":"focus_end"}
```
Volume is clamped to 0–100 and persisted with mute. Preview does not change
the timer; muted/zero-volume audio remains silent. Cues: `touch`, `startup`,
`timer_start`, `focus_end`, `short_break_end`, `long_break_end`, `connected`,
`confirmation`, `error`, `shutdown` (1.2.1+). Previewing `shutdown` plays only
the clip; it does not request sleep. Natural endings refer to the phase that finished;
skipping/resetting/restoring a timer does not play an ending.

Response:
```json
{"type":"audio_status","supported":true,"volume":40,"muted":false,"played":4,"failures":0,"last_cue":"focus_end"}
```
`played` counts processed playback requests (including interrupted cues),
`failures` counts driver/init failures, and `last_cue` is the last started cue
or `none`. Preview is asynchronous; its immediate response can precede playback.
`supported` is false if the codec is missing, initialization/playback failed,
or the board has no configured audio hardware.
Firmware 1.2.3 adds `busy` (queued/active playback) and `amplifier_on`
(amplifier-enable GPIO level), to distinguish finished clips from interrupted
requests and check the amplifier's idle/warmup behavior. These diagnostics
cannot establish audible speaker output; that requires a listening check.

### Codex plan allowance (`state.codex.usage`, firmware 1.3.0+)

The companion reads `account/rateLimits/read` using the installed official
Codex app-server and its existing sign-in. Requests run in a background worker
once a minute. No tasks, credit purchases or resets are requested. No account
identifiers, credentials or credit details are forwarded to the display.

```json
{"available":true,"stale":false,"status":"live","as_of":1798090500,"as_of_label":"21:35","plan":"plus","primary":{"used_percent":24,"remaining_percent":76,"window_minutes":300,"resets_at":1798105252,"reset_label":"Dec 24 01:40"},"secondary":{"used_percent":41,"remaining_percent":59,"window_minutes":10080,"resets_at":1798339283,"reset_label":"Dec 26 18:41"}}
```

Percentages are **remaining**, computed from the reported used percentage,
and rounded down. Zero remaining is valid. Missing windows are null rather
than fabricated as full or empty. Before the first successful read,
`available:false` and `status:loading|unavailable` explain the absent values.
Failed refreshes or samples at least two minutes old are marked stale.
Once a reported reset timestamp passes, the companion sends null remaining
for that window until it obtains fresh limits; it never assumes a refill.
The device also marks cached allowance stale after two minutes without sync.

The device Home card shows the 300-minute and 10080-minute windows; its Codex
page shows their local reset times above recent sessions. Token estimates
remain a separate field and are not used to calculate allowance.
`state_ack` adds `plan_usage`, `plan_5h_left` and `plan_week_left` so a host can
verify that the device accepted the same allowance values.

### Claude plan allowance (`state.claude.usage`, firmware 1.4.0+)

Uses the same normalized `usage` structure as Codex, with optional
`source:claude_statusline|claude_cache`. Claude's documented status-line
`rate_limits.five_hour` / `seven_day` contain `used_percentage` and epoch
`resets_at`. Its saved `/usage` cache uses utilization and ISO reset times.
Both normalize to 300-minute and 10080-minute windows. Local account matching
rejects reports from a previous sign-in; no identifiers or credentials are
included in device payloads.

Claude updates when its own activity produces reports, rather than being
polled by this app. A status-line redraw with unchanged response metadata
does not make an old report fresh. The most recent valid account-matched
source wins, with the same stale and reset-expiry behavior as Codex.
`state_ack` adds `claude_plan_usage`, `claude_5h_left`, `claude_week_left`.

### Timer plans and persistent alerts (firmware 1.5.0)

Explicit configuration, accepted only while paused:
```json
{"type":"pomo_config","config":{"focus":1500,"breaks":[300,300,900,300,300,1800],"day_seconds":28800,"daily":true}}
```
All durations are whole-minute seconds: focus 60–10800; six breaks 60–7200
each; target 60–57600. The response `pomo_config_status` contains `accepted`,
optional `error`, and the actual device `config`. Successful application
resets the cycle/day paused and persists it. Ordinary state sync never applies
configuration. The Mac stores drafts separately from the device's active plan.

`pomo_sync` adds `stop`, `dismiss`, and read-only `get`. Stop ends the plan;
Reset starts its configuration afresh paused; Start after finishing/stopping
starts a new plan. Skip does not credit unworked time. Pause excludes time
from the daily target. Daily mode automatically advances and clamps the last
phase to the exact remaining target; standalone mode waits after each phase.

`pomo_status` retains existing fields and adds `config`, `elapsed` active-day
seconds, `phase` (0–11 within the repeated pattern), `finished`, `alert` (empty
or the completed phase's mode), `alert_day`, and `alert_age` (0–60 seconds).
Alerts remain visible until dismissed. Sounds repeat at 15/30/45 seconds after
the first play and stop at 60 seconds. Dismiss stops further reminders and an
active completion sound without altering the next timer. Maximum status size
remains below the transport's 512-byte output limit.

Maintenance restore accepts these extended snapshot fields, always paused;
legacy snapshots restore a standalone default configuration. No host restore
may replace a running timer. Versioned on-device checkpoints include both
configuration and progress and restore paused after reset/sleep.
