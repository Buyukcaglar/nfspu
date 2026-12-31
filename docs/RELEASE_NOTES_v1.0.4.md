# NFSPU v1.0.4 — release notes (2026-12-31)

A new version of the native port of **Need for Speed: Porsche Unleashed** (*Porsche 2000*) with
**Verok's unofficial patch v1.0.6**, for Windows, PlayStation 3 and PS Vita. Verok is the patch's original
author and owner. It installs over the earlier versions and keeps the game files and saves.

The release files contain no game data and none of the patch's files: you need your own copy of the game
(a PC disc) and Verok's patch v1.0.6. The README of each file says how to make the game folder.

## New

- **4:3 picture** ([#8](https://github.com/Buyukcaglar/nfspu/issues/8), PS3): options > graphics > settings > screen size chooses 16:9 or 4:3, without
  stretching. Not tried on a real 4:3 TV yet.
- **H-pattern shifters** ([#11](https://github.com/Buyukcaglar/nfspu/issues/11), Windows): found by itself on a Logitech G29 or G923 (PlayStation version);
  for others, `wheel_gears` in `USER\port.txt` lists the shifter's buttons. The lever left between gears for a
  second is neutral.
- **Rev lights** ([#11](https://github.com/Buyukcaglar/nfspu/issues/11), Windows) on a Logitech G27, G29 or G923 (PlayStation version). `wheel_lights = 0`
  leaves them off.

## Fixed

- **Stripes and dark wedges on the road at night** ([#10](https://github.com/Buyukcaglar/nfspu/issues/10), all platforms) with projected headlights.
- **Film sound** ([#10](https://github.com/Buyukcaglar/nfspu/issues/10), all platforms): it has more reserve when the system is busy or slow. We could not
  reproduce the reported stutter itself.
- **Force feedback** ([#7](https://github.com/Buyukcaglar/nfspu/issues/7), wheels on Windows and PS3): road effects have half their strength and road grip twice
  as much, so the first no longer drowns the other forces. Vibrations play in whole cycles.
- **Firewall question at every start** (Windows): it now comes only when a network game is hosted or searched.
- `wheel_rotation` (Windows) also works for wheels that Windows lists as joysticks.
- PS3: menu pages open two to three times as fast. PS Vita: the small map in the race shows the road.

## Tested

On Windows, a PS3 and a PS Vita. The wheel changes were tested with a simulated wheel, not with a real one.

## Files

| File | For |
|---|---|
| `NFSPU-v1.0.4-Windows-x64.zip` | Windows 10 or later, 64-bit, OpenGL 2.1 |
| `NFSPU-v1.0.4-PS3-NFSPU0001-nodata.pkg` (+ `README-PS3.txt`) | PS3 with CFW or HEN |
| `NFSPU-v1.0.4-PSVita-nodata.vpk` (+ `README-PSVita.txt`) | PS Vita or PS TV with HENkaku/Ensō |
| `SHA256SUMS.txt` | checksums of the files above |

Full list of features: [FEATURES.md](FEATURES.md).
