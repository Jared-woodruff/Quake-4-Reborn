"""Small toolkit for the README artwork: text as outlines, shapes, icons.

Text is converted to outlines with Inkscape so the SVGs look the same on every
machine and need no web fonts (GitHub shows README images with <img>, which
cannot load fonts). All text of a run is collected first, converted in one
Inkscape call, measured, and then placed.
"""
import os
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
FONTS = os.path.join(ROOT, "assets", "fonts")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import logo  # noqa: E402

INKSCAPE_CANDIDATES = [
    os.environ.get("INKSCAPE", ""),
    r"C:\Program Files\Inkscape\bin\inkscape.com",
    r"C:\Program Files\Inkscape\bin\inkscape.exe",
    "/usr/bin/inkscape",
    "/Applications/Inkscape.app/Contents/MacOS/inkscape",
]

# The launcher's theme (src/ui/ui.cpp)
C = {
    "bg": "#060704", "panel": "#0F1209", "panel2": "#161B0D", "panelHi": "#202713",
    "text": "#ECEEE2", "dim": "#A0A78C", "faint": "#6A715A",
    "accent": "#FF8A1E", "accentHi": "#FFB24D", "accentLo": "#C45A08",
    "good": "#8CD454", "warn": "#FFB020", "bad": "#FF4D4D", "info": "#45C8E6",
    "olive": "#909A49", "line": "#AAB85C",
}

FAMILY = {"display": "Orbitron", "body": "Rajdhani", "mono": "Share Tech Mono"}


def inkscape():
    for c in INKSCAPE_CANDIDATES:
        if c and os.path.exists(c):
            return c
    raise SystemExit("Inkscape not found: install it or set INKSCAPE to inkscape.com")


# ------------------------------------------------------------------ path bbox
_TOKEN = re.compile(r"[MmLlHhVvCcSsQqTtZz]|[-+]?(?:\d*\.\d+|\d+\.?)(?:[eE][-+]?\d+)?")


def path_bbox(d):
    """Bounding box of a path made of M/L/H/V/C/S/Q/T/Z (control points included)."""
    toks = _TOKEN.findall(d)
    i, cmd = 0, None
    x = y = sx = sy = 0.0
    xs, ys = [], []
    nargs = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "T": 2, "Z": 0}
    while i < len(toks):
        t = toks[i]
        if t.isalpha():
            cmd = t
            i += 1
            if cmd in "Zz":
                x, y = sx, sy
                continue
        n = nargs[cmd.upper()]
        a = [float(v) for v in toks[i:i + n]]
        i += n
        rel = cmd.islower()
        U = cmd.upper()
        if U == "H":
            x = x + a[0] if rel else a[0]
            pts = [(x, y)]
        elif U == "V":
            y = y + a[0] if rel else a[0]
            pts = [(x, y)]
        else:
            pts = []
            for k in range(0, n, 2):
                px, py = a[k], a[k + 1]
                if rel:
                    px += x
                    py += y
                pts.append((px, py))
            x, y = pts[-1]
            if U == "M":
                sx, sy = x, y
                cmd = "l" if rel else "L"   # implicit lineto after moveto
        for px, py in pts:
            xs.append(px)
            ys.append(py)
    if not xs:
        return (0, 0, 0, 0)
    return (min(xs), min(ys), max(xs), max(ys))


def path_compact(d, nd=1):
    """Rewrites path data with absolute coordinates rounded to nd decimals (smaller files,
    no drift: rounding relative steps would accumulate)."""
    toks = _TOKEN.findall(d)
    nargs = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "T": 2, "Z": 0}
    out = []
    i, cmd = 0, None
    x = y = sx = sy = 0.0

    def f(v):
        r = round(v, nd)
        s = ("%.*f" % (nd, r)).rstrip("0").rstrip(".")
        return "0" if s in ("-0", "") else s

    last = None
    while i < len(toks):
        t = toks[i]
        if t.isalpha():
            cmd = t
            i += 1
            if cmd in "Zz":
                out.append("Z")
                x, y = sx, sy
                last = "Z"
                continue
        U = cmd.upper()
        n = nargs[U]
        a = [float(v) for v in toks[i:i + n]]
        i += n
        rel = cmd.islower()
        if U == "H":
            x = x + a[0] if rel else a[0]
            vals = [x]
        elif U == "V":
            y = y + a[0] if rel else a[0]
            vals = [y]
        else:
            vals = []
            for k in range(0, n, 2):
                px, py = a[k], a[k + 1]
                if rel:
                    px += x
                    py += y
                vals += [px, py]
            x, y = vals[-2], vals[-1]
        emit = U
        if U == "M":
            sx, sy = x, y
            cmd = "l" if rel else "L"
        nums = " ".join(f(v) for v in vals).replace(" -", "-")
        out.append((emit if emit != last or emit == "M" else " ") + nums)
        last = emit if emit != "M" else "L"
        if emit == "M":
            last = "M"
    return "".join(out).replace("  ", " ")


# ------------------------------------------------------------------ text
class Text:
    def __init__(self, key, s, family, weight, size, spacing):
        self.key, self.s, self.family, self.weight, self.size, self.spacing = key, s, family, weight, size, spacing
        self.d = ""
        self.bbox = (0, 0, 0, 0)

    @property
    def width(self):
        return self.bbox[2] - self.bbox[0]

    def place(self, x, y, anchor="start", fill="#fff", extra="", title=True):
        """<path> with its baseline at y, aligned at x (start = ink left edge)."""
        x0, _, x1, _ = self.bbox
        if anchor == "middle":
            dx = x - (x0 + x1) / 2
        elif anchor == "end":
            dx = x - x1
        else:
            dx = x - x0
        tt = f"<title>{esc(self.s)}</title>" if title else ""
        return (f'<path transform="translate({dx:.1f} {y:.1f})" fill="{fill}" {extra} '
                f'd="{self.d}">{tt}</path>')


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")


class TextBank:
    """Collect every text, convert them all in one Inkscape run, then place."""

    def __init__(self):
        self.items = {}

    def para(self, s, kind="body", weight=500, size=18, spacing=0):
        return Para(self, s, kind, weight, size, spacing)

    def t(self, s, kind="display", weight=700, size=24, spacing=0):
        key = (s, kind, weight, size, spacing)
        if key not in self.items:
            self.items[key] = Text("t%d" % len(self.items), s, FAMILY[kind], weight, size, spacing)
        return self.items[key]

    def convert(self):
        items = list(self.items.values())
        if not items:
            return
        tmp = tempfile.mkdtemp(prefix="q4r_text_")
        conf = os.path.join(tmp, "fonts.conf")
        with open(conf, "w", encoding="utf-8") as f:
            f.write('<?xml version="1.0"?>\n<!DOCTYPE fontconfig SYSTEM "fonts.dtd">\n<fontconfig>\n'
                    f'  <dir>{FONTS.replace(os.sep, "/")}</dir>\n'
                    f'  <cachedir>{os.path.join(tmp, "cache").replace(os.sep, "/")}</cachedir>\n'
                    '</fontconfig>\n')
        src = os.path.join(tmp, "text.svg")
        out = os.path.join(tmp, "text_paths.svg")
        parts = ['<svg xmlns="http://www.w3.org/2000/svg" width="4000" height="4000">']
        for it in items:
            fam = it.family if " " not in it.family else "'%s'" % it.family
            parts.append(f'<text id="{it.key}" x="0" y="0" style="font-family:{fam};font-weight:{it.weight};'
                         f'font-size:{it.size}px;letter-spacing:{it.spacing}px">{esc(it.s)}</text>')
        parts.append("</svg>")
        with open(src, "w", encoding="utf-8") as f:
            f.write("\n".join(parts))
        env = dict(os.environ, FONTCONFIG_FILE=conf)
        subprocess.run([inkscape(), src, "--export-text-to-path", "--export-plain-svg",
                        "--export-filename=" + out], env=env, check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        root = ET.parse(out).getroot()
        found = {}
        for el in root.iter():
            if el.tag.endswith("path") and el.get("id"):
                found[el.get("id")] = el.get("d", "")
        for it in items:
            if it.key not in found:
                raise SystemExit("text was not converted: %r" % it.s)
            it.d = path_compact(found[it.key])
            it.bbox = path_bbox(it.d)


class Para:
    """A paragraph wrapped to a width, from separately measured words."""

    def __init__(self, bank, s, kind, weight, size, spacing=0):
        self.words = [bank.t(w, kind, weight, size, spacing) for w in s.split()]
        self.nn = bank.t("nn", kind, weight, size, spacing)
        self.n_n = bank.t("n n", kind, weight, size, spacing)
        self.size = size

    def lines(self, maxw):
        space = self.n_n.width - self.nn.width
        out, cur, w = [], [], 0.0
        for t in self.words:
            add = t.width + (space if cur else 0)
            if cur and w + add > maxw:
                out.append(cur)
                cur, w = [t], t.width
            else:
                cur.append(t)
                w += add
        if cur:
            out.append(cur)
        return out, space

    def render(self, x, y, maxw, lh, fill, anchor="start"):
        """Returns (svg, number of lines). y is the first baseline."""
        lines, space = self.lines(maxw)
        parts = []
        for i, ln in enumerate(lines):
            total = sum(t.width for t in ln) + space * (len(ln) - 1)
            cx = x if anchor == "start" else (x - total / 2 if anchor == "middle" else x - total)
            for t in ln:
                parts.append(t.place(cx, y + i * lh, "start", fill, title=False))
                cx += t.width + space
        return "".join(parts), len(lines)


# ------------------------------------------------------------------ shapes
def chamfer(x, y, w, h, cut, corners="tl br"):
    """Polygon points of a rectangle with 45-degree cuts (the launcher's panel shape)."""
    c = {k: (cut if k in corners.split() else 0) for k in ("tl", "tr", "br", "bl")}
    pts = [(x + c["tl"], y), (x + w - c["tr"], y), (x + w, y + c["tr"]), (x + w, y + h - c["br"]),
           (x + w - c["br"], y + h), (x + c["bl"], y + h), (x, y + h - c["bl"]), (x, y + c["tl"])]
    out = []
    for p in pts:
        if not out or (abs(out[-1][0] - p[0]) > 1e-6 or abs(out[-1][1] - p[1]) > 1e-6):
            out.append(p)
    return " ".join("%.1f,%.1f" % p for p in out)


# Line icons in a 24 x 24 box (stroke them; no fills)
ICONS = {
    "warning": "M12 3.5 L21.5 20 H2.5 Z M12 9.5 V14 M12 17 V17.2",
    "shield": "M12 2.5 L20 5.5 V11.5 C20 16.5 16.6 20.2 12 21.5 C7.4 20.2 4 16.5 4 11.5 V5.5 Z M8.5 12 L11 14.5 L15.5 9.5",
    "grid": "M4 4 H10 V10 H4 Z M14 4 H20 V10 H14 Z M4 14 H10 V20 H4 Z M14 14 H20 V20 H14 Z",
    "bolt": "M13 2.5 L4.5 13.5 H11 L10 21.5 L19.5 10 H13 Z",
    "download": "M12 3 V14.5 M7 9.5 L12 14.5 L17 9.5 M4 16.5 V20 H20 V16.5",
    "monitor": "M3 4.5 H21 V16 H3 Z M8 20 H16 M12 16 V20",
    "code": "M8 7 L3 12 L8 17 M16 7 L21 12 L16 17 M14 4 L10 20",
    "flag": "M5 21 V3.5 M5 4 H18 L15.5 8 L18 12 H5",
    "question": "M12 21 A9 9 0 1 1 12 3 A9 9 0 1 1 12 21 Z M9.3 9.3 C9.5 6.8 14.6 6.8 14.6 9.6 C14.6 11.6 12 11.8 12 14.2 M12 17.3 V17.5",
    "users": "M9 11 A3.5 3.5 0 1 0 9 4 A3.5 3.5 0 1 0 9 11 Z M2.5 20 C2.5 15.5 5.5 13.5 9 13.5 C12.5 13.5 15.5 15.5 15.5 20 "
             "M15.5 4.3 A3.2 3.2 0 0 1 15.5 10.7 M18 13.8 C20.3 14.5 21.5 16.5 21.5 20",
    "scale": "M12 3 V21 M7 21 H17 M4 7 H20 M6 7 L3 14 H9 Z M18 7 L15 14 H21 Z",
    "file": "M6 2.5 H14 L18.5 7 V21.5 H6 Z M14 2.5 V7 H18.5 M9 12 H15.5 M9 15.5 H15.5",
    "layers": "M12 3 L21 8 L12 13 L3 8 Z M3 12.5 L12 17.5 L21 12.5 M3 17 L12 22 L21 17",
    "play": "M7 4 L19.5 12 L7 20 Z",
    "gamepad": "M6.5 8.5 H17.5 A4.5 4.5 0 0 1 17.5 17.5 C16.3 17.5 15.6 16.6 14.8 15.5 H9.2 C8.4 16.6 7.7 17.5 6.5 17.5 "
               "A4.5 4.5 0 0 1 6.5 8.5 Z M8 11 V15 M6 13 H10 M15.5 12 V12.2 M17.5 14 V14.2",
    "search": "M10.5 17 A6.5 6.5 0 1 0 10.5 4 A6.5 6.5 0 1 0 10.5 17 Z M15.5 15.5 L21 21",
    "clipboard": "M8.5 4.5 H6 V21 H18 V4.5 H15.5 M9 3 H15 V6 H9 Z M9 13 L11 15 L15 11",
    "check": "M4.5 12.5 L9.5 17.5 L19.5 6.5",
    "x": "M6 6 L18 18 M18 6 L6 18",
    "terminal": "M3 4.5 H21 V19.5 H3 Z M7 9 L10 12 L7 15 M12 15 H17",
    "cpu": "M7 7 H17 V17 H7 Z M10 10 H14 V14 H10 Z M9.5 3.5 V7 M14.5 3.5 V7 M9.5 17 V20.5 M14.5 17 V20.5 "
           "M3.5 9.5 H7 M3.5 14.5 H7 M17 9.5 H20.5 M17 14.5 H20.5",
    "eye": "M2.5 12 C5 7 8.5 5 12 5 C15.5 5 19 7 21.5 12 C19 17 15.5 19 12 19 C8.5 19 5 17 2.5 12 Z "
           "M12 15 A3 3 0 1 0 12 9 A3 3 0 1 0 12 15 Z",
    "restore": "M4 12 A8 8 0 1 0 6.3 6.3 M4 4 V9 H9",
}


def icon(name, x, y, size, color, width=2.0, opacity=1.0):
    k = size / 24.0
    return (f'<path transform="translate({x:.1f} {y:.1f}) scale({k:.4f})" d="{ICONS[name]}" fill="none" '
            f'stroke="{color}" stroke-width="{width / k:.3f}" stroke-linecap="round" stroke-linejoin="round" '
            f'opacity="{opacity}"/>')


# The logo (tools/logo.py): the Plate emblem and the chiseled QUAKE 4, as the launcher draws them
def _d(poly):
    return "M" + " L".join("%.3f,%.3f" % p for p in poly) + " Z"


def _stops(stops):
    return "".join('<stop offset="%g" stop-color="%s"/>' % (o, c) for c, o in stops)


def emblem(x, y, size, uid="em"):
    """The Plate with its plate at (x, y), size pixels wide (the edge and its glow reach a little
    past), with what the launcher shows at that size (logo.detail()). The README's plates are 48 px
    and up, which have the full design."""
    cap, top, full, grid = logo.detail(size)
    if not full:
        raise ValueError("emblem(): a plate under 48 px has the small design, which this doesn't draw")
    px = 100.0 / size                  # one pixel, in units
    plate = _d(logo.plate())
    shade_out, shade_in = logo.shade_ring()
    fx, ftop, fk = logo.four_placement(cap, top)
    four, _ = logo.svg_paths("4", fx, ftop, fk)
    band_c, band_a, (bcx, bcy), br = logo.BAND
    grid_c, grid_a, _, arm, gw = logo.GRID
    crosses = "".join("M%g,%g H%g M%g,%g V%g" % (u - arm, v, u + arm, u, v - arm, v + arm)
                      for u, v in logo.grid_crosses())
    grid_path = (f'\n      <path d="{crosses}" fill="none" stroke="{grid_c}" stroke-width="{gw}" opacity="{grid_a}"/>'
                 if grid else "")
    # as in the launcher, the dark edge is at least 1.5 px wide and the rim at least one
    edge_c, edge_w = logo.EDGE
    edge_w = round(max(edge_w, 1.5 * px), 3)
    halo_c, halo_a, halo_w, halo_s = logo.HALO
    rim_c, rim_w = logo.RIM
    rim_w = round(max(rim_w, px), 3)
    hl_c, hl_a, hl_w, hl_x0, hl_x1, hl_y = logo.HILITE
    glow_c, glow_a, glow_s = logo.GLOW
    return f'''
  <defs>
    <linearGradient id="{uid}Plate" x1="0" y1="0" x2="0" y2="1">{_stops(logo.PLATE_STOPS)}</linearGradient>
    <radialGradient id="{uid}Band" gradientUnits="userSpaceOnUse" cx="{bcx}" cy="{bcy}" r="{br}">
      <stop offset="0" stop-color="{band_c}" stop-opacity="{band_a}"/><stop offset="1" stop-color="{band_c}" stop-opacity="0"/>
    </radialGradient>
    <linearGradient id="{uid}Warm" x1="0" y1="0" x2="0" y2="1">{_stops(logo.WARM_STOPS)}</linearGradient>
    <filter id="{uid}Glow" x="-50%" y="-50%" width="200%" height="200%">
      <feGaussianBlur in="SourceAlpha" stdDeviation="{glow_s}" result="b"/>
      <feFlood flood-color="{glow_c}" flood-opacity="{glow_a}"/><feComposite in2="b" operator="in" result="g"/>
      <feMerge><feMergeNode in="g"/><feMergeNode in="SourceGraphic"/></feMerge>
    </filter>
    <filter id="{uid}Halo" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="{halo_s}"/></filter>
    <clipPath id="{uid}Clip"><path d="{plate}"/></clipPath>
  </defs>
  <g transform="translate({x:.2f} {y:.2f}) scale({size / 100.0:.5f})">
    <path d="{plate}" fill="url(#{uid}Plate)"/>
    <g clip-path="url(#{uid}Clip)"><rect width="100" height="100" fill="url(#{uid}Band)"/>{grid_path}</g>
    <path d="{_d(shade_out)} {_d(shade_in)}" fill="#000" fill-rule="evenodd" opacity="{logo.SHADE[0]}"/>
    <path d="{plate}" fill="none" stroke="{edge_c}" stroke-width="{edge_w}"/>
    <path d="{plate}" fill="none" stroke="{halo_c}" stroke-width="{halo_w}" opacity="{halo_a}" filter="url(#{uid}Halo)"/>
    <path d="{plate}" fill="none" stroke="{rim_c}" stroke-width="{rim_w}"/>
    <path d="M{hl_x0},{hl_y} H{hl_x1}" stroke="{hl_c}" stroke-width="{hl_w}" opacity="{hl_a}"/>
    <g filter="url(#{uid}Glow)" fill="url(#{uid}Warm)">{four}</g>
  </g>'''


class LogoWord:
    """QUAKE 4 in the logo's own letters, placed like a Text (baseline at y, ink left edge at x)."""

    def __init__(self, cap, s=logo.WORD):
        self.s, self.cap = s, cap
        shapes, _ = logo.pieces(s, 0, -cap, cap / 100.0, logo.WORD_TRACK, logo.WORD_SPACE)
        conts = [c for piece in shapes for c in piece]
        self.d = " ".join(_d(c) for c in conts)     # outlines one way, counters the other: nonzero fill
        xs = [p[0] for c in conts for p in c]
        ys = [p[1] for c in conts for p in c]
        self.bbox = (min(xs), min(ys), max(xs), max(ys))

    @property
    def width(self):
        return self.bbox[2] - self.bbox[0]

    def gradient(self, uid):
        """The title's warm fill from its cap line to its baseline, in the path's own space."""
        return (f'<linearGradient id="{uid}" gradientUnits="userSpaceOnUse" x1="0" y1="{-self.cap:.1f}" x2="0" y2="0">'
                f'{_stops(logo.WORD_STOPS)}</linearGradient>')

    def glow(self, uid):
        """A filter for the orange glow behind it (logo.WORD_GLOW)."""
        return (f'<filter id="{uid}" x="-10%" y="-40%" width="120%" height="180%">'
                f'<feGaussianBlur stdDeviation="{logo.WORD_GLOW[2] * self.cap:.2f}"/></filter>')

    def place(self, x, y, anchor="start", fill="#fff", extra="", title=True):
        x0, _, x1, _ = self.bbox
        dx = x - ((x0 + x1) / 2 if anchor == "middle" else x1 if anchor == "end" else x0)
        tt = f"<title>{esc(self.s)}</title>" if title else ""
        return (f'<path transform="translate({dx:.1f} {y:.1f})" fill="{fill}" {extra} '
                f'd="{self.d}">{tt}</path>')


REDUCED_MOTION = "@media (prefers-reduced-motion: reduce) { * { animation: none !important; } }"


def svg_doc(w, h, body, title, style=""):
    css = f"<style>{style}\n{REDUCED_MOTION}</style>" if style else ""
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" '
            f'role="img" aria-label="{esc(title)}"><title>{esc(title)}</title>{css}{body}</svg>\n')
