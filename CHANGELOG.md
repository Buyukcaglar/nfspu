# Changelog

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
