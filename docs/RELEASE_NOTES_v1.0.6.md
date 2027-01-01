# NFSPU v1.0.6 — release notes (2027-01-02)

v1.0.6 of the native port of **Need for Speed: Porsche Unleashed** (*Porsche 2000*), with Verok's unofficial patch v1.0.6.

**The downloads contain no game data. You need your own copy of the game** (a PC disc) and the patch.
Each release file comes with a guide to making the game folder.

## Fixed

- **Display settings had no effect in races** ([#13](https://github.com/Buyukcaglar/nfspu/issues/13), all
  platforms): what you changed on the options' display page (speedometer, tachometer, map, translucency and the
  rest) was saved for another screen size than the one the race looked up, so the race kept showing the
  layout's defaults. On PS Vita this only happened with a `hud_size` above 110. Changes made before this version
  have to be made once more.

## New

- **Picture size for TVs that hide the edges** ([#12](https://github.com/Buyukcaglar/nfspu/issues/12), PS3): tube
  TVs cut off the edges of the picture, and with it the bottom row of the menus. Hold **L3 and R3** and press
  the **D-pad**, in the menus or in a race: left and right change the width, up and down the height. The port
  saves it (`picture_width` and `picture_height` in `USER/port.txt`, 70 to 100 percent). A 4:3 picture at 480 or
  576 lines now starts at 90 percent.

## Good to know

- **Updating**: your settings and saves are in the `USER` folder. On Windows unzip a new version over the old folder,
  or copy `USER` into the new one.
- The picture size was tested on a PS3 at 576 lines on a flat TV, not on a tube TV.

## Files

| Platform | File | Guide |
|---|---|---|
| Windows (10 or later, 64-bit) | `NFSPU-v1.0.6-Windows-x64.zip` | `README.txt` inside |
| PS3 (CFW or HEN) | `NFSPU-v1.0.6-PS3-NFSPU0001-nodata.pkg` | `README-PS3.txt` |
| PS Vita (HENkaku/Ensō) | `NFSPU-v1.0.6-PSVita-nodata.vpk` | `README-PSVita.txt` |

`SHA256SUMS.txt` has the checksums.
