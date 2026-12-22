Quake 4 Reborn {version}
====================

A launcher for Quake 4 that keeps your settings the way you set them.


Start
-----

Run Quake4Reborn.exe. It finds the GOG and Steam editions by itself, imports
your settings and key bindings, and shows what it would change to get the best
picture from your PC. Choose Max out or Keep my settings, then press Play.

There is no installer. The launcher runs on Windows XP SP3 through Windows 11,
32-bit or 64-bit.


Things to try
-------------

Point at a setting. The panel on the right draws the difference it makes.

Press Ctrl+K and type what you want: fov, canyon, max out. Enter takes you to
the setting or the mission, or does it.

Press F3 for the Play Hub: the campaign as a route of 29 missions, your saves
and screenshots, a mod library, play profiles to share, a 2x or 4x remaster of
the whole game and a benchmark.

Drop a .pk4 or .zip on the window to add a texture pack or a mod.

Open Mods > Remaster Textures. Choose Weapons and Local to work offline, then
select Preview to compare. Real-ESRGAN is optional and needs a Vulkan graphics
card and 64-bit Windows 7 or newer.

Open Graphics > Atmosphere > Edit lighting to change the light in the whole
game with one small pack. Switch it off there to get the original light back.


Keys
----

Ctrl+K            find anything, and do it
Ctrl+1 to Ctrl+9  Home, Play Hub, Optimize, Display, Graphics, Audio,
and Ctrl+0        Controls, Gameplay, Mods and Launcher
Ctrl+Z, Ctrl+Y    undo and redo, up to 32 steps
Ctrl+P            presets
Ctrl+S            save now (the launcher also saves by itself)
Ctrl+E            engine setup
F3                Play Hub
F1                all shortcuts
Esc               close, or go Home


openQ4 (optional)
-----------------

openQ4 is an independent engine that plays your copy of Quake 4 with Vulkan,
soft shadows and modern lighting. It needs 64-bit Windows 7 or newer.

1. Press F3, open Engines and select Download. Or press Ctrl+E and browse to
   a copy you already have.
2. Try the Classic or Enhanced look. Advanced has more, such as volumetric
   light and temporal anti-aliasing.
3. Test setup > Run test starts the engine out of sight and shows what it
   really uses.
4. Apply switches the Play button to openQ4. To go back, select Quake 4 and
   Apply. Each engine keeps its own settings and saves.


Where things are kept
---------------------

The launcher's own files are in %APPDATA%\Quake 4 Reborn.

Portable mode: put an empty file named portable.txt next to the exe, and the
launcher keeps its files in a Q4R-Data folder next to the exe instead.

In your Quake 4 folder the launcher writes:

  q4base\Quake4Config.cfg    your settings, after a backup
  q4base\config.spec         only if it is missing
  q4base\autoexec.cfg        one line, and
  q4base\q4reborn.cfg        this file, with Guard Outside the Launcher on
  a mod's own folder         mods you install, and the config of mods you play
  Reborn-archive             earlier versions of those mods
  savegames folders          save copies you ask for

It never changes Quake4.exe or the game's original archives, and never reads
your CD key.


Removing it
-----------

1. Turn off Guard Outside the Launcher on the Launcher page. That takes the
   launcher's line back out of autoexec.cfg and deletes q4reborn.cfg.
2. To get your first config back, select Restore beside Original config under
   Config Backups on the same page.
3. Copy what you want to keep out of the launcher's folder: presets, mods
   (your packs), Save backups, and openQ4 (that engine's settings and saves).
4. Close the launcher, then delete the exe and the launcher's folder.

Mods you installed, Reborn-archive and config.spec stay in the Quake 4 folder.
Delete them by hand if you no longer want them.


Checking the download
---------------------

Run this in PowerShell in the download folder:

    Get-FileHash .\Quake4Reborn-{version}.zip -Algorithm SHA256

Compare the result with the SHA-256 on the GitHub release page. If they
differ, discard the ZIP.


More
----

The full guide:
{repo}/blob/v{version}/docs/player-guide.md

Help, source code and updates:
{repo}

Quake 4 Reborn is free software under the GNU General Public License v3
(LICENSE.txt). It is an unofficial fan project, not affiliated with or
endorsed by id Software, Raven Software, ZeniMax Media, Bethesda Softworks
or GOG. Quake is a trademark of id Software LLC, a ZeniMax Media company.

The fonts are used under the SIL Open Font License 1.1 (licenses folder).
