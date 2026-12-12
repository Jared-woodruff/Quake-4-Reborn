[![Quake 4 Reborn — back to the README](media/masthead.svg)](../README.md)

# Player guide

[First launch](#first-launch) · [Play Hub](#play-hub) · [openQ4](#openq4) · [Settings](#settings) · [Find](#find-and-pin) · [Presets](#presets) · [Settings Guard](#settings-guard) · [Optimize](#optimize) · [Asset packs](#asset-packs) · [Atmosphere](#atmosphere) · [Remaster textures](#remaster-textures) · [Full mods](#full-mods) · [Backups](#files-and-backups) · [Troubleshooting](#troubleshooting)

## First launch

[Download the release ZIP](https://github.com/Jared-woodruff/Quake-4-Reborn/releases/latest), extract it and run `Quake4Reborn.exe`. If you want a portable setup, create an empty `portable.txt` next to the executable **before** you start it.

Reborn looks for the GOG and Steam editions of Quake 4. If it can't find your installation, select **Choose folder** and open the folder containing `Quake4.exe`. To switch copies later, use **Launcher → Game Folder → Browse**.

![The welcome screen compares your imported settings with the changes Max out would make.](media/screens/welcome.jpg)

**Keep my settings** starts with your existing config and key bindings. **Max out** applies the changes shown in the preview. You can run it later from **Home** or **Optimize**.

On Home, the line under **Play Quake 4** shows what you'll use now. The line under **Max out** shows what your PC could run. Pick any of the four panels at the bottom to jump to its settings.

<details>
<summary><b>System requirements and download checks</b></summary>

- Use your own copy of Quake 4, preferably patched to **1.4.2 or later**. Development began with GOG 1.4.3.
- The 32-bit launcher targets **Windows XP SP3, Vista, 7, 8, 8.1, 10 and 11**, on 32-bit or 64-bit systems with SSE. It needs no separate runtime. The standard build includes an [XP compatibility check](../tools/check_xp.py). Hands-on testing has focused on Windows 11.
- [Remaster Textures](#remaster-textures) has additional requirements. You can use the rest of the launcher without Real-ESRGAN.
- Windows may flag an unsigned download. The release page lists a SHA-256 checksum for the ZIP. To compare it in PowerShell, run `Get-FileHash .\Quake4Reborn-1.5.0.zip` from the download folder, substituting the filename you downloaded. If it differs, discard the ZIP.

</details>

## openQ4

Choose **openQ4** below **Mods** or press **Ctrl+E**. **Graphics** and **Display** also have an **openQ4 settings** button. The other controls on those pages still change retail Quake 4.

1. Use **[F3 → Engines](openq4.md#install-or-update-in-reborn)** to download a build, check the detected client or browse to the [full Windows x64 installation](openq4.md#get-to-the-menu). For the first launch, leave the visual options on **In game**.
2. Try **Classic** or **Enhanced**. Choose **[Advanced](openq4.md#advanced-visuals)** for the Balanced and Cinematic presets, lighting, temporal AA, render scale and FPS cap. Hover over a row for tips.
3. Use **[Test setup](openq4.md#test-before-applying) → Run test** to check the renderer, graphics settings and packs. Choose **View values** to compare your overrides with the client report. A first run can take a couple of minutes.
4. Return to the settings and choose **Apply** to switch the Play button to openQ4. **Cancel** discards your draft. To return to retail, select **Quake 4 → Apply** in Engine setup.

**Reset** on Advanced clears only that panel. **Reset** on the main screen clears all visual overrides and the renderer. Both keep the pack order you chose in **Mods → openQ4 packs**.

[Installation, graphics and separate saves](openq4.md) · [Engine setup](media/screens/engine.jpg) · [Visual packs](openq4.md#visual-packs)

## Settings

Hover over a setting to see **Intel**. It shows the game's default, Reborn's recommendation, your value and the performance cost. An amber dot means your setting differs from the recommendation. Scroll inside Intel for longer notes.

![Graphics settings with Texture Quality selected. Intel compares the current setting with Ultra and shows a note about an active texture pack.](media/screens/graphics.jpg)

| Open this page | To change |
| --- | --- |
| [Display](media/screens/display.jpg) | Resolution, refresh rate, anti-aliasing, field of view and fullscreen, windowed or borderless mode. |
| [Graphics](media/screens/graphics.jpg) | Textures, lighting, shadows and effects. The quality presets preserve your resolution and anti-aliasing. |
| [Audio](media/screens/audio.jpg) | Volume, OpenAL 3D audio and EAX. Reborn checks whether OpenAL is installed. |
| [Controls](media/screens/controls.jpg) | Mouse behaviour and key bindings. Resetting keys uses the defaults from your own copy of the game. |
| [Gameplay](media/screens/gameplay.jpg) | HUD, crosshair, weapon position and multiplayer name. |
| [Launcher](media/screens/launcher.jpg) | Backups, guard policy, the in-game badge, animations, advanced settings and extra launch arguments. |

Press **F1** or choose **Help** in the title bar to open the [keyboard shortcut guide](media/screens/shortcuts.jpg). Use **Ctrl+1** through **Ctrl+9** in sidebar order, or **Ctrl+Tab** and **Ctrl+Shift+Tab** to cycle. Use the arrows, **Home** or **End** in an open list and press **Enter** to choose. **Esc** closes the list or returns to Home.

<details>
<summary><b>Watch a tour of the settings pages</b></summary>

![A pointer moves between Display, Graphics, Controls, Gameplay and Launcher, pausing on one example setting per page.](media/screens/tour.gif)

</details>

Reborn saves automatically after you finish a change. **Ctrl+S** saves immediately. If you see **Retry save**, check the game and launcher folders for free space and write access, then select it to retry. Keep the launcher open until the save finishes.

In a text field, drag to select or hold **Shift** and press the arrow keys. **Ctrl+A** selects everything. **Ctrl+C**, **Ctrl+X** and **Ctrl+V** copy, cut and paste. Extra Arguments preserves quotes around values that contain spaces.

## Find and pin

Choose **Find** or press **Ctrl+F**. Try `FOV`, `r_multiSamples`, `mouse` or a bound key like `Space`. Each result shows its page and current value. Select one with the arrow keys and press **Enter** to jump there. An advanced result reveals the extra controls for that visit only.

Click a star or press **Ctrl+D** to pin or unpin a result. Pins come first when you reopen Find. Choose **Pinned** to filter the list to your favourites. **Esc** closes Find.

![Find shows mouse settings and current values with Mouse Sensitivity pinned.](media/screens/find.jpg)

## Presets

Open **Presets** with **Ctrl+P**. To compare two setups, start by saving the one you already like.

1. Enter a name such as `Campaign` and press **Enter** or **Save new**. Reborn saves your game settings, window mode and key bindings together. Mods and launcher preferences stay separate.
2. Try **Max out** or make a few changes. Save a second preset if you want to keep both.
3. Select the original preset to review the differences. If the keys differ, clear **Include bindings** to keep your current controls.
4. Choose **Load preset** or press **Ctrl+Enter**. The usual autosave applies your changes.

![The Windowed preset compares display settings and two changed bindings. The Include bindings box is checked.](media/screens/presets.jpg)

**Update** replaces the selected preset with all current settings and keys. **Delete** removes the saved copy. Both ask for confirmation. You can keep up to 32 presets in the launcher data folder.

### Undo and redo

Use the title bar or press **Ctrl+Z** to undo a change. **Ctrl+Y** or **Ctrl+Shift+Z** redoes it. One slider drag, a preset load, **Fix all** or **Max out** each take one step. Finish editing a text field or assigning a key before using the shortcuts.

Reborn keeps up to 32 edits to game settings during each run. Switching game folders, re-importing, restoring a backup or accepting a session report clears the history. For earlier sessions, use [Config Backups](#files-and-backups). Undo covers changes to the active game settings and bindings. It cannot recover a deleted or overwritten preset.

## Settings Guard

You can change settings in Quake 4 without having to remember which ones the game reset. Reborn keeps a separate profile, backs up the game config and merges your preferences into it before launch. It passes options the game forgets, including field of view, on the command line.

After a session started through Reborn, the launcher compares the saved config with its snapshot. **Green** is your old value. **Amber** is what the game wrote.

![Session report showing four changes. The player can restore anti-aliasing and texture quality while keeping new mouse sensitivity and a key binding.](media/screens/session-report.jpg)

For each row, choose **Keep game** to adopt the new value or **Restore mine** to put the old one back. Select **Apply choices**. **Restore all** and **Keep all** decide every row at once.

To skip the report, open **Launcher → After You Play**. **Restore** always returns to your profile. **Keep** accepts the game's changes. **Ask me** brings back the report.

<details>
<summary><b>Watch a player review four changes</b></summary>

![The player switches mouse sensitivity to Restore mine, then applies the selected values.](media/screens/after-play.gif)

</details>

### Starting from a shortcut, GOG or Steam

**Guard Outside the Launcher** is on by default. It adds `exec q4reborn.cfg` to the game's `autoexec.cfg` so your settings also load from other shortcuts. Turn it off under **Launcher** to remove the instruction and its settings file.

For a session report, borderless mode, launcher-managed packs and the optional badge, start the game through Reborn. The badge shows your enhancements on the main menu and loading screens. Mods with their own menus keep them.

[Read the game settings research](quake4-notes.md#why-the-game-loses-settings) · [See how Reborn applies your profile](quake4-notes.md#how-the-launcher-enforces-settings)

## Optimize

**Optimize** checks your profile against your screen, graphics driver and sound setup. Red indicates a problem, amber a recommendation and blue a tip. Use **Fix** for one item or **Fix all** for the listed changes. Each fix is an ordinary setting you can change again.

![Optimize identifies reduced textures, a non-native resolution and disabled anti-aliasing. This PC lists the detected hardware.](media/screens/optimize.jpg)

**Max out** goes further. It selects your native resolution, keeps borderless mode if you use it and otherwise selects fullscreen. It favours refresh rates that display the game's 60 frames per second evenly. That can mean 120 Hz on a 144 Hz monitor.

Reborn asks the driver how much anti-aliasing the game window supports. Asking for too much can drop the game to 640 × 480. It also checks video memory, enables lighting and effects, and selects Ultra textures on cards with at least 2 GB. It won't lower an existing texture choice.

Max out leaves field of view, brightness, gamma, sound, mouse, HUD and key bindings alone.

[Watch Max out](media/screens/max-out.gif) · [Watch Fix all](media/screens/fix-all.gif) · [See the new display prompt](media/screens/new-display.jpg)

<details>
<summary><b>Why do textures look soft, even at Ultra?</b></summary>

Quake 4 can misread the memory on a modern graphics card and shrink textures. Reborn uses `config.spec` to prevent repeat hardware detection.

Separately, the game halves some textures even at Ultra. With uncompressed Ultra textures, Reborn passes `r_skipDownsize 1` to keep the full-size originals. This costs more video memory. A pack with precompressed DDS textures can change which settings apply. Check **Graphics → Texture Quality** for a note in Intel.

</details>

<details>
<summary><b>What happens when I change monitors or graphics cards?</b></summary>

Reborn remembers your hardware. A new display can trigger an offer to update the resolution and refresh rate. A new graphics card can trigger a fresh Max out preview. It asks once if anything would change. Switching a laptop to battery power alone doesn't count as changing displays.

</details>

## Play Hub

Press **F3** or select **Play Hub** on Home. Start with a play profile if you want to keep a particular setup. The Hub uses the same library as Mods and Engine setup.

![Play Hub with hardware recommendation and the Refined material comparison](media/screens/play-hub.jpg)

### Build your remaster

| Edition | Startup | Approximate output | Planning estimate |
|---|---|---|---|
| Original | Retail campaign with asset packs switched off | No new files | Seconds |
| Reborn | 2× AI textures, up to 2,048 px | 3.6 GB | 1–4 hours |
| Reborn Ultra | 4× AI textures, up to 4,096 px | 15 GB | 2–8 hours |

**Build my remaster** uses the full Everything preset. For the two AI editions Reborn downloads openQ4 and Real-ESRGAN if needed, checks their downloads and builds textures from your own game. Allow at least 9 GB free for Reborn or 32 GB for Ultra on the launcher data drive, plus space for downloads and existing packs. The times are rough planning ranges. GPU speed and the source textures determine actual build time. Keep the wizard open while the tools download. Once processing starts, **Mods** shows progress and can stop or resume a build.

The recommendation uses reported video memory and desktop resolution. A typical 8 GB card qualifies for Ultra at 1080p. At higher resolutions the suggested threshold is 12 GB. Unknown VRAM gets a conservative 2× suggestion. Check Vulkan support before starting. **Mods → Remaster Textures → Local** is still available for CPU builds.

The AI editions use Vulkan, native resolution, soft shadow maps, GTAO, High SMAA, 16× anisotropy and soft particles. Bloom, blur, volumetric lighting, reflections, bounced light, HDR, TAA and MSAA start off. Enable **Add volumetric light** if desired. A complete matching Refined AI collection can be reused. Reborn also recognises legacy AI sets created before the finish setting was added. Building a different Everything pack replaces existing generated parts for that preset. Save a copy of the old archives separately if you want to keep both scales. Original leaves installed packs available.

The first divider illustrates a sample material. Run **Benchmark** to replace it with two captures from your PC. For a specific game texture, use the Material Studio in Mods.

### Mod library and collections

Drop one ZIP on Home or **Mod library**. Standalone PK4s and ZIPs containing assets go to the pack manager. A ZIP with PK4s inside opens an installation review. Check the mod, version, target folder and download source before proceeding.

* Supported packages have one folder of PK4s, or PK4s at the archive root. A flat package uses the ZIP filename as its folder name. Use plain folder names up to 48 characters. Version numbers such as `Mod_1.2` are supported. Optional metadata includes `description.txt`, `version.txt`, `cover.png`, `cover.tga`, readme and license files.
* Use standard unencrypted ZIP files. The installer accepts up to 256 PK4s, 1 GB per entry and 3 GB expanded in total. For native code, loose files or multiple folders, follow the author's installation guide. Only install trusted mods.
* **Play mod** selects retail and remembers the mod for Home. Recently played mods appear first in the library. **Select campaign** clears that choice. **Check conflicts** scans exact PK4 paths in the selected mod and enabled retail packs. The full mod takes precedence. Shared paths are common for deliberate overrides.
* Installing an update for a managed folder archives the original and carries the config, saves and screenshots forward. **Uninstall** asks twice and moves the complete folder into `Reborn-archive` beside `q4base`. To roll back, archive the current version first, pick the earlier archive and choose **Restore**. Reborn leaves manually installed folders alone.
* **Collections** groups generated parts behind one switch for the current engine. An incomplete collection needs the missing parts before you can enable it. **Order and details** opens individual files. Only compatible image packs can be selected for openQ4.

### Play profiles

Choose **Play profiles**, review your engine and mod, enter a name and select **Save profile**. **Load** restores managed game options, borderless mode, openQ4 settings, the full mod and both engines' pack lists in order. Additional retail packs stay installed and are switched off. Missing required packs or a missing full mod must be installed first.

**Export setup** writes the current choices to a `.q4r` file in `Exports` and opens its location. **Import** adds a profile without applying it. Import only files from people you trust. The format omits local executable paths, key bindings, custom command lines, saves and pack contents. A profile references pack IDs, so it does not preserve older versions of the underlying archives.

### Continue, saves and screenshots

**Continue campaign** uses the newest save found for the current installation, engine and full mod. Reborn cannot check every engine or mod revision for save compatibility. For a specific checkpoint, use **Saves → Load save**. Progress uses the most recently saved campaign map start, so replaying a mission can change it. Time reflects sessions launched while Reborn stays open. Choose Minimize or Keep open to count a session.

Use **Back up** to copy a save with its available metadata and thumbnail into `Save backups`. **Backups → Restore copy** and **Save a copy** require an unused name. You can also use **Gallery** to compare two PNG or TGA screenshots, drag the split and open the selected file's folder. Refresh after adding files while the launcher is open.

### Benchmark and missions

Connect openQ4 0.15.0 or newer first. **Run benchmark** starts two muted, hidden 1280 × 720 passes of Air Defense Bunker in separate test profiles. Classic uses the same renderer without visual packs. The second pass uses the selected settings and visual packs. Wait for both passes, then drag the divider. The latest comparison is remembered between launches.

Timing starts after the level and capture have loaded. The test discards eight warm-up samples and shows average FPS, mean frame time and the 95th percentile. A 20 ms P95 means 95% of frames took 20 ms or less. The fixed simulation step can limit FPS. Compare frame times on the same PC. These results do not predict uncapped performance at your desktop resolution.

**Missions** starts a map with standard equipment. Its lighting choice applies at mission launch and for matching campaign autosaves. The override lasts until exit, including subsequent map transitions. Choose **Use global** to clear it. The optional overlay requests FPS, frame pacing and renderer memory counters. What appears depends on the connected build and renderer.

### Preferences and troubleshooting

**Engines** can refresh official Windows x64 builds, check for Reborn updates and enable optional startup checks. Checks contact GitHub. Launcher updates open release notes for you to review. **Help & audio** searches offline troubleshooting tips. Both menu sounds and ambient music are optional. Music pauses when the launcher loses focus or a game starts.

## Asset packs

For openQ4, use **Engine setup → [Visual packs](openq4.md#visual-packs)** to select DDS and TGA packs from your library. Your retail switches and priority are independent. This feature is experimental and requires NTFS.

Use a pack for replacement textures, models or sounds. Use [Mod Folders](#full-mods) for a mod installed beside `q4base`.

1. Open **Mods → Asset Packs** and select **Add pack**, or drop a `.pk4` or `.zip` onto the window. Folders such as `textures` and `models` belong at the top level of the archive.
2. Enable the packs you want. If two replace the same file, the **higher pack wins**. Change the order to change which one you see.
3. Launch through Reborn. To compare with the originals, disable the pack and launch again.

![Mods shows the order and status of four asset packs. Intel lists the selected pack's contents.](media/screens/mods.jpg)

Reborn copies packs into its own library. It rejects unreadable packs and ones that contain programs or replace protected settings. Removing a pack sends the library copy to the Recycle Bin where available. On a drive without one, Reborn warns before deleting it.

## Atmosphere

Open **Graphics → Lighting → Atmosphere → Edit lighting**. You can also press **Ctrl+F** and search for `Atmosphere`.

[![Compare the original lighting and Foundry across a sample loading bay](media/screens/atmosphere.jpg)](media/screens/lighting.gif)

[Watch the lighting comparison](media/screens/lighting.gif) · The guide uses an original loading bay and sample light maps.

| Key | Profile | Try it for |
| --- | --- | --- |
| **1** | Foundry | Amber light with darker edges |
| **2** | Cold Steel | Cool light that spreads across metal surfaces |
| **3** | Blacksite | Tighter beams and deep shadows |
| **4** | Beacon | More light at the edges of a dark corridor |

1. **Compare.** Drag the divider. Double-click to centre it. **Scene** simulates the light on the loading bay. **Light map** shows the original image and the pixels Reborn will pack. Use **←** and **→** or the list to inspect another map.
2. **Tune.** Power controls intensity. Spread brightens or darkens the edges of the beam. Move Warmth left for cooler light or right for warmer light. The same settings apply to every included map. **Reset** recalls the saved settings, or neutral light for a new pack.
3. **Build pack** adds and enables a small pack in your library. Launch through Reborn to see the change. The game combines these shared light maps with each level's lighting, so the effect varies across rooms. Display gamma and texture quality stay as you set them.
4. **Edit or restore.** Open the editor again to adjust your pack. **Update pack** keeps its priority and on/off state. Switch Atmosphere off in Graphics or Mods and relaunch to remove its effect. If another pack changes the same lights, the higher enabled pack wins.

Atmosphere works offline, independently of Material Studio. It reads room lights and fixtures from your installation. The flashlight, fog and fire textures are excluded.

## Remaster Textures

Make a pack from the textures in your own copy of Quake 4. Start with a small group so you can compare the result in a level.

1. Open **Mods → Remaster Textures**. Select **Local** to work offline on the CPU with Lanczos filtering. Choose **Real-ESRGAN** for AI upscaling on a Vulkan-capable GPU with 64-bit Windows 7 or newer. For AI, select **Download** (about 45 MB) or **Choose folder** for an existing installation. Reborn checks the downloaded ZIP's SHA-256 before extraction.
2. Choose a group and a size. Try **Effects** at **2×** for smoke, sparks and decals, or **Reflections** for environment maps. **Menus** includes loading screens. You can also choose **Weapons**, **Characters**, **Levels** or **Everything**.
3. Pick a finish and select **Preview** to inspect the result in [Material Studio](#material-studio).
4. Select **Start remaster**. When the job finishes, Reborn adds the pack to your library and enables it. **Stop** saves progress. Use **Carry on** under **Unfinished Remaster** to resume, even after closing the launcher.

If the game is running, the finished pack waits until you quit. If an unrelated pack uses the same filename, move that pack out of the library and choose **Try again**. To use the new pack with openQ4, select it under **Engine setup → Visual packs**.

![A remaster in progress with Everything and 2× selected.](media/screens/remaster.jpg)

| Detail | Maximum dimension | Estimated pack size for Everything |
| --- | --- | --- |
| 2× | 2,048 px | 3.6 GB |
| 4× | 4,096 px | 15 GB |

Allow extra disk space for work files. A full run can take around 45 minutes at 2× or an hour at 4× on a fast GPU. Timing varies with hardware. **4× can use roughly four times the video memory of 2×.** If the game runs out of memory, switch to 2×.

Reborn rebuilds normal maps, alpha masks and mipmaps, then uses the game's texture formats. It reads the original archives without replacing them. **Keep generated packs for personal use.** They contain artwork from your game.

[How the packs work](quake4-notes.md#asset-packs-fs_devpath) · [Python remaster kit](../tools/remaster/README.md)

### Material Studio

Start with **Refined**. Search for a filename, folder or map type such as `normal`, `specular` or `effect`. Use the arrow keys to move through matches. The original comes from the installed archives or the game's texture recipe. The remaster is decoded from the same DDS or TGA output the pack builder produces. Each preview processes just the selected texture. An AI preview may take a few seconds.

![A comparison using an original example panel. Dragging the divider reveals the enlarged surface.](media/screens/materials.gif)

| View | How to inspect it |
| --- | --- |
| **Flat** | Drag the divider to compare. Scroll to zoom up to 8×. Right-drag to pan both sides. Double-click to reset. |
| **Lit** | Select a normal map and move the mouse to change the light. Look for fine relief without harsh edges. |
| **Sphere** | Drag to rotate both samples. Release and move the pointer to change the light. Use **Reset view** to return to the starting position. |

**Classic** keeps the previous processing. **Refined** adds local contrast, slightly deepens surface relief and adjusts highlights. **Strong** makes those changes more pronounced. The finishing pass leaves interface art and recognised masks alone. The light and sphere are inspection tools. The game still supplies its own lighting.

**Skip texture** omits that file from future packs, including other groups that use the same output path. Select **Skipped** and then **Include texture** to put it back. **Apply** saves the finish and exclusions. **Cancel** or **Esc** discards the edits. Select **Start remaster** on Mods when ready. Resuming an unfinished pack uses its original choices. If another enabled pack supplies a skipped texture, that pack can still change what you see.

The size in the footer estimates the whole pack. VRAM estimates the selected texture including its smaller mip levels. Actual use depends on the game and driver. The illustration above uses a synthetic panel so the guide contains no game textures.

## Full mods

A full mod has its own directory beside `q4base`. Look under **Mods → Mod Folders** for the name from its `description.txt`, then select **Play**.

![Mod Folders lists three example mods with individual Play buttons.](media/screens/mod-folders.jpg)

Each mod keeps its own config. Reborn backs it up, applies your profile and skips the first-run hardware check. You still get your asset packs and session report. Where a mod and pack both replace a file, the **mod wins**.

Use the [Mod library](#mod-library-and-collections) to install, update or restore a managed data mod. Other mods still support manual installation.

## Files and backups

Open **Launcher → Launcher Data → Open folder**. By default your data lives in `%APPDATA%\Quake 4 Reborn`. A `portable.txt` file or a `Q4R-Data` directory beside the executable selects portable mode and stores the data in `Q4R-Data`.

To undo a change, open **Launcher → Config Backups**. Choose **Show older backups** to see more than the eight most recent entries. Select **Restore** beside a date or **Original config**. Reborn backs up the current config first, then makes the restored copy your launcher profile.

<details>
<summary><b>Where each file lives</b></summary>

**Settings and history**

- `profile.cfg` holds your retail settings and bindings.
- `checks\openQ4\` holds the separate startup test profile, generated cache and latest test log.
- `openQ4\` holds the separate openQ4 profile and saves when you start that engine through Reborn.
- `presets\` contains named setups. Your pinned shortcuts live in `launcher.ini`.
- `snapshot.cfg` records the game config as Reborn last wrote it.
- `snapshot-mod.cfg` and `snapshot-game.txt` record the last mod's config and folder name.
- `backups\` contains dated copies, `Quake4Config-original.cfg` and a folder for each mod.
- `launcher.ini` tracks your window position, options and last detected hardware.
- `launcher.log` and `gpu.ini` contain the activity log and graphics card details.

**Packs and tools**

- `mods\q4base\` holds active packs and the badge. `mods\disabled\` holds inactive packs.
- `remaster\` holds in-progress work until Reborn adds the finished pack.
- `PlayProfiles` and `Exports` hold portable setup files. `Save backups` keeps named copies separate by game, engine and mod.
- `Engines` holds installed openQ4 releases. `capture` contains isolated benchmark profiles, screenshots, logs and caches.
- `tools\realesrgan\` holds the downloaded upscaler.

In the game's `q4base` folder, Reborn updates `Quake4Config.cfg` and creates `config.spec`. The outside guard also uses `autoexec.cfg` and `q4reborn.cfg`. A full mod has its own config and detection marker. Reborn leaves `Quake4.exe` and the game's original archives intact and never reads your CD key.

</details>

### Removing Reborn

1. Turn off **Launcher → Guard Outside the Launcher** to remove the startup instruction and `q4reborn.cfg`.
2. Restore the original config if you want it back. Save a separate copy of any packs, backups, mod configs or openQ4 saves you want to keep.
3. Close Reborn, then remove the launcher and its data folder. Removing that folder also removes its packs, backups and openQ4 profile.

## Troubleshooting

**The game looks stretched or blurry.** Start with **Optimize**. Check the native resolution, aspect ratio and texture settings. Reborn also prevents Windows display scaling above 100% from stretching the game.

**The game dropped to 640 × 480.** Open **Display**, lower anti-aliasing to a level your driver supports, then select your native resolution again. Check **This PC** on the Optimize page for the detected limits.

**I edited the config by hand.** Use **Launcher → Maintenance → Re-import from Quake 4** to replace the launcher profile with the current game settings.

**My config isn't in the game directory.** With installations under `Program Files`, Windows may redirect config writes to your user profile's VirtualStore. Reborn follows the redirected copy.

**Windows asks for administrator rights.** Reborn runs as a normal user. If you explicitly set `Quake4.exe` to run as administrator in Windows compatibility settings, Reborn respects that choice.

**Something still looks wrong.** Open **Launcher → Launcher Data → Open log**. Remove personal paths before sharing the log. Include your Windows version, launcher version and game edition in a [bug report](https://github.com/Jared-woodruff/Quake-4-Reborn/issues/new/choose).

[Back to the README](../README.md) · [Game research](quake4-notes.md) · [Contributing](../CONTRIBUTING.md)
