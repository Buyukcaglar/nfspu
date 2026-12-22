# NFSPU v1.0.1 — release notes (2026-12-22)

A fix release of the native port of **Need for Speed: Porsche Unleashed** (*Porsche 2000*) with
**Verok's unofficial patch v1.0.6**, for Windows, PlayStation 3 and PS Vita. Verok is the patch's original
author and owner. It installs over v1.0 and keeps the game files and saves.

The release files contain no game data and none of the patch's files: you need your own copy of the game
(a PC disc) and Verok's patch v1.0.6. The README of each file says how to make the game folder.

## Fixed

- **Pointer in races** ([#1](https://github.com/Buyukcaglar/nfspu/issues/1),
  [#3](https://github.com/Buyukcaglar/nfspu/issues/3)): the pointer moved across the screen with the
  steering. During a race the pad now leaves it alone; it still moves it in the pause menu and in replays.
- **Pointer in the pause menu:** it was drawn away from the mouse's real place, further off the higher the
  resolution. It is now where the mouse is.
- **"Couldn't load track" at the start** ([#4](https://github.com/Buyukcaglar/nfspu/issues/4)): this came
  from a game folder without `FE.TXT`, which the PS3 and PS Vita guides had left out of the files to
  copy. The port now starts without it, and the guides list it.
- **Logitech RS50** ([#2](https://github.com/Buyukcaglar/nfspu/issues/2), Windows): the wheel was taken for
  a plain joystick and its pedals were misread. It is now known as a wheel, with its accelerator and brake
  chosen directly.

## New

- **`wheel_own_spring`** in `USER\port.txt` (Windows): `0` lets the port work out the centring force instead
  of the wheel's driver, for wheels that do not centre in a race. Start with a low `wheel_force`. In a
  `port.txt` from v1.0, add the line yourself.

## Tested

The fixes were tested in races on Windows. The RS50 was only simulated, not tried for real. The PS3 and
PS Vita versions share the fixed code, but this version has not been run on the consoles.

## Files

| File | For |
|---|---|
| `NFSPU-v1.0.1-Windows-x64.zip` | Windows 10 or later, 64-bit, OpenGL 2.1 |
| `NFSPU-v1.0.1-PS3-NFSPU0001-nodata.pkg` (+ `README-PS3.txt`) | PS3 with CFW or HEN |
| `NFSPU-v1.0.1-PSVita-nodata.vpk` (+ `README-PSVita.txt`) | PS Vita or PS TV with HENkaku/Ensō |
| `SHA256SUMS.txt` | checksums of the files above |

Full list of features: [FEATURES.md](FEATURES.md).
