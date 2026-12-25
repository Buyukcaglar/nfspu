# NFSPU v1.0.3 — release notes (2026-12-25)

A fix release of the native port of **Need for Speed: Porsche Unleashed** (*Porsche 2000*) with
**Verok's unofficial patch v1.0.6**, for Windows, PlayStation 3 and PS Vita. Verok is the patch's original
author and owner. It installs over the earlier versions and keeps the game files and saves.

The release files contain no game data and none of the patch's files: you need your own copy of the game
(a PC disc) and Verok's patch v1.0.6. The README of each file says how to make the game folder.

## Fixed

- **Wheel or controller missing after a race** ([#7](https://github.com/Buyukcaglar/nfspu/issues/7), all platforms):
  after a race the wheel or controller was gone from the list in the Controllers menu, and on Windows
  "Keyboard" was selected instead. It now stays in the list, with its controls.
- **Clicks lost in the menus** ([#7](https://github.com/Buyukcaglar/nfspu/issues/7), Windows): some mouse clicks did nothing, so
  changing a control could take several clicks.

## Changed

- **Force feedback in a crash** ([#7](https://github.com/Buyukcaglar/nfspu/issues/7), wheels on Windows and PS3): a hit from the side now
  pushes the wheel to one side, as the game asks. Before, it was a short vibration.
- The log file now shows the game's force feedback levels and, on Windows, any force the wheel refuses.

## Known

- **Windows:** on a Logitech G923, the road grip and engine forces were reported missing
  ([#7](https://github.com/Buyukcaglar/nfspu/issues/7)). The cause is not found yet. The game's force feedback page starts at 50% for
  the total strength and for each force, so a quarter arrives: higher levels there make them stronger.
- **PS3:** opening some menu pages (options, controllers) can stop the picture for up to about 2 seconds.
- **PS Vita:** the small map in the race shows the car but not the road, as in the earlier versions.

## Tested

On Windows (with a simulated wheel), a PS3 and a PS Vita: the Controllers menu after a race. On both
consoles also two races in a row. The changed force feedback was not tried on a real wheel.

## Files

| File | For |
|---|---|
| `NFSPU-v1.0.3-Windows-x64.zip` | Windows 10 or later, 64-bit, OpenGL 2.1 |
| `NFSPU-v1.0.3-PS3-NFSPU0001-nodata.pkg` (+ `README-PS3.txt`) | PS3 with CFW or HEN |
| `NFSPU-v1.0.3-PSVita-nodata.vpk` (+ `README-PSVita.txt`) | PS Vita or PS TV with HENkaku/Ensō |
| `SHA256SUMS.txt` | checksums of the files above |

Full list of features: [FEATURES.md](FEATURES.md).
