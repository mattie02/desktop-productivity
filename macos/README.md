# Native Intel Mac companion

Desktop Productivity is a SwiftUI app with a menu bar controller and a bundled
Python companion. It uses the existing firmware and protocol. End users do not
need Python, uv, PlatformIO, or a terminal to run the app.

The app includes session summaries and actions, an eight-button macro editor,
device Pomodoro controls, connection preferences, and recent activity. Closing
the window leaves it running in the menu bar; quitting stops the backend.

Version 0.5.0 adds **Timer plan**: 25/5, 30/5 and 60/20 presets, editable focus
and six break durations, daily target, a full schedule preview, and separate
Save/Apply controls. Defaults to the requested 25/5/25/5/25/15/25/5/25/5/25/30
pattern repeated to eight hours. The final focus is 20 minutes; the day has
14 focus sessions and 27 phases. Breaks count toward the target; pauses do not.
Skip advances without crediting unworked time. Apply requires a paused timer
and resets it; ordinary reconnects never replace the device's active plan.
Local drafts save to `~/.config/cyd-productivity/timer.json`.

Firmware 1.5.0 runs the configured plan independently of the Mac, automatically
advancing phases. Stop ends the plan; Start after finishing/stopping begins a
new one. Reset restarts the configured cycle/day. The device's alert remains
until dismissed; its supplied sound plays immediately and at 15/30/45 seconds,
then stops after one minute. Dismissing also stops an in-progress completion
cue. The next phase runs behind the alert. Dismiss is available on device and
in the app. Standalone mode waits for Start at each natural phase boundary.

Version 0.4.0 added the matching Claude Code allowance card. It reads Claude's
documented status-line rate_limits fields and its saved `/usage` report.
No Claude credentials, keychain items, model requests or direct account API
requests are involved. New Claude activity updates the meter; cached reports
are marked stale after two minutes, and expired windows await new reports.

To connect the status-line collector, the bundled helper supports
`--install-claude-statusline`. It backs up `~/.claude/settings.json`, preserves
other settings, and refuses to replace an existing custom status line. The
collector stores only allowance windows, a sample timestamp and an account
identifier for local account matching in
`~/.config/cyd-productivity/claude-usage.json`; identifiers are not sent to the
device. Run `/usage` in Claude Code to refresh its saved report. Use Claude
normally for subsequent status-line reports. If the app is moved, rerun the
installer from the helper in its new location to update the command path.

Version 0.3.0 added reported Codex plan allowance remaining and reset times.
The account reader uses the installed official Codex app-server with its
existing sign-in, refreshing once a minute on a background worker. It invokes
only initialize/initialized and account/rateLimits/read. No tasks, logins,
credit purchases or resets are started. No credentials are read by this app.
Keep Codex or ChatGPT installed and signed in. API-key-only or unavailable
account limits show an unavailable state. Failed refreshes mark the last
sample stale; expired windows await fresh data instead of assuming a refill.
Firmware 1.3.0 adds the corresponding device UI.

Version 0.2.0 introduced the shared cassette-console design, a two-column macro
bank, and a live device-driven timer transport. Its live timer requires firmware
1.1.0 or later; older firmware displays an awaiting-sync state. See
[the design notes](../DESIGN.md).

## Build

On an Intel Mac with Apple's Command Line Tools and uv installed:

```bash
macos/scripts/build.sh
```

Outputs:

- `dist/Desktop Productivity.app`
- `dist/Desktop-Productivity-0.5.0-Intel.dmg`

The script creates a separate build environment, installs pinned packaging
dependencies, bundles Python and the daemon with PyInstaller, compiles SwiftUI
for `x86_64`, ad-hoc signs the app, and creates/verifies a compressed DMG with an
Applications shortcut. `macos/.build/build.log` can be used for redirected logs.
The SwiftUI deployment target is macOS 13. The build is verified on macOS 26
Intel; dependency compatibility on older macOS versions is not yet verified.

## Development

`Sources/AppModel.swift` manages the child process and consumes newline-delimited
JSON from `companion/desktop_bridge.py`. The bridge accepts actions, refreshes,
and device timer commands on stdin; it emits dashboard snapshots, errors, and
device events on stdout. Diagnostics go to stderr. It continues collecting local
session data while the display is disconnected and exits when its parent closes
stdin. The existing command-line daemon remains available.

The desktop app shares `~/.config/cyd-productivity/macros.json` with the CLI.
Connection mode, USB port, and start-on-open preferences use UserDefaults.
The app does not register a login item. Session detection and token accounting
retain the original daemon's limitations; token figures are estimates.

Tests:

```bash
cd companion
.venv/bin/python -m unittest discover -s tests -v
```

After packaging, the following checks bundled imports and default data without
accessing Bluetooth or the user's session files:

```bash
"dist/Desktop Productivity.app/Contents/MacOS/cyd-daemon" --self-test
```

Launch the app with `--smoke-test` to inspect the UI without automatically
starting the backend. Bluetooth, Automation, and Accessibility prompts must be
approved by the user when exercising their respective features.

## Distribution

The generated DMG is a development build. Ad-hoc signing verifies local bundle
integrity but does not provide a trusted publisher identity. Release distribution
requires an Apple Developer ID, hardened-runtime entitlements for the bundled
runtime, signing nested code and the app, notarization, and stapling. Those
credentials are not included in this repository. Test Bluetooth, USB, Terminal
actions, and macro hotkeys on the target hardware before a public release.
