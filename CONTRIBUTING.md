[![Quake 4 Reborn — back to the README](docs/media/masthead.svg)](README.md)

# Contributing to Quake 4 Reborn

Thanks for wanting to help. Bug reports, ideas, testing and code are all
welcome, and you don't need to write C++ to make a difference.

- [Ways to help](#ways-to-help)
- [Reporting a bug](#reporting-a-bug)
- [Building](#building)
- [The rules that keep Windows XP working](#the-rules-that-keep-windows-xp-working)
- [Testing your change](#testing-your-change)
- [The pictures in the README](#the-pictures-in-the-readme)
- [Code style](#code-style)
- [Pull requests](#pull-requests)
- [Code of conduct](#code-of-conduct)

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
- which Quake 4 you have (GOG, Steam, disc);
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
- **Python 3**, for the Windows XP check that runs after every build.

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
| --- | --- |
| [app](src/app) | Windows, page layout, profiles, sessions and the launcher artwork |
| [ui](src/ui) and [gfx](src/gfx) | Controls, text, animation and the software renderer |
| [game](src/game) | Game discovery, settings, launch, asset packs, remastering and the in-game badge |
| [core](src/core) | Files, hardware detection, archives and image processing |
| [rt](src/rt) | Small runtime built on Win32, including memory, strings and containers |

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
- **SSE1 only** (`/arch:SSE`: Pentium III, Athlon XP). No SSE2 or newer
  intrinsics; `check_xp.py` disassembles the exe and rejects them. SSE1 has no
  double-precision instructions, so keep per-pixel code in `float` and round
  with `f_iround` / `f_ifloor` from `src/rt/rt.h` (`f_itrunc` truncates).
  Casts from `float` to `int` and smaller types are one SSE instruction, but
  a cast to a 32-bit unsigned type (`u32`, `size_t`) or to `long long` calls
  the slow x87 helper `_ftol2`, and one to `unsigned long long` doesn't link.
  For values below 2^31 (and not NaN), convert with these and cast the `int`.
- **The manifest:** `trustInfo` stays in the asm.v2 namespace (XP rejects
  asm.v3 there). The DPI settings sit in `asmv3:windowsSettings`, which XP
  ignores.
- **The PE header** says subsystem 5.01 and OS version 5.1 (set in
  `build.cmd`).

## Testing your change

> [!WARNING]
> A normal, windowed run of the launcher writes to your game's `q4base`
> folder whenever you save settings or press Play. `--data` only moves the
> launcher's own files. If you're testing anything that applies settings,
> back up your config or use a copy of the game folder.

**Self-test.** `build\Quake4Reborn.exe --selftest <dir>` runs the built-in
checks: config parsing and writing, import, apply, the guard, the
launch's command line counted the way the game reads it (64 words), the
after-play comparison, max out on made-up hardware, the asset pack
library with made-up packs, mod folders made in the fake install, and the
texture remaster: PNG, TGA, inflate, SHA-256, resizing and DXT compression
against known results and the game's own files, materials and their
templates read the way the game reads them, the weapons' recipes rebuilt
at the game's size and compared with its textures, the menus' and loading
screens' images planned at 4x, and a small remaster (plain resizing
instead of Real-ESRGAN) stopped, carried on and packed in several parts,
and the in-game badge: the game's menus patched and packed.
It needs Quake 4 installed, copies your game config into a fake
install inside `<dir>` and never writes to the real one; the game's paks
are only read.
To check that the game starts without a UAC prompt, it starts a copy of
`Quake4.exe` in `<dir>` suspended and ends it at once, so none of the game's
code runs. The exit code is the number of failures; the details are in
`<dir>\selftest.log`.

Material Studio checks compare the decoded preview and the texture inside
a test pack pixel for pixel. The default run uses Local. To check the GPU
path as well, run a second pass with `--selftest <dir> --test-esrgan <folder>`.
Use a separate scratch directory and the folder containing the Real-ESRGAN
executable and models. Only the small effects comparison uses the GPU.
The UI checks and `--docs --modal studio` use an original sample panel.

Atmosphere checks build a light pack in a temporary library, compare
every TGA against the editor's output and verify that an update preserves
the pack's position and enabled state. Use `--docs --modal atmosphere`
for an original example scene and three synthetic light maps. Regenerate
the still and recording with `python tools/docs/shots.py atmosphere lighting`.

Engine tests use a synthetic openQ4 package to check layout, command
arguments, startup files and switching back to retail. The tests never
start openQ4. Use `--docs --modal engine` for a sample installation and
`python tools/docs/shots.py home engine advanced openq4 diagnostics startup-values launcher switch-engine`
for the stills and walkthrough. Use `--docs --modal visualpacks` for
the pack list and `python tools/docs/shots.py visual-packs pack-order`
to regenerate the priority example. On supported Windows systems, run
the self-test on NTFS so it can create and unlink scratch packs.
See [openQ4](docs/openq4.md) for the live checks and pack test plan.

**Remaster without the window.** `--remaster <dir>` runs the texture
remaster against the first Quake 4 install found and logs to
`<dir>\remaster-cli.log`; the pack ends up in `<dir>\remaster\pack`:

```
build\Quake4Reborn.exe --remaster <dir> --preset weapons --esrgan <path to realesrgan-ncnn-vulkan.exe>
```

Choose `weapons`, `characters`, `levels`, `menus`, `effects`, `reflections`
or `everything` with `--preset`. Use `--finish classic|refined|strong` to
select the material finish. The default is Classic.
`--include "<globs>"` picks textures instead (`;` between them),
`--rscale 2|4` sets the size and `--rmax <pixels>` the largest side
(2048 at 2x and 4096 at 4x, as the Mods page picks them), and
`--workers N` the threads. Without `--esrgan` the upscaler uses the same local Lanczos
filter as the launcher. `--plan` writes what would be made to `<dir>\plan.txt`:
one line per texture and source image. The textures the game ships as `.dds`
are the same as in the Python kit's `jobs.json`; the lines with `-` for the
game's format are images the game builds from `.tga` files as a level loads
(found in its materials, leaving out the unused `test.mtr` and
`shaderdemo.mtr`, and in `gfx/guis/` and `gfx/mp/` for the images only the
GUIs name), which the kit leaves out, and `TGA` marks the high
quality ones, which the game builds from the `.tga` unless
`image_ignoreHighQuality` is 1 (Low and Medium). `--verify N` rebuilds N of
the game's `.dds` textures made by an image program (or cube faces) at its
own size and compares them with its files (`<dir>\verify.txt`; exit code 1
when there was nothing to compare). The folder can't be
inside a Quake 4 install or this repository (exit code 103): the textures
are the game's art.

**The badge without the window.** `--badge <dir>` writes the in-game badge
for the first Quake 4 install found to `<dir>\q4base\zzz_q4reborn.pk4`,
from the launcher's profile and packs (only read; `--data` picks which
launcher folder), and logs to `<dir>\badge-cli.log`. Start a scratch game
with `+set fs_devpath <dir>` to see it (below). The folder can't be inside a
Quake 4 install or this repository (exit code 103): the pack holds the
game's GUI files.

**In the game.** Quake 4 rewrites `q4base\quake4key` and its configs in its
base folder whenever it saves, so never start it on your install from a
test. Give it a scratch base folder of hard-linked paks instead, as
[docs/quake4-notes.md](docs/quake4-notes.md#running-the-game-for-tests)
describes. That is also how to try an asset pack.

**Screenshots.** Headless runs render without a window, never write to the
game, the profile or `launcher.ini`, and never start the game (Play only
shows a message):

```
build\Quake4Reborn.exe --data <dir> --screenshot shot.png --page graphics --frames 40
```

| Option | What it does |
|---|---|
| `--data <dir>` | keep the launcher's files in `<dir>` (headless runs only log when given this) |
| `--selftest <dir>` | run the self-test, see above |
| `--screenshot <file.png>` | render to a PNG without a window |
| `--page <name>` | `home`, `optimize`, `display`, `graphics`, `audio`, `controls`, `gameplay`, `mods` or `launcher` |
| `--modal <name>` | `none`, `welcome`, `notfound`, `confirm`, `help`, `find`, `presets`, `engine`, `visualpacks`, `studio` and `atmosphere` (with `--docs`), `report`, or a sample hardware change: `newdisplay`, `newgpu`, `newhardware` |
| `--docs --modal hub0` | render Play Hub with demo data. `hub0` through `hub9` select its ten tabs in order. |
| `--demo-report` | show the after-play report with sample changes |
| `--frames N` | frames to run before the picture is taken (default 30) |
| `--size WxH`, `--scale S` | window size, and DPI scale (1.5 = 144 DPI) |
| `--scroll px`, `--mouse x,y`, `--click N` | scroll the page, put the pointer somewhere, click on frame N |
| `--art N` | choose a settings page background for comparable shots |
| `--docs` | use fictional hardware, a sample install and the launcher's own illustrations |
| `--record <dir>` | save every frame as a PNG, for GIFs |
| `--fps N` | frame rate the recording simulates (default 60) |
| `--script "<timeline>"` | timed input for recordings, see below |
| `--cursor` | draw the mouse pointer (always on when recording) |
| `--bench N` | after the screenshot, time N more frames and log the cost of each section |
| `--backdrop <file.png>` | write the code-drawn background and exit |

A `--script` timeline is a list of `frame:action` items separated by `;`.
Positions are in 96-DPI units, so they work at any `--scale`:

| Action | What it does |
|---|---|
| `move=x,y[,frames]` | glide the pointer there (12 frames unless given) |
| `mouse=x,y` | put the pointer there |
| `click`, `click=N` | hold the left button for one frame or N frames. Combine with `move` to drag a control |
| `key=vk[,ctrl,shift]` | send a decimal Windows virtual-key code with optional modifier flags. For Ctrl+3 use `key=51,1` |
| `text=string` | type into the focused input, for example `--modal find --script "2:text=mouse;4:key=68,1"` to search and pin |
| `wheel=n` | turn the mouse wheel n notches (positive is up) |
| `page=name`, `modal=name` | switch page, open a dialog |
| `hide`, `show` | hide or show the pointer |

For example, open the Optimize page and press Fix all:

```
build\Quake4Reborn.exe --docs --record frames --fps 20 --frames 80 --script "0:mouse=640,500;10:move=100,142;24:click;40:move=777,179;56:click"
```

**Frame cost.** Add `--bench 200` to a screenshot run (with `--data`) and the
time per frame of every `PROF("name")` section goes to `launcher.log`. Compare runs
at the same window size and DPI, with the same page and background.

## The pictures in the README

The artwork in [`docs/media`](docs/media) is generated:

```
python tools/docs/make_media.py          everything
python tools/docs/make_media.py svg      README cover, navigation, section art and masthead
python tools/docs/make_media.py shots    screenshots and GIFs
python tools/docs/make_media.py social   the repository's social preview
```

- `svg` needs **Inkscape 1.x** and **Pillow**. It turns all text into outlines with the
  bundled fonts, so the SVGs look the same in every browser. Inkscape is
  found in its default install folder, or set `INKSCAPE` to `inkscape.com`.
- `shots` needs a build, **ffmpeg** on `PATH` and **Pillow**. It runs the
  launcher in `--docs` mode, so the pictures contain no game art and nothing
  about the machine that made them. The scripted GIFs are in
  [`tools/docs/shots.py`](tools/docs/shots.py).
- `social` uses Inkscape and Pillow to render the separate 1280 × 640 card in
  `docs/media/social-preview.jpg`. Upload the image in the repository's
  **Settings > General > Social preview**.
- Edit the lettering and both sizes of the Q4 emblem in
  [`tools/logo.py`](tools/logo.py). Run `python tools/make_icon.py` with
  Inkscape and Pillow installed. Commit `assets/logo.png`, `assets/emblem.png`
  and `res/app.ico` with the source. The script also exports standalone SVGs
  in `build/`. Rebuild the launcher before regenerating the README pictures.

The launcher and documentation masthead use [the marine illustration](assets/marine.png).
The README and social card use [the eclipse illustration](assets/eclipse.png).
See [Artwork and credits](assets/ART.md) for the source files and prompts.
Keep game art out of the repository by capturing screenshots in `--docs` mode.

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
- Use gunmetal panels, phosphor green for selections and primary actions,
  and amber for recommendations. Keep the palette in `tools/docs/svgkit.py`
  consistent with the launcher. Use `ui_section` and `ui_stripes` for section headers.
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
