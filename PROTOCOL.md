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

### `ping` (firmware 1.0.1+)
```json
{"type":"ping"}
```
Requests a `hello` response to verify the attached firmware after opening USB.

## CYD -> Mac (`type`)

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
