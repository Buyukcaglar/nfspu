# NFSPU v1.0.2 — release notes (2026-12-25)

A faster PS3 version and fixes of the native port of **Need for Speed: Porsche Unleashed** (*Porsche 2000*) with
**Verok's unofficial patch v1.0.6**, for Windows, PlayStation 3 and PS Vita. Verok is the patch's original
author and owner. It installs over the earlier versions and keeps the game files and saves.

The release files contain no game data and none of the patch's files: you need your own copy of the game
(a PC disc) and Verok's patch v1.0.6. The README of each file says how to make the game folder.

## Faster on the PS3

Races run at about 56-59 fps at 1920x1080, from about 25-35 in v1.0.1, with the same picture. The bumper
view is the fastest, the outside views the slowest. If the controls feel slow, `fliplate = 0` in
`USER/port.txt` shows each picture a little sooner, with a less even frame rate.

## Fixed

- **Typing on the consoles** ([#5](https://github.com/Buyukcaglar/nfspu/issues/5)): the system keyboard now opens for the game's text fields, such as
  the player name.
- **Changing the controls on the consoles** ([#5](https://github.com/Buyukcaglar/nfspu/issues/5)): when the Controllers menu waits for a new control,
  it now takes the controller's buttons, triggers and sticks. Before, cross was ignored and the next input
  could land on another control.
- **L2 and R2 on the PS3** ([#5](https://github.com/Buyukcaglar/nfspu/issues/5)): they now also work on controllers that do not report how far they
  are pressed.
- **Logitech RS50** ([#2](https://github.com/Buyukcaglar/nfspu/issues/2), Windows): recognised under all its USB ids and by name. If its pedals were
  mapped by hand before, set them again in the Controllers menu. In `USER\port.txt`, `wheel_gas` and the
  other axis options also accept "axis 3".

## Known

- **PS3:** opening some menu pages (options, controllers) can stop the picture for up to about 2 seconds.
- **PS Vita:** the small map in the race shows the car but not the road, as in the earlier versions.
- **Windows:** the reports about the Logitech G923 ([#7](https://github.com/Buyukcaglar/nfspu/issues/7)) are open:
  they are not fixed in this version.

## Tested

This version was run on Windows, a PS3 and a PS Vita. On both consoles: typing a name with the system
keyboard, changing four controls, and a race. On Windows: a race. Not tried on real hardware: the Logitech
RS50 (only simulated) and a PS3 controller that does not report how far L2 and R2 are pressed. The keyboard
for a saved replay's name was not tried.

## Files

| File | For |
|---|---|
| `NFSPU-v1.0.2-Windows-x64.zip` | Windows 10 or later, 64-bit, OpenGL 2.1 |
| `NFSPU-v1.0.2-PS3-NFSPU0001-nodata.pkg` (+ `README-PS3.txt`) | PS3 with CFW or HEN |
| `NFSPU-v1.0.2-PSVita-nodata.vpk` (+ `README-PSVita.txt`) | PS Vita or PS TV with HENkaku/Ensō |
| `SHA256SUMS.txt` | checksums of the files above |

Full list of features: [FEATURES.md](FEATURES.md).
