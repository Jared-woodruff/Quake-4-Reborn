#!/usr/bin/env python3
"""Builds the README artwork in docs/media.

    python tools/docs/make_media.py svg       banners, hero, diagrams, badges (needs Inkscape)
    python tools/docs/make_media.py shots     screenshots and GIFs (needs a build and ffmpeg)
    python tools/docs/make_media.py social    the repository's social preview (needs Inkscape and a build)
    python tools/docs/make_media.py all

Screenshots come from the launcher's own --docs mode: a made-up PC and Quake 4
install, and a background drawn in code. They contain no game art and nothing
from the machine that renders them, so anyone can regenerate them.
"""
import base64
import io
import os
import random
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from svgkit import C, ROOT, TextBank, chamfer, emblem, esc, icon, inkscape, svg_doc  # noqa: E402

MEDIA = os.path.join(ROOT, "docs", "media")


def write(rel, text):
    path = os.path.join(MEDIA, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("  %-34s %6.1f KB" % (rel, len(text.encode()) / 1024))


# ====================================================================== shared
def plate_defs(uid, w, h, cut=24, corners="tl br", grid=24):
    return f'''
  <defs>
    <linearGradient id="{uid}Bg" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#171C0D"/><stop offset="1" stop-color="#080904"/>
    </linearGradient>
    <pattern id="{uid}Grid" width="{grid}" height="{grid}" patternUnits="userSpaceOnUse">
      <path d="M{grid // 2 - 3} {grid // 2}.5h7M{grid // 2}.5 {grid // 2 - 3}v7" fill="none" stroke="{C['olive']}" stroke-opacity=".2"/>
    </pattern>
    <pattern id="{uid}Haz" width="12" height="12" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">
      <rect width="5" height="12" fill="{C['accent']}"/>
    </pattern>
    <clipPath id="{uid}Clip"><polygon points="{chamfer(0, 0, w, h, cut, corners)}"/></clipPath>
  </defs>
  <g clip-path="url(#{uid}Clip)">
    <rect width="{w}" height="{h}" fill="url(#{uid}Bg)"/>
    <rect width="{w}" height="{h}" fill="url(#{uid}Grid)"/>
  </g>'''


def plate_frame(w, h, cut=24, corners="tl br", bar=220):
    return f'''
  <polygon points="{chamfer(0.5, 0.5, w - 1, h - 1, cut, corners)}" fill="none" stroke="{C['line']}" stroke-opacity=".24"/>
  <path d="M{cut} 1.5 H{cut + bar}" stroke="{C['accent']}" stroke-width="3"/>
  <path d="M{w - cut - 90} {h - 1.5} H{w - cut}" stroke="{C['accent']}" stroke-width="3" opacity="0.6"/>'''


# ====================================================================== banners
BANNERS = [
    ("01", "MISSION BRIEFING", "THE PROBLEM", "Why Quake 4 keeps losing your settings", "warning"),
    ("02", "DEFENSE GRID", "THE SETTINGS GUARD", "How the launcher keeps them yours", "shield"),
    ("03", "ARMORY", "FEATURES", "Every setting the game has, in one place", "grid"),
    ("04", "TACTICAL", "OPTIMIZER", "Tuned for your PC in one click", "bolt"),
    ("05", "DEPLOYMENT", "GET STARTED", "Download, unzip, play", "download"),
    ("06", "FIELD SUPPORT", "COMPATIBILITY", "One exe from Windows XP to Windows 11", "monitor"),
    ("07", "ENGINEERING", "UNDER THE HOOD", "No runtime, no installer, no game files", "code"),
    ("08", "OPERATIONS", "ROADMAP", "Installing mods is next", "flag"),
    ("09", "COMMS", "FAQ", "Quick answers", "question"),
    ("10", "RECRUITMENT", "CONTRIBUTING", "Bug reports, ideas and code are all welcome", "users"),
    ("11", "RULES OF ENGAGEMENT", "LICENSE", "Free software under the GNU GPL v3", "scale"),
]

BANNER_CSS = """
.sweep { animation: sweep 9s cubic-bezier(.45,0,.25,1) infinite; }
@keyframes sweep { 0% { transform: translateX(-420px); } 55%, 100% { transform: translateX(1500px); } }
.pulse { animation: pulse 2.6s ease-in-out infinite; transform-origin: center; transform-box: fill-box; }
@keyframes pulse { 0%, 100% { opacity: .35; } 50% { opacity: 1; } }
"""


def ruler(x0, x1, y):
    """HUD-style measuring line with ticks, fading in from the left."""
    if x1 - x0 < 80:
        return ""
    ticks = "".join(f'<path d="M{x:.0f} {y - (7 if i % 4 == 0 else 3)} V{y}" />' for i, x in enumerate(range(int(x0), int(x1), 12)))
    return (f'<g stroke="{C["line"]}" stroke-opacity=".32">{ticks}<path d="M{x0:.0f} {y + .5} H{x1:.0f}"/></g>'
            f'<rect class="pulse" x="{x1 - 3:.0f}" y="{y - 3}" width="6" height="6" fill="{C["accent"]}"/>')


def build_banner(T, num, kicker, title, sub, ic):
    W, H = 1200, 150
    tn = T.t(num, "display", 900, 96, 2)
    tk = T.t("// " + kicker, "mono", 400, 15, 3)
    tt = T.t(title, "display", 800, 38, 4)
    ts = T.t(sub, "body", 500, 23, 0.3)

    def render():
        uid = "b" + num
        x_num = 40
        sep = x_num + tn.width + 30
        tx = sep + 30
        body = plate_defs(uid, W, H)
        body += f'''
  <defs>
    <linearGradient id="{uid}Sw" x1="0" y1="0" x2="1" y2="0">
      <stop offset="0" stop-color="#FFFFFF" stop-opacity="0"/><stop offset=".5" stop-color="#FFFFFF" stop-opacity=".07"/>
      <stop offset="1" stop-color="#FFFFFF" stop-opacity="0"/>
    </linearGradient>
    <radialGradient id="{uid}Ig"><stop offset="0" stop-color="{C['accent']}" stop-opacity=".38"/><stop offset="1" stop-color="{C['accent']}" stop-opacity="0"/></radialGradient>
  </defs>
  <g clip-path="url(#{uid}Clip)">
    {tn.place(x_num, 118, "start", C['accent'], 'fill-opacity="0.07" stroke="%s" stroke-opacity="0.55" stroke-width="1.3"' % C['accent'])}
    <rect class="sweep" x="0" y="0" width="360" height="{H}" fill="url(#{uid}Sw)" transform="skewX(-20)"/>
    <polygon points="{W - 330},{H - 13} {W - 180},{H - 13} {W - 186},{H - 6} {W - 336},{H - 6}" fill="url(#{uid}Haz)" opacity=".5"/>
  </g>
  <path d="M{sep} 34 V116" stroke="{C['accent']}" stroke-opacity=".35"/>
  {tk.place(tx, 50, "start", C['accentHi'])}
  {tt.place(tx, 95, "start", C['text'])}
  {ts.place(tx, 127, "start", C['dim'])}
  {ruler(tx + max(tt.width, ts.width) + 44, W - 168, 75)}
  <circle cx="{W - 88}" cy="75" r="70" fill="url(#{uid}Ig)"/>
  <polygon points="{chamfer(W - 130, 33, 84, 84, 14)}" fill="{C['panelHi']}" fill-opacity=".7" stroke="{C['accent']}" stroke-opacity=".55"/>
  {icon(ic, W - 110, 53, 44, C['accentHi'], 2.4)}'''
        body += plate_frame(W, H)
        body += f'<rect class="pulse" x="{24 + 220 - 3}" y="-1.5" width="6" height="6" transform="rotate(45 {24 + 220} 1.5)" fill="{C["accentHi"]}"/>'
        return svg_doc(W, H, body, f"{num} {title}: {sub}", BANNER_CSS)

    return ("banners/%s-%s.svg" % (num, title.lower().replace(" ", "-").replace("the-", "")), render)


# ====================================================================== hero
HERO_CSS = """
.ember { animation: rise linear infinite; }
@keyframes rise {
  0% { transform: translate(0, 0); opacity: 0; }
  12% { opacity: 1; }
  80% { opacity: .8; }
  100% { transform: translate(var(--dx), -230px); opacity: 0; }
}
.sun { animation: glow 7s ease-in-out infinite; }
@keyframes glow { 0%, 100% { opacity: .75; } 50% { opacity: 1; } }
.sweep { animation: sweep 11s cubic-bezier(.45,0,.25,1) infinite; }
@keyframes sweep { 0% { transform: translateX(-500px); } 50%, 100% { transform: translateX(1700px); } }
"""


def skyline_svg(rng, W, base, min_h, max_h, min_w, max_w, fill, sun_x, lights=0.0, rim=None):
    parts = []
    x = -rng.uniform(0, max_w)
    while x < W:
        w = rng.uniform(min_w, max_w)
        h = rng.uniform(min_h, max_h)
        cx = x + w / 2
        import math
        h *= 1 - 0.5 * math.exp(-((cx - sun_x) ** 2) / (2 * 110 ** 2))
        top = base - h
        kind = rng.randrange(4)
        if kind == 0:
            pts = [(x, base), (x, top + h * 0.12), (x + w, top), (x + w, base)]
        elif kind == 1:
            s = w * 0.22
            pts = [(x, base), (x, top + h * .3), (x + s, top + h * .3), (x + s, top), (x + w - s, top),
                   (x + w - s, top + h * .18), (x + w, top + h * .18), (x + w, base)]
        elif kind == 2:
            k = min(w, h) * 0.3
            pts = [(x, base), (x, top + k), (x + k, top), (x + w - k, top), (x + w, top + k), (x + w, base)]
        else:
            pts = [(x, base), (x, top), (x + w, top), (x + w, base)]
        parts.append('<polygon points="%s"/>' % " ".join("%.1f,%.1f" % p for p in pts))
        if rng.random() < 0.4:
            ax = x + w * rng.uniform(0.3, 0.7)
            ah = h * rng.uniform(0.15, 0.4)
            roof = top if kind != 0 else (top + h * 0.12) + (top - (top + h * 0.12)) * ((ax - x) / w)
            if kind == 1:
                u = (ax - x) / w
                roof = top + h * .3 if u < .22 else (top + h * .18 if u > .78 else top)
            parts.append('<rect x="%.1f" y="%.1f" width="2" height="%.1f"/>' % (ax - 1, roof - ah, ah + 2))
            if rng.random() < 0.6:
                parts.append('<circle cx="%.1f" cy="%.1f" r="1.8" fill="#FF4630"/>' % (ax, roof - ah))
        if lights > 0:
            for r in range(1, int(h / 10)):
                for k in range(int(w / 8)):
                    if rng.random() < lights:
                        ly = top + 6 + r * 10
                        if ly < base - 4:
                            parts.append('<rect x="%.1f" y="%.1f" width="%s" height="1.6" fill="#FFB060" opacity="%.2f"/>'
                                         % (x + 3 + k * 8, ly, "4" if rng.random() < .3 else "2", rng.uniform(.4, 1)))
        if rim and abs(cx - sun_x) < 420:
            ex = x + w - 0.8 if cx < sun_x else x + 0.8
            op = max(0.0, 0.9 * (1 - abs(cx - sun_x) / 420))
            parts.append('<rect x="%.1f" y="%.1f" width="1.4" height="%.1f" fill="%s" opacity="%.2f"/>'
                         % (ex - 0.7, top + 3, base - top - 3, rim, op))
        x += w + rng.uniform(-min_w * 0.4, max_w * 0.3)
    return '<g fill="%s">%s</g>' % (fill, "".join(parts))


def build_hero(T):
    W, H = 1200, 440
    t_title = T.t("QUAKE 4", "display", 900, 104, 24)
    t_reborn = T.t("REBORN", "display", 700, 34, 26)
    t_tag = T.t("Your settings, locked in. Your game, at its best.", "body", 500, 31, 0.3)
    t_sub = T.t("LAUNCHER  //  SETTINGS GUARD  //  WINDOWS XP TO 11", "mono", 400, 16, 3)

    def render():
        rng = random.Random(4)
        sun_x, sun_y = 990, 296
        body = f'''
  <defs>
    <linearGradient id="sky" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#070804"/><stop offset=".45" stop-color="#16180D"/>
      <stop offset=".72" stop-color="#3A1B16"/><stop offset=".86" stop-color="#8A3E1A"/><stop offset="1" stop-color="#2A120C"/>
    </linearGradient>
    <radialGradient id="sunGlow" cx="{sun_x}" cy="{sun_y}" r="420" gradientUnits="userSpaceOnUse">
      <stop offset="0" stop-color="#FFB060" stop-opacity=".95"/><stop offset=".18" stop-color="#FF8A1E" stop-opacity=".45"/>
      <stop offset=".55" stop-color="#C45A08" stop-opacity=".12"/><stop offset="1" stop-color="#C45A08" stop-opacity="0"/>
    </radialGradient>
    <radialGradient id="sunDisk" cx="{sun_x}" cy="{sun_y}" r="48" gradientUnits="userSpaceOnUse">
      <stop offset="0" stop-color="#FFF6E0"/><stop offset=".7" stop-color="#FFD39A"/><stop offset="1" stop-color="#FFA552"/>
    </radialGradient>
    <linearGradient id="haze" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#FF8A3C" stop-opacity="0"/><stop offset="1" stop-color="#FF8A3C" stop-opacity=".28"/>
    </linearGradient>
    <linearGradient id="leftShade" x1="0" y1="0" x2="1" y2="0">
      <stop offset="0" stop-color="#060704" stop-opacity=".96"/><stop offset=".42" stop-color="#060704" stop-opacity=".72"/>
      <stop offset=".7" stop-color="#060704" stop-opacity="0"/>
    </linearGradient>
    <radialGradient id="vig" cx="600" cy="220" r="760" gradientUnits="userSpaceOnUse">
      <stop offset=".55" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#000" stop-opacity=".75"/>
    </radialGradient>
    <linearGradient id="titleFill" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#FFFFFF"/><stop offset="1" stop-color="#CACDB9"/>
    </linearGradient>
    <linearGradient id="sw" x1="0" y1="0" x2="1" y2="0">
      <stop offset="0" stop-color="#FFFFFF" stop-opacity="0"/><stop offset=".5" stop-color="#FFFFFF" stop-opacity=".06"/>
      <stop offset="1" stop-color="#FFFFFF" stop-opacity="0"/>
    </linearGradient>
    <filter id="soft" x="-20%" y="-50%" width="140%" height="200%"><feGaussianBlur stdDeviation="10"/></filter>
    <pattern id="grid" width="28" height="28" patternUnits="userSpaceOnUse">
      <path d="M11 14.5h7M14.5 11v7" fill="none" stroke="{C['olive']}" stroke-opacity=".2"/>
    </pattern>
    <clipPath id="clip"><polygon points="{chamfer(0, 0, W, H, 30)}"/></clipPath>
  </defs>
  <g clip-path="url(#clip)">
    <rect width="{W}" height="{H}" fill="url(#sky)"/>'''
        for _ in range(70):   # stars
            body += '<circle cx="%.1f" cy="%.1f" r="%.2f" fill="#EEEBD6" opacity="%.2f"/>' % (
                rng.uniform(0, W), rng.uniform(0, 190), rng.uniform(.4, 1.1), rng.uniform(.15, .6))
        body += f'''
    <rect class="sun" width="{W}" height="{H}" fill="url(#sunGlow)"/>
    <circle cx="{sun_x}" cy="{sun_y}" r="48" fill="url(#sunDisk)"/>
    <rect x="{sun_x - 40}" y="{sun_y + 8}" width="230" height="5" rx="2.5" fill="#2A1712" opacity=".55"/>
    <rect x="{sun_x - 20}" y="{sun_y - 18}" width="170" height="3" rx="1.5" fill="#2A1712" opacity=".35"/>'''
        body += skyline_svg(rng, W, 352, 18, 80, 8, 26, "#7A3A26", sun_x, rim="#FFB070")
        body += f'<rect y="270" width="{W}" height="90" fill="url(#haze)"/>'
        body += skyline_svg(rng, W, 398, 50, 200, 20, 62, "#2B1714", sun_x, lights=.05, rim="#FF9A50")
        body += skyline_svg(rng, W, 445, 60, 150, 44, 110, "#0D0A0C", sun_x, lights=.015)
        # lattice crane on the right
        gx, gy = 1060, 170
        crane = [f'<rect x="{gx - 150}" y="{gy - 7}" width="290" height="9"/>',
                 f'<rect x="{gx - 120}" y="{gy}" width="1.5" height="88"/>', f'<rect x="{gx - 128}" y="{gy + 86}" width="16" height="11"/>']
        for rail in (gx - 2, gx + 18):
            crane.append(f'<rect x="{rail}" y="{gy}" width="3" height="{H - gy}"/>')
        for yy in range(gy, H, 20):
            crane.append(f'<path d="M{gx - 2} {yy} L{gx + 21} {yy + 20} M{gx + 21} {yy} L{gx - 2} {yy + 20}" stroke="#0B090A" stroke-width="1.5"/>')
        for i in range(12):
            x0 = gx - 150 + i * 24
            crane.append(f'<path d="M{x0} {gy + 2} L{x0 + 24} {gy - 7}" stroke="#0B090A" stroke-width="1.5"/>')
        body += '<g fill="#0B090A">%s</g><circle cx="%d" cy="%d" r="2.4" fill="#FF4630"/>' % ("".join(crane), gx + 9, gy - 12)
        body += f'''
    <rect width="{W}" height="{H}" fill="url(#leftShade)"/>
    <rect width="{W}" height="{H}" fill="url(#grid)"/>
    <rect width="{W}" height="{H}" fill="url(#vig)"/>
    <rect class="sweep" x="0" y="0" width="420" height="{H}" fill="url(#sw)" transform="skewX(-20)"/>'''
        # embers
        for i in range(30):
            x = rng.uniform(260, W - 40)
            y = rng.uniform(H - 60, H + 10)
            r = rng.uniform(1.0, 2.6)
            dur = rng.uniform(6, 13)
            body += ('<circle class="ember" cx="%.1f" cy="%.1f" r="%.2f" fill="%s" '
                     'style="animation-duration:%.2fs;animation-delay:-%.2fs;--dx:%dpx"/>'
                     % (x, y, r, rng.choice(["#FFB24D", "#FF8A1E", "#FFD08A"]), dur, rng.uniform(0, dur), rng.randint(-40, 40)))
        body += "\n  </g>"
        # emblem and title
        tx = 262
        body += emblem(60, 112, 168, "hero")
        body += f'''
  <g filter="url(#soft)" opacity=".5">{t_title.place(tx, 206, "start", C['accent'])}</g>
  {t_title.place(tx, 206, "start", "url(#titleFill)")}'''
        # R E B O R N ends under the 4, as in the launcher and on the game's menu
        rx1 = tx + t_title.width
        rx0 = rx1 - t_reborn.width
        line_l0, line_l1 = tx + 4, rx0 - 40
        body += f'''
  <defs><linearGradient id="rule" x1="0" y1="0" x2="1" y2="0">
    <stop offset="0" stop-color="{C['olive']}" stop-opacity="0"/><stop offset="1" stop-color="{C['olive']}" stop-opacity=".9"/>
  </linearGradient></defs>
  <rect x="{line_l0:.1f}" y="237" width="{line_l1 - line_l0:.1f}" height="2" fill="url(#rule)"/>
  <rect x="{rx0 - 40:.1f}" y="234" width="8" height="8" fill="{C['accent']}"/>
  {t_reborn.place(rx1, 251, "end", C['accent'])}
  {t_tag.place(tx, 318, "start", "#CDD0BE")}
  {t_sub.place(tx, 356, "start", C['accentHi'], 'opacity=".85"')}'''
        body += f'''
  <polygon points="{chamfer(0.5, 0.5, W - 1, H - 1, 30)}" fill="none" stroke="{C['accent']}" stroke-opacity=".35"/>
  <path d="M30 1.5 H330" stroke="{C['accent']}" stroke-width="3"/>
  <path d="M{W - 330} {H - 1.5} H{W - 30}" stroke="{C['accent']}" stroke-width="3"/>'''
        return svg_doc(W, H, body, "Quake 4 Reborn: your settings, locked in. Your game, at its best.", HERO_CSS)

    return ("hero.svg", render)


# ====================================================================== culprits
def build_culprits(T):
    W, H = 1200, 560
    cw, gap = 384, 24
    cards = [
        ("01", ["VIDEO QUALITY", "RESETS YOU"],
         "Touching the in-game Video Quality menu runs a preset that force-sets a 4:3 resolution and switches anti-aliasing off.",
         "Presets that never touch resolution or anti-aliasing, and a report of everything the game changed."),
        ("02", ["YOUR GPU", "LOOKS TINY"],
         "Quake 4 reads video memory as a signed 32-bit number, so any card with 2 GB or more looks like it has less than nothing.",
         "An empty config.spec stops the bad detection, so textures stay at full size."),
        ("03", ["FIELD OF VIEW", "FORGOTTEN"],
         "The game never writes g_fov to its config file, so your field of view is back to 90 every time it starts.",
         "Your field of view goes on the command line at every launch, so it sticks."),
    ]
    tx = []
    for num, title, desc, fix in cards:
        tx.append(dict(
            num=T.t(num, "display", 800, 20, 2),
            title=[T.t(s, "display", 700, 25, 2) for s in title],
            desc=T.para(desc, "body", 500, 19),
            fix=T.para(fix, "body", 500, 18),
        ))
    tag = T.t("PROBLEM", "mono", 400, 13, 2)
    fixlab = T.t("FIXED", "mono", 400, 13, 2)
    # illustration labels
    m = lambda s, size=15, col=None: T.t(s, "mono", 400, size, 1)
    L = dict(
        r1=m("1920 x 1080"), r2=m("1024 x 768"), a1=m("MSAA 8X"), a2=m("OFF"), vq=m("VIDEO QUALITY: HIGH", 12),
        card=m("YOUR CARD", 12), sees=m("QUAKE 4 SEES", 12), gb=m("8 GB", 15), neg=m("-1 MB", 15),
        ds=m("image_downSize 1", 13),
        set110=m("SET: 110", 13), back90=m("AFTER RESTART: 90", 13),
    )

    def render():
        body = f'''
  <defs>
    <linearGradient id="cardBg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#141A23"/><stop offset="1" stop-color="#090C10"/></linearGradient>
    <pattern id="grid" width="22" height="22" patternUnits="userSpaceOnUse"><path d="M8 11.5h7M11.5 8v7" fill="none" stroke="{C['olive']}" stroke-opacity=".2"/></pattern>
    <marker id="arr" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse">
      <path d="M0 0 L10 5 L0 10 Z" fill="{C['accent']}"/></marker>
    <linearGradient id="memBar" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="{C['accentLo']}"/><stop offset="1" stop-color="{C['accentHi']}"/></linearGradient>
  </defs>
  <style>
    .flow {{ stroke-dasharray: 5 7; animation: flow 1.1s linear infinite; }}
    @keyframes flow {{ to {{ stroke-dashoffset: -24; }} }}
    .blink {{ animation: blink 1.6s steps(2, jump-none) infinite; }}
    @keyframes blink {{ 50% {{ opacity: .25; }} }}
  </style>'''
        for i, ((num, _, _, _), t) in enumerate(zip(cards, tx)):
            x = i * (cw + gap)
            ix = x + 28
            body += f'''
  <polygon points="{chamfer(x + .5, .5, cw - 1, H - 1, 20)}" fill="url(#cardBg)" stroke="{C['line']}" stroke-opacity=".24"/>
  <polygon points="{chamfer(x + .5, .5, cw - 1, H - 1, 20)}" fill="url(#grid)"/>
  <path d="M{x + 20} 1.5 H{x + 150}" stroke="{C['bad']}" stroke-width="3"/>
  {t['num'].place(ix, 50, "start", C['accent'])}
  <rect x="{x + cw - 28 - tag.width - 22}" y="31" width="{tag.width + 22}" height="24" rx="3" fill="{C['bad']}" fill-opacity=".14" stroke="{C['bad']}" stroke-opacity=".6"/>
  {tag.place(x + cw - 28 - 11, 48, "end", C['bad'])}
  {t['title'][0].place(ix, 96, "start", C['text'])}
  {t['title'][1].place(ix, 128, "start", C['text'])}
  <rect x="{ix}" y="152" width="{cw - 56}" height="150" rx="4" fill="#060704" fill-opacity=".7" stroke="{C['line']}" stroke-opacity=".18"/>'''
            # illustrations
            bx, by = ix, 152
            if i == 0:
                body += f'''
  {L['vq'].place(bx + 16, by + 28, "start", C['faint'])}
  <rect x="{bx + 16}" y="{by + 42}" width="128" height="34" rx="3" fill="{C['good']}" fill-opacity=".1" stroke="{C['good']}" stroke-opacity=".7"/>
  {L['r1'].place(bx + 80, by + 64, "middle", C['good'])}
  <path class="flow" d="M{bx + 152} {by + 59} H{bx + 184}" stroke="{C['accent']}" stroke-width="2" marker-end="url(#arr)"/>
  <rect x="{bx + 194}" y="{by + 42}" width="118" height="34" rx="3" fill="{C['bad']}" fill-opacity=".1" stroke="{C['bad']}" stroke-opacity=".7"/>
  {L['r2'].place(bx + 253, by + 64, "middle", C['bad'])}
  <rect x="{bx + 16}" y="{by + 92}" width="128" height="34" rx="3" fill="{C['good']}" fill-opacity=".1" stroke="{C['good']}" stroke-opacity=".7"/>
  {L['a1'].place(bx + 80, by + 114, "middle", C['good'])}
  <path class="flow" d="M{bx + 152} {by + 109} H{bx + 184}" stroke="{C['accent']}" stroke-width="2" marker-end="url(#arr)"/>
  <rect x="{bx + 194}" y="{by + 92}" width="118" height="34" rx="3" fill="{C['bad']}" fill-opacity=".1" stroke="{C['bad']}" stroke-opacity=".7"/>
  {L['a2'].place(bx + 253, by + 114, "middle", C['bad'])}'''
            elif i == 1:
                body += f'''
  {L['card'].place(bx + 16, by + 28, "start", C['faint'])}
  <rect x="{bx + 16}" y="{by + 38}" width="{cw - 88}" height="20" rx="2" fill="url(#memBar)"/>
  {L['gb'].place(bx + cw - 80, by + 54, "end", "#1A0E06")}
  {L['sees'].place(bx + 16, by + 86, "start", C['faint'])}
  <rect x="{bx + 16}" y="{by + 96}" width="{cw - 88}" height="20" rx="2" fill="none" stroke="{C['line']}" stroke-opacity=".3" stroke-dasharray="4 4"/>
  <rect class="blink" x="{bx + 16}" y="{by + 96}" width="5" height="20" fill="{C['bad']}"/>
  {L['neg'].place(bx + 30, by + 112, "start", C['bad'])}
  {L['ds'].place(bx + 16, by + 138, "start", C['warn'])}'''
            else:
                cx, cy = bx + (cw - 56) / 2, by + 136
                import math

                def wedge(deg, r):
                    a0, a1 = math.radians(-90 - deg / 2), math.radians(-90 + deg / 2)
                    return "M%.1f %.1f L%.1f %.1f A%d %d 0 0 1 %.1f %.1f Z" % (
                        cx, cy, cx + r * math.cos(a0), cy + r * math.sin(a0), r, r, cx + r * math.cos(a1), cy + r * math.sin(a1))
                body += f'''
  <path d="{wedge(110, 112)}" fill="{C['good']}" fill-opacity=".08" stroke="{C['good']}" stroke-opacity=".8" stroke-dasharray="5 5"/>
  <path d="{wedge(90, 112)}" fill="{C['bad']}" fill-opacity=".16" stroke="{C['bad']}" stroke-opacity=".9"/>
  <circle cx="{cx}" cy="{cy}" r="6" fill="{C['accent']}"/>
  {L['set110'].place(bx + 14, by + 24, "start", C['good'])}
  {L['back90'].place(bx + cw - 70, by + 24, "end", C['bad'])}'''
            dsvg, _ = t['desc'].render(ix, 336, cw - 56, 25, C['dim'])
            body += dsvg
            fy = H - 140
            body += f'''
  <polygon points="{chamfer(ix, fy, cw - 56, 112, 10, 'br')}" fill="{C['good']}" fill-opacity=".07" stroke="{C['good']}" stroke-opacity=".35"/>
  <rect x="{ix}" y="{fy}" width="3" height="112" fill="{C['good']}"/>
  {icon("check", ix + 14, fy + 14, 20, C['good'], 2.6)}
  {fixlab.place(ix + 42, fy + 30, "start", C['good'])}'''
            fsvg, _ = t['fix'].render(ix + 14, fy + 56, cw - 56 - 28, 22, C['text'])
            body += fsvg
        return svg_doc(W, H, body, "Three ways Quake 4 loses your settings, and how the launcher fixes each one")

    return ("diagrams/the-problem.svg", render)


# ====================================================================== guard loop
def build_guard(T):
    W, H = 1200, 730
    nodes = [
        ("01", "PROFILE", "file", "Your settings live in the launcher's own profile: the source of truth.", "profile.cfg"),
        ("02", "APPLY", "layers", "Back up, merge your settings into the game's config, stop the hardware re-detection.", "Quake4Config.cfg + config.spec"),
        ("03", "LAUNCH", "play", "Settings the game forgets go on its command line.", "+set g_fov 110 +set r_mode -1"),
        ("04", "PLAY", "gamepad", "Change anything in the game menus. Quake 4 rewrites its config as it likes.", "Quake4Config.cfg"),
        ("05", "COMPARE", "search", "When the game closes, its config is compared with what the launcher wrote.", "snapshot.cfg vs Quake4Config.cfg"),
        ("06", "REPORT", "clipboard", "See each change and why it happened. Keep it, or restore yours.", "ASK / RESTORE / KEEP"),
    ]
    tx = [dict(num=T.t(n, "mono", 400, 14, 2), title=T.t(t, "display", 800, 22, 3),
               desc=T.para(d, "body", 500, 18), tag=T.t(g, "mono", 400, 13, 1)) for n, t, _, d, g in nodes]
    center = [T.t("EVERY", "display", 800, 15, 4), T.t("LAUNCH", "display", 800, 15, 4)]
    foot_t = T.t("GUARD OUTSIDE THE LAUNCHER", "display", 800, 16, 3)
    foot_d = T.para("Started from GOG Galaxy or a desktop shortcut? One line in autoexec.cfg loads q4reborn.cfg, a copy of your settings, so they apply anyway.", "body", 500, 18)

    def render():
        nw, nh = 330, 206
        cols = [40, 435, 830]
        rows = [44, 364]
        pos = [(cols[0], rows[0]), (cols[1], rows[0]), (cols[2], rows[0]), (cols[2], rows[1]), (cols[1], rows[1]), (cols[0], rows[1])]
        body = plate_defs("gd", W, H, 24, "tl br", 26) + plate_frame(W, H)
        body += f'''
  <defs>
    <linearGradient id="nodeBg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#171C0D"/><stop offset="1" stop-color="#0A0C05"/></linearGradient>
    <marker id="arr" viewBox="0 0 10 10" refX="7" refY="5" markerWidth="8" markerHeight="8" orient="auto"><path d="M0 0 L10 5 L0 10 Z" fill="{C['accent']}"/></marker>
    <radialGradient id="ig"><stop offset="0" stop-color="{C['accent']}" stop-opacity=".35"/><stop offset="1" stop-color="{C['accent']}" stop-opacity="0"/></radialGradient>
  </defs>
  <style>
    .flow {{ stroke-dasharray: 7 9; animation: flow 1.2s linear infinite; }}
    @keyframes flow {{ to {{ stroke-dashoffset: -32; }} }}
    .spin {{ animation: spin 12s linear infinite; transform-box: fill-box; transform-origin: center; }}
    @keyframes spin {{ to {{ transform: rotate(360deg); }} }}
  </style>'''
        # loop path (rounded rectangle through the node centres), drawn under the nodes
        x0, x1 = cols[0] + nw / 2, cols[2] + nw / 2
        y0, y1 = rows[0] + nh / 2, rows[1] + nh / 2
        r = 40
        loop = (f"M{x0 + r} {y0} H{x1 - r} Q{x1} {y0} {x1} {y0 + r} V{y1 - r} Q{x1} {y1} {x1 - r} {y1} "
                f"H{x0 + r} Q{x0} {y1} {x0} {y1 - r} V{y0 + r} Q{x0} {y0} {x0 + r} {y0} Z")
        body += f'<path d="{loop}" fill="none" stroke="{C["accent"]}" stroke-opacity=".18" stroke-width="10"/>'
        body += f'<path class="flow" d="{loop}" fill="none" stroke="{C["accent"]}" stroke-width="2.5"/>'
        # arrowheads at the gaps between nodes
        heads = [(cols[1] - 22, y0, 0), (cols[2] - 22, y0, 0), (x1, rows[1] - 18, 90),
                 (cols[1] + nw + 22, y1, 180), (cols[0] + nw + 22, y1, 180), (x0, rows[0] + nh + 18, 270)]
        for hx, hy, a in heads:
            body += f'<path d="M-7 -8 L7 0 L-7 8 Z" transform="translate({hx} {hy}) rotate({a})" fill="{C["accentHi"]}"/>'
        # centre badge
        cx, cy = 600, (rows[0] + nh + rows[1]) / 2
        body += f'''
  <circle cx="{cx}" cy="{cy}" r="62" fill="url(#ig)"/>
  <circle cx="{cx}" cy="{cy}" r="46" fill="#0A0C05"/>
  <g class="spin"><circle cx="{cx}" cy="{cy}" r="46" fill="none" stroke="{C['accent']}" stroke-opacity=".7" stroke-width="2" stroke-dasharray="14 8"/></g>
  {center[0].place(cx, cy - 2, "middle", C['text'])}
  {center[1].place(cx, cy + 18, "middle", C['accentHi'])}'''
        for (nx, ny), t, n in zip(pos, tx, nodes):
            body += f'''
  <polygon points="{chamfer(nx, ny, nw, nh, 16)}" fill="url(#nodeBg)" stroke="{C['line']}" stroke-opacity=".26"/>
  <path d="M{nx + 16} {ny + 1.5} H{nx + 120}" stroke="{C['accent']}" stroke-width="3"/>
  <polygon points="{chamfer(nx + 18, ny + 20, 44, 44, 8)}" fill="{C['panelHi']}" stroke="{C['accent']}" stroke-opacity=".5"/>
  {icon(n[2], nx + 29, ny + 31, 22, C['accentHi'], 2.2)}
  {t['num'].place(nx + 76, ny + 36, "start", C['accent'])}
  {t['title'].place(nx + 76, ny + 60, "start", C['text'])}'''
            dsvg, nl = t['desc'].render(nx + 20, ny + 96, nw - 40, 23, C['dim'])
            body += dsvg
            body += f'''
  <rect x="{nx + 20}" y="{ny + nh - 38}" width="{t['tag'].width + 18}" height="24" rx="3" fill="#060704" stroke="{C['line']}" stroke-opacity=".26"/>
  {t['tag'].place(nx + 29, ny + nh - 21, "start", C['accentHi'])}'''
        # footer: the autoexec guard
        fy = H - 108
        body += f'''
  <polygon points="{chamfer(40, fy, W - 80, 70, 14)}" fill="{C['info']}" fill-opacity=".06" stroke="{C['info']}" stroke-opacity=".35" stroke-dasharray="6 5"/>
  {icon("shield", 62, fy + 22, 26, C['info'], 2.2)}
  {foot_t.place(104, fy + 30, "start", C['info'])}'''
        fsvg, _ = foot_d.render(104, fy + 54, W - 80 - 90, 22, C['dim'])
        body += fsvg
        return svg_doc(W, H, body, "The settings guard loop: profile, apply, launch, play, compare, report")

    return ("diagrams/settings-guard.svg", render)


# ====================================================================== compatibility
def build_compat(T):
    W, H = 1200, 330
    oses = [("XP", "2001", "SP3, 32-bit"), ("VISTA", "2007", "32 / 64-bit"), ("7", "2009", "32 / 64-bit"),
            ("8", "2012", "32 / 64-bit"), ("8.1", "2013", "32 / 64-bit"), ("10", "2015", "32 / 64-bit"), ("11", "2021", "64-bit")]
    tx = [dict(n=T.t(n, "display", 800, 30, 2), y=T.t(y, "mono", 400, 14, 2), b=T.t(b, "body", 500, 18)) for n, y, b in oses]
    win = T.t("WINDOWS", "mono", 400, 14, 4)
    chips = [("terminal", "ONE 32-BIT EXE"), ("x", "NO INSTALLER"), ("layers", "NO RUNTIME TO INSTALL"), ("cpu", "ANY CPU WITH SSE")]
    tchips = [T.t(s, "mono", 400, 14, 2) for _, s in chips]

    def render():
        body = plate_defs("cp", W, H) + f'''
  <defs>
    <linearGradient id="pulse" x1="0" y1="0" x2="1" y2="0">
      <stop offset="0" stop-color="{C['accentHi']}" stop-opacity="0"/><stop offset=".5" stop-color="{C['accentHi']}"/>
      <stop offset="1" stop-color="{C['accentHi']}" stop-opacity="0"/>
    </linearGradient>
    <clipPath id="lineClip"><rect x="80" y="117" width="1040" height="6"/></clipPath>
  </defs>
  <style>
    .run {{ animation: run 4.5s ease-in-out infinite; }}
    @keyframes run {{ 0% {{ transform: translateX(-200px); }} 100% {{ transform: translateX(1100px); }} }}
  </style>
  {win.place(80, 48, "start", C['faint'])}
  <rect x="80" y="118" width="1040" height="4" fill="{C['good']}" fill-opacity=".35"/>
  <g clip-path="url(#lineClip)"><rect class="run" x="80" y="117" width="200" height="6" fill="url(#pulse)"/></g>'''
        step = 1040 / (len(oses) - 1)
        for i, t in enumerate(tx):
            x = 80 + i * step
            body += f'''
  {t['n'].place(x, 96, "middle", C['text'])}
  <circle cx="{x}" cy="120" r="15" fill="#0A0C05" stroke="{C['good']}" stroke-width="2"/>
  {icon("check", x - 9, 111, 18, C['good'], 2.6)}
  {t['y'].place(x, 160, "middle", C['faint'])}
  {t['b'].place(x, 186, "middle", C['dim'])}'''
        cw = (W - 80 - 3 * 16) / 4
        for i, ((ic, _), t) in enumerate(zip(chips, tchips)):
            x = 40 + i * (cw + 16)
            body += f'''
  <polygon points="{chamfer(x, 226, cw, 64, 12)}" fill="{C['panelHi']}" fill-opacity=".55" stroke="{C['line']}" stroke-opacity=".22"/>
  {icon(ic, x + 20, 246, 24, C['accentHi'], 2.2)}
  {t.place(x + 58, 264, "start", C['text'])}'''
        body += plate_frame(W, H)
        return svg_doc(W, H, body, "Runs on Windows XP SP3, Vista, 7, 8, 8.1, 10 and 11, 32- and 64-bit")

    return ("diagrams/compatibility.svg", render)


# ====================================================================== architecture
def build_arch(T):
    W, H = 1200, 470
    layers = [
        ("APP", "Pages, dialogs, frame pacing, the after-play report", "src/app", C['accent']),
        ("UI + GFX", "Immediate-mode widgets on a software 2D renderer with cached GDI glyphs", "src/ui  src/gfx", C['accentHi']),
        ("GAME", "Everything known about Quake 4: config files, profile, installs, launching", "src/game", C['good']),
        ("CORE", "UTF-8 files, the pk4 (zip) reader, images, registry, GPU probe", "src/core", C['info']),
        ("RT", "Replaces the C runtime: entry point, strings, arrays, formatting, SSE math", "src/rt", "#B48CFF"),
        ("WIN32", "kernel32, user32, gdi32 and friends: only functions Windows XP SP3 has", "checked by tools/check_xp.py", C['dim']),
    ]
    tx = [dict(n=T.t(n, "display", 800, 20, 3), d=T.t(d, "body", 500, 19), p=T.t(p, "mono", 400, 13, 1)) for n, d, p, _ in layers]

    def render():
        body = ""
        lh, gap = 64, 12
        for i, ((_, _, _, col), t) in enumerate(zip(layers, tx)):
            y = 20 + i * (lh + gap)
            inset = i * 0
            body += f'''
  <polygon points="{chamfer(inset, y, W - 2 * inset, lh, 14)}" fill="#0F1209" stroke="{C['line']}" stroke-opacity=".22"/>
  <rect x="{inset}" y="{y + 14}" width="4" height="{lh - 28}" fill="{col}"/>
  {t['n'].place(28, y + 40, "start", col)}
  {t['d'].place(190, y + 39, "start", C['dim'])}
  {t['p'].place(W - 24, y + 38, "end", C['dim'], 'opacity=".75"')}'''
        return svg_doc(W, H, body, "Architecture: app, ui and gfx, game, core, rt, Win32")

    return ("diagrams/architecture.svg", render)


# ====================================================================== badges
BADGES = [
    ("windows", "WINDOWS", "XP TO 11", C['info']),
    ("license", "LICENSE", "GPL-3.0", C['good']),
    ("runtime", "x86", "NO RUNTIME", C['accent']),
    ("game", "FOR", "QUAKE 4  GOG / STEAM", C['accentHi']),
]


def build_badge(T, key, label, value, col):
    tl = T.t(label, "mono", 400, 13, 2)
    tv = T.t(value, "mono", 400, 13, 2)

    def render():
        lw, vw, h = tl.width + 26, tv.width + 26, 30
        w = lw + vw
        body = f'''
  <polygon points="{chamfer(0, 0, w, h, 8)}" fill="{C['panel2']}"/>
  <polygon points="{chamfer(lw, 0, vw, h, 8, 'br')}" fill="{col}" fill-opacity=".16"/>
  <rect x="{lw}" y="0" width="2" height="{h}" fill="{col}"/>
  <polygon points="{chamfer(0.5, 0.5, w - 1, h - 1, 8)}" fill="none" stroke="{C['line']}" stroke-opacity=".34"/>
  {tl.place(13, 20, "start", C['dim'])}
  {tv.place(lw + 13, 20, "start", col)}'''
        return svg_doc(round(w), h, body, f"{label} {value}")

    return ("badges/%s.svg" % key, render)


# ====================================================================== social preview
SOCIAL = "social-preview.jpg"


def brackets(x, y, w, h, gap, arm, color, width=2.0):
    """The launcher's corner brackets (ui_brackets) around a box."""
    l, t, r, b = x - gap, y - gap, x + w + gap, y + h + gap
    d = (f"M{l} {t + arm} V{t} H{l + arm} M{r - arm} {t} H{r} V{t + arm} "
         f"M{r} {b - arm} V{b} H{r - arm} M{l + arm} {b} H{l} V{b - arm}")
    return f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{width}"/>'


def build_social(T, shot):
    """The repository's social preview (GitHub: Settings > General > Social
    preview): 1280 x 640 and still. The hero's dusk, backlighting the home page
    from --docs mode. The text keeps clear of a 1.91:1 crop."""
    W, H = 1280, 640
    t_title = T.t("QUAKE 4", "display", 900, 72, 15)
    t_reborn = T.t("REBORN", "display", 700, 24, 19)
    t_tags = [T.t(s, "body", 600, 36, 0.3) for s in ("Your settings, locked in.", "Your game, at its best.")]
    t_sub = T.t("GOG + STEAM  //  WINDOWS XP TO 11", "mono", 400, 17, 3)

    def render():
        from PIL import Image
        rng = random.Random(11)
        sx, sy, sw, sh = 596, 130, 620, 380       # the screenshot: 1240 x 760, halved
        sun_x, sun_y = 1110, 470
        img = Image.open(shot).convert("RGB")
        if img.size != (sw, sh):
            img = img.resize((sw, sh), Image.LANCZOS)
        buf = io.BytesIO()
        img.save(buf, "PNG")
        href = "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode("ascii")
        body = f'''
  <defs>
    <linearGradient id="sky" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#070804"/><stop offset=".45" stop-color="#16180D"/>
      <stop offset=".72" stop-color="#3A1B16"/><stop offset=".86" stop-color="#8A3E1A"/><stop offset="1" stop-color="#2A120C"/>
    </linearGradient>
    <radialGradient id="sunGlow" cx="{sun_x}" cy="{sun_y}" r="560" gradientUnits="userSpaceOnUse">
      <stop offset="0" stop-color="#FFB060" stop-opacity=".95"/><stop offset=".18" stop-color="#FF8A1E" stop-opacity=".45"/>
      <stop offset=".55" stop-color="#C45A08" stop-opacity=".12"/><stop offset="1" stop-color="#C45A08" stop-opacity="0"/>
    </radialGradient>
    <radialGradient id="sunDisk" cx="{sun_x}" cy="{sun_y}" r="56" gradientUnits="userSpaceOnUse">
      <stop offset="0" stop-color="#FFF6E0"/><stop offset=".7" stop-color="#FFD39A"/><stop offset="1" stop-color="#FFA552"/>
    </radialGradient>
    <linearGradient id="haze" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#FF8A3C" stop-opacity="0"/><stop offset="1" stop-color="#FF8A3C" stop-opacity=".28"/>
    </linearGradient>
    <linearGradient id="leftShade" x1="0" y1="0" x2="1" y2="0">
      <stop offset="0" stop-color="#060704" stop-opacity=".96"/><stop offset=".38" stop-color="#060704" stop-opacity=".78"/>
      <stop offset=".58" stop-color="#060704" stop-opacity="0"/>
    </linearGradient>
    <radialGradient id="vig" cx="640" cy="300" r="820" gradientUnits="userSpaceOnUse">
      <stop offset=".55" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#000" stop-opacity=".7"/>
    </radialGradient>
    <linearGradient id="titleFill" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#FFFFFF"/><stop offset="1" stop-color="#CACDB9"/>
    </linearGradient>
    <linearGradient id="rule" x1="0" y1="0" x2="1" y2="0">
      <stop offset="0" stop-color="{C['olive']}" stop-opacity="0"/><stop offset="1" stop-color="{C['olive']}" stop-opacity=".9"/>
    </linearGradient>
    <filter id="soft" x="-20%" y="-50%" width="140%" height="200%"><feGaussianBlur stdDeviation="10"/></filter>
    <filter id="shadow" x="-20%" y="-20%" width="140%" height="150%"><feGaussianBlur stdDeviation="16"/></filter>
    <filter id="glow" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="12"/></filter>
    <pattern id="grid" width="28" height="28" patternUnits="userSpaceOnUse">
      <path d="M11 14.5h7M14.5 11v7" fill="none" stroke="{C['olive']}" stroke-opacity=".2"/>
    </pattern>
  </defs>
  <rect width="{W}" height="{H}" fill="url(#sky)"/>'''
        for _ in range(90):   # stars
            body += '<circle cx="%.1f" cy="%.1f" r="%.2f" fill="#EEEBD6" opacity="%.2f"/>' % (
                rng.uniform(0, W), rng.uniform(0, 250), rng.uniform(.4, 1.1), rng.uniform(.15, .6))
        body += f'''
  <rect width="{W}" height="{H}" fill="url(#sunGlow)"/>
  <circle cx="{sun_x}" cy="{sun_y}" r="56" fill="url(#sunDisk)"/>'''
        body += skyline_svg(rng, W, 552, 22, 96, 9, 28, "#7A3A26", sun_x, rim="#FFB070")
        body += f'<rect y="450" width="{W}" height="110" fill="url(#haze)"/>'
        body += skyline_svg(rng, W, 604, 56, 220, 22, 68, "#2B1714", sun_x, lights=.05, rim="#FF9A50")
        body += skyline_svg(rng, W, 652, 66, 170, 48, 120, "#0D0A0C", sun_x, lights=.015)
        body += f'''
  <rect width="{W}" height="{H}" fill="url(#leftShade)"/>
  <rect width="{W}" height="{H}" fill="url(#grid)"/>
  <rect width="{W}" height="{H}" fill="url(#vig)"/>'''
        for _ in range(34):   # embers, still: brighter the lower they are
            y = rng.uniform(330, H - 8)
            body += '<circle cx="%.1f" cy="%.1f" r="%.2f" fill="%s" opacity="%.2f"/>' % (
                rng.uniform(40, W - 40), y, rng.uniform(1.0, 2.6),
                rng.choice(["#FFB24D", "#FF8A1E", "#FFD08A"]), 0.2 + 0.7 * (y - 330) / (H - 338))
        # the launcher, backlit by the sun
        body += f'''
  <rect x="{sx}" y="{sy + 18}" width="{sw}" height="{sh}" fill="#000" opacity=".8" filter="url(#shadow)"/>
  <rect x="{sx - 4}" y="{sy - 4}" width="{sw + 8}" height="{sh + 8}" fill="{C['accent']}" opacity=".28" filter="url(#glow)"/>
  <g xmlns:xlink="http://www.w3.org/1999/xlink"><image x="{sx}" y="{sy}" width="{sw}" height="{sh}" preserveAspectRatio="none" xlink:href="{href}"/></g>
  <rect x="{sx + .5}" y="{sy + .5}" width="{sw - 1}" height="{sh - 1}" fill="none" stroke="{C['line']}" stroke-opacity=".45"/>
  {brackets(sx, sy, sw, sh, 10, 26, C['accent'])}'''
        # emblem and title, as in the hero
        tx, ty = 72, 310
        body += emblem(tx, 120, 96, "soc")
        body += f'''
  <g filter="url(#soft)" opacity=".5">{t_title.place(tx, ty, "start", C['accent'])}</g>
  {t_title.place(tx, ty, "start", "url(#titleFill)")}'''
        rx1 = tx + t_title.width
        rx0 = rx1 - t_reborn.width
        body += f'''
  <rect x="{tx + 4:.1f}" y="{ty + 23}" width="{rx0 - 32 - tx - 4:.1f}" height="2" fill="url(#rule)"/>
  <rect x="{rx0 - 32:.1f}" y="{ty + 20}" width="8" height="8" fill="{C['accent']}"/>
  {t_reborn.place(rx1, ty + 35, "end", C['accent'])}
  {t_tags[0].place(tx, ty + 100, "start", "#DADCCB")}
  {t_tags[1].place(tx, ty + 146, "start", "#DADCCB")}
  {t_sub.place(tx, ty + 206, "start", C['accentHi'], 'opacity=".9"')}
  <path d="M40 1.5 H340" stroke="{C['accent']}" stroke-width="3"/>
  <path d="M{W - 340} {H - 1.5} H{W - 40}" stroke="{C['accent']}" stroke-width="3"/>'''
        return svg_doc(W, H, body, "Quake 4 Reborn: your settings, locked in. Your game, at its best.")

    return render


def make_social():
    import shots
    from PIL import Image
    if not os.path.isfile(shots.EXE):
        sys.exit("build the launcher first: %s is missing" % shots.EXE)
    tmp = tempfile.mkdtemp(prefix="q4r_social_")
    try:
        home = os.path.join(tmp, "home.png")
        shots.run(["--screenshot", home, "--frames", "40", "--scale", "1", "--page", "home", "--modal", "none"], tmp)
        T = TextBank()
        render = build_social(T, home)
        T.convert()
        src, png = os.path.join(tmp, "social.svg"), os.path.join(tmp, "social.png")
        with open(src, "w", encoding="utf-8") as f:
            f.write(render())
        subprocess.run([inkscape(), src, "--export-type=png", "--export-filename=" + png,
                        "--export-width=1280", "--export-height=640", "--export-background-opacity=1"],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        dst = os.path.join(MEDIA, SOCIAL)
        Image.open(png).convert("RGB").save(dst, "JPEG", quality=92, subsampling=0, optimize=True, progressive=True)
        print("  %-34s %6.1f KB" % (SOCIAL, os.path.getsize(dst) / 1024))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


# ====================================================================== main
def make_svgs():
    T = TextBank()
    jobs = [build_hero(T), build_culprits(T), build_guard(T), build_compat(T), build_arch(T)]
    jobs += [build_banner(T, *b) for b in BANNERS]
    jobs += [build_badge(T, *b) for b in BADGES]
    print("converting %d texts with Inkscape..." % len(T.items))
    T.convert()
    for rel, render in jobs:
        write(rel, render())


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    if what in ("svg", "all"):
        make_svgs()
    if what in ("shots", "all"):
        import shots
        shots.main()
    if what in ("social", "all"):
        make_social()


if __name__ == "__main__":
    main()
