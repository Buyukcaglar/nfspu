# Need for Speed: Porsche Unleashed — native port for Windows, PlayStation 3 and PS Vita

A native port of **Need for Speed: Porsche Unleashed** (2000, *Porsche 2000* in Europe) with
**Verok's unofficial patch v1.0.6**, for **Windows**, **PlayStation 3** and **PS Vita**. The game
program, as Verok's patch makes it, is translated to C by this project's own static recompiler and
runs natively with its own renderer, sound and controls. There is no emulator and no Windows
compatibility layer.

**The downloads contain no game data. You need your own copy of the game** (a PC disc) and
**Verok's patch v1.0.6** (`nfs5verok106.zip`).

**Verok's patch** is the work of **Verok**, its original author and owner: the port's widescreen, its
renderer choice and the patch's fixes are Verok's. See [NOTICE.md](NOTICE.md).

| Windows (1920x1080) | PlayStation 3 (1920x1080, 4x anti-aliasing) | PS Vita (960x544) |
|---|---|---|
| ![Windows](screenshots/nfspu-windows-2.jpg) | ![PS3](screenshots/nfspu-ps3.jpg) | ![PS Vita](screenshots/nfspu-psvita.png) |

Frames the port saved during races.

## Versions

- **v1.0.6**, 2027-01-02: changes on the display options page reach the race (#13); adjustable picture size on PS3 for
  TVs that hide the edges (#12).
  [Release](https://github.com/Buyukcaglar/nfspu/releases/tag/v1.0.6),
  [notes](docs/RELEASE_NOTES_v1.0.6.md).
- **v1.0.5**, 2027-01-01: wheel fixes on Windows: forces and pedals of PXN wheels and others that Windows lists as joysticks.
  [Release](https://github.com/Buyukcaglar/nfspu/releases/tag/v1.0.5),
  [notes](docs/RELEASE_NOTES_v1.0.5.md).
- **v1.0.4**, 2026-12-31: a 4:3 picture on PS3 (#8), night races without stripes on the road (#10), H-shifters
  and rev lights on Windows (#11), rebalanced force feedback (#7).
  [Release](https://github.com/Buyukcaglar/nfspu/releases/tag/v1.0.4),
  [notes](docs/RELEASE_NOTES_v1.0.4.md).
- **v1.0.3**, 2026-12-25: a wheel or controller stays in the Controllers menu after a race, no lost clicks in
  the menus on Windows.
  [Release](https://github.com/Buyukcaglar/nfspu/releases/tag/v1.0.3),
  [notes](docs/RELEASE_NOTES_v1.0.3.md).
- **v1.0.2**, 2026-12-25: PS3 races at about 56-59 fps (from 25-35), the consoles' system keyboard for player
  names, controller buttons bind in the Controllers menu, Logitech RS50 pedals again.
  [Release](https://github.com/Buyukcaglar/nfspu/releases/tag/v1.0.2),
  [notes](docs/RELEASE_NOTES_v1.0.2.md).
- **v1.0.1**, 2026-12-22: the pointer no longer follows the steering in a race, the PS3 and PS Vita start
  without `FE.TXT`, Logitech RS50 pedals.
  [Release](https://github.com/Buyukcaglar/nfspu/releases/tag/v1.0.1),
  [notes](docs/RELEASE_NOTES_v1.0.1.md).
- **v1.0**, 2026-12-20: the first release, for Windows, PS3 and PS Vita.
  [Release](https://github.com/Buyukcaglar/nfspu/releases/tag/v1.0),
  [notes](docs/RELEASE_NOTES_v1.0.md).

## What it does

- **Native screen sizes and widescreen:**
  - The race runs at the screen's own resolution on Windows (4K on a 4K screen; option `resolution`),
    1920x1080 on PS3 and 960x544 on PS Vita.
  - Verok's widescreen view; the race display (gauges, map, lists) scaled to the screen (`hud_size`).
- **Graphics:** the game's best settings from the start (car detail, chrome, effects, sky, lens flare,
  view distance at their highest), mipmaps, anisotropic filtering and anti-aliasing.
- **Controllers:** analog steering, gas and brake, with rumble from the race (impacts, slides) and a
  strength option.
  - Windows: any controller SDL knows, the keyboard, and steering wheels and other joysticks with force
    feedback. The mouse works in the menus.
  - PS3: the DUALSHOCK 3 with pressure-sensitive L2/R2, and Logitech steering wheels on USB with force
    feedback.
  - PS Vita: the built-in controls with the rear touch.
  - The game's Controllers menu binds any button, trigger, stick or wheel axis.
- **Network play across all three:** LAN races between PCs, PS3s and PS Vitas, with nothing to set up
  (a race with a console always runs in the game's "positional" mode, whatever the host picked); IP
  games between PCs.
- **Saves:** players, the career, records and replays are kept apart from the game files.
- **Releases:** game data from every PC disc release works: Porsche Unleashed (USA and its rereleases)
  and Porsche 2000 (Europe, its Alt pressing and its rerelease).

Full list: [docs/FEATURES.md](docs/FEATURES.md).

| | Windows | PlayStation 3 | PS Vita |
|---|---|---|---|
| Resolution | the screen's own (any) | 1920x1080 | 960x544 |
| Frame rate in a race | full speed | about 56-59 fps | about 20 fps |
| Needs | Windows 10 or later (64-bit), OpenGL 2.1 | homebrew-enabled firmware (CFW or HEN) | HENkaku/Ensō and VitaShell |

## Install

Each release file comes with a short guide:

| Platform | File | Guide |
|---|---|---|
| Windows | `NFSPU-v1.0.6-Windows-x64.zip` | `README.txt` inside |
| PS3 | `NFSPU-v1.0.6-PS3-NFSPU0001-nodata.pkg` | `README-PS3.txt` |
| PS Vita | `NFSPU-v1.0.6-PSVita-nodata.vpk` | `README-PSVita.txt` |

Every platform needs a **game folder**: the game's data with Verok's patch v1.0.6 unpacked over it.

1. Copy the folders `FEDATA` and `GAMEDATA` (and the file `FE.TXT`) from your game disc into a new
   folder, for example `C:\Games\Porsche`.
2. Unpack Verok's `nfs5verok106.zip` into that folder, replacing files. The folder then holds
   `nfs5.exe`, `nfs5.dll`, `nfs5.ini`, `fedata` and `gamedata`.
3. Point the port at it:
   - **Windows:** drag the folder onto `nfspu.exe` once (it is remembered), or unpack the release's
     `NFSPU` folder into the game folder and double-click `nfspu.exe` there.
   - **PS3:** copy `nfs5.exe`, `nfs5.dll`, `nfs5.ini`, `fe.txt`, `fedata` and `gamedata` to
     `/dev_hdd0/game/NFSPU0001/USRDIR/GAME/`.
   - **PS Vita:** copy the same six to `ux0:data/NFSPU/GAME/`.

The port checks that `nfs5.exe` and `nfs5.dll` are those of Verok's patch v1.0.6, and says so when they
are not.

## Controls

| Action | PS3 (Windows controller) | PS Vita |
|---|---|---|
| Steer | left stick or D-pad left/right | left stick or D-pad left/right |
| Gas / brake | R2 / L2 (analog) | R / square |
| Hand brake | cross (A) | rear touch, right half |
| Shift up / down | triangle (Y) / square (X) | triangle / cross |
| Camera | circle (B) | circle |
| Horn / reset car | L1 / R1 | rear touch, left half / L |
| Lights | D-pad up | D-pad up |
| Look behind / look left or right | Select (Back) / right stick | Select |
| Pause | Start | Start |

The game's Controllers menu changes all of these. On Windows the game's own keyboard controls work as
well. Alt+Enter switches full screen.

## Play through a launcher (Windows)

- **[RecompLauncher](https://recomplauncher.com):** the release zip carries `recomplauncher.json`. The
  launcher asks for your game folder (the one with `nfs5.exe`, `nfs5.dll`, `fedata` and `gamedata`) and
  starts the port with it.
- **[recomp-launcher](https://github.com/sp00nznet/recomp-launcher):** `launcher/launcher.json` and
  `launcher/setup.ps1`. The setup checks the game folder, downloads the newest Windows release from this
  repository (checked against GitHub's SHA-256) into `play\`, and writes
  `Need for Speed Porsche Unleashed (recomp).cmd`, which starts it. By hand, from the repository's root:
  `powershell -NoProfile -ExecutionPolicy Bypass -File launcher\setup.ps1 -Game "C:\Games\Porsche"`.

## Build it yourself

[docs/BUILDING.md](docs/BUILDING.md) covers it: the recompiler, the Windows build and the PS3 and PS Vita
packages.

## How it works

- **The program:** Verok's `nfs5.exe` and `nfs5.dll` are combined into one image (`tools/bake_patch.py`):
  the changes `nfs5.dll` makes to the game when it loads are applied ahead of time, by emulating it.
- **Recompiler:** `tools/lifter` reads that image and writes C, one function per x86 function, with
  every guest memory access byte-order neutral, so the same code runs on the big-endian PS3.
- **Runtime:** `src/runtime` stands in for the Windows functions the game calls (files, threads,
  timers, DirectInput, DirectSound, Winsock).
- **Native modules:** `src/thrash` and `src/sound` replace the game's renderer driver and sound.
- **Platform layers:** `src/platform` holds the OpenGL (Windows), RSX (PS3) and GXM (PS Vita) renderers,
  plus each system's audio, input and network.
- **Players' copies:** at start-up the port makes the program image from the player's own `nfs5.exe`
  and `nfs5.dll` and checks it, so the release files carry none of Verok's files.

## Credits and licence

- **Verok's patch:** by **Verok**, its original author and owner, who keeps every right to it. The
  port runs Verok's work; see [NOTICE.md](NOTICE.md).
- **The game:** Need for Speed: Porsche Unleashed is © Electronic Arts. Its data and program are not
  part of this project, and this project is unaffiliated with Electronic Arts.
- **Code:** this project's own code is under the [MIT licence](LICENSE). It grants no rights to the
  game or to Verok's patch.
- **Other components:** [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

By Onur BUYUKCAGLAR, with Anthropic Claude AI assistance.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Play with RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="40"></picture></a>
<a href="https://recompstore.com/dev/buyukcaglar"><img alt="RecompStore verified developer" src="https://recompstore.com/assets/press/verified-dark.svg" height="40"></a>
