Quake 4 Reborn {version}
====================

A launcher for Quake 4 that keeps your settings the way you set them.


Start
-----

Run Quake4Reborn.exe. It finds Quake 4 (GOG and Steam installs are found
automatically), imports your settings and key bindings, and offers to max
everything out for your PC. Then press Play.

Press F1 for the keyboard shortcut guide or Ctrl+S to save now.
Use Ctrl+1 through Ctrl+9 to go straight to a page in sidebar order.
Ctrl+Tab and Ctrl+Shift+Tab cycle through pages. Esc closes an open
menu or returns to Home when you are browsing settings.

Ctrl+F finds settings and bindings. Click a star or press Ctrl+D to pin
a result. Ctrl+P saves and compares named presets. To keep your current
keys when loading, clear Include bindings in the preview.

Ctrl+Z undoes the last edit and Ctrl+Y redoes it. Even Max out and loading
a preset take just one step. Reborn keeps up to 32 edits per session.

There is no installer and nothing else to install. It runs on Windows XP SP3
to Windows 11, 32-bit or 64-bit.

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
delete the exe and its data folder. Your original game config is in
backups\Quake4Config-original.cfg in the data folder.


More
----

Help, source code and updates: {repo}

Quake 4 Reborn is free software under the GNU General Public License v3
(LICENSE.txt). It is an unofficial fan project, not affiliated with or
endorsed by id Software, Raven Software, ZeniMax Media, Bethesda Softworks
or GOG. Quake is a trademark of id Software LLC, a ZeniMax Media company.

The fonts are used under the SIL Open Font License 1.1 (licenses folder).
