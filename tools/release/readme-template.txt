Quake 4 Reborn {version}
====================

A launcher for Quake 4 that keeps your settings the way you set them.


Start
-----

Run Quake4Reborn.exe. It finds Quake 4 (GOG and Steam installs are found
automatically), imports your settings and key bindings, and offers to max
everything out for your PC. Then press Play.

Press F3 for Play Hub. Build a 2x or 4x remaster, install full mod ZIPs,
save and share play profiles or continue a campaign. Engines downloads
verified Windows x64 packages. Benchmark compares two in-game runs.
For the full guide see {repo}/blob/v{version}/docs/player-guide.md

Press F1 for the keyboard shortcut guide or Ctrl+S to save now.
Use Ctrl+1 through Ctrl+9 to go straight to a page in sidebar order.
Ctrl+Tab and Ctrl+Shift+Tab cycle through pages. Esc closes an open
menu or returns to Home when you are browsing settings.

Ctrl+F finds settings and bindings. Click a star or press Ctrl+D to pin
a result. Ctrl+P saves and compares named presets. To keep your current
keys when loading, clear Include bindings in the preview.

Ctrl+Z undoes the last edit and Ctrl+Y redoes it. Even Max out and loading
a preset take just one step. Reborn keeps up to 32 edits per session.

Try Mods > Remaster Textures > Local to work offline. Choose Effects or
Reflections, select Refined and open Preview. Drag the divider to compare,
or choose Sphere to rotate both samples. Apply saves your choices. Start
remaster builds the pack. Real-ESRGAN is optional and needs Vulkan.

To adjust the lighting, go to Graphics > Atmosphere > Edit lighting.
Press 1 through 4 to change profiles. Drag to compare, then select Build
pack. Switch Atmosphere off in Graphics or Mods to restore the lights
on your next retail launch. For openQ4, select the lighting pack in
Engine setup > Visual packs.

The launcher and retail features run on Windows XP SP3 through Windows 11,
32-bit or 64-bit. The launcher needs no installer.

Optional openQ4 support targets the full Windows x64 package of openQ4
0.15.0 on 64-bit Windows 7 or newer. Select openQ4 in the sidebar or
press Ctrl+E. Check the detected installation or browse to the extracted
folder. Keep your original Quake 4 folder selected for the game data.
Try Enhanced for soft shadows, GTAO, Ultra SMAA and bloom.
Select Advanced for Balanced (85% scale) or Cinematic (native scale
with reflections and bounced light). Temporal AA takes priority over
SMAA when active. Volumetric lighting, reflections and bounced light
are experimental.
Reset on Advanced clears that panel. Reset in Engine setup clears
all visual overrides and the renderer. Select Quake 4 and Apply to
return to retail settings, mod folders and Settings Guard.

Before applying changes, select Test setup > Run test. Reborn starts
the selected client in a hidden window with a separate test profile.
Check the renderer, GPU, visual overrides and pack order. View values
compares your choices with the client's startup settings. Show log opens
the folder containing the latest report. Return to settings and choose
Apply, then Play openQ4.

Experimental openQ4 support for packs is off by default. Under Engine
setup > Visual packs, add a DDS or TGA texture pack from Mods. The top
pack wins for matching paths. Apply saves your selection. This uses
temporary hard links on NTFS. Avoid editing linked archives during play.
Turn Use visual packs off to compare without losing your selection.

To check the download, run this command in PowerShell in the download folder.

    Get-FileHash .\Quake4Reborn-{version}.zip -Algorithm SHA256

Compare the result with the SHA-256 on the GitHub release page. If they
differ, discard the ZIP.


Where things are kept
---------------------

The launcher's own files are in %APPDATA%\Quake 4 Reborn.

Portable mode: put an empty file named portable.txt next to the exe, and the
launcher keeps its files in a Q4R-Data folder next to the exe instead.

In the game's q4base folder the launcher writes Quake4Config.cfg (after a
backup) and config.spec. With "Guard outside the launcher" on, it also
writes autoexec.cfg and q4reborn.cfg.


Removing it
-----------

Turn off "Guard outside the launcher" on the Launcher page first. That takes
the launcher's line back out of autoexec.cfg and deletes q4reborn.cfg. Then
back up the openQ4 subfolder in the launcher data folder to keep your
openQ4 settings and saves. You can now delete the exe and data folder.
Your original game config is in
backups\Quake4Config-original.cfg in the data folder.


More
----

Help, source code and updates: {repo}

Quake 4 Reborn is free software under the GNU General Public License v3
(LICENSE.txt). It is an unofficial fan project, not affiliated with or
endorsed by id Software, Raven Software, ZeniMax Media, Bethesda Softworks
or GOG. Quake is a trademark of id Software LLC, a ZeniMax Media company.

The fonts are used under the SIL Open Font License 1.1 (licenses folder).
