#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="$ROOT/macos/.build"
DIST="$ROOT/dist"
APP="$DIST/Desktop Productivity.app"
VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$ROOT/macos/Info.plist")"
DMG="$DIST/Desktop-Productivity-$VERSION-Intel.dmg"
cd "$ROOT"

if [[ "$(uname -m)" != "x86_64" ]]; then
    echo "Build with an Intel Python and Intel tools (on Apple Silicon, use an x86_64 Rosetta shell)." >&2
    exit 1
fi
mkdir -p "$BUILD" "$DIST"
if [[ ! -x "$BUILD/python/bin/python" ]]; then
    uv venv "$BUILD/python" --python 3.11
fi
uv pip install --python "$BUILD/python/bin/python" -r macos/requirements-build.txt

swiftc -swift-version 5 -module-cache-path "$BUILD/ModuleCache" \
    macos/scripts/make-icon.swift -o "$BUILD/make-icon" -framework AppKit
"$BUILD/make-icon" "$BUILD/AppIcon.iconset"
iconutil -c icns "$BUILD/AppIcon.iconset" -o "$BUILD/AppIcon.icns"

export PYINSTALLER_CONFIG_DIR="$BUILD/pyinstaller-cache"
"$BUILD/python/bin/python" -m PyInstaller --noconfirm \
    --distpath "$DIST" --workpath "$BUILD/pyinstaller" macos/companion.spec

swiftc -O -swift-version 5 -parse-as-library -target x86_64-apple-macos13.0 \
    -module-cache-path "$BUILD/ModuleCache" macos/Sources/*.swift \
    -o "$APP/Contents/MacOS/DesktopProductivity" -framework SwiftUI -framework AppKit
# The native executable owns app launch; the Python executable remains a child helper.
cp macos/Info.plist "$APP/Contents/Info.plist"
cp "$BUILD/AppIcon.icns" "$APP/Contents/Resources/AppIcon.icns"
codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"
"$APP/Contents/MacOS/cyd-daemon" --self-test

STAGING="$(mktemp -d "$BUILD/dmg.XXXXXX")"
trap 'rm -rf "$STAGING"' EXIT
ditto "$APP" "$STAGING/Desktop Productivity.app"
ln -s /Applications "$STAGING/Applications"
cp macos/INSTALL.txt "$STAGING/Read Me.txt"
hdiutil create -volname "Desktop Productivity" -srcfolder "$STAGING" \
    -ov -format UDZO "$DMG"
hdiutil verify "$DMG"
echo "Built: $DMG"
