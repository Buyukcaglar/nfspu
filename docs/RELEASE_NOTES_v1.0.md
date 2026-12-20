# NFSPU v1.0 — release notes (2026-12-20)

The first release of the native port of **Need for Speed: Porsche Unleashed** (*Porsche 2000*) with
**Verok's unofficial patch v1.0.6**, for Windows, PlayStation 3 and PS Vita. Verok is the patch's original
author and owner; the widescreen view, the renderer choice and the patch's fixes the port runs are Verok's
work.

The release files contain no game data and none of the patch's files. You need your own copy of the game
(a PC disc) and Verok's patch v1.0.6: copy the disc's `FEDATA` and `GAMEDATA` to a folder, unpack the
patch over them, and point the port at the folder (the README of each file says how).

## Files

| File | For |
|---|---|
| `NFSPU-v1.0-Windows-x64.zip` | Windows 10 or later, 64-bit, OpenGL 2.1 |
| `NFSPU-v1.0-PS3-NFSPU0001-nodata.pkg` (+ `README-PS3.txt`) | PS3 with CFW or HEN |
| `NFSPU-v1.0-PSVita-nodata.vpk` (+ `README-PSVita.txt`) | PS Vita or PS TV with HENkaku/Ensō |
| `SHA256SUMS.txt` | checksums of the files above |

## What is in it

- **Picture:** the race at the screen's own resolution on Windows (4K on a 4K screen), 1920x1080 on PS3
  and 960x544 on PS Vita, with Verok's widescreen view, the race display scaled to the screen, the game's
  best graphics settings, mipmaps, anisotropic filtering and anti-aliasing.
- **Controls:** controllers with analog steering and pedals out of the box, rumble from the race with a
  strength option, D-pad steering, binding in the game's Controllers menu. On Windows also the keyboard,
  the mouse in the menus, and steering wheels and joysticks with force feedback; on PS3 Logitech wheels
  on USB; on PS Vita the rear touch.
- **Network:** LAN races between PCs, PS3s and PS Vitas, which always run in the game's "positional"
  mode so that consoles and PCs race each other whatever the host picks; IP games between PCs.
- **Files:** saves apart from the game files, `USER/port.txt` options, a language option, the game
  folder remembered on Windows, and the program image made from the player's own copy of the patch and
  checked.
- **Discs:** every PC release: Porsche Unleashed (USA and its rereleases) and Porsche 2000 (Europe, its
  Alt pressing and its rerelease).

Frame rates in a race at the best settings: Windows full speed, PS3 about 25-35 fps, PS Vita about
20 fps.

Full list: [FEATURES.md](FEATURES.md).
