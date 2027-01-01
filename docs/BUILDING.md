# Building

The repository holds the recompiler, the runtime and the build scripts. It holds nothing from the game
and nothing from Verok's patch. Every build starts from your own copy of the game (a PC disc) and of
Verok's patch v1.0.6. Everything you make lands in `_work/`, which git ignores. **Never share `_work/`:**
it holds the game's data, the patch and the code translated from them.

The scripts are written for Windows. Run them from the repository's root with `python -I`.

## 1. What you need

- **Python 3.10 or later**, with `pip install capstone==5.0.7 pefile unicorn`.
- **[7-Zip](https://www.7-zip.org)** in `C:\Program Files\7-Zip`, used by `tools/import_disc.py`.
- **The Europe rerelease disc of Porsche 2000** (or its image): `nfs5.exe` of Verok's patch has no
  relocation table, and the translation needs one. The same table is stored unencrypted in that disc's
  `porsche.icd`, which has the same layout; `tools/bake_patch.py` checks every entry against `nfs5.exe`.
  The game data itself can come from any disc. (Players need none of this: the release programs make
  their image from the patch's own files.)
- **For Windows builds:** [MSYS2](https://www.msys2.org) with its UCRT64 packages:
  ```
  pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
  pacman -S mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-libepoxy
  ```
- **For PS3 builds:** a ps3dev toolchain with ppu-gcc, the PSL1GHT source, and scetool with the keys it
  needs to sign a homebrew `EBOOT.BIN`. Set `NFS5_PS3DEV` (the `ps3dev` folder), `NFS5_PSL1GHT_SRC` and
  `NFS5_SCETOOL` (`scetool.exe`); see `tools/ps3/ps3env.py`.
- **For PS Vita builds:** [VitaSDK](https://vitasdk.org). Set `NFS5_VITASDK` to it, or put it in
  `_work/toolchain/vitasdk`.

## 2. The discs and the patch

```
python -I tools/import_disc.py import D:\images\porsche2000-europe-rerelease.cue --name europe_rerelease
python -I tools/import_disc.py import D:\images\porsche-usa.cue --name usa
```

- **Discs:** `import_disc.py` takes a `.7z` holding a BIN/CUE or ISO, a `.cue`, a `.bin`, an `.iso`, or
  a folder of them. Each gets its own folder in `_work/editions/<name>`: `game/` (the disc's `fedata`,
  `gamedata` and `fe.txt`) and `porsche.icd` as it is on the disc. The disc's program is SafeDisc
  encrypted on every release; nothing here decrypts it.
- **Patch:** unpack Verok's `nfs5verok106.zip` into `_work/patch` (it holds `nfs5.exe`, `nfs5.dll`,
  `nfs5.ini`, `FEData`, `GameData`).

## 3. Translate the game program

```
python -I tools/bake_patch.py _work/patch _work/editions/europe_rerelease/porsche.icd _work/lift/nfs5_baked.exe
python -I tools/lifter/lift.py _work/lift/nfs5_baked.exe _work/gen
python -I tools/image_delta.py _work/lift/nfs5_baked.exe _work/patch
python -I tools/assemble_game.py _work/editions/usa _work/patch _work/lift/nfs5_baked.exe _work/game
```

- **`bake_patch.py`** checks the patch's files, gives `nfs5.exe` the relocation table, and applies what
  `nfs5.dll` changes in the game when it loads (by emulating its start-up with unicorn; nothing of the
  patch runs on your machine). The result, `nfs5_baked.exe`, holds both in one image.
- **`lift.py`** writes about 8,500 C functions to `_work/gen`. Nothing there is edited by hand: the
  recompiler is changed instead.
- **`image_delta.py`** writes `_work/gen/nfs5_image_delta.c`: the table with which the programs make
  `nfs5_baked.exe`'s bytes from a player's `nfs5.exe` and `nfs5.dll`.
- **`assemble_game.py`** makes `_work/game`, the reference game folder: a disc's data, the patch over it,
  and `nfs5_baked.exe` (a folder with the patch's `nfs5.exe` and `nfs5.dll` instead works the same).

## 4. Windows

```
set PATH=C:\msys64\ucrt64\bin;%PATH%
cmake -S . -B _work/build-pc -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe
cmake --build _work/build-pc
_work\build-pc\nfspu.exe _work\game
```

- **Console output:** this build keeps a console window and logs there.
- **Release build:** `-DNFS5_GUI=ON` builds without a console window and logs to `USER\nfspu.log`.
- **DLLs:** `nfspu.exe` needs `SDL2.dll`, `SDL3.dll`, `libiconv-2.dll`, `libepoxy-0.dll` and
  `libwinpthread-1.dll` from `C:\msys64\ucrt64\bin`, beside it or on `PATH`.

**Debug aids:**

| Setting | What it does |
|---|---|
| `NFS5_SHOT=n,...` | saves frames as BMP |
| `NFS5_KEYS` | a scripted key sequence |
| `NFS5_TEST_MOUSE` | scripted mouse clicks in the menus |
| `NFS5_DET=1` | deterministic mode (a fixed clock) |
| `NFS5_TEST_WHEEL`, `NFS5_TEST_WHEEL_NAME` | a virtual steering wheel or joystick |
| `NFS5_FFSIM=file` | writes down the forces sent to the virtual wheel, for `tools/tests/ff_sim.py` |
| `NFS5_SHAPES=1`, `NFS5_TV43=1` | the PS3's 16:9 / 4:3 option, and a console set to a 4:3 TV |
| `NFS_LOOPBACK=1` | the network stays on 127.0.0.1 (no firewall question; two copies on one PC) |
| `NFS5_POKE=flip:address=value;...` | sets words of the game's memory at a frame |
| `--trace-api`, `--trace-net` | log every Windows call, or the network ones |

## 5. PS3

```
python -I tools/ps3/build_psl1ght.py                   (once)
python -I tools/ps3/build_cgcomp.py                    (once: the shader compiler)
python -I tools/ps3/build_ps3.py --package             (nfspu.elf, EBOOT.BIN and a PKG with _work/game inside)
python -I tools/ps3/package.py --no-data               (a PKG without the game files)
```

- **Output:** the PKG lands in `_work/ps3`. Install it from the XMB's Package Manager.
- **Game files:** a PKG without them needs `nfs5.exe`, `nfs5.dll`, `nfs5.ini`, `fedata` and `gamedata`
  (or `nfs5_baked.exe` instead of the first two) in `/dev_hdd0/game/NFSPU0001/USRDIR/GAME/`.
- **Remote control:** `tools/ps3/console.py` drives a PS3 running webMAN for test runs: install, launch,
  log, screenshot.

## 6. PS Vita

```
python -I tools/vita/build_vita.py                      (eboot.bin and nfspu_update.vpk, no game files)
python -I tools/vita/build_vita.py --full               (also nfspu_full.vpk, with _work/game inside)
```

- **Game files:** the VPK without them needs the game files in `ux0:data/NFSPU/GAME/`.
- **Shaders:** compiled on the Vita on the first start when the build carries none (this needs
  `ur0:data/libshacccg.suprx`) and cached in `ux0:data/NFSPU/shaders`. GXP files put in
  `_work/vita/shaders` are built into the eboot.

## 7. Release files

```
python -I tools/release.py --version 1.0.5
```

It builds all three and writes the release files to `_work/release/v1.0.5`: the Windows zip, the PS3 PKG
and the Vita VPK, none with game data or the patch's files, with `SHA256SUMS.txt`.

The PS3 version in the releases is built with `build_ps3.py --hot-gcc`: the translated code goes through a
newer PS3 compiler (ps3toolchain, GCC 13) in WSL, named by the environment variable `NFS5_PPU_GCC`. This is
what makes races run at 56-59 fps; without the option the build works but is slower.
