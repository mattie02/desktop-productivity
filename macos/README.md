# Native Intel Mac companion

Desktop Productivity is a SwiftUI app with a menu bar controller and a bundled
Python companion. It uses the existing firmware and protocol. End users do not
need Python, uv, PlatformIO, or a terminal to run the app.

The app includes session summaries and actions, an eight-button macro editor,
device Pomodoro controls, connection preferences, and recent activity. Closing
the window leaves it running in the menu bar; quitting stops the backend.

Version 0.2.0 introduces the shared cassette-console design, a two-column macro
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
- `dist/Desktop-Productivity-0.2.0-Intel.dmg`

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
