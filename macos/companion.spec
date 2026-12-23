# Build a proper macOS bundle with PyInstaller's library/resource layout.
# The build script adds the native SwiftUI executable as the app entry point.
from pathlib import Path
import plistlib

root = Path(SPECPATH).parent
with (root / "macos/Info.plist").open("rb") as stream:
    info = plistlib.load(stream)

analysis = Analysis(
    [str(root / "companion/desktop_bridge.py")],
    pathex=[str(root / "companion")],
    datas=[(str(root / "companion/macros.default.json"), ".")],
    hiddenimports=["bleak.backends.corebluetooth"],
)
archive = PYZ(analysis.pure)
executable = EXE(
    archive, analysis.scripts, [], exclude_binaries=True,
    name="cyd-daemon", console=True, target_arch="x86_64",
)
collection = COLLECT(executable, analysis.binaries, analysis.datas, name="backend")
app = BUNDLE(
    collection, name="Desktop Productivity.app",
    icon=str(root / "macos/.build/AppIcon.icns"),
    bundle_identifier=info["CFBundleIdentifier"], info_plist=info,
)
