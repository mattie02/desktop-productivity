# Device sound assets

These are the user's supplied files from `tape - sounds`, with their original
filenames retained in `source/`. No new audio is synthesized. Run
`python3 firmware/scripts/prepare_audio.py` from the project root to regenerate
the raw signed 16-bit little-endian, 16 kHz mono PCM files using ffmpeg.
Playback duplicates mono into both I2S channels and applies the saved volume.
The touch conversion keeps the first 85 ms (the original click plus a short
silent tail), removes the remaining silence, and adds 12 dB to its quiet source.
Touch playback uses 75% of the selected volume; originals remain unchanged.

| Event | Supplied file |
| --- | --- |
| Touch | touch_heedback.mp3 (quieter than alerts) |
| Startup / wake | startup2sec.mp3 |
| Timer start / resume (all phases) | foucus_start.mp3 |
| Focus completes | foucus1.mp3 |
| Short break completes | foucus2.mp3 |
| Long break completes | focus3.mp3 |
| Host link connects | connection_established.mp3 |
| Sound setting confirmation | confirmation.mp3 |
| Error toast | error.mp3 |
| Confirmed device sleep | shutdown.mp3 |

`focus4.mp3` is reserved as the spare ending. `Startup.mp3` (the longer startup)
is retained for later use. Spare-ending PCM is generated
but not linked into the firmware. Reset, skip, restore, and ordinary timer
telemetry do not play completion sounds. Break ending sounds correspond to
the phase that **finished**, before the timer advances to the next phase.
