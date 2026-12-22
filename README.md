<p align="center">
  <img src="docs/media/cover.svg" width="100%" alt="Quake 4 Reborn: settings that stay set. The launcher runs on a rugged field terminal in front of a window with a burning eclipse.">
</p>
<p align="center">
  <a href="https://github.com/Jared-woodruff/Quake-4-Reborn/releases/latest"><img src="docs/media/actions/download.svg" width="32%" alt="Download the latest release"></a>
  <a href="docs/player-guide.md"><img src="docs/media/actions/guide.svg" width="32%" alt="Player guide"></a>
  <a href="CHANGELOG.md"><img src="docs/media/actions/news.svg" width="32%" alt="What's new"></a>
</p>

<h3 align="center">Quake 4 forgets your settings. This launcher doesn't.</h3>

<p align="center">
Reborn keeps your resolution, field of view and controls the way you set them.<br>
It shows what a graphics option does before you change it,<br>
and builds sharper textures from the copy of the game you already own.
</p>

<p align="center">
  <strong>Windows XP SP3 to 11</strong> &nbsp;·&nbsp; <strong>GOG and Steam</strong> &nbsp;·&nbsp; <strong>One 5 MB file</strong> &nbsp;·&nbsp; <strong>Free and open source</strong>
</p>

<p align="center">
  <a href="#live-previews">Live previews</a> · <a href="#settings-guard">Settings Guard</a> · <a href="#optimizer">Optimize</a> · <a href="#play-hub">Play Hub</a> · <a href="#asset-packs">Mods</a> · <a href="#openq4">openQ4</a> · <a href="#shortcuts">Shortcuts</a> · <a href="#faq">FAQ</a> · <a href="#under-the-hood">Under the hood</a>
</p>

## Get started

1. **[Download the ZIP](https://github.com/Jared-woodruff/Quake-4-Reborn/releases/latest)**, extract it anywhere and run `Quake4Reborn.exe`. There is no installer.
2. Reborn finds your GOG or Steam copy and imports your settings. Look over the changes it suggests, then choose **Keep my settings** or **Max out**.
3. Press **Play Quake 4**.

[![Home: a large Play button over a painted marine, with the current resolution, anti-aliasing and field of view below it. A strip along the bottom shows campaign progress, the engine, the display, Settings Guard and the optimizer.](docs/media/screens/home.jpg)](docs/media/screens/tour.gif)

<sub>**New in 1.6.0:** a redesigned launcher with live previews, a campaign map and a search that does things, plus over a hundred fixes. [See everything that changed](CHANGELOG.md) · [First run](docs/media/screens/welcome.jpg) · [Take the tour](docs/media/screens/tour.gif)</sub>

<a id="features"></a>
<a id="live-previews"></a>

![Live previews. See what a setting does before you touch it.](docs/media/banners/previews.svg)

Point at a setting and the panel beside it draws the difference. Shadows fall, jagged cables turn smooth, the view widens. Slide the pointer across the picture to compare. Sound settings show you the room, and key bindings light up on a keyboard.

| [Anti-aliasing](docs/media/screens/previews.gif) | [Normal mapping](docs/media/screens/previews.gif) |
| :--- | :--- |
| [![The Display page. The preview compares jagged cables with smooth ones at 8x anti-aliasing.](docs/media/screens/display.jpg)](docs/media/screens/previews.gif) | [![The Graphics page. The preview shows a steel door with and without normal mapping.](docs/media/screens/graphics.jpg)](docs/media/screens/previews.gif) |

<sub>Click either picture to watch it move. The launcher draws this room itself, without any art from the game, so take it as a guide to the setting rather than a screenshot of Quake 4.</sub>

<a id="the-problem"></a>
<a id="settings-guard"></a>

![Settings Guard. Quake 4 forgets. Reborn puts it back.](docs/media/banners/guard.svg)

Pick **Ultra** in the game's own Video Quality menu and you can land back at **1024 × 768** with anti-aliasing off. Restart, and your 110° field of view is 90° again.

Reborn keeps its own profile and puts your values back, whether you start the game here, from Steam, from GOG Galaxy or from a shortcut. After you play, it lists what the game changed and lets you decide line by line. Keep the new mouse sensitivity, restore the anti-aliasing, carry on.

[![After a session, four changed settings are listed with Keep game and Restore mine for each.](docs/media/screens/session-report.jpg)](docs/media/screens/after-play.gif)

[Watch a session report](docs/media/screens/after-play.gif) · [Always restore, or never](docs/player-guide.md#settings-guard) · [Why the game does this](docs/quake4-notes.md#why-the-game-loses-settings)

<a id="optimizer"></a>

![Optimize. One press. Tuned for your PC.](docs/media/banners/optimize.svg)

**Max out** reads your screen, graphics card and driver, then picks the resolution, refresh rate, texture quality and anti-aliasing to match. Your field of view, brightness, sound, mouse and keys stay as they are, and **Ctrl+Z** takes the whole thing back in one step.

![Max out on the first run: one press, and the optimizer has nothing left to fix.](docs/media/screens/max-out.gif)

Prefer to go one at a time? **[Optimize](docs/player-guide.md#optimize)** lists what is holding your setup back, with a **Fix** button beside each line. Save a setup you like as a **[preset](docs/player-guide.md#presets)** and compare it with the next one.

<a id="play-hub"></a>

![Play Hub. Every mission, save, screenshot and mod.](docs/media/banners/hub.svg)

Press **F3** and the campaign unrolls as a route through all 29 missions, with a light on the one you reached. Continue from your last autosave, or start any mission with its own lighting.

[![The Play Hub: 29 numbered missions on a winding route. Thirteen are lit, and the selected one offers Continue, Start mission and a choice of lighting.](docs/media/screens/play-hub.jpg)](docs/media/screens/hub.gif)

| [Saves](docs/player-guide.md#continue-saves-and-screenshots) | [Gallery](docs/player-guide.md#continue-saves-and-screenshots) |
| :--- | :--- |
| [![Saves with thumbnails, and buttons to load, copy or back one up](docs/media/screens/saves.jpg)](docs/media/screens/saves.jpg) | [![The gallery: one large screenshot, twelve small ones and a button to compare two](docs/media/screens/gallery.jpg)](docs/media/screens/hub.gif) |

The hub also [installs mods from ZIP files](docs/player-guide.md#mod-library-and-collections) and keeps the version you had, [benchmarks your look](docs/player-guide.md#benchmark-and-missions) against the classic one, and saves your engine, mod and packs as a [play profile](docs/player-guide.md#play-profiles) you can share. Starting at a mission and the benchmark need [openQ4](#openq4).

<a id="asset-packs"></a>
<a id="remaster-textures"></a>
<a id="full-mods"></a>

![Mods and textures. Remaster the game from your own copy.](docs/media/banners/packs.svg)

Drop a `.pk4` or `.zip` on the window to add it. Texture packs go in a list you can switch and reorder, and complete mods get a folder of their own. Your game's archives stay as they are.

**Remaster Textures** enlarges the game's own textures two or four times, on your PC. **Local** works offline on the processor. **Real-ESRGAN** adds AI upscaling on a Vulkan graphics card with 64-bit Windows 7 or later. Start with **Weapons**: that takes a few minutes, and you'll have the result in your hands for the whole game.

| [Material Studio](docs/player-guide.md#material-studio) | [Atmosphere](docs/player-guide.md#atmosphere) |
| :--- | :--- |
| [![A steel hatch, before and after, with a divider between them](docs/media/screens/studio.jpg)](docs/media/screens/materials.gif) | [![A loading bay with its original light and with the warm Foundry profile](docs/media/screens/atmosphere.jpg)](docs/media/screens/lighting.gif) |
| Compare any texture with its remaster, flat or wrapped around a sphere, before you build. | Relight the whole game with one small pack. Start from four profiles and tune the warmth. |

<sub>Click either picture to watch. Both use original sample art. Reborn builds packs from your own game files, and those stay with you.</sub>

[Manage packs](docs/player-guide.md#asset-packs) · [Remaster textures](docs/player-guide.md#remaster-textures) · [Full mods](docs/player-guide.md#full-mods)

<a id="openq4"></a>

![openQ4. A modern engine, one switch away.](docs/media/banners/openq4.svg)

**[openQ4](https://github.com/themuffinator/openQ4)** is an independent open-source engine for the game data you already have. Reborn can download it, check the file against its published checksum and set it up: Vulkan or OpenGL, soft shadows, ambient occlusion, volumetric light and temporal anti-aliasing.

| [Choose a look](docs/openq4.md#choose-a-look) | [Go further](docs/openq4.md#advanced-visuals) |
| :--- | :--- |
| [![Engine setup with openQ4, Vulkan and the Enhanced look selected](docs/media/screens/engine.jpg)](docs/media/screens/switch-engine.gif) | [![Advanced visuals with the Cinematic preset](docs/media/screens/advanced.jpg)](docs/media/screens/advanced.jpg) |

Not sure it will run? **[Test setup](docs/openq4.md#test-before-applying)** starts the engine out of sight, reads back what it really used and points out anything that differs from your choice. The original game stays one switch away, and each engine keeps its own settings and saves.

[Watch the switch](docs/media/screens/switch-engine.gif) · [Use your texture packs in openQ4](docs/openq4.md#visual-packs) · [Setup guide](docs/openq4.md) · [What has been tested](docs/openq4.md#verification-status)

<a id="shortcuts"></a>

![Keyboard shortcuts. With Ctrl: 1 Home, 2 Play Hub, 3 Optimize, 4 Display, 5 Graphics, 6 Audio, 7 Controls, 8 Gameplay, 9 Mods, 0 Launcher, K find, P presets, E engine setup, S save, Z undo, Y redo, D pin. On their own: Esc back, F1 help, F3 Play Hub, Tab next control, arrows to move or change a value, Enter or Space to press.](docs/media/keyboard.svg)

Every control works from the keyboard. If you learn only one shortcut, make it **Ctrl+K**: type `fov`, `canyon` or `max out`, press **Enter**, and you're at the setting, on the mission, or done. [Watch it](docs/media/screens/palette.gif) · [All shortcuts](docs/player-guide.md#keyboard-shortcuts)

## FAQ

<details>
<summary><b>Reborn doesn't find my game. What now?</b></summary>

Select **Choose folder** and point it at the folder that contains `Quake4.exe` and `q4base`. Disc installs work too. You can change it later under **Launcher → Game Folder → Browse**. Patch 1.4.2 or newer is recommended.

</details>

<details>
<summary><b>Can I still start the game from Steam or GOG Galaxy?</b></summary>

Yes. **Guard Outside the Launcher** is on by default and loads your settings however the game starts. Use Reborn's own **Play** button when you want asset packs, borderless mode or the badge in the game's menu.

</details>

<details>
<summary><b>What does it change on my disk, and can I undo it?</b></summary>

In the game folder, Reborn updates the game's config and adds a hardware marker, a startup line and a settings file. Mods you install through it get their own folders. The game's executable and original archives are never modified.

It backs up your config first. **Launcher → Config Backups** brings back any earlier copy, including the very first. [See every file, and how to remove Reborn](docs/player-guide.md#files-and-backups).

</details>

<details>
<summary><b>Does it go online?</b></summary>

Only when you ask it to: to download openQ4 or Real-ESRGAN, or to check for updates. Checking at startup is off until you turn it on. There is no account and no tracking.

</details>

<details>
<summary><b>Can I keep everything on a USB drive?</b></summary>

Yes. Put an empty file named `portable.txt` beside `Quake4Reborn.exe` before the first run. Reborn then keeps its profile, backups and packs in `Q4R-Data`, next to the program.

</details>

<a id="compatibility"></a>
<a id="roadmap"></a>

## Under the hood

![Data plate. Mass: 5.1 MB, one file, no installer. Runtime: none. Rated for: Windows XP SP3 to 11. Processor: any with SSE. Drawn by: the CPU. Originals: intact. Transmits: when asked. Fuel: your Quake 4, from GOG or Steam, not included.](docs/media/data-plate.svg)

Reborn is 35,000 lines of C++20 without a C runtime, a standard library or a UI framework. It draws every pixel of its own interface on the processor, from the lettering to the lit freight bay at the top of this page. That is how one file can run on Windows XP SP3 and on Windows 11.

Each build is [taken apart](tools/check_xp.py) to make sure no newer system call or processor instruction slipped in. Hands-on testing has focused on Windows 11, so reports from older systems are especially welcome.

<a id="contributing"></a>

### Build and contribute

```
build.cmd
```

You need Visual Studio 2022 or newer with **Desktop development with C++**, and Python 3. The result is `build\Quake4Reborn.exe`.

[Build and test guide](CONTRIBUTING.md) · [How Quake 4 really handles settings](docs/quake4-notes.md) · [Build status](https://github.com/Jared-woodruff/Quake-4-Reborn/actions/workflows/build.yml) · [Report a bug](https://github.com/Jared-woodruff/Quake-4-Reborn/issues/new/choose) · [Report a security issue](SECURITY.md)

<a id="license"></a>

---

<p align="center">
  <a href="#get-started"><img src="assets/emblem.png" width="72" alt="Back to Get started"></a><br>
  <strong>Made for everyone still fighting the Strogg.</strong>
</p>

Quake 4 Reborn is an unofficial fan project under the [GNU GPL v3](LICENSE). It includes no game files. Quake is a trademark of id Software LLC, a ZeniMax Media company. This project is independent of id Software, Raven Software, ZeniMax Media, Bethesda Softworks, GOG and openQ4.

[Artwork and credits](assets/ART.md) · [Font licences](assets/fonts)
