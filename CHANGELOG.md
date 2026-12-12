[![Quake 4 Reborn — back to the README](docs/media/masthead.svg)](README.md)

# Changelog

All notable changes to Quake 4 Reborn are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and version numbers
follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [1.5.0] - 2026-12-12

**Reinforcements**

Press **F3** on Home to open the Play Hub. The new tools share the existing settings, engine and pack libraries.

### Added

- Build a 2× or 4× remaster from the full game, reuse complete AI collections or switch back to retail. The wizard recommends a tier and estimates time and storage.
- Install data mods from ZIPs, review conflicts and restore archived versions. Generated multipart packs get a single switch.
- Save, import and export play profiles with graphics, engine choice, mod folder and both pack lists.
- Download official openQ4 Windows x64 releases with SHA-256 verification. Compare two measured Air Defense Bunker runs, choose mission lighting and turn on performance counters.
- Continue the most recent campaign, back up saves and compare screenshots. Retail, full mods and openQ4 keep separate histories.
- Search offline help, enable ambient music and menu sounds or opt into launcher update checks.

[Play Hub guide](https://github.com/Jared-woodruff/Quake-4-Reborn/blob/v1.5.0/docs/player-guide.md#play-hub)

## [1.4.0] - 2026-12-12

Open **openQ4** below **Mods** or press **Ctrl+E**, then choose **Advanced**.
Try **Balanced** for an 85% render scale or **Cinematic** for native resolution
with screen-space reflections and bounced light. Your current engine stays
selected until you choose **Apply**.

### Added

- Twelve advanced controls cover volumetric lighting, reflections, bounce
  light, light grids, tone mapping, soft particles, temporal AA, sharpening,
  render scale, MSAA, anisotropic filtering and frame rate.
- **Test setup → Run test → View values** compares your choices with the
  client report and puts missing or different values first.

### Changed

- **Graphics** and **Display** open the engine settings. **Mods** links to
  the openQ4 pack order even while retail Quake 4 is selected.
- Search for **openQ4**, **openQ4 advanced** or **openQ4 packs** to jump
  straight to the controls. Home shows both your main and advanced presets.

### Fixed

- If Reborn can't save your settings, the engine stays unchanged and the
  draft remains open for another attempt.
- **Detect** rechecks a custom client folder, including after a repair.
  Holding **Esc** no longer cancels edits as you leave a test.
- Startup checks fit within the client's command limit and account for
  the shared lighting switch when verifying each effect.

### Using openQ4

Install the [full openQ4 0.15.0 Windows x64 package](https://github.com/themuffinator/openQ4/releases/tag/v0.15.0)
separately on 64-bit Windows 7 or later. The launcher still supports retail
Quake 4 without openQ4. Volumetric lighting, reflections and bounced light
are experimental. [See the setup guide and screenshots](https://github.com/Jared-woodruff/Quake-4-Reborn/blob/v1.4.0/docs/openq4.md).

## [1.3.0] - 2026-12-12

Compare textures in **Material Studio**, tune the lighting in **Atmosphere**
and try Vulkan or OpenGL with **openQ4**. Retail Quake 4 remains the default.
You can keep your existing launcher data when upgrading.

### Added

- **Engine setup** can start an existing openQ4 Windows x64 installation
  with separate settings and saves. Retail Quake 4 stays the default.
  Choose Vulkan or OpenGL, try **Classic** or **Enhanced**, or tune
  shadows, ambient occlusion, SMAA, bloom and motion blur individually.
  **In game** leaves each choice to openQ4.
- **Test setup** runs the selected openQ4 client in a hidden window
  before you apply a change. Check the active renderer and GPU, verify
  visual overrides and confirm pack order in a separate test profile.
- **Visual packs** for openQ4 are experimental. Link selected DDS and
  TGA packs on NTFS, including Atmosphere and Material Studio output.
  Set an independent priority, inspect shared paths and suspend all
  packs without losing the order.
- **Atmosphere** lets you try four lighting profiles and adjust power,
  spread and warmth. Drag the divider across a simulated loading bay or
  compare the actual light maps. Reborn saves the result as an editable
  pack you can switch off in Graphics or Mods.
- **Material Studio** compares one texture from your game with the finished
  texture before you build a pack. Drag the divider, zoom, rotate two samples
  together or move the light over a normal map. Search the list and skip
  individual textures. See the estimated pack size and texture memory.
- **Effects** and **Reflections** are separate remaster categories.
- **Local** enlarges textures on the CPU with Lanczos filtering. It works
  offline without Real-ESRGAN. Both upscalers offer **Classic**, **Refined**
  and **Strong** finishes. The last two adjust surface relief and highlights
  and preserve bright edges in transparent effects when seen at a distance.

### Changed

- Carry on remembers the upscaler, finish and skipped textures from the
  unfinished job. Previous Classic jobs can still resume.
- Search for Material Studio, the upscaler, a remaster group or detail level
  with **Ctrl+F**.

### Fixed

- Pack changes now wait for both engines to close, including when you
  reopen Reborn during an openQ4 session.
- Remasters check every part before replacing a previous build. An
  unrelated pack with a matching filename stays in your library.
- Reborn checks filenames in saved remaster jobs and rejects incomplete
  PK4 directory listings.

## [1.2.0] - 2026-12-12

The redesigned launcher shows your current settings and the **Max out**
recommendation together on Home. Save a setup, try a change and undo
it in one step.

[Download for Windows](https://github.com/Jared-woodruff/Quake-4-Reborn/releases/download/v1.2.0/Quake4Reborn-1.2.0.zip) · [Player guide](https://github.com/Jared-woodruff/Quake-4-Reborn/blob/v1.2.0/docs/player-guide.md)

![Quake 4 Reborn 1.2.0 Home screen](https://raw.githubusercontent.com/Jared-woodruff/Quake-4-Reborn/v1.2.0/docs/media/screens/home.jpg)

### Added

- **Find and pin** with **Ctrl+F**. Search settings, console commands and
  bound keys. Star favourites and jump straight to an advanced setting.
- **Presets** with **Ctrl+P**. Save up to 32 named setups, compare
  changes before loading and choose whether to include key bindings.
- **Undo and redo** with **Ctrl+Z** and **Ctrl+Y**. Keep up to 32 edits
  per session. Loading a preset, using Max out or Fix all, and dragging a
  slider each count as one step.
- Press **F1** for the shortcut guide, **Ctrl+S** to save immediately or
  **Ctrl+1** through **Ctrl+9** to jump between pages. Navigate dropdowns
  with the keyboard and select, copy or paste text in editable fields.

### Changed

- Redesigned the launcher and setup screens with new artwork, a steel
  wordmark and a green emblem shared by the Windows icon and in-game badge.
- Click any section of the Home status strip to open its settings.
  Maximize and restore the window, or scroll through Intel and hardware
  details independently on smaller displays.
- Expand the backup list to see older copies. If saving fails, use
  **Retry save**. The launcher warns before closing with unsaved edits.
- Updated the README, setup instructions and illustrated player guide.

### Fixed

- Backups created in the same second now keep distinct filenames. Restore
  reads the selected copy before rotating backups and saves the outgoing
  config even when it matches the latest automatic save.
- An unreadable config is no longer treated as an empty file. Settings
  Guard reports errors when it cannot update the game files.
- **Restore all** works after a failed **Keep all** in the session report.
  Resetting settings preserves a deliberately empty list of key bindings.
- Extra launch arguments retain quotation marks. Hidden fields and
  cancelled key assignments release keyboard focus.
- Controls and dialogs fit short, high-DPI displays. Turning off animations
  stops page transitions and keeps autosave timing consistent.

## [1.1.0] - 2026-12-11

### Added

- **Remaster the menus and loading screens.** A new **Menus** choice on
  the Mods page remasters the main menu, the settings screens and the
  picture of every level on its loading screen, which the game stretches
  over the whole screen, in a few minutes. Everything now covers them too,
  including the 54 images that only the game's GUIs name, which it ships
  only as `.tga` files (mostly multiplayer maps' loading screens and menu
  pictures).

### Changed

- **A new logo: the Plate.** The icon, the launcher's emblem and the
  QUAKE 4 letters on the home page are redrawn in the style of Quake 4's
  menus: a black plate with an olive rim, a faint cross grid and a warm,
  glowing 4, and chiseled, flared letters. The in-game badge, the README
  pictures and the social preview use it too.
- **4x goes up to 4096 px.** At 4x, remastered textures can now be up to
  4096 px (2048 at 2x, as before), so 1024 px images get the whole
  enlargement too. On an NVIDIA card, textures live in the graphics card's
  memory, not in the 32-bit game's address space: on airdefense2 the 4x
  packs came to 2.8 GB of textures, and the game still used under 900 MB
  of address space, as without them. Other cards weren't measured: if the
  game runs out of memory with 4x packs, use 2x.
- **Compressed normal maps only for packs that have normal maps.** A pack
  with `.dds` textures still starts Quake 4 with precompressed textures,
  but only one with normal maps also turns on compressed normal maps. So
  with Menus HD alone, High looks as it did, and Ultra as High.
- **Frames draw faster.** Anti-aliased edges, shadows and glows no longer
  round every pixel through the x87 floating-point unit, which takes 10 to
  14% off each frame on a current PC. The pictures look the same.

### Fixed

- **Extra arguments can't crowd out the launcher's own.** Quake 4 reads
  only the first 64 words of its command line and drops the rest without
  a message. Borderless's window position came after your extra
  arguments, so a long line lost it first; now the launcher's own
  arguments always come first, and the Launcher page says when the end of
  yours won't reach the game. The game would still run a command it got
  only part of (a `+set` without its value empties the setting), so the
  launcher leaves out whole commands instead.
- **Play does nothing in a test run.** A screenshot or recording run that
  clicked Play could start the game; it now shows a message instead.

## [1.0.0] - 2026-12-10

The first release.

### Added

- **Play.** Starts Quake 4 with your settings applied. The launcher
  minimizes, stays open or closes while you play, your choice. It starts
  the game as you, without the UAC prompt Windows' compatibility list would
  bring up (unless you set `Quake4.exe` to run as administrator yourself),
  and keeps the game's compatibility settings, yours and those made for all
  users.
- **Settings guard.** Your settings live in the launcher's profile. Before
  every launch they are merged into `Quake4Config.cfg` (after a dated
  backup), an empty `config.spec` stops the game's hardware re-detection, and
  the settings the game forgets (video mode, anti-aliasing, field of view) go
  on its command line. One line in `autoexec.cfg` loads `q4reborn.cfg`, so
  your settings also apply when the game is started from GOG Galaxy or a
  shortcut; turning the guard off removes both.
- **Session report.** After you play, every setting the game changed is
  listed with the likely reason, and you keep or restore each one. Or have
  the launcher always restore or always keep.
- **Max out.** One click sets the game to the best your PC can show: your
  display's native resolution, a refresh rate that shows Quake 4's 60 frames
  per second evenly (120 Hz on a 144 Hz display), the most anti-aliasing your
  graphics card gives the game's window, 16x filtering, Ultra textures and
  every light and effect. Field of view, brightness, sound, mouse and keys
  stay as they are. Ultra textures need 2 GB of video memory: cards with
  less, or that don't say, get High (Medium below 256 MB), and less
  anti-aliasing where the screen buffers would crowd it out. The welcome
  screen offers it on the first run.
- **Full-size textures.** Quake 4 halves the textures of every first-person
  weapon and many monsters, even at Ultra. With Ultra textures the launcher
  also sets `r_skipDownsize 1`, so they load at the size the artists made
  them, for about a quarter more video memory.
- **New hardware detection.** Connect a new monitor and the launcher offers
  to switch the game to its native resolution; fit a new graphics card and
  it offers to max out again. Each change is offered once, and only if a
  setting would change.
- **Optimize page.** Checks your settings against your PC and fixes what
  Quake 4 gets wrong on modern hardware, one fix at a time or all at once,
  including anti-aliasing the game's window can't have (Quake 4 would fall
  back to 640 × 480) and textures too big for your graphics card's memory.
- **Display, Graphics, Audio, Controls and Gameplay pages** covering the
  game's settings and every key binding, with an Intel panel that explains
  each setting.
- **Asset packs.** The Mods page installs packs of new textures, models and
  sounds (`.pk4` or `.zip`). Add them with the button or drop them on the
  window, switch each one on or off, and put them in order: where two packs
  change the same file, the higher one wins. Packs are kept in the
  launcher's data folder, never in the game folder, and Quake 4 reads them
  only when the launcher starts it. A pack with programs in it, one that
  would replace the game's or the launcher's configs, or one Quake 4 can't
  read is turned away with the reason. While a pack with `.dds` textures is
  on, the launcher starts Quake 4 with precompressed textures, which those
  packs need. Removing a pack puts it in the Recycle Bin.
- **Remaster Textures.** Pick Weapons, Characters, Levels or Everything and
  2x or 4x on the Mods page, press Start, and the launcher remasters the
  game's textures on your own graphics card with Real-ESRGAN (a 45 MB
  download it offers and checks) and adds the result to your packs,
  switched on. Each texture is rebuilt the way Quake 4 builds its own:
  normal maps with their height maps, alpha masks, mip maps and the
  compressed formats the game loads. A remaster can be stopped and carried
  on later. It needs 64-bit Windows 7 or later and a graphics driver with
  Vulkan; the rest of the launcher runs on Windows XP.
- **Play mods.** Mods in their own folder next to `q4base` are listed on the
  Mods page by the name in their `description.txt`, each with a Play button
  that starts it with your settings, your packs and the session report. The
  launcher puts your settings into the mod's own config first and skips the
  game's first-run hardware check, which would set the mod to Low quality.
- **A badge in the game.** The main menu shows R E B O R N under the game's
  title, and the main menu and loading screens show what the launcher
  enhances: HD textures or asset packs, the resolution, the refresh rate in
  fullscreen and anti-aliasing. It loads like an asset pack, so the game
  folder stays as it is. Switch it off on the Launcher page.
- **Borderless window mode**, which Quake 4 doesn't have on its own.
- **High-DPI fix**, so Windows doesn't blur or stretch the game on scaled
  displays.
- **Backups** of the game's config before every change, plus the very first
  config, restorable from the Launcher page.
- Finds GOG and Steam installs automatically, and follows the game's config
  into the VirtualStore when Quake 4 is installed under `Program Files`.
- **Portable mode** with `portable.txt` or a `Q4R-Data` folder next to the
  exe.
- Styled after Quake 4's own menus: olive drab and orange, with the game's
  raised tabs, menu bars and corner brackets.
- One 32-bit exe with no runtime to install, for Windows XP SP3 to
  Windows 11.

[Unreleased]: https://github.com/Jared-woodruff/Quake-4-Reborn/compare/v1.5.0...HEAD
[1.5.0]: https://github.com/Jared-woodruff/Quake-4-Reborn/compare/v1.4.0...v1.5.0
[1.4.0]: https://github.com/Jared-woodruff/Quake-4-Reborn/compare/v1.3.0...v1.4.0
[1.3.0]: https://github.com/Jared-woodruff/Quake-4-Reborn/compare/v1.2.0...v1.3.0
[1.2.0]: https://github.com/Jared-woodruff/Quake-4-Reborn/compare/v1.1.0...v1.2.0
[1.1.0]: https://github.com/Jared-woodruff/Quake-4-Reborn/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/Jared-woodruff/Quake-4-Reborn/releases/tag/v1.0.0
