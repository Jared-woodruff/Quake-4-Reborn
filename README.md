<div align="center">

<img src="docs/media/hero.svg" width="100%" alt="Quake 4 Reborn. Your settings, locked in. Your game, at its best.">

<br>

<a href="https://github.com/Jared-woodruff/Quake-4-Reborn/releases/latest"><img src="docs/media/badges/windows.svg" height="30" alt="Windows XP to 11"></a>&nbsp;
<a href="#license"><img src="docs/media/badges/license.svg" height="30" alt="License: GPL-3.0"></a>&nbsp;
<a href="#under-the-hood"><img src="docs/media/badges/runtime.svg" height="30" alt="x86, no runtime to install"></a>&nbsp;
<a href="#get-started"><img src="docs/media/badges/game.svg" height="30" alt="For Quake 4, GOG or Steam"></a>

<a href="https://github.com/Jared-woodruff/Quake-4-Reborn/actions/workflows/build.yml"><img src="https://github.com/Jared-woodruff/Quake-4-Reborn/actions/workflows/build.yml/badge.svg" alt="Build status"></a>

<h3>Quake 4 forgets your settings. This launcher doesn't.</h3>

<b><a href="https://github.com/Jared-woodruff/Quake-4-Reborn/releases/latest">Download</a></b> &nbsp;•&nbsp;
<a href="#the-problem">The problem</a> &nbsp;•&nbsp;
<a href="#settings-guard">How it works</a> &nbsp;•&nbsp;
<a href="#features">Features</a> &nbsp;•&nbsp;
<a href="#faq">FAQ</a> &nbsp;•&nbsp;
<a href="#contributing">Contributing</a>

<br><br>

<img src="docs/media/screens/tour.gif" width="100%" alt="A tour of the launcher: the Display, Graphics, Controls, Gameplay and Launcher pages, each explaining one setting in its Intel panel">

</div>

<br>

You set 1920 × 1080, 8x anti-aliasing and a 110° field of view. Then you open
the game's own Video Quality menu once, and you're back at a 4:3 1024 × 768
with jagged edges. You restart, and your field of view is 90 again. And if
your graphics card has 2 GB or more, Quake 4 has been quietly shrinking its
textures the whole time.

It isn't you. It's three bugs from 2005 that never got fixed.
**Quake 4 Reborn** takes your settings out of the game's hands: it keeps them
in its own profile, writes them into the game before every launch, and after
you play it shows you anything the game changed, so you can put it back with
one click. And if you'd rather not think about settings at all, **Max out**
sets everything to the best your PC can show, native resolution included.
Its Ultra textures are the real thing, too: Quake 4 halves the textures of
every first-person weapon and many monsters even at Ultra, and the launcher
keeps them at full size.

One small exe. No installer, no runtimes, nothing to set up, and it runs on
everything from Windows XP to Windows 11.

<br>

<a name="the-problem"></a>
<img src="docs/media/banners/01-problem.svg" width="100%" alt="01. The problem: why Quake 4 keeps losing your settings">

Quake 4 runs beautifully on modern hardware. Its settings code doesn't. Three
bugs do most of the damage:

<img src="docs/media/diagrams/the-problem.svg" width="100%" alt="Three problems. One: the in-game Video Quality menu resets 1920 x 1080 to 1024 x 768 and 8x MSAA to off. Two: Quake 4 reads an 8 GB graphics card as -1 MB and shrinks textures. Three: the field of view is never saved, so 110 becomes 90 after a restart.">

All three were tracked down inside the game itself. None of them can be fixed
from the game's menus, which is why this launcher exists.

<details>
<summary><b>What the Video Quality menu really does</b></summary>
<br>

Each Video Quality tier runs a hard-coded preset inside `Quake4.exe`. Even
**Ultra** sets a 4:3 resolution and switches anti-aliasing off:

| Tier | Resolution | Anti-aliasing | Anisotropic filtering |
|---|---|---|---|
| Ultra | 1024 × 768 | off | 8x |
| High | 800 × 600 | off | 4x |
| Medium | 640 × 480 | off | off |
| Low | 640 × 480 | off | off |

The full story, with what was found where in the game files, is in
[docs/quake4-notes.md](docs/quake4-notes.md).

</details>

<br>

<a name="settings-guard"></a>
<img src="docs/media/banners/02-settings-guard.svg" width="100%" alt="02. The settings guard: how the launcher keeps them yours">

The idea is simple: **the launcher holds the real copy of your settings, and
the game only ever gets a copy of it.** Every launch goes round the same loop:

<img src="docs/media/diagrams/settings-guard.svg" width="100%" alt="The settings guard loop. 1 Profile: your settings live in the launcher. 2 Apply: back up, merge them into the game's config, stop the hardware re-detection. 3 Launch: settings the game forgets go on its command line. 4 Play. 5 Compare: when the game closes, its config is compared with what the launcher wrote. 6 Report: see each change and keep it or restore yours.">

### After you play

When you quit, Quake 4 writes its config however it likes. The launcher
compares that with what it wrote and, if anything changed, shows you a
session report: each change, the old and new value, and the likely reason.
Keep the game's value or restore yours, row by row.

<p align="center">
<img src="docs/media/screens/after-play.gif" width="100%" alt="The session report after playing: Quake 4 changed anti-aliasing, texture downsizing, mouse sensitivity and a key binding. One click restores the player's mouse sensitivity, and Apply choices keeps one change and restores three.">
</p>

Rather not be asked? Set **After you play** on the Launcher page to
**Restore** (your settings always win) or **Keep** (whatever you change in the
game becomes your setting).

### Started from GOG Galaxy or a shortcut?

Covered. With **Guard outside the launcher** on (it is by default), Quake 4's
`autoexec.cfg` gets one extra line that loads `q4reborn.cfg`, a copy of your
settings. They apply however the game is started. Turn the option off and
both are removed again.

<details>
<summary><b>Exactly what gets written, and where</b></summary>
<br>

1. Your settings live in the launcher's profile, `profile.cfg`, not in the
   game.
2. Before every launch the launcher merges the profile into Quake 4's
   `Quake4Config.cfg`. It replaces only the settings and key bindings it
   manages; everything else in the file stays. It backs the file up first.
3. It creates an empty `config.spec`, which stops the game from re-detecting
   your hardware. That detection is what shrinks textures on cards with 2 GB
   or more.
4. Settings the game ignores or forgets in its config, such as the video mode
   and the field of view, go on the game's command line. So does
   `r_skipDownsize 1` with Ultra textures, which keeps weapons and monsters
   at full size.
5. With **Guard outside the launcher** on, `autoexec.cfg` loads
   `q4reborn.cfg` at every start.
6. After the game closes, the launcher compares its config with what it
   wrote, and shows the session report (or restores or keeps, as you chose).

In the game's `q4base` folder the launcher writes `Quake4Config.cfg` and
`config.spec`, and with the guard on also `autoexec.cfg` and `q4reborn.cfg`.
Nothing else in the game folder is touched.

</details>

<br>

<a name="features"></a>
<img src="docs/media/banners/03-features.svg" width="100%" alt="03. Features: every setting the game has, in one place">

Point at any setting and the **Intel** panel explains it: what it does, the
game's default, what the launcher recommends, what yours is, and what it
costs in performance.

<table>
<tr>
<td width="50%" valign="top">
<img src="docs/media/screens/display.jpg" width="100%" alt="The Display page, explaining anti-aliasing">
<p><b>Display</b><br>
Resolution, refresh rate, anti-aliasing and field of view. Fullscreen,
windowed, or borderless, which Quake 4 can't do on its own.</p>
</td>
<td width="50%" valign="top">
<img src="docs/media/screens/graphics.jpg" width="100%" alt="The Graphics page, explaining texture quality">
<p><b>Graphics</b><br>
Texture quality, lighting and effects. Its presets, unlike the game's, never
touch your resolution or anti-aliasing and never shrink textures, and its
Ultra keeps weapons and monsters at full size.</p>
</td>
</tr>
<tr>
<td width="50%" valign="top">
<img src="docs/media/screens/controls.jpg" width="100%" alt="The Controls page, explaining mouse smoothing">
<p><b>Controls</b><br>
Mouse settings and every key binding. <i>Reset to defaults</i> uses the
defaults from your own copy of the game, in its language.</p>
</td>
<td width="50%" valign="top">
<img src="docs/media/screens/gameplay.jpg" width="100%" alt="The Gameplay page, explaining weapon position">
<p><b>Gameplay</b><br>
HUD, weapon position, your multiplayer name, and the game's own crosshairs
in any size and colour.</p>
</td>
</tr>
<tr>
<td width="50%" valign="top">
<img src="docs/media/screens/audio.jpg" width="100%" alt="The Audio page, explaining OpenAL 3D audio">
<p><b>Audio</b><br>
Volume, OpenAL 3D audio and EAX surround sound, with a check that OpenAL is
actually installed.</p>
</td>
<td width="50%" valign="top">
<img src="docs/media/screens/launcher.jpg" width="100%" alt="The Launcher page, explaining the guard outside the launcher">
<p><b>Launcher</b><br>
The settings guard, backups, what happens when the game starts, the in-game
badge, and extra command-line arguments.</p>
</td>
</tr>
</table>

Also on board:

- **Backups.** Every time the launcher changes the game's config it saves a
  dated backup first, and it keeps your very first config forever. Restore
  any of them from the Launcher page.
- **High-DPI screens.** Stops Windows from blurring or stretching the game
  when display scaling is above 100%.
- **Portable mode.** Keep the launcher and everything it knows on a USB stick.
- **A badge in the game.** The main menu and loading screens show QUAKE 4
  REBORN and what the launcher enhances: HD textures, resolution, refresh
  rate and anti-aliasing. It loads like an asset pack, so your game folder
  stays as it is, and a mod with its own menus keeps them. Switch it off on
  the Launcher page.

### Asset packs

<p align="center">
<img src="docs/media/screens/mods.jpg" width="80%" alt="The Mods page with four asset packs in load order, three on and one off. The Intel panel shows the first, Weapon Textures x4: on, version 1.0, 412 MB, 1,204 textures, with .dds normal maps.">
</p>

New textures, models and sounds go on the **Mods** page as `.pk4` or `.zip`
packs. Add them with the button or drop them on the window, switch each one
on or off, and put them in order: where two packs change the same file, the
higher one wins.

- **Your game folder stays as it is.** Packs are copied into the launcher's
  own folder, and Quake 4 reads them from there only when you start it from
  the launcher. Start it from GOG or Steam and you get the original game.
- **Checked on the way in.** A pack that carries programs, would replace your
  settings or the launcher's guard, or that Quake 4 can't read is turned away
  with the reason. A broken one put in the folder by hand is switched off.
- **Removing a pack** puts it in the Recycle Bin. On a drive that has none,
  such as a USB stick, the launcher tells you before it deletes the file.

**Make your own** with [Remaster Textures](#remaster-textures), right above
the packs on the same page.

### Remaster Textures

<p align="center">
<img src="docs/media/screens/remaster.jpg" width="80%" alt="The top of the Mods page: Remaster Textures with Real-ESRGAN ready, Everything chosen at 2x, and a remaster in progress at 3,814 of 9,100 textures with 30 minutes left.">
</p>

The **Mods** page remasters Quake 4's own textures for you. Choose what:
**Weapons**, **Characters**, **Levels**, **Menus** or **Everything**, and
how much detail: **2x** or **4x**. Press **Start remaster**, and when it's
done the new pack is in your list, switched on.

- **AI on your own graphics card.** Real-ESRGAN redraws each of the game's
  images at four times the size. It's a 45 MB download the page offers, from
  the project's own GitHub release (the launcher checks the zip's SHA-256
  before unpacking it), or use **Choose folder** for a copy you already
  have. Nothing else is needed.
- **Rebuilt the way the game builds them.** Normal maps get their height
  maps added again, alpha masks and mip maps are made from the new images,
  and every texture is compressed in the format the game used. That
  includes the images the game ships only as `.tga` files and builds as a
  level loads, like the napalm gun's, and the few it keeps uncompressed,
  like the blaster's flare, which come out as bigger `.tga` files. Textures
  the game shows at half size, like every first-person weapon, come out at
  four times that at 2x and eight times at 4x.
- **Menus and loading screens too.** The main menu's pictures and every
  level's loading screen are remastered with the rest, including the ones
  the game has only as `.tga` files for its menus to show. **Menus** does
  just those, in a few minutes.
- **2x or 4x.** 2x makes each texture twice as wide and tall, up to 2048
  pixels; 4x four times, up to 4096. On an NVIDIA card the textures live in
  the graphics card's memory, not the game's, so 4x needs about four times
  as much of it there. Other cards weren't measured: if the game runs out
  of memory with 4x packs, use 2x.
- **Stop any time.** A remaster carries on where it was, even after the
  launcher was closed. Weapons take a few minutes; Everything takes about
  45 minutes on a fast graphics card and makes about 3.6 GB of packs at 2x,
  and about an hour and 15 GB at 4x.
- **Needs** 64-bit Windows 7 or later and a graphics driver with Vulkan,
  which NVIDIA, AMD and Intel drivers of the last several years have.

The game's files are only read. A remastered pack holds the game's own art,
enlarged, so it's for your copy of Quake 4: please don't share it.
[`tools/remaster`](tools/remaster/README.md) is the Python kit this grew
from, for experiments.

### Full mods

<p align="center">
<img src="docs/media/screens/mod-folders.jpg" width="80%" alt="The bottom of the Mods page: three mods found in the Quake 4 folder, Arena Remix, Classic HUD and Night Ops, each with a Play button. The Intel panel describes Arena Remix and what Play does.">
</p>

Mods that come as a folder of their own next to `q4base` show up under
**Mod Folders**, by the name in their `description.txt`. **Play** starts one
the way the big Play button starts Quake 4: with your settings, your packs
and the after-play report.

- **Your settings come along.** Each mod keeps its own copy of the game's
  config. Before a mod starts, the launcher puts your settings into that copy
  and skips the game's first-run hardware check, which would set the mod to
  Low quality.
- **Packs still load.** Where a mod and a pack change the same file, the mod
  wins; the rest of the pack still shows.

<br>

<a name="optimizer"></a>
<img src="docs/media/banners/04-optimizer.svg" width="100%" alt="04. Optimizer: tuned for your PC in one click">

### Max out

Don't want to think about any of it? **Max out** sets everything to the best
your PC can show, in one click. The welcome screen offers it the first time
you start the launcher, and the button stays on the Play and Optimize pages.

<p align="center">
<img src="docs/media/screens/max-out.gif" width="100%" alt="The welcome screen offers to max out for this PC: fullscreen 1920 x 1080 at 120 Hz, 8x anti-aliasing, 16x filtering, v-sync, Ultra textures and every light and effect. One click, and the Play page shows Maxed out while the Optimize page reports all systems go.">
</p>

- **Your display:** its native resolution, fullscreen (borderless stays
  borderless), at a refresh rate that shows Quake 4's 60 frames per second
  evenly: 120 Hz on a 144 Hz display, for example.
- **Your graphics card:** the most anti-aliasing it gives the game's window,
  16x filtering, Ultra textures, and every light and effect. The launcher
  asks the driver what the card can really do, because a Quake 4 that asks
  for too much anti-aliasing falls back to 640 × 480. Ultra textures need
  2 GB of video memory, so smaller cards get compressed ones, and at high
  resolutions a card with little memory gets less anti-aliasing. A texture
  level you already chose is never lowered.
- **Left alone:** field of view, brightness, gamma, sound, mouse, HUD and key
  bindings. Those are yours.

### New monitor? New graphics card?

The launcher remembers both. When it starts on a different display, it offers
to switch the game to the new native resolution and refresh rate. With a
different graphics card, it offers to max out again. It asks once, and only if
a setting would change. A laptop that drops to 60 Hz on battery is still the
same display.

<p align="center">
<img src="docs/media/screens/new-display.jpg" width="80%" alt="New display detected: the display is now 1920 x 1080, up to 144 Hz; it was 1680 x 1050, up to 60 Hz. Update for this display: fullscreen, 1920 x 1080, 120 Hz.">
</p>

### Checks and fixes

The Optimize page looks at your PC (Windows, processor, memory, graphics
card, what OpenGL can do, and your display) and checks your settings against
it. Problems in red, recommendations in orange, tips in blue. Fix them one at
a time, or all at once:

<p align="center">
<img src="docs/media/screens/fix-all.gif" width="100%" alt="The Optimize page finds one problem and three recommendations. Fix all applies all four, and the home page then shows 1920 x 1080 with 8x anti-aliasing.">
</p>

What it looks for:

- textures shrunk because the game misread your video memory, or Ultra
  textures on a card with too little of it;
- a resolution your display doesn't support, or not its native one;
- stretched pictures, from a wrong aspect ratio or an ultrawide display;
- refresh rates and anti-aliasing levels your hardware can't do;
- low texture filtering, and lighting or effects switched off;
- an effects limit left over from before patch 1.4.2;
- OpenAL selected but not installed;
- screen tearing, and mouse smoothing that adds input lag.

Every fix is an ordinary setting change: you'll see it on its page, and you
can change it back.

<br>

<a name="get-started"></a>
<img src="docs/media/banners/05-get-started.svg" width="100%" alt="05. Get started: download, unzip, play">

1. **Download** the zip from
   [Releases](https://github.com/Jared-woodruff/Quake-4-Reborn/releases/latest).
2. **Unzip** it anywhere (your desktop, the game folder, a USB stick) and run
   `Quake4Reborn.exe`.
3. **Play.** The launcher finds Quake 4 (GOG and Steam installs are found
   automatically), imports your current settings and key bindings, and
   offers to max everything out for your PC.

<p align="center">
<img src="docs/media/screens/welcome.jpg" width="80%" alt="The welcome screen: Quake 4 Reborn found the game and imported 87 settings and 36 key bindings, and offers to max out for this PC with 13 changes: fullscreen 1920 x 1080 at 120 Hz, 8x anti-aliasing, 16x filtering, Ultra textures">
</p>

Game somewhere unusual? Pick its folder with **Browse** on the Launcher page.

> [!NOTE]
> Windows SmartScreen may warn you about a new program that isn't
> code-signed. Choose **More info**, then **Run anyway**. Each release lists
> the SHA-256 of its zip, so you can check that your download is the real one.

### Where things are kept

The launcher's own files are in `%APPDATA%\Quake 4 Reborn`:

| File | What it is |
|---|---|
| `profile.cfg` | your settings and key bindings |
| `snapshot.cfg` | the game's config as the launcher last wrote it |
| `snapshot-mod.cfg`, `snapshot-game.txt` | the same for the mod you last started from the launcher, and which mod that was |
| `backups\` | dated copies of `Quake4Config.cfg`, plus `Quake4Config-original.cfg`; a folder per mod with that mod's original config |
| `launcher.ini` | launcher options, window position, and the display and graphics card it last saw |
| `launcher.log` | what the launcher did, for troubleshooting |
| `gpu.ini` | the graphics card details it detected |
| `mods\` | asset packs: `q4base\` holds the ones that are on, `disabled\` the ones that are off; `q4base\zzz_q4reborn.pk4` is the in-game badge |
| `remaster\` | a remaster's work files while it runs or waits to be carried on; deleted when its pack is added |
| `tools\realesrgan\` | Real-ESRGAN, when the launcher downloaded it |

**Portable mode:** put an empty file named `portable.txt` next to
`Quake4Reborn.exe` (or a folder named `Q4R-Data`), and the launcher keeps its
files in `Q4R-Data` next to the exe instead.

### Removing it

Turn off **Guard outside the launcher** on the Launcher page first. That takes
the launcher's line back out of `autoexec.cfg` and deletes `q4reborn.cfg`.
Then delete the exe and its data folder. Your original game config is in
`backups\Quake4Config-original.cfg` if you want it back, and a mod's in
`backups\<mod folder>\`.

<br>

<a name="compatibility"></a>
<img src="docs/media/banners/06-compatibility.svg" width="100%" alt="06. Compatibility: one exe from Windows XP to Windows 11">

<img src="docs/media/diagrams/compatibility.svg" width="100%" alt="Supported Windows versions: XP SP3, Vista, 7, 8, 8.1, 10 and 11, 32-bit and 64-bit. One 32-bit exe, no installer, no runtime to install, any CPU with SSE.">

- **Windows** XP SP3, Vista, 7, 8, 8.1, 10 or 11, 32-bit or 64-bit.
- **A processor with SSE:** Pentium III, Athlon XP or anything newer. If it
  runs Quake 4, it has SSE.
- **Quake 4**, ideally patched to 1.4.2 or later. The launcher is developed
  against the GOG version (1.4.3). The Steam version is found automatically
  too, and any other copy can be picked by folder.

How do we know it runs on XP? Every build goes through
[`tools/check_xp.py`](tools/check_xp.py), which fails the build if the exe
imports anything Windows XP SP3 doesn't have, has the wrong PE header or
manifest, or contains a single SSE2 instruction. So far it has been tested by
hand on Windows 11 only. If you have an older machine,
[a report of how it went](https://github.com/Jared-woodruff/Quake-4-Reborn/issues/new/choose)
is very welcome.

<br>

<a name="under-the-hood"></a>
<img src="docs/media/banners/07-under-hood.svg" width="100%" alt="07. Under the hood: no runtime, no installer, no game files">

<img src="docs/media/diagrams/architecture.svg" width="100%" alt="The layers of the program, from top to bottom: app, UI and graphics, game, core, rt (the C runtime replacement), and Win32.">

Quake 4 Reborn is C++ with no C runtime, no STL and no exceptions, which is
what lets one 32-bit exe start on a fresh Windows XP as happily as on
Windows 11. The interface is drawn in software by the launcher itself, so it
looks the same everywhere and doesn't depend on the graphics driver. Anything
newer than XP, like per-monitor DPI, is loaded at run time only when Windows
has it.

### Build it yourself

You need Visual Studio 2022 or newer with the **Desktop development with
C++** workload, and Python 3 for the XP check.

```
build.cmd            build, then check that the exe loads on Windows XP
build.cmd nocheck    build only
```

The result is `build\Quake4Reborn.exe`, and that one file is the whole
program. The coding rules that keep it running on XP, the test options and
how the pictures in this README are made are all in
[CONTRIBUTING.md](CONTRIBUTING.md).

<br>

<a name="roadmap"></a>
<img src="docs/media/banners/08-roadmap.svg" width="100%" alt="08. Roadmap: installing mods is next">

- [x] **1.0:** the settings guard, the optimizer and max out for your PC,
  every settings page, backups, borderless windows and the high-DPI fix;
  full-size weapons and monsters with Ultra textures; a new monitor or
  graphics card noticed at start; [asset packs](#asset-packs) switched on
  and off and put in order without touching the game's own files;
  [remastered textures](#remaster-textures) made on your own graphics card;
  [mods](#full-mods) in your Quake 4 folder started with a click; and a
  badge in the game's menus that shows what the launcher enhances
- [ ] **Installing mods:** add single-player and multiplayer mods from a
  download in one step
- [ ] **Safe by design:** anything the launcher installs can be removed again
  with one click

<br>

<a name="faq"></a>
<img src="docs/media/banners/09-faq.svg" width="100%" alt="09. FAQ: quick answers">

<details>
<summary><b>Does it change my game files?</b></summary>
<br>

Only the config files in `q4base`: `Quake4Config.cfg` and `config.spec`, and
with the guard on also `autoexec.cfg` and `q4reborn.cfg`. It backs up the
config before every change. It never modifies `Quake4.exe` or the game's
`.pk4` archives, and it never reads your CD key.

</details>

<details>
<summary><b>Does it modify the game itself?</b></summary>
<br>

No. It doesn't touch the game's code or memory. It writes the same config
files and command-line options you could write by hand, so the game sees
exactly what it would see if you'd typed your settings into the console.

</details>

<details>
<summary><b>I changed a setting in the game. Will the launcher undo it?</b></summary>
<br>

Not without asking. After you play, the session report shows every change and
you decide which to keep. If you'd rather not be asked, set **After you play**
to **Keep** (your in-game changes win) or **Restore** (the launcher's copy
wins).

</details>

<details>
<summary><b>Does it work with the Steam version?</b></summary>
<br>

It finds Steam installs automatically, and the settings are the same. It's
developed against the GOG version (1.4.3), so if anything misbehaves with
Steam, please [open an issue](https://github.com/Jared-woodruff/Quake-4-Reborn/issues/new/choose).

</details>

<details>
<summary><b>Does it need administrator rights?</b></summary>
<br>

No, it runs as a normal user, and so does the game. Windows' own
compatibility list asks for administrator rights for every `Quake4.exe`, but
the game doesn't need them, so the launcher starts it without them and you
get no UAC prompt. If you ticked *Run this program as an administrator* on
`Quake4.exe` yourself, for your account or for all users, the launcher leaves
that alone and Windows asks as usual.

If Quake 4 is installed under `Program Files`, Windows redirects the game's
config into your user profile (the VirtualStore), and the launcher follows it
there.

</details>

<details>
<summary><b>Why doesn't Quake 4 just remember my field of view?</b></summary>
<br>

Because `g_fov` isn't an archived setting: the game never writes it to its
config file. The launcher passes it on the command line at every start
instead.

</details>

<details>
<summary><b>Why do weapons look soft, even at Ultra?</b></summary>
<br>

Because Quake 4 halves their textures. 184 of its materials, among them
every first-person weapon and many monsters, are shrunk to half size at every
quality level, Ultra included. With Ultra textures the launcher sets
`r_skipDownsize 1`, which keeps them at the size the artists made them. That
only works with the uncompressed textures Ultra uses, and it takes about a
quarter more video memory, so Max out picks Ultra only on cards with 2 GB or
more.

</details>

<details>
<summary><b>Windows says it protected my PC. Is that a problem?</b></summary>
<br>

SmartScreen warns about new programs that aren't code-signed. Choose
**More info**, then **Run anyway**. Every release lists the SHA-256 of its
zip, and the source is all here if you'd rather
[build it yourself](#under-the-hood).

</details>

<br>

<a name="contributing"></a>
<img src="docs/media/banners/10-contributing.svg" width="100%" alt="10. Contributing: bug reports, ideas and code are all welcome">

- **Found a bug?** [Open an issue](https://github.com/Jared-woodruff/Quake-4-Reborn/issues/new/choose)
  and attach `launcher.log` from `%APPDATA%\Quake 4 Reborn`.
- **Have an old PC?** Running the launcher on XP, Vista, 7 or 8 and telling us
  how it went is one of the most useful things you can do.
- **Want to write code?** Read [CONTRIBUTING.md](CONTRIBUTING.md) first. The
  launcher has a few unusual rules (no C runtime, XP-only imports, SSE1 only)
  and they are what keep it running everywhere.

<br>

<a name="license"></a>
<img src="docs/media/banners/11-license.svg" width="100%" alt="11. License: free software under the GNU GPL v3">

Quake 4 Reborn is free software: you can share it and change it under the
terms of the [GNU General Public License v3](LICENSE).

It's an unofficial fan project, not affiliated with or endorsed by id
Software, Raven Software, ZeniMax Media, Bethesda Softworks or GOG. Quake is a
trademark of id Software LLC, a ZeniMax Media company.

The launcher contains no game files. The background art, crosshairs and
default key bindings are read from your own copy of Quake 4 while it runs.
The pictures in this README come from the launcher's `--docs` mode, which
draws its own background on a made-up PC, so they contain no game art either.

The fonts Orbitron, Rajdhani and Share Tech Mono are used under the SIL Open
Font License 1.1 (licence texts in [assets/fonts](assets/fonts)). The logo
and icon are original artwork: [tools/logo.py](tools/logo.py) holds the
design and [tools/make_icon.py](tools/make_icon.py) draws the icon.

<br>

<div align="center">
<sub>Made for everyone still fighting the Strogg.</sub>
</div>
