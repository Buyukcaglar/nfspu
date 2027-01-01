# Changelog

## v1.0.6 — 2027-01-02

- **Display settings had no effect in races** (#13, all
  platforms): what you changed on the options' display page (speedometer, tachometer, map, translucency and the
  rest) was saved for another screen size than the one the race looked up, so the race kept showing the
  layout's defaults. On PS Vita this only happened with a `hud_size` above 110. Changes made before this version
  have to be made once more.
- **Picture size for TVs that hide the edges** (#12, PS3): tube
  TVs cut off the edges of the picture, and with it the bottom row of the menus. Hold **L3 and R3** and press
  the **D-pad**, in the menus or in a race: left and right change the width, up and down the height. The port
  saves it (`picture_width` and `picture_height` in `USER/port.txt`, 70 to 100 percent). A 4:3 picture at 480 or
  576 lines now starts at 90 percent.

Notes: [docs/RELEASE_NOTES_v1.0.6.md](docs/RELEASE_NOTES_v1.0.6.md).

## v1.0.5 — 2027-01-01

Windows only; the PS3 and PS Vita versions play as v1.0.4.

- **Force feedback still pulling to one side on rough ground with a PXN V99**: the port sent the
  game's square-shaped vibration as a triangle wave. PXN's wheels say they can play that, but their
  Linux driver only ever sends them sine waves. The port now sends sine waves only.
- **`wheel_effects = constant`** in `USER/port.txt`: if a wheel still pulls or feels wrong, the port
  works all forces out itself and sends them as one.
- **Gas and brake in the Controllers menu**: on wheels that Windows lists as joysticks, each pedal
  also moved the other one's axis, so assigning one took the other's place. They are separate now. The
  menu calls them "Axis Z" and "Axis z".

Notes: [docs/RELEASE_NOTES_v1.0.5.md](docs/RELEASE_NOTES_v1.0.5.md).

## v1.0.4 — 2026-12-31

- All platforms: with projected headlights, night races no longer show stripes and dark wedges on the road in
  front of the car (#10).
- All platforms: the sound goes on while the game is held up, so films, such as those between the eras, stutter
  less on a busy or slow system (#10; the stutter did not appear on our own machines).
- PS3: option for a 4:3 picture without stretching, in options > graphics > settings > screen size, for races,
  menus and films (#8). At 480 and 576 lines the 16:9 picture has the right proportions now too.
- Wheels on Windows and PS3: road effects at half their strength, road grip twice as strong, so the first no
  longer drowns the other forces (#7; not tried on a real wheel).
- Windows: H-pattern shifters, found by itself on a Logitech G29 or G923 (PlayStation version), option
  `wheel_gears`; rev lights on a Logitech G27, G29 or G923, option `wheel_lights` (#11; not tried on a real wheel).
- Windows: `wheel_rotation` also works for wheels that Windows lists as joysticks.
- Windows: the firewall no longer asks about the game at its start, only when a network game is hosted or searched.
- PS3: menu pages open two to three times as fast. PS Vita: the race's small map shows the road.

Notes: [docs/RELEASE_NOTES_v1.0.4.md](docs/RELEASE_NOTES_v1.0.4.md).

## v1.0.3 — 2026-12-25

- All platforms: a wheel or controller no longer disappears from the Controllers menu after a race (#7).
- Windows: mouse clicks in the menus are no longer lost, so changing a control takes one click (#7).
- Wheels on Windows and PS3: a hit from the side pushes the wheel instead of shaking it (#7; not tried on a
  real wheel).
- The log shows the game's force feedback levels and, on Windows, the forces a wheel refuses.

Notes: [docs/RELEASE_NOTES_v1.0.3.md](docs/RELEASE_NOTES_v1.0.3.md).

## v1.0.2 — 2026-12-25

- PS3: races run at about 56-59 fps at 1920x1080 (before: about 25-35), depending on the camera view.
- PS3 and PS Vita: the system keyboard opens for the game's text fields, such as the player name (#5).
- PS3 and PS Vita: the Controllers menu takes the controller's buttons, triggers and sticks when it waits
  for a new control (#5).
- PS3: L2 and R2 also work on controllers that do not report how far they are pressed (#5; not tried on
  such a controller).
- Windows: the Logitech RS50 is recognised under all its USB ids and by name (#2; not tried on a real one).
  `wheel_gas` and the other axis options also accept "axis 3".

Notes: [docs/RELEASE_NOTES_v1.0.2.md](docs/RELEASE_NOTES_v1.0.2.md).

## v1.0.1 — 2026-12-22

- The pointer no longer moves with the steering during a race (#1, #3); the pad still moves it in the
  pause menu and in replays.
- The pointer in the pause menu is where the mouse is, at every resolution.
- A game folder without `FE.TXT` starts normally instead of quitting with "Couldn't load track" (#4); the
  PS3 and PS Vita guides now list the file.
- Windows: the Logitech RS50 is known as a wheel and its pedals are found (#2; not yet tried on a real
  one). New option `wheel_own_spring`.

Notes: [docs/RELEASE_NOTES_v1.0.1.md](docs/RELEASE_NOTES_v1.0.1.md).

## v1.0 — 2026-12-20

First release, for Windows, PlayStation 3 and PS Vita: Need for Speed: Porsche Unleashed with Verok's
unofficial patch v1.0.6 (Verok is the patch's original author and owner), translated to C by static
recompilation. Native resolutions and widescreen, the game's best graphics settings, anti-aliasing and
texture filtering, controllers with rumble, steering wheels with force feedback (Windows, PS3), LAN races
between all three platforms, saves apart from the game files. No game data and none of the patch's files
in the downloads. Notes: [docs/RELEASE_NOTES_v1.0.md](docs/RELEASE_NOTES_v1.0.md).
