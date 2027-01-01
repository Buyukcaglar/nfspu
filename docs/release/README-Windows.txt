Need for Speed: Porsche Unleashed - native Windows port, v1.0.6
https://github.com/Buyukcaglar/nfspu

This program is translated from Verok's unofficial patch v1.0.6 for the game. Verok is the patch's
original author and owner: the widescreen view, the renderer choice and the fixes the port runs are
Verok's work (NOTICE.md). The program contains none of the game's data and none of the patch's files:
you need your own copy of Need for Speed: Porsche Unleashed / Porsche 2000 (a PC disc) and Verok's
patch v1.0.6 (nfs5verok106.zip).

1. MAKE A GAME FOLDER (once)

   - Copy FEDATA and GAMEDATA (and FE.TXT) from your game disc into a new folder, for example
     C:\Games\Porsche. Every PC disc release works: Porsche Unleashed (USA and its rereleases) and
     Porsche 2000 (Europe, its Alt pressing and its rerelease).
   - Unpack nfs5verok106.zip into that folder, replacing files. The folder then holds nfs5.exe,
     nfs5.dll, nfs5.ini, fedata and gamedata.

   The program checks that nfs5.exe and nfs5.dll are those of Verok's patch v1.0.6 and says so when
   they are not. The text and speech language is the one in nfs5.ini (Language=), or USER\port.txt's
   language option.

2. START THE GAME

   The first time, drag the game folder onto nfspu.exe, or start it with the folder as its argument:
       "C:\Ports\NFSPU\nfspu.exe" "C:\Games\Porsche"
   or let RecompLauncher (https://recomplauncher.com) do it: it reads recomplauncher.json and asks for
   the game folder.
   The folder is remembered (USER\gamefolder.txt): after that, double-click nfspu.exe.
   Or unpack this NFSPU folder into the game folder (so that it holds NFSPU\nfspu.exe beside the
   game's nfs5.exe, fedata and gamedata) and double-click NFSPU\nfspu.exe: it finds the game by itself.

   Alt+Enter switches full screen. The window can be resized. The race is drawn at the screen's own
   resolution (4K on a 4K screen) and scaled to the window; USER\port.txt can set another (resolution).
   The menus and films are 640x480, shown 4:3.

3. CONTROLS

   The game's own keyboard controls, and the first game controller found:
     left stick  steer            RT / LT   gas / brake
     A  hand brake  B  camera     Y / X     shift up / down
     LB  horn       RB  reset car D-pad up  lights
     D-pad left / right  steer (full lock)
     right stick  look left / right
     Back  look behind            Start     pause
   The game's Controllers menu changes them. Controllers rumble with the race (impacts, slides);
   USER\port.txt sets the strength (rumble = off, low or high). The mouse works in the menus.

   Steering wheels (install the wheel's own driver): the wheel steers, the pedals are gas and brake,
   and the game's force feedback turns the wheel. The buttons follow the controller's layout (Logitech
   G29 / G920 order), and the Controllers menu changes them as for a controller. Other joysticks
   (flight sticks, HOTAS) work the same way, and the Controllers menu can choose any of their first six
   axes. As in the original, the wheel's whole turn is the game's full lock: set how far it turns in
   its driver (Logitech G HUB: operating range). To keep a wide range such as 900 degrees, set
   wheel_rotation in USER\port.txt to it; the game's full lock is then at wheel_lock (default 270).
   Also there: wheel_force (strength, percent) and wheel_invert; the axes and buttons can be chosen
   there if they are not found by themselves. The Controllers menu shows the wheel by its own name.
   If the forces pull to one side or feel wrong, try wheel_effects = constant in USER\port.txt.
   H-pattern shifter: choose the manual gearbox in the game. Logitech's on a G29 or G923 (PlayStation
   version) is found by itself; for others give its button numbers in wheel_gears. Between gears for a
   second is neutral. wheel_lights = 0 turns the rev lights of a G27, G29 or G923 off.

4. SAVES AND LOG

   Players, the career, records, saved cars and replays are kept in the USER folder beside nfspu.exe,
   with the log (nfspu.log). The game folder is never written to. USER\port.txt holds the port's own
   options (resolution, anti-aliasing, filtering, race display size, rumble strength, wheels, text
   language), explained inside.

   To update, unzip the new version over the old folder, or copy the old USER folder into the new one.

5. NETWORK PLAY

   LAN games: every PC, PS3 and PS Vita running this port on your network finds the others' games
   (UDP ports 21820-21835). A race with a console always runs in the game's "positional" mode, so
   consoles and PCs race each other whatever the host picks (the lobby still shows its choice).
   Peer to peer - IP: games between PCs by address (TCP port 9442).

NEEDS: Windows 10 or later (64-bit), a graphics card with OpenGL 2.1.

Need for Speed: Porsche Unleashed is (c) Electronic Arts. This project is unaffiliated with Electronic
Arts and with Verok. Verok's patch is Verok's, who keeps every right to it. This project's own code is
under the MIT licence (LICENSE.txt), which covers neither the game nor the patch (NOTICE.md); the
libraries it uses are listed in THIRD_PARTY_NOTICES.md and LICENSES\.

By Onur BUYUKCAGLAR, with Anthropic Claude AI assistance.
