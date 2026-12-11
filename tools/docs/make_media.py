"""Build the GitHub artwork. Run python tools/docs/make_media.py [svg|social|shots|all].

Covers use original illustrations and the launcher's vector lettering. All SVGs
are self-contained. Only screenshots and recordings require a launcher build.
"""
import base64
import io
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import logo  # noqa: E402
from docs.svgkit import C, ROOT, TextBank, chamfer, icon, inkscape, svg_doc  # noqa: E402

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
    buf = io.BytesIO()
    with Image.open(path) as src:
        width = max(w, round(h * src.width / src.height))
        height = round(width * src.height / src.width)
        y = round((height - h) * focus)
        src = src.convert("RGB").resize((width, height), Image.Resampling.LANCZOS)
        src.crop((0, y, w, y + h)).save(buf, "JPEG", quality=94, subsampling=0, optimize=True)
    return "data:image/jpeg;base64," + base64.b64encode(buf.getvalue()).decode("ascii")


def stripes(x, y, color=GREEN, size=1):
    return f'''<path transform="translate({x} {y}) scale({size})" d="M0 16 9 0h7l-9 16z M13 16 22 0h7l-9 16z M26 16 35 0h7l-9 16z" fill="{color}"/>'''


def mark(x, y, width):
    return f'<g transform="translate({x} {y}) scale({width / 900:.6f})">{logo.wordmark()}</g>'


def sparks():
    rng = random.Random(2005)
    parts = []
    for _ in range(48):
        x, y = rng.randint(455, 1180), rng.randint(245, 515)
        r, t, delay = rng.uniform(.6, 2.3), rng.uniform(4, 9), rng.uniform(-10, 0)
        parts.append(f'<circle cx="{x}" cy="{y}" r="{r:.1f}" fill="#ffbf5e" opacity=".65" '
                     f'style="animation:ember {t:.1f}s linear {delay:.1f}s infinite"/>')
    return "".join(parts)


EMBERS = """
@keyframes ember {
  0% { opacity: 0; transform: translate(0, 32px); }
  20% { opacity: .9; }
  100% { opacity: 0; transform: translate(-38px, -143px); }
}"""


def cover(bank, social=False):
    # Let the eclipse sit above the skyline and the Q clear the ring.
    w, h = (1280, 640) if social else (1200, 486)
    cx, top, width = (346, 186, 588) if social else (319, 121, 548)
    label = bank.t("WINDOWS LAUNCHER", "display", 800, 23 if social else 24, 5)
    caption = bank.t("SETTINGS    /    MODS    /    HD TEXTURES", "mono", 400, 21, 1.3)

    def render():
        src = art(Path(ROOT) / "assets" / "eclipse.png", w, h, .32)
        y = top + round(width * 290 / 900) + 39
        edge = label.width / 2 + 23
        ticks = stripes(cx-edge-42, y-17) + stripes(cx+edge, y-17)
        extra = caption.place(cx, y+54, "middle", "#d4ddc5") if social else sparks()
        frame = "" if social else f'''
  <path d="M1 57 V25 L25 1 H{w-1} V{h-25} l-24 24 H1Z" stroke="#a5ab8c" stroke-opacity=".42" stroke-width="2" fill="none"/>
  <path d="M1 90 V25 L25 1 H180 M{w-1} {h-90} V{h-25} l-24 24 h-155" stroke="{GREEN}" stroke-width="4" fill="none"/>
  {stripes(194, 0, GREEN, .57)}{stripes(w-232, h-9, GREEN, .57)}'''
        body = f'''
  <defs>
    <clipPath id="crop"><polygon points="{chamfer(0, 0, w, h, 0 if social else 25)}"/></clipPath>
    <linearGradient id="shade">
      <stop stop-color="#030605" stop-opacity=".34"/>
      <stop offset=".38" stop-color="#040805" stop-opacity=".56"/>
      <stop offset=".56" stop-color="#040805" stop-opacity="0"/>
    </linearGradient>
  </defs>
  <g clip-path="url(#crop)">
    <image xmlns:xlink="http://www.w3.org/1999/xlink" width="{w}" height="{h}" xlink:href="{src}"/>
    <rect width="{w}" height="{h}" fill="url(#shade)"/>
    {extra}
    {mark(cx - width//2, top, width)}
    {ticks}
    {label.place(cx, y, "middle", WHITE)}
{frame}
  </g>'''
        return svg_doc(w, h, body, "Quake 4 Reborn • Windows launcher", "" if social else EMBERS)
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
        return svg_doc(464, 110, body, text.title())

    return "actions/" + key + ".svg", render


# Each strip illustrates one workflow, using the same palette as the launcher.
# The diagram on the right stays separate from the lettering at all sizes.
def guard():
    ticks = "".join(f'<path d="M0 -104v{12 if i%5 == 0 else 5}" transform="rotate({i*6})"/>'
                    for i in range(60))
    return f'''
    <g stroke="{GREEN}" stroke-width="2" opacity=".47">{ticks}</g>
    <circle r="88" stroke="#95bd64" stroke-width="2" fill="#101b15" stroke-opacity=".58"/>
    <circle r="88" stroke="{GREEN}" stroke-width="5" fill="none" stroke-dasharray="81 11 10 11 13 12"/>
    <path d="M0 -65 L54 -45 V-5 Q54 39 0 65 Q-54 39 -54 -5 V-45Z" stroke="{GREEN}" stroke-width="4" fill="#213418"/>
    <path d="M0 -59 V58 Q48 33 48 -5 V-41Z" fill="#36491e"/>
    <path d="M-29 0l19 19 42 -44" fill="none" stroke="{GREEN}" stroke-width="11"/>
    <path d="M-254 0H-117M117 0H254M-176 -13H-121M121 13H176" stroke="{GREEN}" stroke-opacity=".6" stroke-width="2"/>'''


def optimize():
    # Four segments of the instrument are left dark.
    dial = []
    for i in range(33):
        angle = -122 + i * 244 / 32
        color = GREEN if i < 29 else "#41503e"
        dial.append(f'<path d="M0 -91 V-70" stroke="{color}" stroke-width="7" transform="rotate({angle:.1f})"/>')
    return f'''
    <g>
      <circle r="106" fill="#0c140d" stroke="#708568" stroke-width="2"/>
      {"".join(dial)}
      <path d="M-6 -7 L61 -42 L5 8Z" fill="{WHITE}"/>
      <circle r="13" fill="{WHITE}"/><circle r="6" fill="#19231c"/>
      <path d="M-26 44 l26 -25 26 25 M-26 67 l26 -25 26 25" stroke="{GREEN}" stroke-width="7" fill="none"/>
    </g>
    <path d="M-250 0 h46 l12 -24 19 48 16 -24 H-120 M120 0 h42 l10 -23 18 46 13 -23 H250" stroke="{GREEN}" fill="none" stroke-width="3"/>'''


def packs():
    planes = []
    for y, color in ((43, "#18281e"), (0, "#344c27"), (-43, "#80af2e")):
        planes.append(f'''<g transform="translate(0 {y})">
      <path d="M-101 0 L0 45 101 0 V10 L0 55 -101 10Z" stroke="{GREEN}" stroke-width="2" fill="#0f180e"/>
      <path d="M-101 0 L0 -45 101 0 0 45Z" stroke="{GREEN}" stroke-width="3" fill="{color}"/>
    </g>''')
    lines = []
    for v in range(1, 8):
        t = v / 8
        lines.append(f'<path d="M{101*t-101} {-43-45*t} l101 45 M{101*t} {-88+45*t} l-101 45"/>')
    return f'''{"".join(planes)}
    <g stroke="#deff94" stroke-width="1.4">{"".join(lines)}</g>
    <path d="M-240 0H-127L-96 -31 M240 0 H127L96 -31" stroke="{GREEN}" stroke-width="2" fill="none"/>
    <circle cx="240" r="6" fill="{GREEN}"/><circle cx="-240" r="6" fill="{GREEN}"/>'''


STRIPS = [
    ("guard", "01", "SETTINGS GUARD", guard),
    ("optimize", "02", "OPTIMIZE", optimize),
    ("packs", "03", "MODS & TEXTURES", packs),
]


def strip(bank, name, num, text, drawing):
    label = bank.t(text, "display", 800, 48, 1.5)
    index = bank.t(num, "mono", 400, 52, 2)

    def render():
        assert label.width < 630, (text, label.width)
        body = f'''
  <defs>
    <clipPath id="frame"><polygon points="{chamfer(1, 1, 1198, 202, 24)}"/></clipPath>
    <linearGradient id="steelCase" x2="0" y2="1">
      <stop stop-color="#303933"/><stop offset=".04" stop-color="#222a24"/>
      <stop offset=".65" stop-color="#131815"/><stop offset="1" stop-color="#0c100e"/>
    </linearGradient>
    <radialGradient id="phosphor">
      <stop stop-color="#263c13"/><stop offset="1" stop-color="#090f0c"/>
    </radialGradient>
    <pattern id="target" width="40" height="40" patternUnits="userSpaceOnUse">
      <path d="M16 20h8 M20 16v8" stroke="#c7d99d" stroke-width="1.6" opacity=".27"/>
    </pattern>
    <pattern id="scan" width="4" height="5" patternUnits="userSpaceOnUse">
      <rect width="4" height="2" fill="#000" opacity=".16"/>
    </pattern>
  </defs>
  <g clip-path="url(#frame)">
    <rect width="1200" height="204" fill="url(#steelCase)"/>
    <rect width="1200" height="204" fill="url(#target)" opacity=".34"/>
    <path d="M827 0 H1200 V204 H748Z" fill="url(#phosphor)"/>
    <path d="M810 0 L731 204 M827 0 L748 204" stroke="#a1b794" stroke-width="2" opacity=".3"/>
    <path d="M827 0H1200V204H748Z" fill="url(#target)"/>
    <g transform="translate(991 102) scale(.84)">{drawing()}</g>
    <path d="M827 0H1200V204H748Z" fill="url(#scan)"/>
    <path d="M0 0 H159 L80 204 H0Z" fill="#0b110f"/>
    <path d="M155 0 L76 204" stroke="{GREEN}" stroke-width="6"/>
    {index.place(59, 118, "middle", GREEN)}
    {label.place(172, 121, fill=WHITE)}
    <path d="M172 51 H490 M172 153 H490" stroke="#96a48b" opacity=".26" stroke-width="2"/>
    {stripes(172, 44)}
    <rect x="172" y="151" width="41" height="4" fill="{GREEN}"/>
  </g>
  <polygon points="{chamfer(1, 1, 1198, 202, 24)}" fill="none" stroke="#5b6654" stroke-width="2"/>'''
        return svg_doc(1200, 204, body, text.title())

    return "banners/" + name + ".svg", render


def make_svgs():
    bank = TextBank()
    jobs = [("eclipse-banner.svg", cover(bank)), ("masthead.svg", masthead)]
    jobs += [button(bank, *row) for row in ACTIONS]
    jobs += [strip(bank, *row) for row in STRIPS]
    bank.convert()
    for rel, render in jobs:
        write(rel, render())


def make_social():
    from PIL import Image

    bank = TextBank()
    render = cover(bank, social=True)
    bank.convert()
    with tempfile.TemporaryDirectory(prefix="q4r_social_") as tmp:
        src, png = Path(tmp) / "social.svg", Path(tmp) / "social.png"
        src.write_text(render(), encoding="utf-8")
        subprocess.run([inkscape(), str(src), "--export-filename=" + str(png)],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        dst = MEDIA / "social-preview.jpg"
        with Image.open(png) as im:
            im.convert("RGB").save(dst, "JPEG", quality=94, subsampling=0, optimize=True, progressive=True)
        print(f"  {dst.name:34} {dst.stat().st_size / 1024:6.1f} KB")


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    if what in ("svg", "all"):
        make_svgs()
    if what in ("shots", "all"):
        from docs import shots
        shots.main()
    if what in ("social", "all"):
        make_social()


if __name__ == "__main__":
    main()
