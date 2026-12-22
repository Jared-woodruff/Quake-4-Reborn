"""Build the GitHub artwork. Run python tools/docs/make_media.py [svg|shots|hero|cover|all].

    svg     banners, buttons, the keyboard and the data plate (a launcher build, Inkscape)
    shots   screenshots and recordings (a launcher build, ffmpeg)
    hero    render the field terminal in Blender, then the cover (a build, Blender)
    cover   only the cover and the social card, from the last render in build/terminal

Everything uses original illustrations and the launcher's vector lettering. All
SVGs are self-contained, and hold still for readers who ask for less motion.
"""
import glob
import json
import os
from pathlib import Path
import random
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import logo  # noqa: E402
from docs import banners  # noqa: E402
from docs.svgkit import C, ROOT, TextBank, chamfer, icon, inkscape, jpeg, stripes, svg_doc  # noqa: E402

MEDIA = Path(ROOT) / "docs" / "media"
GREEN = C["accent"]
WHITE = C["text"]


def write(rel, text):
    path = MEDIA / rel
    path.parent.mkdir(exist_ok=True, parents=True)
    with path.open("w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print(f"  {rel:34} {path.stat().st_size / 1024:6.1f} KB")


def art(path, w, h, focus):
    """Embed a JPEG at the requested crop. The source PNG remains untouched."""
    from PIL import Image
    with Image.open(path) as src:
        width = max(w, round(h * src.width / src.height))
        height = round(width * src.height / src.width)
        y = round((height - h) * focus)
        return jpeg(src.convert("RGB").resize((width, height), Image.Resampling.LANCZOS).crop((0, y, w, y + h)), 94)


def mark(x, y, width):
    return f'<g transform="translate({x} {y}) scale({width / 900:.6f})">{logo.wordmark()}</g>'


# ------------------------------------------------------------------ the cover
# The field terminal goes through these screens (see tools/docs/shots.py). The
# first one stays longest, and is the only one for readers who ask for less motion.
SCREENS = ["home", "route", "preview", "atmosphere", "studio"]
RENDERS = Path(ROOT) / "build" / "terminal"
FIRST, EACH, FADE = 7.0, 5.0, 0.4       # seconds


def render_terminal():
    """Take the screens at twice the size and render the terminal with each of them."""
    from docs import shots
    blender = os.environ.get("BLENDER") or shutil.which("blender")
    if not blender:
        found = sorted(glob.glob(r"C:\Program Files\Blender Foundation\Blender *\blender.exe"))
        blender = found[-1] if found else sys.exit("Blender not found: install it or set BLENDER")
    (RENDERS / "screens").mkdir(parents=True, exist_ok=True)
    pictures = [str(RENDERS / "screens" / (name + ".png")) for name in SCREENS]
    for args, png in zip((shots.STILLS["home"], shots.STILLS["play-hub"], shots.setting("graphics", "r_shadows"),
                          shots.STILLS["atmosphere"], shots.STILLS["studio"]), pictures):
        shots.capture(args, png, 2)
    subprocess.run([blender, "-b", "--factory-startup", "-P", str(Path(ROOT) / "tools" / "docs" / "terminal.py"), "--",
                    str(RENDERS), "2400", "256"] + pictures, check=True, stdout=subprocess.DEVNULL)


def sparks(w, h):
    rng = random.Random(2005)
    parts = []
    for _ in range(40):
        x, y = rng.randint(20, w // 2 + 40), rng.randint(h // 2, h + 40)
        r, t, delay = rng.uniform(.6, 2.1), rng.uniform(4, 9), rng.uniform(-10, 0)
        parts.append(f'<circle cx="{x}" cy="{y}" r="{r:.1f}" fill="#ffbf5e" opacity=".6" '
                     f'style="animation:ember {t:.1f}s linear {delay:.1f}s infinite"/>')
    return "".join(parts)


def cover_motion(h):
    """Keyframes: the screens in turn, a scan line at each change, embers and a blinking lamp."""
    total = FIRST + EACH * (len(SCREENS) - 1) + FADE + 0.1
    at = lambda sec: f"{100 * sec / total:.2f}%"          # noqa: E731
    css, scan = [], ["0% { opacity: 0; transform: translateY(0); }"]
    for i in range(1, len(SCREENS)):
        t, end = FIRST + EACH * (i - 1), FIRST + EACH * i
        last = i == len(SCREENS) - 1                      # the others stay until the next one covers them
        css.append(f"@keyframes s{i} {{ 0%, {at(t)} {{ opacity: 0; }} {at(t + FADE)}, {at(end if last else end + FADE)} {{ opacity: 1; }} "
                   f"{at(end + FADE + (0 if last else .02))}, 100% {{ opacity: 0; }} }}\n#s{i} {{ animation: s{i} {total:.1f}s linear infinite; }}")
    for t in [FIRST + EACH * i for i in range(len(SCREENS))]:
        scan.append(f"{at(t - .02)} {{ opacity: 0; transform: translateY(0); }} {at(t)} {{ opacity: .9; transform: translateY(0); }} "
                    f"{at(t + FADE)} {{ opacity: .9; transform: translateY({h}px); }} "
                    f"{at(min(total, t + FADE + .02))} {{ opacity: 0; transform: translateY({h}px); }}")
    return "\n".join(css) + f"""
@keyframes scan {{ {" ".join(scan)} }}
#scan {{ animation: scan {total:.1f}s linear infinite; }}
@keyframes blink {{ 0%, 55% {{ opacity: 0; }} 56%, 100% {{ opacity: .9; }} }}
#lamp {{ animation: blink 2.6s linear infinite; }}
@keyframes ember {{
  0% {{ opacity: 0; transform: translate(0, 32px); }}
  20% {{ opacity: .85; }}
  100% {{ opacity: 0; transform: translate(46px, -190px); }}
}}"""


def cover(bank, social=False):
    """The terminal, with the lettering on the dark bench under the window."""
    w, h, top = (1280, 640, 0) if social else (1200, 566, 24)      # the render is 2:1; the cover trims it
    x, y, width = (58, 418, 470) if social else (50, 372, 424)
    label = bank.t("SETTINGS THAT STAY SET", "display", 800, 25 if social else 21.8, 2.5)

    def render():
        from PIL import Image
        assert abs(label.width - width) < 50, label.width
        full = Image.open(RENDERS / "home.png").convert("RGB")
        k = full.width / w                                          # picture pixels per unit
        quad = [(px * w, py * w / 2 - top) for px, py in json.loads((RENDERS / "screen.json").read_text())]
        body = full.crop((0, round(top * k), full.width, round((top + h) * k)))
        x0, y0 = int(min(p[0] for p in quad)) - 1, int(min(p[1] for p in quad)) - 1
        x1, y1 = int(max(p[0] for p in quad)) + 2, int(max(p[1] for p in quad)) + 2
        middle = sum(p[0] for p in quad) / 4, sum(p[1] for p in quad) / 4
        edge = " ".join("%.1f,%.1f" % (px + (1 if px > middle[0] else -1), py + (1 if py > middle[1] else -1)) for px, py in quad)
        screens = []
        for i, name in enumerate(SCREENS[:1] if social else SCREENS):
            shot = Image.open(RENDERS / (name + ".png")).convert("RGB")
            shot = shot.crop(tuple(round(v * k) for v in (x0, y0 + top, x1, y1 + top)))
            screens.append(f'<image id="s{i}" x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" '
                           f'opacity="{0 if i else 1}" xlink:href="{jpeg(shot, 95 if social else 87)}"/>')
        base = body if social else body.resize((2000, round(2000 * h / w)), Image.Resampling.LANCZOS)
        lamp = (1512 / 1800 * w, 600 / 1800 * w - top)              # the amber one on the terminal
        base_y = y + round(width * 290 / 900) + (27 if social else 25)
        moving = "" if social else f'''
    <rect id="scan" x="{x0}" y="{y0 - 46}" width="{x1 - x0}" height="46" fill="url(#beam)" opacity="0"/>'''
        frame = "" if social else f'''
  <ellipse id="lamp" cx="{lamp[0]:.1f}" cy="{lamp[1]:.1f}" rx="6.5" ry="6.5" fill="#1b130a" opacity="0"/>
  {sparks(w, h)}
  <path d="M1 57 V25 L25 1 H{w-1} V{h-25} l-24 24 H1Z" stroke="#a5ab8c" stroke-opacity=".42" stroke-width="2" fill="none"/>
  <path d="M1 90 V25 L25 1 H180 M{w-1} {h-90} V{h-25} l-24 24 h-155" stroke="{GREEN}" stroke-width="4" fill="none"/>
  {stripes(194, 0, GREEN, .57)}{stripes(w-232, h-9, GREEN, .57)}'''
        art_svg = f'''
  <defs>
    <clipPath id="crop"><polygon points="{chamfer(0, 0, w, h, 0 if social else 25)}"/></clipPath>
    <clipPath id="glass"><polygon points="{edge}"/></clipPath>
    <radialGradient id="shade">
      <stop stop-color="#020403" stop-opacity=".93"/><stop offset=".55" stop-color="#030504" stop-opacity=".78"/>
      <stop offset="1" stop-color="#040705" stop-opacity="0"/>
    </radialGradient>
    <linearGradient id="beam" x2="0" y2="1">
      <stop stop-color="{GREEN}" stop-opacity="0"/><stop offset=".85" stop-color="{GREEN}" stop-opacity=".45"/>
      <stop offset="1" stop-color="#efffd0" stop-opacity=".95"/>
    </linearGradient>
  </defs>
  <g clip-path="url(#crop)" xmlns:xlink="http://www.w3.org/1999/xlink">
    <image width="{w}" height="{h}" xlink:href="{jpeg(base, 94 if social else 84, 0 if social else 2)}"/>
    <g clip-path="url(#glass)">{"".join(screens)}{moving}</g>
    <ellipse cx="{x + width / 2:.0f}" cy="{y + 78}" rx="{width * .86:.0f}" ry="150" fill="url(#shade)"/>
    {mark(x, y, width)}
    {label.place(x + width / 2, base_y, "middle", WHITE)}{frame}
  </g>'''
        return svg_doc(w, h, art_svg, "Quake 4 Reborn: settings that stay set. The launcher on a field terminal, an eclipse behind it",
                       "" if social else cover_motion(y1 - y0 + 46))
    return render


def masthead():
    # Short link back to the README on the other documentation pages.
    src = art(Path(ROOT) / "assets" / "marine.png", 1200, 158, .35)
    body = f'''
  <defs>
    <clipPath id="trim"><polygon points="{chamfer(0, 0, 1200, 158, 22)}"/></clipPath>
    <linearGradient id="shade">
      <stop stop-color="#0a0f0c"/><stop offset=".65" stop-color="#0a0f0c" stop-opacity="0"/>
    </linearGradient>
  </defs>
  <g clip-path="url(#trim)">
    <image xmlns:xlink="http://www.w3.org/1999/xlink" width="1200" height="158" xlink:href="{src}"/>
    <rect width="1200" height="158" fill="url(#shade)"/>
    {mark(46, 19, 374)}
    <path d="M0 74 V22 L22 0 H152 M1200 84 V136 L1178 158 H1048" fill="none" stroke="{GREEN}" stroke-width="6"/>
  </g>'''
    return svg_doc(1200, 158, body, "Quake 4 Reborn")


ACTIONS = [
    ("download", "DOWNLOAD", "download"),
    ("guide", "PLAYER GUIDE", "clipboard"),
    ("news", "WHAT'S NEW", "layers"),
]


def button(bank, key, text, symbol):
    label = bank.t(text, "body", 700, 48, 1.9)
    primary = key == "download"
    top, bottom, edge, ink = (("#d9ff69", "#94cb2b", "#68851d", "#10160a") if primary else
                               ("#2a332c", "#121714", "#61705c", WHITE))

    def render():
        x = (464 - label.width - 63) / 2
        assert x > 27, text
        body = f'''
  <defs>
    <linearGradient id="plate" x2="0" y2="1">
      <stop stop-color="{top}"/><stop offset="1" stop-color="{bottom}"/>
    </linearGradient>
  </defs>
  <polygon points="{chamfer(2, 2, 460, 106, 22)}" fill="url(#plate)" stroke="{edge}" stroke-width="4"/>
  <path d="M6 29 L28 6 H456" stroke="#fff" stroke-opacity=".3" stroke-width="2" fill="none"/>
  {icon(symbol, x, 32, 46, ink if primary else GREEN, 4.5)}
  {label.place(x + 63, 71, fill=ink)}
  <g opacity=".32">{stripes(409, 6, edge, 1.05)}{stripes(11, 87, edge, 1.05)}</g>'''
        return svg_doc(464, 110, body, text.capitalize())

    return "actions/" + key + ".svg", render


def make_svgs():
    from docs import shots
    if not os.path.isfile(shots.EXE):
        sys.exit("build the launcher first (it draws the freight bay): build.cmd")
    bank = TextBank()
    jobs = [("masthead.svg", masthead), banners.previews(bank, shots.EXE), banners.keyboard(bank), banners.plate(bank)]
    jobs += [button(bank, *row) for row in ACTIONS]
    jobs += [banners.strip(bank, *row) for row in banners.STRIPS]
    bank.convert()
    for rel, render in jobs:
        write(rel, render())


def make_cover():
    """The animated cover of the README, and a still for links to the repository."""
    from PIL import Image

    if not (RENDERS / "screen.json").is_file():
        sys.exit("No render in build/terminal yet: run make_media.py hero")
    bank = TextBank()
    animated, still = cover(bank), cover(bank, social=True)
    bank.convert()
    write("cover.svg", animated())
    with tempfile.TemporaryDirectory(prefix="q4r_social_") as tmp:
        src, png = Path(tmp) / "social.svg", Path(tmp) / "social.png"
        src.write_text(still(), encoding="utf-8")
        subprocess.run([inkscape(), str(src), "--export-filename=" + str(png)],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        dst = MEDIA / "social-preview.jpg"
        with Image.open(png) as im:
            im.convert("RGB").save(dst, "JPEG", quality=92, subsampling=0, optimize=True, progressive=True)
        print(f"  {dst.name:34} {dst.stat().st_size / 1024:6.1f} KB")


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    if what not in ("svg", "shots", "hero", "cover", "all"):
        sys.exit(f"{what}? Choose svg, shots, hero, cover or all.")
    if what in ("svg", "all"):
        make_svgs()
    if what in ("shots", "all"):
        from docs import shots
        shots.main()
    if what in ("hero", "all"):
        render_terminal()
    if what in ("hero", "cover", "all"):
        make_cover()


if __name__ == "__main__":
    main()
