[![Quake 4 Reborn — back to the README](media/masthead.svg)](../README.md)

# Play with openQ4

**Quake 4 Reborn 1.6.0 · 64-bit Windows 7 or later · Optional**

Play your copy of Quake 4 with the [openQ4 engine](https://github.com/themuffinator/openQ4): Vulkan, soft shadows, modern lighting. The original game stays one switch away, and each engine keeps its own settings and saves.

[![Engine setup with openQ4, Vulkan, soft shadows, GTAO, Ultra SMAA and bloom selected](media/screens/engine.jpg)](media/screens/switch-engine.gif)

[Watch the switch](media/screens/switch-engine.gif) · [Get to the menu](#get-to-the-menu) · [Choose a look](#choose-a-look) · [Advanced visuals](#advanced-visuals) · [Visual packs](#visual-packs) · [Settings and saves](#where-your-settings-and-saves-go) · [What has been tested](#verification-status)

Choose **openQ4** in the sidebar or press **Ctrl+E** to open Engine setup. Your current engine stays active until you choose **Apply**.

## Install or update in Reborn

Open **F3 → Engines**, or select **Install** or **Updates** in Engine setup. Pick a build and select **Download**. Reborn checks the archive against the SHA-256 digest published with its [official release](https://github.com/themuffinator/openQ4/releases) before it unpacks anything. **Refresh** looks for newer builds. Version 0.15.0 is always in the list.

[![The Engines page with openQ4 0.15.0 ready to download](media/screens/engines.jpg)](media/screens/engines.jpg)

Each version gets its own folder under `Engines`, and **Use** switches between them. Keep the previous one in case you want to go back. All versions share one openQ4 profile, so back up your saves before you move to another version.

With openQ4 selected, the Play Hub can also [start any mission](player-guide.md#missions) with its own lighting. The [benchmark](player-guide.md#benchmark) compares your settings with the classic look in a real level. **Test setup** is the quick check: it starts the engine without loading a level.

## Get to the menu

1. Set up your copy of Quake 4 in Reborn. Leave the original game folder selected under **Launcher → Game Folder**.
2. Install or extract the **full Windows x64** package from the [openQ4 0.15.0 release](https://github.com/themuffinator/openQ4/releases/tag/v0.15.0) in its own folder. The smaller update archive needs an existing installation. The client requires 64-bit Windows 7 or later.
3. Open **openQ4** in the sidebar. **Detect** checks your current folder first, then looks in common locations. If it misses your client, use **Browse** to choose the folder containing `openQ4-client_x64.exe`. Choosing its `baseoq4` subfolder works too. For a build that Reborn downloaded, go to **F3 → Engines** and select **Use**.
4. Leave everything on **In game** for the first launch. Choose **Apply**, then **Play openQ4**. Let openQ4 detect your hardware and choose your resolution in its Display menu.
5. After quitting, open Engine setup again to try a different look. To go back, select **Quake 4 → Apply**. **Esc** returns from a subpage. **Cancel** or **Esc** on the main screen discards the draft.

The [openQ4 setup guide](https://github.com/themuffinator/openQ4/blob/v0.15.0/docs/user/getting-started.md) covers the engine's own installation and first run. Reborn can install the client. You still need your own copy of Quake 4.

## Test before applying

Select **openQ4**, choose a renderer, look or pack order, then open **Test setup → Run test**. You can press **T** from the main engine screen. Only run a client you trust. Reborn starts the selected executable in a hidden window, reads its report and waits for it to close.

[![Sample startup report showing the active GPU, five confirmed settings and two mounted packs](media/screens/diagnostics.jpg)](media/screens/diagnostics.jpg)

| Result | What to check |
| --- | --- |
| Renderer | Compare the active API and GPU with your selection. Auto accepts either backend. |
| Visual settings | Each explicit choice must match all of its console variables. In game choices use the test profile's settings and do not count toward the total. |
| Visual packs | Reborn looks for each linked archive in the engine's search path, in the order you selected. It cannot tell whether a particular surface used a replacement. |

The first OpenGL run can take a couple of minutes while shaders compile. **Stop test** or **Esc** stops the check. It times out after three minutes. **Show log** selects the latest `reborn-test.log` in the test profile. Review the file for personal paths before sharing it.

Choose **[View values](media/screens/startup-values.jpg)** after a test to compare requested and reported console variables. Missing or different values appear first. A setting with several variables, such as soft shadows, counts as confirmed only when every variable matches. **Summary** returns to the report.

**Back to engine** or **Back to advanced** preserves your draft. Only **Apply** saves it. The check uses a small window with sound disabled and a separate profile under `checks\openQ4` in Reborn's data folder. It checks startup only. Use **Play openQ4** to judge image quality, sound and frame rate in a level.

## Choose a look

The two looks are Reborn shortcuts. They keep your selected renderer, resolution and frame rate. Each visual choice is editable.

| Setting | Classic | Enhanced |
| --- | --- | --- |
| Shadows | Sharp stencil edges | Soft shadow maps |
| Ambient occlusion | Off | GTAO |
| SMAA | High | Ultra |
| Bloom | Off | On |
| Motion blur | Off | Off |

Try **Classic** for the crisp shadow outlines of the original game. **Enhanced** softens shadow edges and shades the corners where surfaces meet. If the view feels too bright, switch **Bloom** off. Try **OpenGL** if you have trouble starting with **Vulkan**.

**In game** leaves an individual choice to openQ4. **Reset** in Engine setup clears every visual override, including the renderer and any Advanced choices. Your pack selection stays in place. Changes take effect after **Apply** on your next launch. The engine can remember values in its own config, so Reset won't restore an earlier config. See [openQ4's display settings](https://github.com/themuffinator/openQ4/blob/v0.15.0/docs/user/display-settings.md) for more ways to tune the result.

[![Home with Play openQ4. The panels at the bottom show the engine, Vulkan, the Enhanced look and the game data.](media/screens/openq4.jpg)](media/screens/openq4.jpg)

## Advanced visuals

Open **openQ4 → Advanced** or press **Ctrl+E**, then **A**. Try **Enhanced** on the main screen first if you want shadowed light shafts. Choose a preset here, then use **Test setup → Run test** to check your choices before applying them.

[![Advanced visuals with Cinematic selected](media/screens/advanced.jpg)](media/screens/advanced.jpg)

| Choice | Balanced | Cinematic |
| --- | --- | --- |
| 3D render scale | 85% | 100% |
| Temporal AA | Auto | On |
| Reflections and bounce light | Off | On |
| Volumetric lighting | Half resolution | Half resolution |

Both presets use 50% temporal sharpening, 16x anisotropic filtering, light grids where available, tone mapping and soft particles. Both turn MSAA off and keep your main effects, renderer and FPS cap. **Reset** on this panel clears only the twelve Advanced choices, including the cap.

- **Lighting** · The first three effects are experimental. Enabling any of them also enables openQ4's modern lighting switch. Choose **Soft maps** on the main screen so shadows can block light beams. Reflections and bounced light use what's visible on screen. [How the lighting works](https://github.com/themuffinator/openQ4/blob/v0.15.0/docs/user/advanced-screen-space-lighting.md)
- **Sharpness** · Temporal AA takes priority over SMAA when active. **Auto** normally engages below native scale. Choose **On** for temporal smoothing at 100% or **Off** to use your SMAA choice. TAA sharpening only works while temporal AA is active.
- **Performance** · Try **Render scale → Auto** to vary the 3D resolution between 70% and 100% while keeping menus sharp. **FPS cap** limits the game's frame rate independently of your monitor's refresh rate. [Temporal AA and scaling](https://github.com/themuffinator/openQ4/blob/v0.15.0/docs/user/temporal-presentation.md)

The report checks startup values. Load a level to judge smoothness, lighting and the actual MSAA sample count. You can switch individual options back to **In game** at any time.

## Visual packs

**Experimental · Off by default · NTFS**

Try a lighting pack or remastered textures with openQ4. The retail and openQ4 lists use the same archives, but each has its own switches and priority. A pack can be off in retail and first in openQ4.

[![Three selected packs with a priority conflict on sixteen paths](media/screens/visual-packs.jpg)](media/screens/pack-order.gif)

[Watch the priority change](media/screens/pack-order.gif)

1. Build a pack in [Atmosphere](player-guide.md#atmosphere) or [Remaster Textures](player-guide.md#remaster-textures), or add a texture pack to the Mods library.
2. Open **Engine setup**, select **openQ4**, then choose **Visual packs**. The **P** key switches between the two screens. You can also go straight there from **Mods → openQ4 packs**.
3. Choose **Add** for each pack or part you want. Eligible archives contain only DDS or TGA images, plus an optional Reborn manifest. Packs with maps, scripts, material definitions or other file types stay out of this list of choices.
4. Use the arrows to move a pack up or down. When two selected archives contain the same path, **the higher pack wins**. Hover over a row marked **overridden** to see a sample path and the winning pack. The check ignores case and slash direction. It compares the selected archives only. A **Partial check** means the index reached its memory limit or an archive couldn't be read.
5. **Apply** saves your settings and pack order. Play openQ4 and load a map. For a comparison, turn off **Use visual packs** and launch again. **Remove** drops one selection. **Clear** drops all selections. Both keep your library files.

**What gets linked.** Reborn checks the archive list again at launch. It creates temporary hard links in `openQ4\visuals\baseoq4` under your Reborn data folder and points openQ4's `fs_cachepath` at `openQ4\visuals`. This avoids duplicating the original PK4s. The game may still generate cache files there. The size shown in the panel is the sum of the selected archives. Keep your library and cache on the same NTFS volume. Don't edit linked files during play, since each pair of names points to the same file.

**After play.** Reborn removes its links when it sees the client exit. If Reborn closed on launch, it checks for leftover links on the next startup when openQ4 is closed. An unexpected file or an old link that no longer has a second name is left in place. Move that file somewhere safe before retrying. To play without links, switch off **Use visual packs**.

**What can look different.** With any DDS pack selected, Reborn passes `+set image_usePrecompressedTextures 1`. A TGA-only selection leaves this setting alone. The panel counts `progimg/` DDS files separately as image programs. openQ4 can use a replacement input ahead of a finished program. Its own content, loose files, renderer support and texture settings can also change which image appears. See the [openQ4 replacement guide](https://github.com/themuffinator/openQ4/blob/v0.15.0/docs/user/texture-replacements.md) for the lookup order and how to inspect it.

## Where your settings and saves go

- **Engine setup → Profile** opens the folder after the first launch. The default is `%APPDATA%\Quake 4 Reborn\openQ4`. Portable mode uses `Q4R-Data\openQ4`. Back up that folder before removing Reborn.
- A separate `baseoq4\autoexec.cfg` keeps the original game's startup instructions out of the openQ4 profile. Reborn creates it once and preserves your edits. You may need to choose your language in openQ4.
- Your retail config, Settings Guard, session report, extra arguments, preset library, in-game badge, mod folders and retail pack switches stay with retail Quake 4. The other settings pages still edit retail settings. Reborn doesn't copy saved games between engines or import a standalone openQ4 profile.
- The two engines have different game modules and multiplayer support. See the [openQ4 compatibility notes](https://github.com/themuffinator/openQ4/tree/v0.15.0#readme).

## Setup checks

Reborn checks for all 22 core retail archives, from `pak001.pk4` through `pak022.pk4`. If one is missing, verify your Quake 4 files in Steam or GOG. If you see a voice warning, check for a main language archive such as `zpak_english.pk4`. Numbered updates alone can leave characters silent. A custom translation may still work, so this warning allows play.

The dialog checks for a nonempty x64 client file, OpenAL, the OpenGL and Vulkan renderers, both game modules, `mod.json` and `baseoq4\pak0.pk4` through `pak2.pk4`. A missing file usually means an incomplete extraction. Select the folder with the client, or extract the full package again. The client checks the contents of its packs.

Reborn starts the client from its own folder, sets `fs_basepath` to your Quake 4 installation and points `fs_homepath` and `fs_savepath` at the Reborn openQ4 profile. Only explicit visual choices add graphics arguments. For implementation details see [openq4.cpp](../src/game/openq4.cpp), the upstream [filesystem](https://github.com/themuffinator/openQ4/blob/v0.15.0/src/framework/FileSystem.cpp) and [startup sequence](https://github.com/themuffinator/openQ4/blob/v0.15.0/src/framework/Common.cpp).

## Verification status

The v1.5.0 test installed the official 0.15.0 ZIP with digest verification and ran paired Vulkan captures using separate profiles. Both passes produced 240 post-warm-up timing samples. A separate Air Defense Trenches session verified save creation and read back all three performance counters.

We tested the full [openQ4 0.15.0 Windows x64 client](https://github.com/themuffinator/openQ4/releases/tag/v0.15.0) with Steam game data on one GeForce RTX 4070 Ti. The download matched the published SHA-256. Each renderer used a separate local profile.

| Live check | Vulkan | OpenGL |
| --- | --- | --- |
| Startup with Enhanced | Passed | Passed |
| All 17 visual settings and two packs | Passed | Passed |
| Balanced and Cinematic in `game/airdefense1` | Passed | Passed |
| Effects HD and Atmosphere archives listed in order | Passed | Passed |
| Load `game/airdefense1` and create an autosave | Passed | Passed |
| Save and reload `game/airdefense2` with both packs enabled | Passed | Passed |

In a 1280 × 720 window, the renderer reported an active volumetric pass for both presets. Balanced drew a 1088 × 612 scene, and Cinematic drew a 1280 × 720 scene with reflections and bounce light enabled.

The opening cinematic prevents manual saves, so the manual save check uses the second map. The client exited cleanly after reloading on both renderers. The retail config and save files checked before and after these runs were unchanged.

These runs used hidden windows and muted audio. They establish startup, archive order and save compatibility within each test profile. Visible menu navigation, audio, the appearance of individual replacements and other GPUs still need hands-on checks. Reborn's automated tests also cover renderer fallback, incomplete logs, duplicate paths, pack priority and link cleanup.

## Texture pack test plan

Reborn writes DDS and some TGA replacements to PK4s, including finished image programs under `progimg/`. The [openQ4 lookup order](https://github.com/themuffinator/openQ4/blob/v0.15.0/docs/user/texture-replacements.md) gives several input paths priority over precomputed results. Its documented package destination is `baseoq4`. Reborn's current retail path uses [fs_devpath](quake4-notes.md#asset-packs-fs_devpath).

| Test in a disposable openQ4 installation | What to verify |
| --- | --- |
| One plain DXT1 surface and one transparent DXT5 effect | The expected replacement loads and the alpha edge looks correct at a distance. |
| A finished RXGB normal map and a separate height-map input | Inspect the selected path with `image_showPrecompressedTextures`. Check that lighting relief runs in the right direction. |
| A texture using `downsize` and an input using `addnormals` | Record which input or finished result wins with and without an overlapping pack. |
| An uncompressed high-quality TGA and an environment cube | Check fallback and face orientation in both renderers. Treat these as unverified until observed. |
| A multi-part pack, followed by disabling it | Confirm load order, restore the previous files and check that no unrelated package was removed. |

Keep these experiments in the player's own installation. Only distribute code and original test art.
