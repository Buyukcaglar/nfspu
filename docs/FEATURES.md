# Features

What the port does on each platform, as of v1.0.6. The game program is Verok's patch v1.0.6, so
everything the patch brings to the game (widescreen, its fixes) is Verok's work and comes with it.

## Picture

| | Windows | PS3 | PS Vita |
|---|---|---|---|
| Race resolution | the screen's own (4K on a 4K screen), or `resolution` in `port.txt` | 1920x1080 | 960x544 |
| Menus and films | 640x480, shown 4:3 | 640x480, shown 4:3 | 640x480, scaled |
| Widescreen | Verok's view, set from the real mode size | same | same |
| Race display (gauges, map, lists) | scaled to the screen, `hud_size` 50-200% | same | same |
| Anti-aliasing (`antialias`) | 2, 4 or 8 samples, 4 by default | 2 or 4, off by default | 4 samples |
| Mipmaps, anisotropic filtering | yes, up to 16x | yes, up to 16x | mipmaps |

- **4:3 TVs (PS3):** options > graphics > settings > screen size chooses 16:9 or 4:3 (also `aspect` in
  `port.txt`). With 480 or 576 lines, 4:3 fills a 4:3 TV in races, menus and films, without stretching; with
  720 or 1080 lines it is the middle of the picture.
- **Picture size (PS3):** for a TV that hides its edges, hold L3 and R3 and press the D-pad: left and right change the
  width, up and down the height (also `picture_width` and `picture_height` in `port.txt`, 70 to 100 percent).
- **Graphics settings:** the game's own hardware test sees a fast machine and picks its top class: car
  detail, chrome, effects, sky, lens flare and view distance at their highest.
- **Renderer:** the game's THRASH driver is replaced by a native one (OpenGL 2.1, RSX, GXM). Whatever
  `ThrashDriver` the patch's `nfs5.ini` names, the native one answers.

## Controls

- **Windows:** the keyboard, any controller SDL knows, steering wheels and other joysticks (DirectInput
  devices through SDL) with force feedback, and the mouse in the menus. Alt+Enter switches full screen;
  the window can be resized.
- **PS3:** the DUALSHOCK 3 with pressure-sensitive L2/R2 as analog pedals, in any controller slot.
  Logitech wheels on USB (Driving Force EX, Pro and GT, G25, G27, G29 in PS3 mode) with force feedback.
- **PS Vita:** the built-in controls; the rear touch's halves are hand brake and horn. On a PlayStation
  TV, a DUALSHOCK 3 or 4 rumbles.
- **Out of the box:** the controller drives without setting anything up, next to the game's own keyboard
  controls (layout in the README). The game's Controllers menu binds any button, trigger, stick axis or
  wheel axis; a binding made there keeps its input to itself.
- **D-pad steering:** in a race, D-pad left and right steer at full lock while held; in the menus they
  move the selection.
- **Rumble:** the game's force feedback, plus effects from the race itself (impacts, slides), with a
  strength option (`rumble = off`, `low` or `high`).
- **Steering wheels (Windows):** steering, separate or combined pedals and buttons are found by
  themselves; `wheel_steer`, `wheel_gas`, `wheel_brake` and `wheel_buttons` choose them by hand. The
  wheel's whole turn is the game's full lock, as in the original; `wheel_rotation` and `wheel_lock` keep
  a wide driver setting instead. `wheel_force` (0-200%) and `wheel_invert`; `wheel_effects = constant` for a wheel that pulls to one side;
  `wheel_own_spring = 0` lets the port work out the centring force instead of the wheel's driver. Wheels and controllers show
  by their own names in the Controllers menu. Axes that read 0 until they first report (some wheels on
  Windows) are waited for, so the pedals are not taken as pressed.
- **H-pattern shifters (Windows):** with the manual gearbox chosen in the game, the car takes the gear the
  lever is in; between gears for a second is neutral. Logitech's shifter on a G29 or G923 (PlayStation version)
  is found by itself; `wheel_gears` names the buttons of others.
- **Rev lights (Windows):** on a Logitech G27, G29 or G923 (PlayStation version); `wheel_lights = 0` turns them off.
- **Other joysticks (Windows):** flight sticks and HOTAS: any of their first six axes can be bound.
- **Typing:** player names with the keyboard on Windows (punctuation and the number pad too, so IP
  addresses can be typed) and with the system keyboard on the consoles.

## Network

- **LAN games** (the game's IPX, carried over UDP ports 21820-21835): every PC, PS3 and PS Vita running
  the port on the network finds the others' games, with nothing to set up.
- **Cross-play:** a network race always runs in the game's "positional" mode. In "input exchange" every
  machine must keep the host's pace, which the consoles cannot; positional lets each run at its own
  speed. The lobby still shows the mode the host picked.
- **Peer to peer - IP** (TCP port 9442): games between PCs by address.

## Files

- **Game folder:** the game's `fedata` and `gamedata` from any PC disc release, with Verok's patch
  v1.0.6 unpacked over them. The port makes its program image from the patch's `nfs5.exe` and
  `nfs5.dll` and checks it; other versions are refused with a message.
- **Saves:** players, the career, records, saved cars and replays go to the `USER` folder (beside
  `nfspu.exe` on Windows; `USRDIR/USER` on PS3; `ux0:data/NFSPU/USER` on PS Vita). The game folder is
  never written to.
- **Port options:** `USER/port.txt`, written with every option and its explanation on the first start.
- **Language:** the patch's `nfs5.ini` (`Language=`) or `language` in `port.txt`: English, German,
  French, Spanish, Italian, Swedish, Dutch, Portuguese or Polish, as the game folder has them.
- **Windows:** the game folder is remembered; a release folder unpacked into the game folder finds the
  game by itself.
- **Disc releases:** Porsche Unleashed (USA, and its two rereleases) and Porsche 2000 (Europe, its Alt
  pressing, and its rerelease).

## Frame rates (races, best settings)

| Windows | PS3 | PS Vita |
|---|---|---|
| full speed | about 56-59 fps, depending on the camera view | about 20 fps |

## Not in this version

- **Split screen:** the game has none (its multiplayer menu offers internet, LAN, modem and IP games).
- **Internet lobby:** the game's EA online service is long gone; LAN and IP games work.
- **PS Vita ad-hoc play** (`adhoc` in `port.txt`) is built in but not yet checked with two Vitas.
