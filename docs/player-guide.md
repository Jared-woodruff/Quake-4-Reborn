[![Quake 4 Reborn — back to the README](media/masthead.svg)](../README.md)

# Player guide

Everything Reborn can do, sorted like its sidebar. New here? Read [First launch](#first-launch), then go and play. The rest will be here when you want it.

| Play | Tune | Extend | Look after |
| :--- | :--- | :--- | :--- |
| [First launch](#first-launch) | [Settings](#settings) | [Asset packs](#asset-packs) | [Settings Guard](#settings-guard) |
| [Getting around](#getting-around) | [Live previews](#live-previews) | [Remaster Textures](#remaster-textures) | [Files and backups](#files-and-backups) |
| [Keyboard shortcuts](#keyboard-shortcuts) | [Presets](#presets) | [Atmosphere](#atmosphere) | [Removing Reborn](#removing-reborn) |
| [Play Hub](#play-hub) | [Optimize](#optimize) | [Full mods](#full-mods) and [openQ4](#openq4) | [Troubleshooting](#troubleshooting) |

## First launch

1. [Download the release ZIP](https://github.com/Jared-woodruff/Quake-4-Reborn/releases/latest), extract it anywhere and run `Quake4Reborn.exe`. There is no installer. For a [portable setup](#files-and-backups), create an empty `portable.txt` beside it first.
2. Reborn looks for the GOG and Steam editions of Quake 4. If it can't find yours, select **Choose folder** and open the folder that contains `Quake4.exe`. To switch copies later, use **Launcher → Game Folder → Browse**.
3. **Keep my settings** starts with the config and key bindings you already have. **Max out** applies the changes on the card. It leaves your field of view, brightness, sound, mouse and keys alone, and one undo takes it all back.

![The welcome screen lists what Max out would change for this PC: display, image quality and detail.](media/screens/welcome.jpg)

### Home

![Home with Play Quake 4, Maxed out and Play Hub. A strip along the bottom shows mission 13 of 29 and a Continue button above four panels.](media/screens/home.jpg)

| On Home | What it does |
| :--- | :--- |
| **Play Quake 4** | Starts the game with your profile. The line below shows the resolution, anti-aliasing and field of view you'll get. |
| **Max out** | Applies the best picture your PC can run, which is the line under it. With nothing left to raise, it reads **Maxed out**. |
| **Continue** | Loads your newest save. The strip shows how far into the campaign you are. |
| The four panels | Open the engine, your display, Settings Guard and Optimize. |

<details>
<summary><b>System requirements and download checks</b></summary>

- Use your own copy of Quake 4, preferably patched to **1.4.2 or later**. Development began with GOG 1.4.3.
- The 32-bit launcher targets **Windows XP SP3, Vista, 7, 8, 8.1, 10 and 11**, on 32-bit or 64-bit systems with SSE. It needs no separate runtime. The standard build includes an [XP compatibility check](../tools/check_xp.py). Hands-on testing has focused on Windows 11.
- [Real-ESRGAN](#remaster-textures) and [openQ4](openq4.md) need more. Everything else works without them.
- Windows may flag an unsigned download. The release page lists a SHA-256 checksum for the ZIP. To compare it in PowerShell, run `Get-FileHash .\Quake4Reborn-1.6.0.zip` from the download folder, substituting the filename you downloaded. If it differs, discard the ZIP.

</details>

## Getting around

The sidebar sorts the pages into **Play**, **Tune** and **Extend**. The bar at the bottom starts the game from any page. It also shows what is running in the background, such as a remaster or a download, with a button to stop it.

The title bar holds the search, undo and redo, and a light that tells you how things stand. Reborn saves by itself a moment after every change, and **Ctrl+S** saves at once. If the light turns red and **Retry save** appears, check the game and launcher folders for free space and write access, then select it. Keep the launcher open until the save finishes.

Make the window as large as you like. The interface grows with it.

### Find and pin

Press **Ctrl+K** or select the search field in the title bar. It takes you to a setting, and it does things too.

[![Search results for mouse settings, each with its page and its current value. One is pinned.](media/screens/find.jpg)](media/screens/palette.gif)

| Type | Then press Enter to |
| :--- | :--- |
| `fov`, `r_multiSamples`, `mouse` | Jump to that setting. The list already shows its current value. |
| `max out`, `fix`, `undo` | Do it, there and then. |
| `canyon`, `saves`, `benchmark` | Open that mission or that part of the Play Hub. |
| `space`, `mouse 2` | See what the key does, and change it. |

**Tab** moves between **All**, **Actions**, **Settings**, **Play** and **Pinned**. Select a star or press **Ctrl+D** to pin a result, and it comes first from then on. Choosing an advanced setting shows the advanced controls for that visit only.

[Watch Ctrl+K at work](media/screens/palette.gif)

<a id="shortcuts"></a>

### Keyboard shortcuts

![A keyboard with every shortcut lit. The table below lists them all.](media/keyboard.svg)

| Press | To |
| :--- | :--- |
| **Ctrl+1** to **Ctrl+9**, then **Ctrl+0** | Open Home, Play Hub, Optimize, Display, Graphics, Audio, Controls, Gameplay, Mods or Launcher |
| **Ctrl+Tab** or **Ctrl+Shift+Tab** | Open the next or the previous page |
| **F3** | Open the Play Hub where you left it |
| **Ctrl+K** | Find anything, and do it |
| **Ctrl+D** | Pin the selected search result |
| **Ctrl+P**, then **Ctrl+Enter** | Open your presets, then load the selected one |
| **Ctrl+Z** | Undo |
| **Ctrl+Y** or **Ctrl+Shift+Z** | Redo |
| **Ctrl+S** | Save now |
| **Ctrl+E** | Open the engine setup |
| **F1** | [Show these shortcuts](media/screens/shortcuts.jpg) in the launcher |
| **Tab** and **Shift+Tab** | Go to the next or the previous control |
| **Arrow keys** | Move through a list, or change the selected value |
| **Enter** or **Space** | Press the selected control |
| **Page Up** and **Page Down** | Scroll |
| **Esc** | Close a list or a dialog, or go Home |

In a text field, hold **Shift** with the arrow keys to select. **Ctrl+A**, **Ctrl+C**, **Ctrl+X** and **Ctrl+V** work as usual.

## Play Hub

Press **F3** or select **Play Hub** in the sidebar.

[![The campaign as a route of 29 missions. Thirteen are lit. The selected mission offers Continue, Start mission, its lighting and an overlay.](media/screens/play-hub.jpg)](media/screens/hub.gif)

[Watch a visit to the hub](media/screens/hub.gif)

<a id="benchmark-and-missions"></a>

### Missions

The missions behind you are lit, and the brightest one is where you are. Select any of them to see what you can do there.

| Choice | What it does | Needs |
| :--- | :--- | :--- |
| **Continue** or **Load autosave** | Loads the save the game made when you entered this mission | |
| **Start mission** | Begins this mission with standard equipment | openQ4 |
| **Lighting** | Gives this mission a look of its own. **Clear** has no glow and no haze, **Soft glow** adds bloom, and **Volumetric** lets light hang in the air. | openQ4 |
| **Overlay** | Shows the frame rate, or detailed timing and memory counters, while you play | openQ4 |

"openQ4" here means version 0.15 or newer, [selected as your engine](openq4.md). A mission's lighting applies when you start it or load its autosave, and stays until you quit the game. **As set** goes back to your usual openQ4 choices.

### Continue, saves and screenshots

| Saves | Gallery |
| :--- | :--- |
| ![Five saves with thumbnails. The selected one can be loaded, copied or backed up.](media/screens/saves.jpg) | ![A large screenshot beside twelve small ones, with a Compare two button.](media/screens/gallery.jpg) |

**Continue** picks your newest save. Quake 4, openQ4 and every mod keep their own saves, so the list follows the engine and mod you have selected. Reborn can't tell whether a save still fits after an engine or mod update.

- **Load save** starts the game from the save you selected.
- **Back up** puts a copy, with its picture, in **Backups**. There it stays, whatever happens to the original. **Restore** brings it back under a new name.
- **Save a copy** keeps a second one beside the original. Existing saves are never overwritten.

Your progress follows the last mission you entered, so replaying an old one can move it back. Play time counts while Reborn stays open. Choose **Minimize** or **Stay open** under **Launcher → When the Game Starts** to keep it counting.

**Gallery** shows the screenshots you took in the game. Select **Compare two**, pick a second picture and drag the divider.

### Mod library and collections

Drop a mod's ZIP anywhere on the window, or select **Install ZIP** under **Mods**. Reborn shows the name, the version and the folder it will use before it touches anything.

![The mod library lists the campaign and three installed mods. The selected one can be played or set for Home.](media/screens/mod-library.jpg)

- **Play** starts the mod with retail Quake 4, whichever engine you had selected. **Use on Home** makes Home's big button start it from now on. Choose the campaign to go back.
- **Check conflicts** lists the files a mod shares with the packs you have switched on. The mod wins, and overlaps are often intended.
- Installing a newer version archives the old folder and carries your settings, saves and screenshots over.
- **Uninstall** asks twice, then moves the mod to `Reborn-archive` beside `q4base`. Archived versions wait at the end of the list with a **Restore** button. Reborn never moves mods you installed by hand.

**Collections** puts all parts of a remaster under one switch, for the engine you have selected. A collection with parts missing can't be switched on. **Order and details** opens the individual files.

<details>
<summary><b>What a mod's ZIP should look like</b></summary>

- One folder of `.pk4` files, or `.pk4` files at the top level. In the second case the ZIP's own name becomes the folder name.
- Folder names of up to 48 plain characters. Version numbers such as `Mod_1.2` are fine.
- Optional extras: `description.txt`, `version.txt`, `cover.png` or `cover.tga`, and readme and license files.
- An ordinary, unencrypted ZIP with up to 256 `.pk4` files, 1 GB per file and 3 GB in total.

For native code, loose files or several folders, follow the author's installation guide. A ZIP of textures without `.pk4` files goes to your [asset packs](#asset-packs) instead. Only install mods you trust.

</details>

### Play profiles

A play profile is a whole setup under one name: settings, engine, mod and the order of your packs. Name yours under **Profiles**, select **Save profile**, and switch back with **Load**. The line under each name tells you what it holds. Undo returns the previous setup, engine and packs included.

![Three saved profiles with their engine, resolution and anti-aliasing, beside the current setup and a field to name it.](media/screens/play-profiles.jpg)

**Export to a file** makes a `.q4r` file to share. It leaves out what is yours: your player name, mouse sensitivity, volumes, resolution and window mode. Whoever loads it keeps their own. Key bindings, file paths, extra arguments, saves and the packs themselves are never included, so the other player needs the same mod and packs. **Import file** adds a profile to the list without applying it.

### Build your remaster

Let Reborn rebuild every texture and set up the engine to show them off.

![Three editions side by side. Reborn, every texture at 2x, is marked best for this PC.](media/screens/build-remaster.jpg)

| Edition | Textures | Size | Time |
| :--- | :--- | :--- | :--- |
| **Original** | The game's own, with your packs switched off | Nothing to build | Seconds |
| **Reborn** | 2× AI, up to 2,048 px | About 3.6 GB | 1 to 4 hours |
| **Reborn Ultra** | 4× AI, up to 4,096 px | About 15 GB | 2 to 8 hours |

The launcher marks the edition that suits your graphics card. Ultra wants 8 GB of video memory, or 12 GB on a desktop larger than 3000 × 1800. Below 4 GB, or on a PC that can't run openQ4 or Real-ESRGAN, stay with Original, or make smaller packs in [Remaster Textures](#remaster-textures).

**Build it** downloads openQ4 and Real-ESRGAN if you don't have them, checks both files, and works from your own copy of the game. Stay on the page until the downloads finish. After that you can use the launcher as usual, stop whenever you like and carry on later. Allow 9 GB of free space for Reborn or 32 GB for Ultra.

<details>
<summary><b>The look these editions use</b></summary>

Vulkan, full render scale, soft shadow maps, GTAO, High SMAA, 16× anisotropic filtering and soft particles. Bloom, motion blur, reflections, bounced light, HDR tone mapping, temporal AA and MSAA start switched off. **Add volumetric light** turns on light shafts. You can change all of it in the [engine setup](openq4.md#choose-a-look) afterwards.

If your library already holds a complete Refined set, Reborn offers to use it. Building again replaces the parts of the old one, so copy those files first if you want to keep both.

</details>

### Benchmark

**Run the benchmark** plays Quake 4's first mission twice in openQ4, out of sight and without sound: once with classic settings, once with yours. Then drag the divider to compare the two pictures. It needs openQ4 0.15 or newer to be installed, but not selected.

![A finished benchmark: one scene split between the classic look and yours, what yours costs per frame, and bars for frames per second, average frame and slowest 5 percent.](media/screens/benchmark.jpg)

The scene and the numbers in this picture are a sample, not a measurement.

| Result | How to read it |
| :--- | :--- |
| **What your look costs** | The extra time for each frame. 60 frames per second leave 16.7 ms for one. |
| **Frames per second** | The average over the whole run |
| **Average frame** | How long a frame took. Lower is better. |
| **Slowest 5%** | 95 of 100 frames were at least this quick. A high number here is what you feel as stutter. |

Both runs use a 1280 × 720 picture and a fixed simulation step, which can hold the frame rate back. Use the numbers to compare setups on your own PC. They don't predict the frame rate at your resolution.

### Engines, updates and help

![Engines shows what Play uses, the openQ4 builds you can download and a check for launcher updates.](media/screens/engines.jpg)

**Engines** lists the official openQ4 builds. **Download** fetches one and checks it against its published checksum, and **Use** switches to it. Your previous build stays installed. The same page can check for a newer launcher. It asks GitHub only when you select **Check now** or switch on **Check when Reborn starts**.

**Help** answers common questions offline. Type a word such as `saves` or `frame rate`. Menu sounds and ambient music are there as well, both off until you want them.

## openQ4

[openQ4](https://github.com/themuffinator/openQ4) is an independent engine that plays your copy of the game with Vulkan, soft shadows and modern lighting. It is optional, and your original game stays one switch away.

1. Open **F3 → Engines** and **Download** a build, or choose **openQ4** in the sidebar and select a copy you already have.
2. Press **Ctrl+E**. Leave everything on **In game** for the first launch, or start with the **Classic** or **Enhanced** look.
3. Use **[Test setup](openq4.md#test-before-applying) → Run test** to see whether it starts and what it really uses.
4. **Apply** switches the Play button to openQ4. To go back, select **Quake 4 → Apply**.

[![Engine setup with openQ4 selected, Vulkan, soft shadow maps, GTAO, Ultra SMAA and bloom](media/screens/engine.jpg)](media/screens/switch-engine.gif)

The other settings pages, Settings Guard, mods and the session report belong to retail Quake 4. [Read the openQ4 guide](openq4.md) for looks, advanced lighting, packs and saves.

## Settings

| Page | What you change there |
| :--- | :--- |
| [Display](media/screens/display.jpg) | Window mode, resolution, refresh rate, anti-aliasing, field of view and brightness |
| [Graphics](media/screens/graphics.jpg) | Textures, lighting, shadows and effects. The quality presets leave your resolution and anti-aliasing alone. |
| [Audio](media/screens/audio.jpg) | Volumes, OpenAL 3D sound, EAX and voice chat |
| [Controls](media/screens/controls.jpg) | Mouse, movement and two keys for each of 52 actions |
| [Gameplay](media/screens/gameplay.jpg) | Crosshair, HUD, weapon position and your multiplayer name |
| [Launcher](media/screens/launcher.jpg) | Settings Guard, how the game starts, backups and the launcher itself |

Each page has tabs that jump to a section. An amber dot marks a setting that differs from Reborn's recommendation. **Use recommended** changes that one, and **Use all recommended** the whole page. **Show advanced settings** at the end of a page adds the expert options.

[Take the tour](media/screens/tour.gif)

### Live previews

Point at a setting, or move to it with the keyboard, and the panel on the right shows what it does.

![The preview follows the pointer: field of view, anti-aliasing, shadows and normal mapping, each compared with a divider.](media/screens/previews.gif)

| On this page | You see |
| :--- | :--- |
| **Display** and **Graphics** | A freight bay, drawn twice and split down the middle. The corners say what each side shows. Move the pointer over the picture to slide the divider. |
| **Audio** | A room seen from above, with the speakers that play |
| **Controls** | How far your mouse moves for a full turn, or the key on a keyboard |
| **Gameplay** | Your crosshair, HUD and weapon as they will appear |

Below the picture are the game's default, the recommendation, your own value and what the setting costs in performance. The launcher draws all of this itself, without any art from the game. Take it as a guide to the kind of change rather than a screenshot of Quake 4.

### Good to know

- **Borderless** covers the screen like fullscreen, but Alt+Tab is instant. It works when you start the game with Reborn.
- **Refresh rate**: the game moves in 60 steps per second. 60, 120 and 180 Hz show them evenly, which is why Max out can pick 120 Hz on a 144 Hz monitor.
- **Anti-aliasing**: Reborn asks your graphics driver what it supports. Asking for more can drop the game to 640 × 480.
- **Key bindings**: select a slot and press a key or a mouse button. Right-click clears it. Names follow your keyboard layout, and **Reset to defaults** reads the bindings from your own copy of the game.
- **Crosshair Style** offers the 18 crosshairs in the game, previewed in your colour.
- **Extra Arguments** go to the game's command line. Keep quotes around values with spaces. Quake 4 reads only the first 64 words, and Reborn warns you when yours don't fit.

### Presets

Presets keep complete setups side by side. Open them with **Ctrl+P**.

1. Enter a name such as `Campaign` and press **Enter**. Reborn saves your game settings, window mode and key bindings. Mods and launcher options stay out of it.
2. Try **Max out**, or change what you like. Save a second preset if you want to keep both.
3. Select the first one again to see every difference. Clear **Include bindings** to keep your current keys.
4. **Load preset** or **Ctrl+Enter** switches over.

![The Windowed preset compared with the current setup, line by line, including two key bindings.](media/screens/presets.jpg)

**Update** replaces the selected preset with your current setup, and **Delete** removes it. Both ask first. There is room for 32.

### Undo and redo

**Ctrl+Z** takes back your last change, and **Ctrl+Y** repeats it. A slider drag, a preset, **Fix all** and **Max out** each count as one step. The message that confirms a larger change has an **Undo** button as well.

Reborn remembers 32 steps while it runs. Switching game folders, re-importing, restoring a backup and accepting a session report start over. For anything older, use [Config Backups](#files-and-backups). Undo can't bring back a preset you deleted.

## Settings Guard

Change what you like in the game's own menus. You don't have to remember what else they reset.

Reborn keeps its own profile. Before each launch it backs up the game's config, merges your settings into it and passes along the ones Quake 4 always forgets, such as the field of view. After you play, it compares.

[![A session report with four changes. Anti-aliasing and texture size are set to be restored, the new mouse sensitivity and key are kept.](media/screens/session-report.jpg)](media/screens/after-play.gif)

**Green** is your value, **amber** is what the game wrote. Choose **Keep game** or **Restore mine** for each line and select **Apply choices**, or decide them all at once with **Keep all** or **Restore all**. [Watch it happen](media/screens/after-play.gif).

Would you rather not be asked? Set **Launcher → After You Play** to **Restore** or **Keep**.

### Starting from a shortcut, GOG or Steam

**Guard Outside the Launcher** is on by default. It adds one line, `exec q4reborn.cfg`, to the game's `autoexec.cfg`, so your settings load however the game starts. Reborn reports what such a session changed the next time you open it. Switching the guard off removes the line and the file.

Start the game with Reborn's **Play** button when you want your packs, borderless mode or the Reborn badge on the game's menu and loading screens.

[Why the game loses settings](quake4-notes.md#why-the-game-loses-settings) · [How Reborn applies your profile](quake4-notes.md#how-the-launcher-enforces-settings)

## Optimize

Optimize compares your profile with your screen, graphics driver and sound setup. Red is a problem, amber a recommendation and blue a tip.

[![Optimize found four things to fix, from shrunken textures to a resolution that isn't the screen's own.](media/screens/optimize.jpg)](media/screens/fix-all.gif)

**Fix** handles one line. **Fix all** takes the problems and recommendations and leaves the tips to you. Each fix is an ordinary setting that you can change again.

**Max out** goes further:

- Your screen's own resolution, in borderless mode if you use it and otherwise in fullscreen, at a refresh rate that shows the game's 60 steps per second evenly
- V-sync, and as much anti-aliasing as your driver and video memory allow
- Every light and effect, and Ultra textures on cards with 2 GB or more. It never lowers a texture setting.

Field of view, brightness, gamma, sound, mouse, HUD and keys stay as they are.

[Watch Max out](media/screens/max-out.gif) · [Watch Fix all](media/screens/fix-all.gif) · [The offer after a new monitor](media/screens/new-display.jpg)

<details>
<summary><b>Why do textures look soft, even at Ultra?</b></summary>

Quake 4 can misread the memory of a modern graphics card and shrink its textures. Reborn makes sure the game finds a `config.spec` file, so it doesn't run that detection again.

The game also halves some textures even at Ultra. With uncompressed Ultra textures, Reborn passes `r_skipDownsize 1` to keep the originals. This takes more video memory. A pack with precompressed DDS textures can change which settings apply. **Graphics → Texture Quality** tells you when that is the case.

</details>

<details>
<summary><b>What happens when I change my monitor or graphics card?</b></summary>

Reborn notices. A new display brings an offer to update the resolution and refresh rate, and a new graphics card a fresh look at Max out. It asks once, and only if something would change. Running a laptop on battery doesn't count as a new display.

</details>

## Asset packs

Use a pack for replacement textures, models or sounds. For a mod with a folder of its own, see [Full mods](#full-mods).

1. Drop a `.pk4` or `.zip` on the window, or open **Mods → Asset Packs** and select **Add pack**. Folders such as `textures` and `models` belong at the top level of the archive.
2. Switch on the packs you want. When two of them replace the same file, the **higher pack wins**. Move them with the arrows.
3. Start the game with Reborn. To compare, switch the pack off and start again.

![Four asset packs with their order and switches. The panel lists what the selected pack contains.](media/screens/mods.jpg)

Reborn copies packs into its own library, so the game folder stays as it is. It turns away files it can't read, and packs that contain programs or override protected settings. Removing a pack sends the library's copy to the Recycle Bin. On a drive without one, Reborn asks before deleting it.

openQ4 has its own list, with its own order. Choose image packs for it under **Engine setup → [Visual packs](openq4.md#visual-packs)**.

## Remaster Textures

Make a pack from the textures in your own copy of Quake 4. Start with a small group, look at it in the game, then go bigger.

1. Open **Mods → Remaster Textures** and choose how to enlarge. **Local** works offline on the processor. **Real-ESRGAN** redraws detail with AI on a Vulkan graphics card, with 64-bit Windows 7 or newer. **Download** fetches it (45 MB) and checks the file, or use **Choose folder** for a copy you have.
2. Choose a group and a size. **Weapons** takes a few minutes and you'll look at the result for the whole game. There are also **Characters**, **Levels**, **Effects**, **Reflections**, **Menus** and **Everything**.
3. Pick a finish and select **Preview** to judge it in [Material Studio](#material-studio).
4. **Start remaster**. The finished pack goes into your library, switched on. **Stop** keeps what is done, and **Carry on** picks it up again, even after you close the launcher. **Discard** deletes the unfinished work.

![A remaster of everything at 2x, 40 percent done. The bar at the bottom shows its progress on every page.](media/screens/remaster.jpg)

| Detail | Largest side | Everything needs about | Time for everything |
| :--- | :--- | :--- | :--- |
| 2× | 2,048 px | 3.6 GB | 1 to 4 hours |
| 4× | 4,096 px | 15 GB | 2 to 8 hours |

Times depend on your graphics card, and a fast one can be done sooner. Allow extra space for work files. **4× can use four times the video memory of 2×.** If the game runs out of memory, go back to 2×.

A pack that finishes while you play is added when you quit. If another file already has its name, move that one out of the library and select **Try again**. To use the pack in openQ4, add it under **Engine setup → Visual packs**.

Reborn rebuilds normal maps, alpha masks and mipmaps, then stores everything in the game's own formats. It only reads the original archives. **Keep generated packs for yourself.** They contain artwork from the game.

[How packs load](quake4-notes.md#asset-packs-fs_devpath) · [The same jobs from Python](../tools/remaster/README.md)

### Material Studio

See a texture beside its remaster before you build anything. The picture on the right is decoded from the very file the pack would contain. An AI preview can take a few seconds.

![A steel hatch compared with a divider, then wrapped around two spheres that turn under a moving light.](media/screens/materials.gif)

| View | How to use it |
| :--- | :--- |
| **Flat** | Drag the divider. Scroll to zoom up to 8×, drag with the right button to pan, and double-click to reset. |
| **Lit** | Select a normal map and move the pointer to move the light. Look for fine relief without harsh edges. |
| **Sphere** | Drag to turn both samples, or use **←** and **→**. Move the pointer to change the light. |

Search for a file, a folder or a kind of map, such as `normal`, `specular` or `effect`.

**Classic** keeps the plain enlargement. **Refined** adds local contrast, slightly deeper relief and cleaner highlights. **Strong** takes that further. Interface art and masks are left alone. The light and the spheres are only there to inspect the surface, since the game brings its own lighting.

**Skip texture** leaves a file out of future packs. To bring it back, select **Skipped**, then **Include texture**. **Apply** saves your choices, and **Cancel** or **Esc** drops them. An unfinished remaster carries on with the choices it started with.

The footer estimates the size of the whole pack, and the video memory for the selected texture. The hatch in these pictures is sample art, so this guide contains nothing from the game.

## Atmosphere

Change the light in the whole game with one small pack. Open **Graphics → Lighting → Atmosphere → Edit lighting**.

[![A loading bay, half in its original light and half in the warm Foundry profile](media/screens/atmosphere.jpg)](media/screens/lighting.gif)

[Watch the comparison](media/screens/lighting.gif)

| Key | Profile | Try it for |
| :--- | :--- | :--- |
| **1** | Foundry | Amber light with darker edges |
| **2** | Cold Steel | Cool light that spreads across metal |
| **3** | Blacksite | Tighter beams and deep shadows |
| **4** | Beacon | More light in dark corridors |

1. **Compare.** Drag the divider, and double-click to centre it. **Scene** shows the light on a sample loading bay. **Light map** shows the original image beside the one that goes into the pack. **←** and **→** move to another map.
2. **Tune.** **Power** sets the intensity. **Spread** brightens or darkens the edge of the beam. **Warmth** goes from cool on the left to warm on the right. All light maps get the same treatment, and **Reset** starts over.
3. **Build pack** adds the pack to your library, switched on. Start the game with Reborn to see it. The light maps combine with each level's own lights, so the effect varies from room to room.
4. **Change your mind.** Open the editor again and select **Update pack**, or switch Atmosphere off in Graphics or Mods to get the original light back.

Atmosphere works offline and reads the light maps from your own installation. It leaves the flashlight, fog and fire alone. If another pack changes the same lights, the higher one wins.

## Full mods

A full mod has its own folder beside `q4base`. Reborn finds it by itself and lists it under **Mods → Mod Folders**, with the name from its `description.txt`. **Play** starts it.

![Three mods from the game folder, each with its own Play button.](media/screens/mod-folders.jpg)

Your settings, packs and session report come along. Each mod keeps its own config, which Reborn backs up first. When a mod and a pack replace the same file, the **mod wins**.

Mods run on retail Quake 4. With openQ4 selected, the button here reads **Retail only**. Playing a mod from the [Mod library](#mod-library-and-collections) switches back to retail for you. The library also installs, updates and restores mods from ZIP files.

## Files and backups

**Launcher → Launcher Data → Open folder** shows where everything lives. By default that is `%APPDATA%\Quake 4 Reborn`. If a file named `portable.txt` or a folder named `Q4R-Data` sits beside the program, Reborn uses `Q4R-Data` instead.

To go back to an earlier game config, open **Launcher → Config Backups** and select **Restore** beside a date, or beside **Original config**, the copy from before Reborn first touched it. Your current config is backed up first, and the restored one becomes your profile. Reborn keeps the last 30.

<details>
<summary><b>What Reborn writes into your Quake 4 folder</b></summary>

| File or folder | Why |
| :--- | :--- |
| `q4base\Quake4Config.cfg` | Your settings, merged into the game's own config after a backup |
| `q4base\config.spec` | Created only if it is missing, to stop the game from detecting your hardware again |
| `q4base\autoexec.cfg` and `q4base\q4reborn.cfg` | One line and one file for **Guard Outside the Launcher** |
| A mod's config and `config.spec` | The same, for a mod you start with Reborn |
| New mod folders and `Reborn-archive` | Mods you install, update or uninstall with the Mod library |
| Files in `savegames` | Copies you ask Reborn to make or restore |

Reborn never changes `Quake4.exe` or the game's original archives, and it never reads your CD key. In a folder that Windows protects, such as `Program Files`, the game's config can live in your user profile's VirtualStore. Reborn follows it there.

</details>

<details>
<summary><b>What is in the launcher's own folder</b></summary>

**Settings and history**

- `profile.cfg` holds your settings and key bindings, and `presets\` your named setups.
- `launcher.ini` remembers options, pins, the window and your hardware. `launcher.log` and `gpu.ini` hold the activity log and details of your graphics card.
- `backups\` holds dated copies of the config, `Quake4Config-original.cfg` and a folder for each mod.
- `snapshot.cfg`, `snapshot-mod.cfg` and `snapshot-game.txt` record what Reborn last wrote, so it can tell what the game changed.

**Play Hub**

- `PlayProfiles\` and `Exports\` hold your play profiles and the files you made to share.
- `Save backups\` keeps save copies, separated by game, engine and mod.
- `Engines\` holds downloaded openQ4 builds, and `openQ4\` that engine's settings and saves.
- `capture\` and `checks\` hold benchmark pictures, test profiles and logs.

**Packs and tools**

- `mods\q4base\` holds the packs that are on, and `mods\disabled\` the ones that are off.
- `remaster\` holds unfinished work until its pack is ready. `tools\realesrgan\` holds the upscaler.

</details>

### Removing Reborn

1. Switch off **Launcher → Guard Outside the Launcher**. This removes the line and the file from your game.
2. To get your first config back, select **Restore** beside **Original config** under **Config Backups**.
3. Copy out what you want to keep from the launcher's folder: presets, packs, `Save backups` and `openQ4`, which holds that engine's settings and saves.
4. Close Reborn, then delete the program and its folder.

Mods you installed, `Reborn-archive` and `config.spec` stay in the Quake 4 folder. Delete them by hand if you no longer want them.

## Troubleshooting

**F3 → Help** answers these inside the launcher, with a button that takes you to the right page.

| What you see | What to do |
| :--- | :--- |
| **The picture is stretched or blurry** | Open **Optimize** and check the resolution, aspect ratio and textures. Reborn also stops Windows from scaling the game when display scaling is above 100%. |
| **The game dropped to 640 × 480** | It couldn't open its window. Lower the anti-aliasing under **Display**, then choose your resolution again. **This PC** on the Optimize page shows what your driver supports. |
| **I edited the config by hand** | Use **Launcher → Maintenance → Re-import from Quake 4** to take your edits into the profile. |
| **My saves are missing** | Quake 4, openQ4 and every mod keep their own. Select the engine and mod you played. |
| **Packs don't show up in the game** | Packs load only when you start the game with Reborn's Play button. |
| **Windows asks for administrator rights** | Reborn doesn't need them. If you set `Quake4.exe` to run as administrator, Reborn respects that. |
| **The launcher feels slow on an old PC** | Switch off **Launcher → Animations**. |

Something else? Open **Launcher → Launcher Data → Open log**, remove any personal paths, and send it with your Windows version, launcher version and game edition in a [bug report](https://github.com/Jared-woodruff/Quake-4-Reborn/issues/new/choose).

[Back to the README](../README.md) · [Play with openQ4](openq4.md) · [Game research](quake4-notes.md) · [Contributing](../CONTRIBUTING.md)
