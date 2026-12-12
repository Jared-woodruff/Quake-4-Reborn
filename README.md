<p align="center">
  <img src="docs/media/eclipse-banner.svg" width="100%" alt="Quake 4 Reborn — Windows launcher">
</p>
<p align="center">
  <a href="https://github.com/Jared-woodruff/Quake-4-Reborn/releases/latest"><img src="docs/media/actions/download.svg" width="32%" alt="Download the latest release"></a>
  <a href="docs/player-guide.md"><img src="docs/media/actions/guide.svg" width="32%" alt="Player guide"></a>
  <a href="CHANGELOG.md"><img src="docs/media/actions/news.svg" width="32%" alt="What's new"></a>
</p>

**Quake 4 Reborn** is a free Windows launcher that remembers your settings. Play at your screen's native resolution, keep your field of view between sessions and try new textures without replacing the originals.

<p align="center">
  <strong>Windows XP SP3 to 11</strong> &nbsp; · &nbsp; <strong>GOG &amp; Steam</strong>
</p>

## Get started

1. With Quake 4 installed, **[download the latest ZIP](https://github.com/Jared-woodruff/Quake-4-Reborn/releases/latest)**, extract it anywhere and run `Quake4Reborn.exe`. No installer required.
2. **Choose your setup.** Reborn finds GOG and Steam installs and imports your settings. Review the suggested changes, then choose **Keep my settings** or **Max out**.
3. Press **Play Quake 4**. When you quit, Reborn shows you any settings the game changed.

<img src="docs/media/screens/home.jpg" width="100%" alt="Home shows your current resolution, anti-aliasing and field of view above a suggested Max out preset. Shortcuts below open Engine setup, Display, Settings Guard and Optimize.">

<sub>[What's new in 1.5.0](CHANGELOG.md) · [First run](docs/media/screens/welcome.jpg) · [Settings tour](docs/media/screens/tour.gif)</sub>

## Reinforcements · v1.5.0

Press **F3** to open the [Play Hub](docs/player-guide.md#play-hub). Choose a remaster, save your setup and compare two runs of Air Defense Bunker on your own PC.

[![Play Hub showing the 2× Reborn recommendation and a draggable material preview](docs/media/screens/play-hub.jpg)](docs/player-guide.md#build-your-remaster)

| I want to… | Open |
|---|---|
| Build a 2× or 4× remaster and compare the result | [Remaster](docs/player-guide.md#build-your-remaster) · [Benchmark](docs/player-guide.md#benchmark-and-missions) |
| Install a mod ZIP or restore a previous version | [Mod library](docs/player-guide.md#mod-library-and-collections) |
| Save my load order or share a setup | [Play profiles](docs/player-guide.md#play-profiles) |
| Pick up where I left off | [Continue campaign](docs/player-guide.md#continue-saves-and-screenshots) on Home |

<a id="features"></a>
<a id="the-problem"></a>
<a id="settings-guard"></a>

![01 · Settings Guard](docs/media/banners/guard.svg)

Choosing **Ultra** in Quake 4's Video Quality menu can put you back at **1024 × 768** with anti-aliasing off. Even a simple restart can reset a 110° field of view to 90°.

Reborn keeps a separate profile and backs up your game config. Say you liked the new mouse sensitivity but lost anti-aliasing. In the session report, pick **Keep game** for the mouse and **Restore mine** for anti-aliasing.

[Session report](docs/media/screens/session-report.jpg) · [Auto-restore](docs/player-guide.md#settings-guard) · [Why this happens](docs/quake4-notes.md#why-the-game-loses-settings)

<a id="optimizer"></a>

![02 · Optimize](docs/media/banners/optimize.svg)

**Max out** checks your display and graphics card to choose a resolution, refresh rate, texture quality and anti-aliasing level. It leaves your field of view, brightness, sound, mouse and key bindings alone.

Prefer to tune one thing at a time? **Optimize** flags problems and suggests fixes. Hover over any setting to see its default, your value and the performance cost in **Intel**.

Press **Ctrl+F** to find a setting or key binding and pin it for next time. Save your setup with **Ctrl+P** before trying Max out. **Ctrl+Z** takes you back in one step.

[Find and pin](docs/player-guide.md#find-and-pin) · [Compare presets](docs/player-guide.md#presets) · [Optimizer](docs/media/screens/optimize.jpg) · [Watch Fix all](docs/media/screens/fix-all.gif) · [All settings](docs/player-guide.md#settings)

<a id="asset-packs"></a>
<a id="remaster-textures"></a>
<a id="full-mods"></a>

![03 · Mods and textures](docs/media/banners/packs.svg)

Drop a `.pk4` or `.zip` onto the launcher to add an asset pack. Switch packs on and off, set their priority, or start a full mod from its own folder. Reborn keeps the packs separate from your game files.

**Remaster Textures** builds a 2× or 4× pack from your copy of Quake 4. Choose **Local** to work offline on the CPU or **Real-ESRGAN** for AI upscaling on a Vulkan-capable GPU with 64-bit Windows 7 or later.

Try **Effects** or **Reflections** at 2×, then open **[Material Studio](docs/player-guide.md#material-studio)**. Drag the divider across a texture or rotate both samples under the same light. Skip individual textures before building the pack.

**[Atmosphere](docs/player-guide.md#atmosphere)** offers four lighting profiles. Warm up a room with **Foundry** or bring out the edges of a dim corridor with **Beacon**. Save your lighting as a pack and switch it off whenever you want.

| [Material Studio](docs/media/screens/materials.gif) | [Atmosphere](docs/media/screens/lighting.gif) |
| :--- | :--- |
| [![Compare textures on an industrial panel](docs/media/screens/studio.jpg)](docs/media/screens/materials.gif) | [![Compare lighting on a simulated loading bay](docs/media/screens/atmosphere.jpg)](docs/media/screens/lighting.gif) |

<sub>Click either preview to watch the comparison. These examples use original sample art. Reborn builds packs from your own game files.</sub>

[Manage packs](docs/player-guide.md#asset-packs) · [Remaster textures](docs/player-guide.md#remaster-textures) · [Full mods](docs/player-guide.md#full-mods)

## Play with openQ4

Choose **openQ4** below **Mods** or press **Ctrl+E**. Download a verified Windows x64 package through **F3 → Engines**, or point Reborn at an existing installation. Keep your original Quake 4 installation selected for game data.

| [Engine setup](docs/openq4.md#choose-a-look) | [Advanced visuals](docs/openq4.md#advanced-visuals) |
| :--- | :--- |
| [![Engine setup with Vulkan and Enhanced selected](docs/media/screens/engine.jpg)](docs/media/screens/engine.jpg) | [![Cinematic with volumetric lighting, reflections and temporal AA](docs/media/screens/advanced.jpg)](docs/media/screens/advanced.jpg) |

Try **Classic** for crisp stencil shadows or **Enhanced** for soft shadows, GTAO and bloom. Under **Advanced**, choose **Balanced** for an 85% render scale or **Cinematic** for native resolution with reflections and bounced light. Both presets add experimental volumetric lighting.

**[Test setup](docs/openq4.md#test-before-applying)** checks your renderer, graphics settings and pack order in a separate profile. **[View values](docs/media/screens/startup-values.jpg)** shows what the client actually reported. Choose **Apply** when you're ready to switch. Each engine keeps its own settings and saves.

Use **[Visual packs](docs/openq4.md#visual-packs)** to try Atmosphere and remastered textures in openQ4. Choose a separate pack order, see which textures overlap and switch everything off for comparison. This experimental feature uses NTFS hard links to avoid a second copy of each archive.

[Watch the switch](docs/media/screens/switch-engine.gif) · [Compare pack priority](docs/media/screens/pack-order.gif) · [Setup guide](docs/openq4.md) · [Home with openQ4](docs/media/screens/openq4.jpg) · [What has been tested](docs/openq4.md#verification-status)

## FAQ

<details>
<summary><b>What if Reborn doesn't find my game?</b></summary>

Select **Choose folder** and point it at the folder containing `Quake4.exe` and `q4base`. You can change it later under **Launcher → Browse**. Patch 1.4.2 or newer is recommended.

</details>

<details>
<summary><b>Can I still use Steam or GOG Galaxy?</b></summary>

Yes. **Guard Outside the Launcher** is on by default and loads your saved settings when the game starts. Use Reborn's **Play** button for asset packs, the in-game badge and the session report.

</details>

<details>
<summary><b>What changes on disk? Can I undo it?</b></summary>

Reborn updates the game config and hardware detection marker. The optional guard adds a startup instruction and a settings file. The game executable and original archives stay intact.

Use **Launcher → Config Backups** to restore an earlier config. [See every file and how to remove Reborn](docs/player-guide.md#files-and-backups).

</details>

<details>
<summary><b>Can I keep everything on a USB drive?</b></summary>

Yes. Put an empty `portable.txt` beside `Quake4Reborn.exe` before the first run. Reborn will put its profile, backups and packs in `Q4R-Data` beside the executable.

</details>

<a id="compatibility"></a>
<a id="under-the-hood"></a>
<a id="roadmap"></a>
<a id="contributing"></a>

## Build and contribute

The launcher is a single 32-bit C++ executable with a software-rendered interface. Run `build.cmd` with Visual Studio 2022 or newer, **Desktop development with C++** and Python 3. The result is `build\Quake4Reborn.exe`.

The default build runs an [XP compatibility check](tools/check_xp.py). Hands-on testing has focused on Windows 11. Reports from older systems are especially useful.

[Build and test guide](CONTRIBUTING.md) · [Build status](https://github.com/Jared-woodruff/Quake-4-Reborn/actions/workflows/build.yml) · [Report a bug](https://github.com/Jared-woodruff/Quake-4-Reborn/issues/new/choose) · [Report a security issue](SECURITY.md)

<a id="license"></a>

---

<p align="center">
  <a href="#get-started"><img src="assets/emblem.png" width="64" alt="Back to Get started"></a><br>
  <strong>Made for everyone still fighting the Strogg.</strong>
</p>

Quake 4 Reborn is an unofficial fan project under the [GNU GPL v3](LICENSE). It includes no game files. Quake is a trademark of id Software LLC, a ZeniMax Media company. This project is independent of id Software, Raven Software, ZeniMax Media, Bethesda Softworks and GOG.

[Artwork and credits](assets/ART.md) · [Font licences](assets/fonts) · [Game research](docs/quake4-notes.md)
