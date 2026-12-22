[![Quake 4 Reborn — back to the README](../../docs/media/masthead.svg)](../../README.md)

# Remaster kit

> [Remaster Textures](../../docs/player-guide.md#remaster-textures) on the Mods page
> runs the same steps in `Quake4Reborn.exe` (`src/game/q4remaster.cpp`) and
> adds the pack to the library. This kit stays as the reference the launcher
> is checked against (`--remaster <dir> --plan` writes the same jobs as
> `scan` for the `.dds` files the game ships) and for experiments. The
> launcher also remasters the images the game builds from `.tga` files as a
> level loads, which this kit leaves out.

Rebuilds Quake 4's textures at a higher resolution with a local AI upscaler
and packs them for the launcher's Mods page. It reads your install's paks and
never writes to the install. Everything it makes goes into a working folder
you choose, outside the install and outside this repository (it refuses
both).

Packs made with it hold the game's own art, enlarged, so they are for your own
copy of Quake 4. Don't commit them or attach them to issues.

## What it does

| Step | What happens |
|---|---|
| `scan` | Lists every precompressed texture (`.dds`) the game ships and works out how the game builds it: from the `.tga` of the same name, or from an image program in a material. `progimg/addnormals/x_local_heightmap__x_h_2.dds`, for example, is `addnormals(x_local, heightmap(x_h, 2))`. Writes `jobs.json`. |
| `verify` | Rebuilds a sample at the game's own resolution and compares it with the game's files, which checks the image programs. Normal maps come out 1 to 3 degrees off on average, which is what block compression costs (up to 6 on small, grainy textures). |
| `upscale` | Enlarges each source image 4x with Real-ESRGAN, then resizes it to the target. Tiling textures are padded with their opposite edge first, so they still tile. Alpha channels and height maps go through as greyscale images. |
| `build` | Runs the image programs on the enlarged sources (normal maps from height maps, with the bumps' slope kept at the new size; alpha from brightness), makes mipmaps (renormalized for normal maps) and writes each `.dds` in the format the game used: DXT1, DXT5, RXGB for normal maps, or uncompressed. |
| `compare` | Before/after sheets of a sample, for review. |
| `pack` | Zips the results into a `.pk4` with a manifest (`q4reborn/pack.ini`: name, version, author, description) and fresh timestamps, because the game ignores a `.dds` older than its `.tga`. Packs are split below 2 GB, the launcher's limit. |

Textures the game halves with `downsize(...)` (every first-person weapon and
many monsters) are rebuilt from the full-size art, so they come out at four
times the size the game shows them. Three kinds of images are left alone:
`gfx/lights/` (the game keeps them uncompressed, and builds the first ones
from the `.tga` whatever a pack holds), `fonts/` (glyph pages that pair with
metrics files), and four pictures that the menus size by their pixels: both
scroll bars, their thumb and the slider's.

## What you need

- Python 3.10 or newer with numpy and Pillow
- ImageMagick 7 (`magick` on `PATH`), for DXT compression
- [Real-ESRGAN ncnn Vulkan](https://github.com/xinntao/Real-ESRGAN/releases)
  (`realesrgan-ncnn-vulkan`, BSD-3-Clause) with its `models` folder next to
  the exe, and a graphics card with Vulkan. Pass `--esrgan <exe>`, set
  `REALESRGAN_EXE`, or put it on `PATH`.

## Use

All in one go, for the weapons:

```
python tools/remaster/remaster.py all --game "C:\GOG Games\Quake 4" --work D:\q4remaster\weapons --include "models/weapons/*" --esrgan C:\Tools\realesrgan\realesrgan-ncnn-vulkan.exe --out D:\q4remaster\weapons_hd.pk4 --name "Weapons HD"
```

Then add `weapons_hd.pk4` on the Mods page and play.

Or step by step, looking at the results on the way (later steps read the
settings `scan` saved in the working folder):

```
python tools/remaster/remaster.py scan    --game "C:\GOG Games\Quake 4" --work D:\q4remaster\weapons --include "models/weapons/*"
python tools/remaster/remaster.py verify  --work D:\q4remaster\weapons
python tools/remaster/remaster.py upscale --work D:\q4remaster\weapons --esrgan C:\Tools\realesrgan\realesrgan-ncnn-vulkan.exe
python tools/remaster/remaster.py build   --work D:\q4remaster\weapons
python tools/remaster/remaster.py compare --work D:\q4remaster\weapons
python tools/remaster/remaster.py pack    --work D:\q4remaster\weapons --out D:\q4remaster\weapons_hd.pk4 --name "Weapons HD"
```

Each step skips what is already done, so a stopped run picks up where it
left off. To change `--scale` or `--max`, use a new working folder (`scan`
refuses otherwise). After changing `--model`, `--normals` or `--heights`,
delete `hd\` and `out\` first.

| Option | What it does |
|---|---|
| `--include GLOB`, `--exclude GLOB` | only (or not) textures whose path matches, e.g. `models/weapons/*`, `textures/*`, `models/monsters/*`; repeatable |
| `--scale 2` | how much bigger: 2 (default) or 4 |
| `--max 2048` | largest side in pixels; bigger sources keep their size |
| `--normals`, `--heights` | `esrgan` (default) or `lanczos` for normal and height maps |
| `--model` | the Real-ESRGAN model (default `realesrgan-x4plus`) |
| `--jobs N`, `--fast` | parallel DDS encoders; faster, slightly worse DXT compression |

## Sizes and time

| | Textures | Upscaling | Pack | Texture memory |
|---|---|---|---|---|
| Weapons (`models/weapons/*`) | 93 | about 2 minutes | 82 MB | 22.5 MB → 141 MB |
| The whole game (estimated) | 8,340 | about 50 minutes | about 2 GB, in two files | 0.8 GB → 3.4 GB |

Real-ESRGAN takes about 2.5 seconds per megapixel of source on a current
desktop graphics card: 52 megapixels for the weapons, 1,200 for the whole
game. Building the weapons' `.dds` files took another 14 seconds.

Quake 4 is a 32-bit program. `Quake4.exe` is large-address-aware, so it gets
4 GB of address space on 64-bit Windows, and with NVIDIA's driver its
textures live in the graphics card's memory, not in that address space
([docs/quake4-notes.md](../../docs/quake4-notes.md), "Memory"); other
drivers weren't measured. A level only loads part of the game's textures:
on airdefense2 the game's own took 176 MB, and 289 MB with the weapons
rebuilt. Try a level before remastering everything, and use `--max 1024`
or a narrower `--include` if it runs out of memory.

## Good to know

- Upscaling sharpens what is there. It doesn't redesign anything, and it can
  overdo fine scratches and noise; check the `compare` sheets.
- Texture Quality Low shrinks every texture (`image_downSize`), a pack's too.
- While a pack with `.dds` files is on, the launcher starts Quake 4 with
  precompressed textures on, or the pack's textures wouldn't load, and with
  compressed normal maps when the pack has normal maps.
- How the game finds these files is in
  [docs/quake4-notes.md](../../docs/quake4-notes.md#asset-packs-fs_devpath),
  and so is how to try a pack in the game without touching the install.
