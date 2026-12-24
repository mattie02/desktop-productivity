#!/usr/bin/env python3
"""Convert the user's existing clips to 16 kHz, mono, signed little-endian PCM.

Run from anywhere; requires ffmpeg. No sounds are synthesized or extended.
"""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CLIPS = {
    "touch": "touch_heedback.mp3",
    "startup": "startup2sec.mp3",
    "timer_start": "foucus_start.mp3",
    "focus_end": "foucus1.mp3",
    "short_break_end": "foucus2.mp3",
    "long_break_end": "focus3.mp3",
    "spare_end": "focus4.mp3",
    "connected": "connection_established.mp3",
    "confirmation": "confirmation.mp3",
    "error": "error.mp3",
    "shutdown": "shutdown.mp3",
}

if __name__ == "__main__":
    for name, source in CLIPS.items():
        target = ROOT / "assets/audio" / f"{name}.pcm"
        # Preserve the existing click; remove its trailing silence and raise
        # its quiet level by 12 dB without clipping. Original remains untouched.
        filters = ["-af", "atrim=duration=0.085,volume=4"] if name == "touch" else []
        subprocess.run([
            "ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
            "-i", str(target.parent / "source" / source),
            *filters,
            "-map_metadata", "-1", "-ac", "1", "-ar", "16000",
            "-c:a", "pcm_s16le", "-f", "s16le", str(target),
        ], check=True)
        print(f"{name}: {target.stat().st_size // 2 / 16000:.3f}s")
