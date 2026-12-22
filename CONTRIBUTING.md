[![Quake 4 Reborn — back to the README](docs/media/masthead.svg)](README.md)

# Contributing to Quake 4 Reborn

Thanks for wanting to help. Bug reports, ideas, testing and code are all
welcome, and you don't need to write C++ to make a difference.

| Help out | Work on the code | Finish it |
| :--- | :--- | :--- |
| [Ways to help](#ways-to-help) | [Building](#building) | [Code style](#code-style) |
| [Reporting a bug](#reporting-a-bug) | [The Windows XP rules](#the-rules-that-keep-windows-xp-working) | [Pull requests](#pull-requests) |
| [Code of conduct](#code-of-conduct) | [Testing your change](#testing-your-change) | [The pictures in the README](#the-pictures-in-the-readme) |

## Ways to help

- **Test on old Windows.** The launcher is checked automatically for Windows
  XP compatibility, but so far it has only been run by hand on Windows 11. If
  you have a machine with XP, Vista, 7 or 8, run it there and tell us how it
  went, good or bad.
- **Report bugs**, especially settings that don't stick or that the launcher
  gets wrong.
- **Share what you know about Quake 4.** A setting the game mishandles, a fix
  that works on your hardware, a mod that should be supported: open an issue
  with the idea.
- **Try the remaster kit.** [`tools/remaster`](tools/remaster/README.md)
  rebuilds the game's textures on your own graphics card. Tell us what looks
  wrong and which settings worked. Packs made from the game's art are for
  your own copy of the game, so don't attach them.
- **Write code.** Read the rest of this page first.

## Reporting a bug

Use the [bug report form](https://github.com/Jared-woodruff/Quake-4-Reborn/issues/new/choose).
It asks for:

- the launcher version (in the title bar, next to the name);
- your Windows version, and whether it's 32-bit or 64-bit;
- which Quake 4 you have (GOG, Steam, disc), and whether you play with the
  original engine or openQ4;
- `launcher.log`, from `%APPDATA%\Quake 4 Reborn`, or from the `Q4R-Data`
  folder next to the exe in portable mode.

Paths in the log can show your Windows user name; edit them out if you'd
rather. The launcher never reads the game's CD key file, so the key can't end
up in the log, and you should never post it anywhere.

## Building

You need:

- **Visual Studio 2022 or newer** with the **Desktop development with C++**
  workload (the MSVC x86 tools and a Windows SDK). The free Community edition
  is fine.
- **Python 3**, for the Windows XP check that runs after every build. Without
  it the check is skipped with a note.

```
build.cmd            build, then check that the exe loads on Windows XP
build.cmd nocheck    build only
```

`build.cmd` finds Visual Studio with `vswhere`, compiles every `.cpp` under
`src\rt`, `core`, `game`, `gfx`, `ui` and `app`, links
`build\Quake4Reborn.exe` and runs [`tools/check_xp.py`](tools/check_xp.py). A
failed XP check fails the build. GitHub Actions runs the same script on every
push and pull request. [CodeQL](.github/workflows/codeql.yml) scans the code
from that build too, with the Python tools and the workflows; its findings are
under the repository's **Security** tab.

### Where to make a change

| Source | What it handles |
| :--- | :--- |
| [app](src/app) | The window, every page and dialog, the setting previews, sessions and the launcher artwork |
| [ui](src/ui) | Controls, keyboard focus, tooltips and animation |
| [gfx](src/gfx) | The software renderer, text, and the freight bay behind the previews (`scene.cpp`) |
| [game](src/game) | Game discovery, settings, launch, packs, mods, remastering, openQ4 and the in-game badge |
| [core](src/core) | Files, hardware detection, downloads, archives and image processing |
| [rt](src/rt) | Small runtime built on Win32, including memory, strings and containers |

A new setting is one entry in `src/game/q4data.cpp`. Its page, search,
presets and recommendation follow from there. Give it a picture in
`src/app/preview.cpp`.

## The rules that keep Windows XP working

The launcher is one x86 exe that has to start on Windows XP SP3 as well as on
Windows 11, on any processor with SSE. That takes a few rules you won't see in
most C++ projects:

- **No C runtime, no STL, no exceptions, no RTTI, no thread-safe statics.**
  `src/rt` provides `Str`, `Vec`, memory, formatting, math and the `rt_entry`
  entry point. Don't include standard headers that pull in the CRT.
- **Imports must exist on XP SP3.** Anything newer than XP is loaded at run
  time with `sys_fn<T>(dll, name)` (`src/core/sys.h`). A new import fails
  `check_xp.py` until it has been checked against XP SP3 (the "minimum
  supported client" in Microsoft's documentation) and added to the `ALLOWED`
  list in the script.
- **SSE1 only** (`/arch:SSE`: Pentium III, Athlon XP). `check_xp.py`
  disassembles the finished exe and rejects any newer instruction, including
  the ones intrinsics such as `__popcnt` compile to whatever `/arch` says. It
  needs `dumpbin` for that, which `build.cmd` puts on the path. SSE1 has no
  double-precision instructions, so keep per-pixel code in `float` and round
  with `f_iround` / `f_ifloor` from `src/rt/rt.h` (`f_itrunc` truncates).
  Casts from `float` to `int` and smaller types are one SSE instruction, but
  a cast to a 32-bit unsigned type (`u32`, `size_t`) or to `long long` calls
  the slow x87 helper `_ftol2`, and one to `unsigned long long` doesn't link.
  For values below 2^31 (and not NaN), convert with these and cast the `int`.
- **The manifest:** `trustInfo` stays in the asm.v2 namespace, because XP
  before SP3 can restart over an asm.v3 one. The DPI settings sit in
  `asmv3:windowsSettings`, which XP ignores.
- **The PE header** says subsystem 5.01 and OS version 5.1 (set in
  `build.cmd`).

## Testing your change

> [!WARNING]
> A normal, windowed run of the launcher writes to your game's `q4base`
> folder whenever you save settings or press Play. `--data` only moves the
> launcher's own files. If you're testing anything that applies settings,
> back up your config or use a copy of the game folder.

### Self-test

```
build\Quake4Reborn.exe --selftest <dir>
```

This needs Quake 4 installed. It copies your game config into a fake install
inside `<dir>` and never writes to the real one; the game's paks are only
read. The details are in `<dir>\selftest.log`. The exit code is the number of
failed checks, 100 without a folder, and 100 plus that number when it found no
game config to work with.

After the basics come groups that don't depend on each other. `--only`
runs the ones you name, and several runs can go side by side, each in a folder
of its own:

```
build\Quake4Reborn.exe --selftest <dir> --only studio,atmosphere
```

| Groups | What they check |
| :--- | :--- |
| `settings` `recovery` | Import, apply, the guard, the after-play comparison, Max out on made-up hardware, damaged files |
| `packs` `mods` `hub` | The pack library, mod ZIPs, archives and updates, saves, play profiles, downloads that stop half-way |
| `launch` `badge` `openq4` | Command lines counted the way the game reads them, the badge in the game's menus, engine setup |
| `images` `visuals` `materials` | PNG, TGA, inflate, SHA-256, resizing and DXT against known results and the game's own files |
| `plans` `samples` `remaster` | What a remaster would make, recipes rebuilt at the game's size, a small run stopped and carried on |
| `studio` `atmosphere` | The preview compared with the finished pack, pixel for pixel |
| `tools` `window` | Search, presets, undo, layout, keyboard and pointer on every page |

- To check that the game starts without a UAC prompt, the self-test starts a
  copy of `Quake4.exe` in `<dir>` suspended and ends it at once, so none of
  the game's code runs. It never starts openQ4 either; those checks use a
  synthetic package.
- Material Studio is checked with Local. To check the GPU path as well, run a
  second pass with `--selftest <dir> --test-esrgan <folder>`, where the folder
  holds the Real-ESRGAN executable and its models.
- On supported Windows systems, run it on NTFS so it can create and unlink
  scratch packs. See [openQ4](docs/openq4.md#verification-status) for the live
  checks.

### Pictures and recordings

Headless runs render without a window, never write to the game, the profile or
`launcher.ini`, and never start the game (Play only shows a message):

```
build\Quake4Reborn.exe --data <dir> --screenshot shot.png --page graphics --frames 40
```

| Option | What it does |
| :--- | :--- |
| `--data <dir>` | keep the launcher's files in `<dir>` (headless runs only log when given this) |
| `--docs` | use fictional hardware, a sample install and the launcher's own illustrations |
| `--screenshot <file.png>` | render to a PNG without a window |
| `--record <dir>` | save every frame as a PNG, for GIFs |
| `--page <name>` | `home`, `hub`, `optimize`, `display`, `graphics`, `audio`, `controls`, `gameplay`, `mods` or `launcher` |
| `--modal <name>` | `none`, `welcome`, `notfound`, `confirm`, `help`, `find`, `presets`, `report`, or a sample hardware change: `newdisplay`, `newgpu`, `newhardware`. With `--docs` also `engine`, `visualpacks`, `studio` and `atmosphere`. |
| `--modal hub0` to `hub9` | open the Play Hub on Remaster, Mods, Collections, Profiles, Saves, Gallery, Benchmark, Missions, Engines or Help |
| `--script "<timeline>"` | timed input, see below |
| `--frames N` | frames to run before the picture is taken (default 30) |
| `--size WxH`, `--scale S` | window size, and DPI scale (1.5 = 144 DPI) |
| `--scroll px`, `--mouse x,y`, `--click N` | scroll the page, put the pointer somewhere, click on frame N |
| `--intel <setting>` | show a setting's details and preview, as if the pointer were on it |
| `--art N` | choose a settings page background for comparable shots |
| `--fps N` | frame rate the recording simulates (default 60) |
| `--cursor` | draw the mouse pointer (always on when recording) |
| `--demo-report` | show the after-play report with sample changes |
| `--bench N` | after the screenshot, time N more frames and log the cost of each section |
| `--backdrop <file.png>` | write the code-drawn background and exit |
| `--scene <file.png> [WxH] [key=value;…]` | draw only the previews' freight bay, for example `shot=0;fov=74;samples=16`. The keys are in `scene_cli` in [`main.cpp`](src/app/main.cpp). |

A `--script` timeline is a list of `frame:action` items separated by `;`. An
action points at a control by its name in the code, so a script survives a new
layout:

| Action | What it does |
| :--- | :--- |
| `mouse=<where>` | put the pointer there |
| `move=<where>[,frames]` | glide the pointer there (12 frames unless given) |
| `click`, `click=N` | hold the left button for one frame or N frames. Combine with `move` to drag a control |
| `row=name` | scroll to a row of the page: a setting such as `r_multiSamples`, or an id such as `set_backups` |
| `wheel=n` | turn the mouse wheel n notches (positive is up) |
| `text=string` | type into the focused field |
| `key=vk[,ctrl,shift]` | send a decimal Windows virtual-key code with optional modifier flags. For Ctrl+3 use `key=51,1` |
| `page=name`, `modal=name` | switch page, open a dialog |
| `hide`, `show` | hide or show the pointer |

`<where>` is `@name`, with an index for the parts of a control and a spot
across and down it: `@fix_all`, `@nav/4`, `@hub_tabs/2` or
`@r_multiSamples/3:0.7:0.5`. Plain `x,y` works too, in 96-DPI units at any
`--scale`. When a control isn't there, the run ends with exit code 4 and a
`script:` line in `launcher.log` says which.

For example, open the Optimize page and press Fix all:

```
build\Quake4Reborn.exe --docs --data demo --record frames --fps 20 --frames 80 --script "0:mouse=640,500;10:move=@nav/2;24:click;40:move=@fix_all;56:click"
```

**Frame cost.** Add `--bench 200` to a screenshot run (with `--data`) and the
time per frame of every `PROF("name")` section goes to `launcher.log`. Compare
runs at the same window size and DPI, with the same page and background.

### Remaster without the window

`--remaster <dir>` runs the texture remaster against the first Quake 4 install
found and logs to `<dir>\remaster-cli.log`; the pack ends up in
`<dir>\remaster\pack`:

```
build\Quake4Reborn.exe --remaster <dir> --preset weapons --esrgan <path to realesrgan-ncnn-vulkan.exe>
```

| Option | What it does |
| :--- | :--- |
| `--preset <name>` | `weapons`, `characters`, `levels`, `menus`, `effects`, `reflections` or `everything` |
| `--include "<globs>"` | pick textures instead (`;` between them) |
| `--finish <name>` | `classic` (the default), `refined` or `strong` |
| `--rscale 2` or `4`, `--rmax <pixels>` | the size, and the largest side (2048 at 2x and 4096 at 4x, as the Mods page picks them) |
| `--esrgan <exe>` | use Real-ESRGAN; without it, the launcher's own Lanczos filter |
| `--workers N` | threads |
| `--plan` | write what would be made to `<dir>\plan.txt` and stop |
| `--verify N` | rebuild N of the game's image-program textures (or cube faces) at its own size and compare them with its files (`<dir>\verify.txt`; exit code 1 when there was nothing to compare) |

`plan.txt` has one line per texture and source image. The textures the game
ships as `.dds` are the same as in the Python kit's `jobs.json`. Lines with `-`
for the game's format are images the game builds from `.tga` files as a level
loads, which the kit leaves out. They come from the game's materials (without
the unused `test.mtr` and `shaderdemo.mtr`), and from `gfx/guis/` and `gfx/mp/`
for the images only the GUIs name. `TGA` marks the high quality ones, which the
game builds from the `.tga` unless `image_ignoreHighQuality` is 1 (Low and
Medium).

The folder can't be inside a Quake 4 install or this repository (exit code
103): the textures are the game's art.

### The badge, and the real game

`--badge <dir>` writes the in-game badge for the first Quake 4 install found to
`<dir>\q4base\zzz_q4reborn.pk4`, from the launcher's profile and packs (only
read; `--data` picks which launcher folder), and logs to
`<dir>\badge-cli.log`. Start a scratch game with `+set fs_devpath <dir>` to see
it. The same folders are off limits (exit code 103), since the pack holds the
game's GUI files.

Quake 4 rewrites `q4base\quake4key` and its configs in its base folder whenever
it saves, so never start it on your install from a test. Give it a scratch base
folder of hard-linked paks instead, as
[docs/quake4-notes.md](docs/quake4-notes.md#running-the-game-for-tests)
describes. That is also how to try an asset pack.

## The pictures in the README

Everything in [`docs/media`](docs/media) is generated:

```
python tools/docs/make_media.py          everything
python tools/docs/make_media.py svg      section banners, buttons, keyboard, data plate and masthead
python tools/docs/make_media.py shots    screenshots and recordings
python tools/docs/make_media.py hero     render the field terminal, then the cover and the social card
python tools/docs/make_media.py cover    only the cover and the social card, from the last render
```

All of them need **Pillow**, and all but `cover` a build of the launcher.

- `svg` also needs **Inkscape 1.x**, in its default install folder or named by
  `INKSCAPE`. It turns all text into outlines with the bundled fonts, so the
  SVGs look the same in every browser. The banners are in
  [`tools/docs/banners.py`](tools/docs/banners.py). Animations start and end on
  the picture that readers with reduced motion get.
- `shots` also needs **ffmpeg** on `PATH`. It runs the launcher in `--docs`
  mode, so the pictures contain no game art and nothing about the machine that
  made them. To retake a few, or look at them before replacing the old ones:
  `python tools/docs/shots.py --out some/folder home tour`. The recordings are
  scripted in [`tools/docs/shots.py`](tools/docs/shots.py).
- `hero` also needs **Blender 5.2 or newer**, in its default install folder or
  named by `BLENDER`. It photographs five pages of the launcher, puts them on
  the screen of [the terminal](tools/docs/terminal.py) and takes a few minutes
  on a fast graphics card.
- `docs/media/social-preview.jpg` is the picture GitHub shows when somebody
  shares a link. It isn't picked up by itself: upload it in the repository's
  **Settings > General > Social preview**.
- Edit the lettering and both sizes of the Q4 emblem in
  [`tools/logo.py`](tools/logo.py). Run `python tools/make_icon.py` with
  Inkscape and Pillow installed. Commit `assets/logo.png`, `assets/emblem.png`
  and `res/app.ico` with the source. The script also exports standalone SVGs
  in `build/`. Rebuild the launcher before regenerating the README pictures.

See [Artwork and credits](assets/ART.md) for the illustrations and how they
were made. Keep game art out of the repository by capturing screenshots in
`--docs` mode.

## Code style

- Follow the code around you: 4 spaces, LF line endings, UTF-8.
  [`.editorconfig`](.editorconfig) sets this up in most editors. `build.cmd`
  is the exception: cmd needs CRLF.
- Paths inside the program are UTF-8 `Str`; convert to UTF-16 only at Win32
  calls (`src/core/fs.h`).
- The UI is immediate mode: `app_frame` redraws everything. Call
  `ui.request_frames()` only while something animates, or the idle CPU use
  goes up.
- UI sizes are in 96-DPI units, scaled with `S()`.
- Every control works from the keyboard. Controls that go through `ui_hit`
  with a name are reached with Tab and can be named in a `--script`; draw a
  focus ring and give icons a tooltip.
- Use gunmetal panels, phosphor green for selections and primary actions,
  and amber for recommendations. Keep the palette in `tools/docs/svgkit.py`
  consistent with the launcher. Use `ui_section` and `ui_stripes` for section
  headers.
- Before changing how settings are applied, read
  [`docs/quake4-notes.md`](docs/quake4-notes.md). If you find out something new
  about how the game behaves, add it there.
- Keep comments short, and make them say why rather than what.

## Pull requests

- Keep each pull request to one change, and say what it does, why, and how you
  tested it.
- For UI changes, include before and after screenshots made with `--docs`.
- `build.cmd` must pass, XP check included. It runs automatically on every
  pull request.
- Every pull request gets an automatic code review from Codex.
- **No game files, ever:** nothing from the game's `.pk4` archives, no
  textures, sounds or configs. The launcher reads those from the player's own
  install at run time.
- By contributing, you agree that your contribution is licensed under the
  project's license, the [GNU GPL v3](LICENSE).

## Code of conduct

Be kind, and assume good faith. Critique code, not people. Harassment,
insults and discrimination of any kind aren't welcome here, in issues, pull
requests or anywhere else the project lives. The maintainers may edit or
remove comments and block people who don't follow this.

If someone's behaviour is a problem, open an issue, or use **Report content**
in the comment's `...` menu if it shouldn't be public.
