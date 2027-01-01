# NFSPU v1.0.5 — release notes (2027-01-01)

v1.0.5 of the native port of **Need for Speed: Porsche Unleashed** (*Porsche 2000*), with Verok's unofficial patch v1.0.6.
This version changes the **Windows** program only. The PS3 and PS Vita packages play as v1.0.4; there is no
need to update them.

**The downloads contain no game data. You need your own copy of the game** (a PC disc) and the patch.
Each release file comes with a guide to making the game folder.

## Fixed

- **Force feedback still pulling to one side on rough ground with a PXN V99**: the port sent the
  game's square-shaped vibration as a triangle wave. PXN's wheels say they can play that, but their
  Linux driver only ever sends them sine waves. The port now sends sine waves only.
- **`wheel_effects = constant`** in `USER\port.txt`: if a wheel still pulls or feels wrong, the port
  works all forces out itself and sends them as one.
- **Gas and brake in the Controllers menu**: on wheels that Windows lists as joysticks, each pedal
  also moved the other one's axis, so assigning one took the other's place. They are separate now. The
  menu calls them "Axis Z" and "Axis z".

## Good to know

- **Updating**: your settings and saves are in the `USER` folder beside `nfspu.exe`. Unzip a new version over
  the old folder, or copy `USER` into the new one; a folder without it starts with a new `port.txt`.
- These changes were tested with a simulated wheel, not with a real one.

## Files

| Platform | File | Guide |
|---|---|---|
| Windows (10 or later, 64-bit) | `NFSPU-v1.0.5-Windows-x64.zip` | `README.txt` inside |
| PS3 (CFW or HEN) | `NFSPU-v1.0.5-PS3-NFSPU0001-nodata.pkg` | `README-PS3.txt` |
| PS Vita (HENkaku/Ensō) | `NFSPU-v1.0.5-PSVita-nodata.vpk` | `README-PSVita.txt` |

`SHA256SUMS.txt` has the checksums.
