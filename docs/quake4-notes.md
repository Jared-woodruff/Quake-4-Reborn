[![Quake 4 Reborn — back to the README](media/masthead.svg)](../README.md)

# Quake 4 notes

What Quake 4 (GOG 1.4.3, `Quake4.exe` / `q4base\pak*.pk4`) does with its
settings, and why the launcher works the way it does. Everything here was
read from the installed game in place or checked by running it; no game
files are copied into this repository.

## Where settings live

| File | Written by | Notes |
|---|---|---|
| `q4base\Quake4Config.cfg` | the game, at exit | `seta` lines for every archived cvar, then `unbindall` and the binds. |
| `q4base\autoexec.cfg` | the user | Executed after `Quake4Config.cfg` on every start. |
| `q4base\config.spec` | the game, once | Marks that hardware detection already ran (see below). |
| `q4base\quake4key` | the installer; the game rewrites it, unchanged, whenever it saves its config | The CD key, always at `fs_basepath`. The launcher never reads or shows it. |
| `<mod>\Quake4Config.cfg`, `<mod>\config.spec` | the game, when started with `fs_game` | A mod's own config and detection marker (see "Mods" below). |

When the game sits under `Program Files`, Vista and later redirect these
writes to `%LOCALAPPDATA%\VirtualStore\...`. GOG installs to `C:\GOG Games`
by default, so there is usually no redirection, but the launcher resolves the
VirtualStore copy first when one exists (`q4_user_file` in `q4install.cpp`).

## Why the game loses settings

### 1. "Video Quality" overwrites resolution and anti-aliasing

The Video Quality option in the main menu (`guis/mainmenu.gui` in
`pak025.pk4`, the `set_sys_vidqual` item) runs the console command
`video low|medium|high|ultra`. That calls the machine-spec code in
`Quake4.exe`, which force-sets a block of cvars per tier. Scanning the exe for
pushes of the cvar names and their values (file offsets 0x201e0-0x20af8):

| Tier | `r_mode` | `r_multiSamples` | `image_anisotropy` | `image_ignoreHighQuality` |
|---|---|---|---|---|
| Ultra | 5 (1024x768) | 0 | 8 | 0 |
| High | 4 (800x600) | 0 | 4 | 0 |
| Medium | 3 (640x480) | 0 | 1 | 1 |
| Low | 3 (640x480) | 0 | 1 | 1 |

It also sets `image_useCompression`, `image_useNormalCompression`,
`image_lodbias`, `g_brassTime`, `bse_scale`, `r_skipNewAmbient`, `g_decals`,
`g_projectileLights`, `com_purgeAll` and `s_maxSoundsPerShader`. So touching
Video Quality silently drops a widescreen resolution back to 4:3 and turns
anti-aliasing off. The session report recognises that pattern ("The in-game
Video Quality option resets resolution and anti-aliasing.") and proposes to
restore those settings.

### 2. Modern video cards are mistaken for tiny ones

The game reads video memory from WMI (`Win32_VideoController.AdapterRAM`;
strings at file offsets 0x2ea364 / 0x2ea370). `AdapterRAM` is a 32-bit value
(it cannot report more than 4 GB) and the game treats it as signed, so a card
with 2 GB or more reads as negative, far below every threshold. The
machine-spec code then turns on `image_downSize` and lowers the
`image_downSize*Limit` cvars, which makes textures blurry.

Detection (`setMachineSpec`, "detects system capabilities and sets
com_machineSpec") runs when `config.spec` is missing. When it is, the launcher
writes an empty one as it applies settings, so detection never runs. The
profile keeps `image_downSize 0`, unless the player picks the Low preset or
Low textures, which switch it on for old cards. `com_videoRam` ("holds the
last amount of detected video ram") only matters when detection runs. It is an
advanced setting on the Graphics page, *Video Memory Hint (MB)*, with no
recommendation.

### 3. `g_fov` is not archived

`g_fov` is never written to `Quake4Config.cfg`, so the game forgets the field
of view at every restart. Settings with the `SF_NOARCHIVE` flag
(`src/game/q4data.cpp`) are passed on the command line instead.

## How the launcher enforces settings

1. `profile.cfg` in the launcher's data folder is the source of truth.
2. Before every launch, `q4_apply` (`src/game/q4profile.cpp`) merges the
   profile into `Quake4Config.cfg`: managed cvars and binds are replaced,
   everything else in the file is kept. A dated backup comes first, unless the
   file is still what the launcher wrote or what the newest backup holds. The
   last 30 are kept, and the very first config stays for good as
   `Quake4Config-original.cfg`. Then a snapshot of the result is stored, and
   `config.spec` is created if it is missing.
3. The game starts with `+set` arguments for the settings flagged
   `SF_CMDLINE` or `SF_NOARCHIVE` (video mode, custom size, aspect ratio,
   fullscreen, refresh rate, MSAA, field of view), plus `r_skipDownsize 1`
   when precompressed textures are off (see "Half-size weapons and
   monsters" below). Command-line values win over the config file.
4. Optional guard hook: `autoexec.cfg` gets two lines,
   `// Quake 4 Reborn: ...` and `exec q4reborn.cfg`, and `q4reborn.cfg`
   holds the managed settings and binds. That re-applies them even when the
   game is started from GOG Galaxy or a desktop shortcut. Turning the guard
   off removes both lines again.
5. After the game exits, its config is compared with the snapshot. Changes
   are handled by the "After you play" policy: ask (session report), restore
   or keep. The same check runs after a game that was started without the
   launcher, at once when the launcher is open and otherwise at its next
   start.

A mod started from the Mods page gets the same, in its own config (see
"Mods (`fs_game`)").

## Asset packs (`fs_devpath`)

Packs from the Mods page never go into the game folder. They sit in the
launcher's data folder (`mods\q4base` for the ones that are on,
`mods\disabled` for the others), and the launcher points the game at them
with `+set fs_devpath "<data>\mods"`, only while at least one is on or the
in-game badge is shown (below). Checked by running GOG 1.4.3:

- **Search order.** The game searches `<devpath>\q4base` ahead of the whole
  install: its loose files first, then its `.pk4` files, a later name winning
  over an earlier one as in `q4base`. The launcher names packs
  `NNN_<name>.pk4` and lists them highest number first, so the top of the
  list wins. Paths with spaces work. `Quake4.exe` only uses the ANSI file
  functions (`CreateFileA`, `FindFirstFileA`), so for a path the ANSI code
  page can't spell the launcher passes its short (8.3) name, and loads no
  packs when there is none.
- **Packs can replace configs.** A `.cfg` in a pack wins over the install's.
  A pack's `autoexec.cfg` would replace the user's and the guard's line, so
  packs that carry one, or `Quake4Config.cfg`, `q4reborn.cfg`, `config.spec`
  or `quake4key`, are refused. So are packs with `.dll` or `.exe` files,
  nested `.pk4` files, files under a `q4base/` folder (the game would never
  find them), encryption, compression other than stored or deflate, and
  packs of 2 GB or more.
- **Precompressed textures.** With `image_usePrecompressedTextures 1`, and
  `image_useNormalCompression 2` for normal maps, the game loads the `.dds`
  of an image when there is one, at whatever size it is: DXT1, DXT5,
  uncompressed 32-bit, and RXGB normal maps (DXT5 with x in alpha and red
  unused; `listImages` shows them as DXT5). Images made by an image program
  are looked up under `progimg/`, named after the program:
  `addnormals(a_local, heightmap(a_h, 2))` is
  `progimg/addnormals/a_local_heightmap__a_h_2.dds` (paths after the first
  lose their slashes), `downsize(a_d, 1)` is `progimg/downsize/a_d_1.dds`,
  and sky box faces are `progimg/<path>_<face>.dds`, turned or flipped per
  face. A pack that ships the `downsize` ones at full size undoes the
  halving described under "Half-size weapons and monsters".
- **With precompressed textures off** (the launcher's Ultra) the game ignores
  every `.dds` and builds images from the `.tga` files. So while a pack with
  `.dds` files is on, the launcher adds `+set image_usePrecompressedTextures 1`,
  and `+set image_useNormalCompression 2` when one has normal maps (`.dds`
  files named `_local`, or under `progimg/heightmap/` or
  `progimg/addnormals/`). The after-play report doesn't count those as
  changes. Without normal maps in a pack (Menus HD), High is unchanged and
  Ultra loads the colour textures precompressed, as High does; with them,
  normal maps are compressed too, as at Medium.
- **A `.dds` older than its source is ignored**, so packs need fresh
  timestamps.
- **Images built at load time.** Many images ship only as a `.tga` (all of
  the napalm gun's, for one), and the game builds and compresses them as a
  level loads: bump maps to RXGB, specular maps to DXT1 without alpha, the
  others to DXT1, or DXT5 when they have alpha. A `fragmentMap 1` image and
  the result of `heightmap` or `addnormals` count as bump maps whatever the
  stage: built uncompressed, `energy_sparks`' `vpring2` (unit 1) comes out
  RGBA8 like a bump map and `vpring2_alpha` (unit 2, also 24-bit) RGB8, and
  the heat haze programs read x from alpha. An image used in more than
  one way gets the format of the use that comes last in this order:
  specular, diffuse, other, bump. A pack's `.dds` under the image's name,
  or the `progimg/` name of its image program, is used instead, as for the
  images the game ships as `.dds`.
- **High quality images.** A material stage marked `highQuality` or
  `uncompressed` (the blaster's flare, for one) makes the game ignore every
  `.dds` of that image, its own and a pack's, and build it from the `.tga`,
  uncompressed (RGB8), unless `image_ignoreHighQuality` is 1 (the launcher's
  Low and Medium), when the `.dds` is used. `forceHighQuality` never uses a
  `.dds`. A pack's `.tga` replaces the game's, though, so packs enlarge
  these with a `.tga`, which `listImages` shows bigger but without a `P`. A
  pack can hold both: a `.tga` next to a `.dds` of the same image doesn't
  stop the `.dds` being used where the image isn't high quality. The new
  `.tga` does make every older `.dds` of the image stale, though, the game's
  and other packs', so a pack with one needs its own `.dds` of the image
  too (the remaster makes both when the game ships a `.dds`).
- **Sizes are rounded down to a power of two** when the game builds an
  image from a `.tga`: a 384 px `.tga` loads at 256.
- **Downsizing still applies.** `image_downSize` and its limits (Low texture
  quality) shrink a pack's textures like the game's own.
- **Lights.** Quake 4's light images are in `gfx/lights/` (62 `.tga`, 3
  `.dds`; there is no `lights/` folder). The game keeps the ones it builds
  from a `.tga` uncompressed whatever the settings, and the first ones it
  loads at start-up (`squarelight1`, `round` and
  `makeIntensity(gfx/lights/squarelight1a)`) always come from the `.tga`,
  even when a pack has a `.dds` of them and `image_ignoreHighQuality` is 1.
  Remaster Textures leaves `gfx/lights/` alone. The separate
  [Atmosphere tool](../src/game/q4atmosphere.cpp) reads up to 32 named
  room and fixture images from the game archives in search order and
  writes native-size 24-bit TGA replacements. It omits the flashlight,
  dedicated falloff strips, fog, fire and maps with shipped DDS copies.
  Multiple materials can use a single projection. A light in a level
  can also have its own tint, intensity and animation. The editor's scene
  illustrates one projection on a neutral surface. Archive tests compare
  the packed pixels with the Light map view. In-game results still need
  a visual check.
- **Menus and loading screens.** The menus and loading screens are GUIs
  (`guis/*.gui`) that name their images by path (`background
  "gfx/guis/mainmenu/load_bar"`), without a material. The game makes a
  plain material for each, so the image loads as a material's does: from
  its `.dds` (most ship as one), or built from the `.tga` at load, and a
  pack's `.dds` replaces either. A level's loading screen is
  `guis/loading/generic.gui` showing the picture its `mapDef` names
  (`"loadimage" "gfx/guis/loadscreens/airdefense"` in `def/maps.def`;
  `"savethumb"` is its picture in the Load Game menu). The pictures are
  square images of 4:3 art, 512 px (1024 for some multiplayer maps),
  stretched over the whole 640x480 GUI space, and so over the whole window:
  at 3840x2160 a 512 px picture is stretched more than four times. 54 of
  the images only GUIs name ship only as a `.tga` (in `gfx/guis/` and
  `gfx/mp/`); the 48 of them in the menus and loading screens are mostly
  multiplayer maps' loading screens and menu pictures (`q4cmp*`, `q4dz*`,
  `q4x*`), and the rest are in-game screens such as the HUD's. Nine more
  `.tga` files there are only masks the materials make with `makealpha`,
  never loaded as they are. Of `gfx/guis/common/` the menus use four
  pictures; its other 256 are the levels' screens. The GUI code sizes a
  few images by their pixels: a list's or edit box's scroll bar is as wide
  as `scrollbarv` (as tall as `scrollbarh`), and its thumb
  (`scrollbar_thumb`) and a slider's `thumbShader`
  (`gfx/guis/mainmenu/slider_bar`, in every menu slider) as big as the
  image, so packs leave those four at their size. The splash
  screen (`gfx/guis/mainmenu/splash`) and the loading screens' fallback
  picture (`gfx/guis/loadscreens/generic`) have materials with
  `forceHighQuality`, so packs enlarge them with a `.tga`.
- **Add-on paks** (those with an `addon.conf`) are searched only while one of
  their own maps is loaded, unless `fs_searchAddons` is 1. That is the id
  Tech 4 rule from the Doom 3 source; `Quake4.exe` has both names, but it
  wasn't tried. The Mods page marks such packs "add-on".
- **Memory.** `Quake4.exe` is large-address-aware: 4 GB of address space on
  64-bit Windows. On airdefense2 `listImages` counted 200 MB of textures
  with precompressed textures, 803 MB at Ultra (every image built from the
  `.tga`, uncompressed), 740 MB with the Everything packs at 2x and
  2,810 MB at 4x. Past 2 GB its own total wraps and prints a negative
  number, so that last figure adds up its rows. The game's address space
  stayed between 849 and 886 MB in all four, with the largest free block at
  2 GB: the textures are in the graphics card's memory (measured on an
  NVIDIA card), so 4x needs room on the card, not in the game.

## Mods (`fs_game`)

Full mods have their own folder next to `q4base`, usually with a
`description.txt` whose first line is the mod's name in the game's Mods
menu. The Mods page lists every such folder that has `.pk4` files or a
`description.txt` (not `q4base` or `q4mp`) and starts one with
`+set fs_game <folder>`. Checked by running GOG 1.4.3 on a scratch base and
save folder:

- **Search order.** With `fs_game` set, all of the mod's folders come before
  all of `q4base`'s: `<savepath>\<mod>`, `<devpath>\<mod>`,
  `<basepath>\<mod>`, then the same three for `q4base`. In each folder loose
  files come before `.pk4` files. So a mod's files win over asset packs
  (`<devpath>\q4base`), and packs still replace the game's own files that
  the mod leaves alone. The game searches `<devpath>\<mod>` too, so for a
  mod named like a folder of the packs library (`disabled` holds the packs
  that are off) the launcher leaves the packs out.
- **The mod's own config.** Once the mod has a `Quake4Config.cfg` the game
  reads that one; until then it finds `q4base`'s through the search path.
  It writes the mod's at `<savepath>\<mod>`, at the end of start-up and at
  exit, and leaves `q4base`'s alone. As in `q4base`, `default.cfg` runs
  first and `autoexec.cfg` last.
- **`config.spec` is looked for only in the mod's folder.** Without one the
  first start of a mod runs the hardware detection and saves Low settings
  (`com_machineSpec 0`, `com_videoRam -1`, `image_downSize 1`,
  `image_downSizeLimit 128`, `image_ignoreHighQuality 1`, `r_mode 3`), over
  `+set r_mode` on the command line too, then leaves an empty `config.spec`
  in the mod's folder. With an empty one there beforehand nothing is
  detected and the config's values stay.
- **`autoexec.cfg`.** A mod without one runs `q4base`'s, guard line
  included. A mod's own replaces it, so the guard doesn't run for that mod;
  the launcher's `+set` arguments and the config it writes still apply.
- **Other files.** The game copies `gamex86.dll` into `<savepath>\<mod>` at
  every start. `qconsole.log` stays in `q4base`.
- **Folder names.** A name with spaces works when quoted. The game splits
  its command line with the console's lexer (`TokenizeString` in the Doom 3
  source): unquoted, a name ends at most punctuation and bytes above 127
  count as spaces, so the launcher quotes every name that isn't only
  letters, digits and `_`. An argument that starts with `+` begins a new
  command even in quotes, and `Quake4.exe` opens files with the ANSI
  functions, so the Mods page can't start a folder whose name starts with
  `+` or that the ANSI code page can't spell.

So before a mod starts, `q4_apply` with `ApplyOptions.game` merges the
profile into the mod's `Quake4Config.cfg` (a copy of `q4base`'s the first
time; VirtualStore-aware like the rest) and creates the mod's empty
`config.spec`. The mod's config as it was before the launcher first changed
it is kept as `backups\<mod>\Quake4Config-original.cfg`. The snapshot goes
to `snapshot-mod.cfg`, with the mod's folder in `snapshot-game.txt`;
`q4base`'s config and `snapshot.cfg` stay as they were. After the session
the mod's config is compared with that snapshot. When it shows no changes,
here or when the launcher starts, `q4base`'s is checked as well, for a game
started from GOG since. The report's choices go only into the config the
changes came from, so changes waiting in the other are still offered later.
Values kept from a mod reach `q4base`'s config at its next apply; the guard
file has them at once.

## The in-game badge

With "Reborn Badge in the Game" on (Launcher page, on by default) the
launcher writes `mods\q4base\zzz_q4reborn.pk4` before every launch
(`q4badge.cpp`). It holds copies of `guis/mainmenu.gui`,
`guis/loading/generic.gui` and `guis/loading/intro.gui` with the badge
added, and the emblem as `gfx/guis/q4reborn/emblem.tga`. It loads through
`fs_devpath` like an asset pack, and its name sorts after the `NNN_` packs,
so its copies win over theirs. The Mods page doesn't list it, and with the
option off the next launch deletes it. Checked by running GOG 1.4.3:

- **Copies of what the game would show.** Each file comes from the first
  place that has it in the game's search order: the packs that are on, top
  of the list first, then loose files in the install's `q4base` (its
  VirtualStore copy first), then the install's paks. Within a folder the
  game reads loose files before that folder's paks, and `fs_devpath` comes
  before the install, so the badge's copy of a loose menu replaces it: it
  has to be made from that file, or a menu installed as loose files would
  disappear. Add-on paks (with an `addon.conf`) are skipped, as the game
  skips them outside their own maps, and they aren't counted in the status
  line. So a pack with its own menu gets the badge on its menu. Loose files
  in `mods\q4base` come before every pack, the badge's included, so a menu
  there shows without the badge.
- **The GUI files** are Latin-1 text with CRLF line endings, laid out in a
  640x480 space that is stretched to the window. The badge is a few
  `windowDef`s with `noevents 1`, so they take no clicks, added at the end
  of `p_main` (the main menu's front page) and of each loading screen's
  `Desktop`. A file without that window (a pack's own menu may have none)
  is logged and left out. The emblem's width is worked out from the game's
  resolution so it stays square on screen.
- **Text.** The badge uses `fonts/marine`, which has `·` (0xB7) and `×`
  (0xD7). Quake 4's colour codes aren't Doom 3's (`^6` is magenta), so each
  colour is a window of its own. At `textscale 0.16` a character is about
  5.75 units wide; where the line would run out of room the least important
  items go first: refresh rate, then resolution, then anti-aliasing.
- **The title's fades.** The front page fades its title (`q4text`) in from
  black and dims it to 0.4 while a submenu is open, with `transition
  "q4text::matcolor" ...` in its event handlers. A GUI can't read another
  window's colour, so the badge adds the same transition for its own
  windows after each of those, with the alpha scaled by the title's
  brightness.
- **What it shows.** On the main menu, R E B O R N under the 4 of the
  game's title (placed from `q4text`'s rect, so it follows a menu that
  moves or resizes the title; left out when the title isn't in `p_main` or
  has another shape, which means other art), and at the bottom left the
  emblem, QUAKE 4 REBORN and the version over a
  line like `ENHANCED · HD TEXTURES · 1920×1080 · 120 HZ · 8X AA`: the packs
  that are on, the resolution, the refresh rate in fullscreen, and
  anti-aliasing. On the loading screens, the emblem, QUAKE 4 REBORN and the
  same line, in the room left of the load bar (which starts at x 235).
- **Only from the launcher.** A game started from GOG Galaxy or a shortcut
  has no `fs_devpath`, so no packs and no badge; the guard's settings still
  apply. A mod's own menus win over the badge, because the mod's folders are
  searched first. The badge is made at launch, so a resolution changed in
  the game shows from the next launch. A pure multiplayer server makes the
  game load only the paks the server has (the Doom 3 source's rule; not
  tried), so its loading screens there are the game's own.

## Running the game for tests

The game rewrites `q4base\quake4key` at `fs_basepath` every time it saves
its config, at the end of start-up included. So tests never run it on the
install folder itself, but on a scratch base folder:

- Make `<scratch>\base\q4base` with hard links to the install's `.pk4` files
  (same drive; the game only reads them) and a copy of `gamex86.dll`, and
  start `Quake4.exe` with `+set fs_basepath <scratch>\base +set fs_savepath
  <scratch>\save`, plus `+set fs_devpath <packs>` to try a pack.
- Put an empty `config.spec` in the save folder's `q4base`. Without it the
  first-run detection reads -1 MB of video memory and picks Low quality,
  which shrinks every texture.
- To try a mod, put its folder next to `q4base` in the scratch base, add
  `+set fs_game <folder>`, and give the mod's save folder its own empty
  `config.spec` too.
- Only `+set` works on the command line of such a base, and it is applied
  after the configs. `+exec`, `+map` and `+quit` are ignored because the base
  has no `quake4key`: id Tech 4 drops start-up commands without a valid key
  (`idCommonLocal::Init` in the Doom 3 source). An installed game has its key,
  which is what *Continue campaign* (`+loadGame`) counts on. Commands go in an
  `autoexec.cfg` in the scratch base, with `wait` between them. It runs
  before the game has started up (`map` is still an unknown command then),
  so it starts with a `wait` too, e.g. `wait 30`, `map game/airdefense2`,
  `wait 300`, `screenshot 1600 1200`, `listImages`, `quit`.
  `+set com_skipLevelLoadPause 1` skips "click to continue" after a level
  loads, and `+set logFile 2` writes `qconsole.log` to the save folder.
- The game keeps only the first 64 words of its command line ("The command
  line holds 64 words" below). A test that sets more cvars than fit puts
  them in `set` lines at the top of the `autoexec.cfg` instead, ahead of the
  first `wait`; checked after a map had loaded, every one of them held.
- A new save folder has no config, so the game asks about usage statistics
  over the main menu. `+set net_reportUsageStatistics 0` stops it (1, the
  default, asks; 2 reports without asking).
- `listImages` marks the images the game loaded from a `.dds` with a `P`
  after the number (` 709:P  512  512 dflt DXT1A ...`). A pack's textures
  show there at their new size; images the game built from a `.tga` at load
  time have no `P`.
- Windows wants administrator rights for `Quake4.exe` (see "Administrator
  rights" below). Tests set `__COMPAT_LAYER=RunAsInvoker HighDpiAware` for
  the game, as the launcher does.
- PrintWindow captures the game's window as white: use `screenshot`.
- List the install's files (size and time) before and after: nothing should
  change.

## Other details

- **Administrator rights.** On Windows 11 `CreateProcess` fails for
  `Quake4.exe` with error 740 (`ERROR_ELEVATION_REQUIRED`) even with no
  compatibility setting asking for it and no manifest in the exe. A copy in
  another folder fails the same way, and the same copy renamed starts
  normally, so it is Windows' own compatibility database matching the exe by
  name, most likely for PunkBuster (`pb\` in the install), which once needed
  the rights. The game runs normally without them. `q4_create_process`
  (`q4launch.cpp`) therefore tries again with `__COMPAT_LAYER=RunAsInvoker`,
  followed by the layers the game would have had (`HighDpiAware`, or the
  user's own from the registry), so there is no UAC prompt and the game runs
  as the user. Running as the user also keeps writes to a `Program Files`
  install in the VirtualStore, where `q4_user_file` looks for them. When the
  user ticked *Run this program as an administrator* (`RUNASADMIN`), the
  launcher asks with `runas` as before. Compatibility settings are the
  user's own (`HKCU`) or for all users (`HKLM`, *Change settings for all
  users*), and Windows applies both. The `HKLM` values are only in the 64-bit
  registry view: a 32-bit program's default view (`WOW6432Node`) has none of
  them, so `read_compat` reads both hives in the 64-bit view.
- **The command line holds 64 words.** The game keeps the first 64 words of
  its command line and drops the rest without a message. A quoted path is
  one word and `+set name value` is three, so a test with 33 `+set`s kept
  only the first 21: the others stayed at their defaults. That matches
  `idCmdArgs` in the Doom 3 source (64 words; it also stops at 2048
  characters, and at a quote that isn't closed), and the game splits the
  words with its lexer: quotes group words, other punctuation starts a new
  one (`a+b` is two), bytes above 127 count as spaces, `//` and `/* */`
  are comments (the byte right after `*/` is skipped too, and `/*/` is a
  whole comment), and `$ name` is one word, the cvar's value, which is
  empty that early. It reads the line in the ANSI code page, so a
  character that code page lacks is a `?`, a word of its own.
  `q4_cmdline_words` counts the words the same way.
- **A command cut in two still runs.** Each word that starts with `+`
  begins a console command, which gets the words up to the next one
  (`ParseCommandLine`), and `set` lines take their value from the third
  word. When the 64th word is a `+set`'s name, the game runs `set name`
  without a value and the cvar ends up empty, which overrides the config.
  So the launcher's own arguments come first (33 words with packs on, at
  most 45 with every setting it passes, a mod, packs and borderless), and
  the user's extra arguments come last, so they can override: they have 19
  words or more, and the launcher leaves out the ones from the first
  command that wouldn't reach the game whole (or from the command with a
  quote that isn't closed) on. The Launcher page warns when that happens,
  and the log counts the words of every launch.
- **Video modes.** `r_mode` indexes a fixed table (`Q4_VIDMODES` in
  `q4data.cpp`); any other size uses `r_mode -1` with `r_customWidth` and
  `r_customHeight`. `r_aspectRatio` is 0 = 4:3, 1 = 16:9, 2 = 16:10.
- **Anti-aliasing levels.** With `r_multiSamples` above 1 the game asks
  `wglChoosePixelFormatARB` for a double-buffered window format with that many
  samples (24-bit depth, 8-bit stencil, 8 bits per channel). When the driver
  has none, it logs "qwglChoosePixelFormatARB() couldn't find any matches"
  (a string in `Quake4.exe`) and can't open its window, and id Tech 4 then
  retries in safe mode: 640x480 without anti-aliasing. The limit for windows is
  often lower than `GL_MAX_SAMPLES` (the off-screen limit), so the GPU probe
  asks for 16, 8, 4 and 2 samples the same way the game does, and Max out and
  the Optimize check use the highest one that works.
- **Half-size weapons and monsters.** 184 materials wrap their images in
  `downsize(...)`, which halves them at every texture level. They include
  all ten first-person weapons (1024 px art shown at 512), the weapons'
  world models, and many monsters and characters. The paks also ship the
  halved results precompressed, as `progimg/downsize/*.dds`.
  - `r_skipDownsize 1` ("skip downsize command in materials" in
    `Quake4.exe`) keeps the full size, but only for textures built from the
    `.tga` files at load time. With `image_usePrecompressedTextures 1` the
    half-size DDS files load anyway: in game only 4 generated images
    changed.
  - With precompressed textures off (the launcher's Ultra), it doubled all
    75 such textures on airdefense2 and added about 137 MB of texture
    memory (+24%). With it, Ultra used about 1.2 GB on airdefense1.
  - The game doesn't archive the cvar. So when the profile has
    `image_usePrecompressedTextures 0`, the launcher passes
    `+set r_skipDownsize 1` and writes `set r_skipDownsize 1` into
    `q4reborn.cfg`; otherwise it leaves the cvar alone.
  - Max out picks Ultra textures on cards with 2 GB of video memory or more,
    which leaves room for the screen buffers and bigger levels; High from
    256 MB or when the memory is unknown; and Medium below that. Cards report
    a little less than they are sold with, so each limit allows 1/16 below
    it. Max out never lowers the texture level the player chose; the
    Optimize page points out Ultra on a smaller card instead.
- **Borderless.** Quake 4 has no borderless mode. The launcher starts it
  windowed at the desktop size with `win_xpos 0` / `win_ypos 0` and strips
  the window frame once it appears (`make_borderless` in `q4launch.cpp`).
- **High DPI.** On scaled desktops Windows would render the game at a lower
  virtual resolution and stretch it. The launcher sets
  `__COMPAT_LAYER=HighDpiAware` for the game process on Vista and later,
  unless the user set compatibility options on `Quake4.exe` themselves.
- **Default binds** come from `default.cfg` in the newest pak that has one,
  because later pak names override earlier ones. In GOG 1.4.3 that is
  `pak021.pk4`: it adds `-` for the Napalm Launcher (`_impulse10`) and `b` for
  the buy menu to the `pak001.pk4` set. It binds `f` twice and the later bind
  wins, so 59 bind lines give 58 keys. Language packs
  (`zpak_<language>*.pk4`) only count for the language in `sys_lang`; the
  French, Italian and Spanish ones carry their own `default.cfg` (the French
  one uses an AZERTY layout), the English ones do not. `q4_paks` in
  `q4install.cpp` lists the paks in this order, and the launcher reads
  default binds and crosshairs through it.
- **Crosshairs** are `gfx/guis/crosshairs/*.tga` (uncompressed 32-bit; the
  `crosshair_q3_*` ones are 64x64 white with the shape in alpha, the weapon
  ones 32x32). The in-game picker runs `chooseCrosshair`; the launcher sets
  `g_crosshairCustom 1` and `g_crosshairCustomFile`.
- **Safe mode is saved.** When the game can't open its window it falls back
  to `r_mode 3` without anti-aliasing, with refresh rate and aspect ratio 0,
  and writes that to its config at exit. The session report recognises the
  pattern and proposes to restore all four.
- **Refresh rates.** `r_displayRefresh` takes 0 to 200 (the range in the
  Doom 3 source), so the launcher doesn't offer rates above 200 Hz. 0 leaves
  the choice to Windows.
- **Key names.** The game names letters and digits by their virtual key and
  other keys by the character they type without Shift, so the names follow
  the player's keyboard layout. The key left of 1 always opens the console. A
  one-character name is case-sensitive: `bind "F"` doesn't bind the F key,
  which the game calls `f`.
- **Save names.** The game turns spaces and punctuation in a save's file name
  into `_` (`ScrubSaveGameFileName` in the Doom 3 source). The launcher
  names its copies the same way, or the game couldn't load them.
- **Background art.** Behind the settings pages the launcher shows the 12
  loading screens from `pak001.pk4` (`gfx/guis/loadscreens/*.tga`, 512x512
  images of 4:3 art), decoded at run time from the user's own install. Home
  and the first run use the launcher's own [illustrations](../assets/ART.md).
