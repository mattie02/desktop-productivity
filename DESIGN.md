# Cassette console interface

The Mac companion and touchscreen share a cassette-futurism visual language:
warm printed legends, dark petrol instrument wells, amber readouts, teal links,
burnt-orange warnings, and keys with a clipped lower corner. The references are
translated into native drawing rather than embedded as image backgrounds.

The Mac uses a cream workspace and charcoal navigation rail. Claude and Codex
are labeled as channels A and B. A cassette transport shows the device's actual
remaining time, phase, paused/running status, completed cycles, and elapsed-phase
progress. Reel graphics are static; there is no decorative continuous animation.
Unknown/disconnected timer state displays dashes rather than a simulated timer.

The macro editor uses a two-column bank with explicit Save Changes. Run is
disabled while edits are unsaved, so a tile cannot silently execute an older
saved action. Connection controls and the activity log use the same panel style.
The app retains native text fields, menus, keyboard controls, and accessibility
labels rather than drawing the entire interface as a bitmap.

On the 320×240 device, large countdown digits and the existing touch targets take
priority over ornamental detail. Reels and segmented progress fit inside the
timer's existing update rectangles. All drawing remains buffered in PSRAM;
one-second ticks transfer only the completed timer regions. Device sleep and the
saved touch calibration remain available.

Firmware 1.1.0 adds `pomo_status` telemetry on timer changes and after a host
snapshot. The Mac consumes that state without running a second countdown. Token
figures retain the existing local-history estimates and are labeled accordingly;
the design adds no invented usage percentages or billing data.
