Need for Speed: Porsche Unleashed - native PS Vita port, v1.0.3
https://github.com/Buyukcaglar/nfspu

NFSPU-v1.0.3-PSVita-nodata.vpk is the program only. It is translated from Verok's unofficial patch
v1.0.6 for the game; Verok is the patch's original author and owner (LICENSES/NOTICE.md in the
package). It contains none of the game's data and none of the patch's files: you need your own copy
of Need for Speed: Porsche Unleashed / Porsche 2000 (a PC disc) and Verok's patch v1.0.6
(nfs5verok106.zip).

NEEDS: a PS Vita or PlayStation TV with HENkaku/Enso and VitaShell, about 600 MB free on ux0:.

1. INSTALL THE PACKAGE

   Copy the .vpk to the Vita (VitaShell's FTP or USB) and install it with VitaShell. The bubble is
   "Need for Speed: Porsche Unleashed" (title ID NFSPU0001).

2. COPY THE GAME FILES (once)

   Make a game folder on a PC: FEDATA and GAMEDATA (and FE.TXT) from your game disc, with
   nfs5verok106.zip unpacked over them, replacing files. Copy these from it to ux0:data/NFSPU/GAME/ :
       nfs5.exe   nfs5.dll   nfs5.ini   fe.txt   fedata   gamedata
   (about 530 MB). Upper- or lower-case names both work. Updating the package later keeps them.

   The package carries its shaders compiled: no shader compiler (libshacccg.suprx) is needed.

3. CONTROLS

     left stick / D-pad  steer    R  gas      square  brake
     rear touch, right half  hand brake       rear touch, left half  horn
     triangle / cross  shift up / down        circle  camera
     L  reset car                 D-pad up  lights
     Select  look behind          Start  pause
   The game's Controllers menu changes them. On a PlayStation TV, a DUALSHOCK 3 or 4 rumbles with the
   race. Player names are typed with the system keyboard.

4. GOOD TO KNOW

   - The race runs at 960x544 with Verok's widescreen view and the game's best settings, at about
     20 fps.
   - Saves and the log (nfspu.log) are in ux0:data/NFSPU/USER.
   - Network play: LAN games (Wi-Fi) find every PC, PS3 and PS Vita running this port on your network;
     a race with a console runs in the game's "positional" mode whatever the host picks.
   - Port options (anti-aliasing, race display size, rumble strength, text language) are in
     USER/port.txt, explained inside.

Need for Speed: Porsche Unleashed is (c) Electronic Arts. This project is unaffiliated with Electronic
Arts and with Verok. Verok's patch is Verok's, who keeps every right to it. This project's own code is
under the MIT licence, which covers neither the game nor the patch.

By Onur BUYUKCAGLAR, with Anthropic Claude AI assistance.
