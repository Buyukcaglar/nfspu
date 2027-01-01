Need for Speed: Porsche Unleashed - native PlayStation 3 port, v1.0.6
https://github.com/Buyukcaglar/nfspu

NFSPU-v1.0.6-PS3-NFSPU0001-nodata.pkg is the program only. It is translated from Verok's unofficial
patch v1.0.6 for the game; Verok is the patch's original author and owner (USRDIR/LICENSES/NOTICE.md).
It contains none of the game's data and none of the patch's files: you need your own copy of Need for
Speed: Porsche Unleashed / Porsche 2000 (a PC disc) and Verok's patch v1.0.6 (nfs5verok106.zip).

NEEDS: a PS3 with homebrew-enabled firmware (CFW or HEN) and a way to copy files to it (FTP, for
example webMAN's, or a USB stick and a file manager).

1. INSTALL THE PACKAGE

   Copy the .pkg to the PS3 and install it with Package Manager (Install Package Files). The game
   appears as "Need for Speed: Porsche Unleashed" under Game.

2. COPY THE GAME FILES (once)

   Make a game folder on a PC: FEDATA and GAMEDATA (and FE.TXT) from your game disc, with
   nfs5verok106.zip unpacked over them, replacing files. Copy these from it to
   /dev_hdd0/game/NFSPU0001/USRDIR/GAME/ :
       nfs5.exe   nfs5.dll   nfs5.ini   fe.txt   fedata   gamedata
   (about 530 MB). Upper- or lower-case names both work. Updating the package later keeps them.

3. CONTROLS (DUALSHOCK 3)

     left stick / D-pad  steer    R2 / L2   gas / brake (analog)
     cross  hand brake            circle  camera
     triangle / square  shift up / down
     L1  horn     R1  reset car   D-pad up  lights
     right stick  look left / right
     Select  look behind          Start  pause
   The game's Controllers menu changes them. The controller rumbles with the race (impacts, slides).
   Logitech steering wheels on USB (Driving Force EX, Pro and GT, G25, G27, G29 in PS3 mode): the
   wheel steers, the pedals are gas and brake, the paddles shift, and the game's force feedback turns
   the wheel. USER/port.txt: wheel_lock (degrees lock to lock, default 270), wheel_force (percent),
   wheel_invert, and wheel = off to leave the wheel alone.
   Player names are typed with the system keyboard.

4. GOOD TO KNOW

   - The race runs at 1920x1080 with Verok's widescreen view and the game's best settings, at about
     56-59 fps, depending on the camera view (test race; the bumper view is the fastest).
   - 4:3 TV: choose 4:3 in options > graphics > settings > screen size (or aspect = 4:3 in
     USER/port.txt). Races, menus and films then have the right proportions on it.
   - If the TV cuts off the edges of the picture: hold L3 and R3 and press the D-pad. Left and right
     change the width, up and down the height (picture_width and picture_height in USER/port.txt).
   - Saves and the log (nfspu.log) are in /dev_hdd0/game/NFSPU0001/USRDIR/USER.
   - Network play: LAN games find every PC, PS3 and PS Vita running this port on your network; a race
     with a console runs in the game's "positional" mode whatever the host picks.
   - Port options (anti-aliasing, filtering, race display size, rumble strength, wheels, text
     language) are in USER/port.txt, explained inside. If the controls feel slow, fliplate = 0 there
     shows each picture a little sooner, with a less even frame rate. Anti-aliasing (antialias = 2
     or 4) starts off.

Need for Speed: Porsche Unleashed is (c) Electronic Arts. This project is unaffiliated with Electronic
Arts and with Verok. Verok's patch is Verok's, who keeps every right to it. This project's own code is
under the MIT licence, which covers neither the game nor the patch; the package's USRDIR/LICENSES
lists the libraries it uses.

By Onur BUYUKCAGLAR, with Anthropic Claude AI assistance.
