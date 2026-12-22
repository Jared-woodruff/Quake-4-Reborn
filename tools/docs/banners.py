"""The README's section banners, its keyboard and its data plate. make_media.py writes them.

Each banner acts out what its section is about: values break and are put back,
a needle climbs, a light follows the campaign. Without motion they rest on a
sensible frame, which is why the attributes hold the end state and the
keyframes start elsewhere. A drawing gets the text bank first (all lettering is
converted in one go) and returns a function that gives its SVG and its CSS.
"""
import os
import subprocess
import tempfile

from docs.svgkit import C, chamfer, icon, jpeg, stripes, svg_doc

GREEN, WHITE, DIM, BAD = C["accent"], C["text"], C["dim"], C["bad"]
W, H = 1200, 204

DEFS = f'''
    <linearGradient id="case" x2="0" y2="1">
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
    </pattern>'''


def readout(x, y, w, text, color, lit=True):
    """One value with its lamp."""
    return f'''<g transform="translate({x} {y})">
      <polygon points="{chamfer(0, 0, w, 34, 8)}" fill="{'#17230f' if lit else '#0d1310'}" stroke="{color}" stroke-opacity="{.75 if lit else .4}" stroke-width="1.6"/>
      <rect x="11" y="12" width="10" height="10" fill="{color}"/>
      {text.place(33, 24, fill=color)}
    </g>'''


def fade(name, seconds, steps, inverse=False):
    """The rule for #name (and .name) that goes through (percent, opacity) steps."""
    frames = " ".join(f"{p}% {{ opacity: {1 - o if inverse else o}; }}" for p, o in steps)
    return f"@keyframes {name} {{ {frames} }}\n#{name}, .{name} {{ animation: {name} {seconds}s linear infinite; }}"


# ------------------------------------------------------------------ the drawings
def guard(bank):
    """The game resets three values, one after the other; the shield puts them back."""
    good = [bank.t(s, "mono", 400, 22) for s in ("1920 × 1080", "8X MSAA", "110° FOV")]
    broken = [bank.t(s, "mono", 400, 22) for s in ("1024 × 768", "NO MSAA", "90° FOV")]

    def render():
        ticks = "".join(f'<path d="M0 -92v{11 if i % 5 == 0 else 5}" transform="rotate({i * 6})"/>' for i in range(60))
        rows, css = [], []
        for i in range(3):
            y, lost, back = 35 + 50 * i, 26 + 5 * i, 56 + 5 * i
            rows.append(f'<g id="ok{i}">{readout(1000, y, 172, good[i], GREEN)}</g>'
                        f'<g id="no{i}" opacity="0">{readout(1000, y, 172, broken[i], BAD)}</g>')
            steps = (0, 1), (lost, 1), (lost + .4, 0), (back, 0), (back + .4, 1), (100, 1)
            css += [fade(f"ok{i}", 11, steps), fade(f"no{i}", 11, steps, True)]
        css += [fade("alarm", 11, ((0, 0), (27, 0), (27.4, 1), (53, 1), (53.4, 0), (100, 0))), '''@keyframes turn { to { transform: rotate(360deg); } }
#ring { animation: turn 48s linear infinite; }
@keyframes wave { 0%, 53% { opacity: 0; transform: scale(1); } 54% { opacity: .9; transform: scale(1); }
  70%, 100% { opacity: 0; transform: scale(1.75); } }
#wave { animation: wave 11s ease-out infinite; }
@keyframes beat { 0%, 52%, 60%, 100% { transform: scale(1); } 55% { transform: scale(1.13); } }
#shield { animation: beat 11s ease-in-out infinite; }''']
        return f'''
    <path d="M790 102H806M970 102H1000M985 52V152M985 52H1000M985 152H1000" stroke="{GREEN}" stroke-opacity=".55" stroke-width="2" fill="none"/>
    <g transform="translate(888 102)">
      <g id="wave" opacity="0"><circle r="76" stroke="{GREEN}" stroke-width="4" fill="none"/></g>
      <g id="ring"><g stroke="{GREEN}" stroke-width="2" opacity=".5">{ticks}</g>
        <circle r="76" stroke="{GREEN}" stroke-width="5" fill="none" stroke-dasharray="70 9.5 9 9.5 11 10.4"/></g>
      <circle r="68" fill="#101b15"/>
      <g id="alarm" opacity="0"><circle r="76" stroke="{BAD}" stroke-width="5" fill="none"/><circle r="68" fill="#2a1410"/></g>
      <g id="shield">
        <path d="M0 -54 L45 -37 V-4 Q45 32 0 54 Q-45 32 -45 -4 V-37Z" stroke="{GREEN}" stroke-width="4" fill="#213418"/>
        <path d="M0 -49 V48 Q40 28 40 -4 V-34Z" fill="#36491e"/>
        <path d="M-24 0l16 16 35 -37" fill="none" stroke="{GREEN}" stroke-width="9.5"/>
      </g>
    </g>
    {"".join(rows)}''', "\n".join(css)
    return render


def optimize(bank):
    """The needle climbs, and the things it stands for fill up behind it."""
    names = [bank.t(s, "mono", 400, 17.5) for s in ("RESOLUTION", "REFRESH RATE", "TEXTURES", "ANTI-ALIASING")]

    def render():
        low, high = -122, 98
        ticks = "".join(f'<path d="M0 -84V-64" transform="rotate({-122 + i * 244 / 32:.1f})"/>' for i in range(33))
        # the same arc as the ticks, so the needle and what it uncovers stay together
        arc = "M-62.76 39.21 A74 74 0 1 1 62.76 39.21"
        lit = 100 * (high + 122) / 244 + 1
        bars, css = [], []
        for i, name in enumerate(names):
            y, t = 36 + 41 * i, 9 + 5 * i
            bars.append(f'''<g transform="translate(1000 {y})">{name.place(0, 0, fill=WHITE)}
      <rect y="9" width="170" height="8" fill="#26322a"/><rect id="bar{i}" y="9" width="170" height="8" fill="{GREEN}"/>
      <g id="tick{i}">{icon("check", 151, -17, 20, GREEN, 3)}</g></g>''')
            css.append(f'''@keyframes bar{i} {{ 0%, {t}% {{ transform: scaleX({.22 + .06 * i:.2f}); }} {t + 12}%, 92% {{ transform: scaleX(1); }} 100% {{ transform: scaleX({.22 + .06 * i:.2f}); }} }}
#bar{i} {{ animation: bar{i} 9s ease-out infinite; }}
''' + fade(f"tick{i}", 9, ((0, 0), (t + 11, 0), (t + 13, 1), (92, 1), (94, 0), (100, 0))))
        css.append(f'''@keyframes needle {{ 0%, 6% {{ transform: rotate({low + 34 - high}deg); }} 34% {{ transform: rotate(5deg); }} 38%, 92% {{ transform: rotate(0deg); }} 100% {{ transform: rotate({low + 34 - high}deg); }} }}
#needle {{ animation: needle 9s ease-in-out infinite; }}
@keyframes sweep {{ 0%, 6% {{ stroke-dashoffset: {100 - 100 * 34 / 244:.1f}; }} 34% {{ stroke-dashoffset: {100 - lit - 2:.1f}; }} 38%, 92% {{ stroke-dashoffset: {100 - lit:.1f}; }} 100% {{ stroke-dashoffset: {100 - 100 * 34 / 244:.1f}; }} }}
#sweep {{ animation: sweep 9s ease-in-out infinite; }}''')
        return f'''
    <defs><mask id="reach" maskUnits="userSpaceOnUse" x="-110" y="-110" width="220" height="220">
      <path id="sweep" d="{arc}" pathLength="100" stroke-dasharray="100" stroke-dashoffset="{100 - lit:.1f}" stroke="#fff" stroke-width="30" fill="none"/></mask></defs>
    <g transform="translate(893 102)">
      <circle r="92" fill="#0c140d" stroke="#708568" stroke-width="2"/>
      <g stroke="#3a4838" stroke-width="6.5">{ticks}</g>
      <g stroke="{GREEN}" stroke-width="6.5" mask="url(#reach)">{ticks}</g>
      <g id="needle"><g transform="rotate({high})"><path d="M-7 8 L0 -60 7 8Z" fill="{WHITE}"/></g></g>
      <circle r="12" fill="{WHITE}"/><circle r="5.5" fill="#19231c"/>
      <path d="M-24 46 l24 -22 24 22 M-24 66 l24 -22 24 22" stroke="{GREEN}" stroke-width="6.5" fill="none"/>
    </g>
    {"".join(bars)}''', "\n".join(css)
    return render


def hub(bank):
    """A light runs along the campaign's 29 missions and leaves them lit."""
    def render():
        xs, ys, r = [840 + 36 * i for i in range(10)], (50, 102, 154), 15
        spots = [(x, ys[0]) for x in xs] + [(x, ys[1]) for x in reversed(xs)] + [(x, ys[2]) for x in xs[:9]]
        route = (f"M{xs[0] - 12} {ys[0]} H{xs[-1]} q{r} 0 {r} {r} V{ys[1] - r} q0 {r} {-r} {r} H{xs[0]} "
                 f"q{-r} 0 {-r} {r} V{ys[2] - r} q0 {r} {r} {r} H{xs[8] + 12}")
        node = lambda x, y, more: f'<polygon points="{chamfer(x - 11, y - 9, 22, 18, 5)}" {more}/>'          # noqa: E731
        off = "".join(node(x, y, 'fill="#141c17" stroke="#56654f" stroke-width="1.6"') for x, y in spots)
        on = "".join(node(x, y, f'fill="#4c6f1c" stroke="{GREEN}" stroke-width="1.8"') for x, y in spots)
        css = '''@keyframes run { 0% { stroke-dashoffset: 1000; opacity: 1; } 82%, 94% { stroke-dashoffset: 0; opacity: 1; } 99% { stroke-dashoffset: 0; opacity: 0; } 100% { stroke-dashoffset: 1000; opacity: 0; } }
#done { animation: run 15s linear infinite; }
@keyframes head { 0% { stroke-dashoffset: 0; opacity: 1; } 82% { stroke-dashoffset: -1000; opacity: 1; } 84%, 100% { stroke-dashoffset: -1000; opacity: 0; } }
.head { animation: head 15s linear infinite; }'''
        path = f'<path d="{route}" pathLength="1000" fill="none" '
        return f'''
    <defs><mask id="reached" maskUnits="userSpaceOnUse" x="760" y="0" width="440" height="204">
      {path} id="done" stroke="#fff" stroke-width="38" stroke-dasharray="1000" stroke-dashoffset="558"/></mask></defs>
    {path} stroke="#4a5945" stroke-width="3"/>{off}
    <g mask="url(#reached)">{path} stroke="{GREEN}" stroke-width="3.4"/>{on}</g>
    {path} class="head" stroke="{GREEN}" stroke-opacity=".35" stroke-width="30" stroke-dasharray="14 2000" stroke-dashoffset="-428" stroke-linecap="round"/>
    {path} class="head" stroke="#f4ffd9" stroke-width="13" stroke-dasharray="8 2000" stroke-dashoffset="-431" stroke-linecap="round"/>''', css
    return render


def packs(bank):
    """One surface, at the game's own detail, twice and four times that."""
    names = [bank.t(s, "mono", 400, 21) for s in ("ORIGINAL", "2× REMASTER", "4× REMASTER")]

    def render():
        plane = lambda color: (f'<path d="M-92 0 L0 41 92 0 V9 L0 50 -92 9Z" stroke="{GREEN}" stroke-width="2" fill="#0f180e"/>'     # noqa: E731
                               f'<path d="M-92 0 L0 -41 92 0 0 41Z" stroke="{GREEN}" stroke-width="3" fill="{color}"/>')

        def grid(n):
            return "".join(f'<path d="M{92 * t - 92:.1f} {-41 * t:.1f} l92 41 M{92 * t:.1f} {-41 + 41 * t:.1f} l-92 41"/>'
                           for t in [k / n for k in range(1, n)])
        rows, css = [], ['''@keyframes up { 0%, 100% { transform: translateY(0); } 50% { transform: translateY(-9px); } }
@keyframes down { 0%, 100% { transform: translateY(0); } 50% { transform: translateY(9px); } }
#top { animation: up 6s ease-in-out infinite; } #low { animation: down 6s ease-in-out infinite; }''']
        steps = (((0, 1), (33, 1), (35, 0), (98, 0), (100, 1)), ((0, 0), (33, 0), (35, 1), (66, 1), (68, 0), (100, 0)),
                 ((0, 0), (66, 0), (68, 1), (98, 1), (100, 0)))
        for i, name in enumerate(names):
            y, best = 35 + 50 * i, int(i == 2)
            rows.append(f'<g class="off{i}" opacity="{1 - best}">{readout(1000, y, 172, name, "#7d8d78", False)}</g>'
                        f'<g class="on{i}" opacity="{best}">{readout(1000, y, 172, name, GREEN)}</g>')
            css += [fade(f"on{i}", 9, steps[i]), fade(f"off{i}", 9, steps[i], True)]
        grids = "".join(f'<g class="on{i}" opacity="{1 if i == 2 else 0}" stroke="#deff94" stroke-width="{w}">{grid(n)}</g>'
                        for i, (n, w) in enumerate(((4, 2.2), (8, 1.7), (16, 1.1))))
        return f'''
    <path d="M790 102H797M986 102H1000M986 52V152M986 52H1000M986 152H1000" stroke="{GREEN}" stroke-opacity=".55" stroke-width="2" fill="none"/>
    <g transform="translate(891 100)">
      <g id="low"><g transform="translate(0 42)">{plane("#18281e")}</g></g>
      {plane("#344c27")}
      <g id="top"><g transform="translate(0 -42)">{plane("#6f9a27")}{grids}</g></g>
    </g>
    {"".join(rows)}''', "\n".join(css)
    return render


def engine(bank):
    """Two engines and a switch between them."""
    chips = [(bank.t(a, "body", 700, 25), bank.t(b, "mono", 400, 16)) for a, b in (("QUAKE 4", "OPENGL"), ("openQ4", "VULKAN"))]

    def render():
        def chip(x, texts, color, fill):
            pins = "".join(f'<path d="M{-34 + 17 * i} -63V-50M{-34 + 17 * i} 50V63"/>' for i in range(5))
            sides = "".join(f'<path d="M-63 {-34 + 17 * i}H-50M50 {-34 + 17 * i}H63"/>' for i in range(5))
            return f'''<g transform="translate({x} 102)"><g stroke="{color}" stroke-width="5">{pins}{sides}</g>
      <polygon points="{chamfer(-50, -50, 100, 100, 13)}" fill="{fill}" stroke="{color}" stroke-width="3"/>
      <circle cx="-36" cy="-29" r="4.5" fill="{color}"/>
      {texts[0].place(0, 8, "middle", color)}{texts[1].place(0, 30, "middle", color)}</g>'''
        dark, css = "#66755f", []
        steps = (0, 0), (40, 0), (46, 1), (92, 1), (98, 0), (100, 0)
        css += [fade("lit0", 10, steps, True), fade("lit1", 10, steps)]
        css.append('''@keyframes knob { 0%, 38% { transform: translateX(-46px); } 45%, 90% { transform: translateX(0); } 97%, 100% { transform: translateX(-46px); } }
#knob { animation: knob 10s ease-in-out infinite; }
@keyframes flow { to { stroke-dashoffset: -48; } }
.flow { animation: flow 1.6s linear infinite; }''')
        return f'''
    {chip(866, chips[0], dark, "#10160f")}{chip(1112, chips[1], dark, "#10160f")}
    <path d="M931 102H942M1036 102H1047" stroke="{dark}" stroke-width="3"/>
    <g id="lit0" opacity="0">{chip(866, chips[0], GREEN, "#22350f")}<path class="flow" d="M942 102H929" stroke="{GREEN}" stroke-width="4" stroke-dasharray="7 5"/></g>
    <g id="lit1">{chip(1112, chips[1], GREEN, "#22350f")}<path class="flow" d="M1036 102H1049" stroke="{GREEN}" stroke-width="4" stroke-dasharray="7 5"/></g>
    <polygon points="{chamfer(942, 78, 94, 48, 12)}" fill="#0b110d" stroke="{GREEN}" stroke-opacity=".7" stroke-width="2.5"/>
    <g id="knob"><polygon points="{chamfer(993, 84, 37, 36, 8)}" fill="{GREEN}"/>
      <path d="M1005 95v14M1011.500 95v14M1018 95v14" stroke="#26380c" stroke-width="2.6"/></g>''', "\n".join(css)
    return render


# ------------------------------------------------------------------ banners
STRIPS = [
    ("guard", "02", "SETTINGS GUARD", "Quake 4 forgets. Reborn puts it back.", guard),
    ("optimize", "03", "OPTIMIZE", "One press. Tuned for your PC.", optimize),
    ("hub", "04", "PLAY HUB", "Every mission, save, screenshot and mod.", hub),
    ("packs", "05", "MODS & TEXTURES", "Remaster the game from your own copy.", packs),
    ("openq4", "06", "openQ4", "A modern engine, one switch away.", engine),
]


def strip(bank, name, num, text, line, drawing):
    label = bank.t(text, "display", 800, 46, 1.5)
    under = bank.t(line, "body", 500, 27, .3)
    index = bank.t(num, "mono", 400, 52, 2)
    draw = drawing(bank)

    def render():
        assert label.width < 566 and under.width < 555, (text, label.width, under.width)
        art, css = draw()
        body = f'''
  <defs>
    <clipPath id="frame"><polygon points="{chamfer(1, 1, W - 2, H - 2, 24)}"/></clipPath>{DEFS}
  </defs>
  <g clip-path="url(#frame)">
    <rect width="{W}" height="{H}" fill="url(#case)"/>
    <rect width="{W}" height="{H}" fill="url(#target)" opacity=".34"/>
    <path d="M827 0 H1200 V204 H748Z" fill="url(#phosphor)"/>
    <path d="M810 0 L731 204 M827 0 L748 204" stroke="#a1b794" stroke-width="2" opacity=".3"/>
    <path d="M827 0H1200V204H748Z" fill="url(#target)" opacity=".7"/>
    {art}
    <path d="M827 0H1200V204H748Z" fill="url(#scan)"/>
    <path d="M0 0 H159 L80 204 H0Z" fill="#0b110f"/>
    <path d="M155 0 L76 204" stroke="{GREEN}" stroke-width="6"/>
    {index.place(59, 118, "middle", GREEN)}
    {label.place(170, 108, fill=WHITE)}
    {under.place(170, 149, fill=DIM)}
    {stripes(170, 41)}
    <path d="M226 49 H470" stroke="#96a48b" opacity=".26" stroke-width="2"/>
  </g>
  <polygon points="{chamfer(1, 1, W - 2, H - 2, 24)}" fill="none" stroke="#5b6654" stroke-width="2"/>'''
        return svg_doc(W, H, body, f"{text if text.islower() or text[0].islower() else text.capitalize()}: {line}", css)
    return "banners/" + name + ".svg", render


# The same room twice, drawn by the launcher's own preview renderer.
ROOM = "shot=0;fov=74;"
ROOM_OFF = ROOM + "samples=1;aniso=1;shadows=0;specular=0;bump=0;ambient=0;flat=0.35;sharpness=0.3;texels=64"
ROOM_ON = ROOM + "samples=16;aniso=16;shadows=1;specular=1;bump=1;ambient=1;sparks=1.5;brightness=1.25"


def previews(bank, exe):
    """The first banner is a big one: a divider sweeps over the freight bay."""
    w, h, plate = 1200, 430, 104
    num = bank.t("01", "mono", 400, 52, 2)
    title = bank.t("LIVE PREVIEWS", "display", 800, 46, 1.5)
    line = bank.t("See what a setting does before you touch it.", "body", 500, 27, .3)
    tags = bank.t("EVERYTHING OFF", "body", 700, 22, 1.4), bank.t("EVERYTHING ON", "body", 700, 22, 1.4)

    def render():
        from PIL import Image
        room = h - plate
        with tempfile.TemporaryDirectory(prefix="q4r_bay_") as tmp:
            shots = []
            for look, width, quality in ((ROOM_OFF, 1200, 72), (ROOM_ON, 1800, 80)):
                png = os.path.join(tmp, "%d.png" % width)
                subprocess.run([exe, "--scene", png, look, f"{2 * w}x{2 * room}"], check=True)
                with Image.open(png) as im:
                    size = (width, round(width * room / w))
                    shots.append(jpeg(im.convert("RGB").resize(size, Image.Resampling.LANCZOS), quality, 2))
        x = 500                                         # where the divider rests
        css = f'''@keyframes wipe {{ 0%, 100% {{ transform: translateX({180 - x}px); }} 50% {{ transform: translateX({1040 - x}px); }} }}
.wipe {{ animation: wipe 13s ease-in-out infinite; }}'''
        chip = lambda left, text, fill, ink: (f'<polygon points="{chamfer(left, 24, text.width + 34, 38, 9)}" fill="{fill}" stroke="{GREEN}" stroke-width="2"/>'     # noqa: E731
                                              + text.place(left + 17, 50, fill=ink))
        body = f'''
  <defs>
    <clipPath id="frame"><polygon points="{chamfer(1, 1, w - 2, h - 2, 26)}"/></clipPath>
    <clipPath id="on"><rect class="wipe" x="{x}" width="{2 * w}" height="{h}"/></clipPath>
    <clipPath id="off"><rect class="wipe" x="{x - 2 * w}" width="{2 * w}" height="{h}"/></clipPath>{DEFS}
  </defs>
  <g clip-path="url(#frame)" xmlns:xlink="http://www.w3.org/1999/xlink">
    <image width="{w}" height="{room}" preserveAspectRatio="none" xlink:href="{shots[0]}"/>
    <g clip-path="url(#off)">{chip(28, tags[0], "#10160f", WHITE)}</g>
    <g clip-path="url(#on)"><image width="{w}" height="{room}" preserveAspectRatio="none" xlink:href="{shots[1]}"/>
      {chip(w - 62 - tags[1].width, tags[1], GREEN, "#131d08")}</g>
    <g class="wipe"><rect x="{x - 2}" width="4" height="{room}" fill="{GREEN}"/>
      <circle cx="{x}" cy="{room / 2:.0f}" r="23" fill="#0c130b" stroke="{GREEN}" stroke-width="4"/>
      <path d="M{x - 5} {room / 2 - 8:.0f}l-8 8 8 8M{x + 5} {room / 2 - 8:.0f}l8 8 -8 8" stroke="{GREEN}" stroke-width="3.6" fill="none"/></g>
    <g transform="translate(0 {room})">
      <rect width="{w}" height="{plate}" fill="url(#case)"/><rect width="{w}" height="{plate}" fill="url(#target)" opacity=".34"/>
      <path d="M0 0H138L98 {plate}H0Z" fill="#0b110f"/><path d="M135 0L95 {plate}" stroke="{GREEN}" stroke-width="6"/>
      {num.place(59, 69, "middle", GREEN)}{title.place(170, 68, fill=WHITE)}
      {line.place(w - 44, 62, "end", DIM)}
      <path d="M0 1H{w}" stroke="{GREEN}" stroke-opacity=".55" stroke-width="2"/>
    </g>
  </g>
  <polygon points="{chamfer(1, 1, w - 2, h - 2, 26)}" fill="none" stroke="#5b6654" stroke-width="2"/>'''
        return svg_doc(w, h, body, "Live previews: see what a setting does before you touch it. "
                       "A freight bay with everything off on the left, and with shadows, normal maps and anti-aliasing on the right", css)
    return "banners/previews.svg", render


# ------------------------------------------------------------------ the keyboard
CTRL = {"1": "HOME", "2": "HUB", "3": "OPTIMIZE", "4": "DISPLAY", "5": "GRAPHICS", "6": "AUDIO", "7": "CONTROLS",
        "8": "GAMEPLAY", "9": "MODS", "0": "LAUNCHER", "E": "ENGINE", "Y": "REDO", "P": "PRESETS", "S": "SAVE",
        "D": "PIN", "K": "FIND", "Z": "UNDO"}
ALONE = {"Esc": "BACK", "F1": "HELP", "F3": "HUB", "Tab": "NEXT", "Enter": "PRESS", "Space": "PRESS",
         "PgUp": "SCROLL", "PgDn": "SCROLL"}
ARROWS = {"left": "M-7 0L6 -8V8Z", "right": "M7 0L-6 -8V8Z", "up": "M0 -7L8 6H-8Z", "down": "M0 7L8 -6H-8Z"}
KEYS = [
    # y, then (name, x, width) in key widths
    (0, [("Esc", 0, 1)] + [("F%d" % (i + 1), 2 + i + (i // 4) * .5, 1) for i in range(12)]),
    (1.25, [("`", 0, 1)] + [(k, 1 + i, 1) for i, k in enumerate("1234567890-=")] + [("Back", 13, 2)]),
    (2.25, [("Tab", 0, 1.5)] + [(k, 1.5 + i, 1) for i, k in enumerate("QWERTYUIOP[]")] + [("\\", 13.5, 1.5)]),
    (3.25, [("Caps", 0, 1.75)] + [(k, 1.75 + i, 1) for i, k in enumerate("ASDFGHJKL;'")] + [("Enter", 12.75, 2.25)]),
    (4.25, [("Shift", 0, 2.25)] + [(k, 2.25 + i, 1) for i, k in enumerate("ZXCVBNM,./")] + [("Shift", 12.25, 2.75)]),
    (5.25, [("Ctrl", 0, 1.25), ("Win", 1.25, 1.25), ("Alt", 2.5, 1.25), ("Space", 3.75, 6.25), ("Alt", 10, 1.25),
            ("Win", 11.25, 1.25), ("Menu", 12.5, 1.25), ("Ctrl", 13.75, 1.25)]),
    (1.25, [("Ins", 15.4, 1), ("Home", 16.4, 1), ("PgUp", 17.4, 1)]),
    (2.25, [("Del", 15.4, 1), ("End", 16.4, 1), ("PgDn", 17.4, 1)]),
    (4.25, [("up", 16.4, 1)]),
    (5.25, [("left", 15.4, 1), ("down", 16.4, 1), ("right", 17.4, 1)]),
]


def keyboard(bank):
    u, gap, left, top = 61, 6, 40, 104                      # key pitch, space between keys, and where it starts
    text = {}
    for _, row in KEYS:
        for name, _, _ in row:
            if name not in ARROWS:
                text[name] = bank.t(name, "body", 700, 21 if len(name) == 1 else 17)
    captions = {s: bank.t(s, "body", 700, 11.7) for s in list(CTRL.values()) + list(ALONE.values())}
    head = bank.t("EVERY KEY YOU NEED", "display", 800, 25, 1.4)
    hints = [bank.t("WITH CTRL", "body", 700, 19, 1), bank.t("ON ITS OWN", "body", 700, 19, 1)]

    def render():
        w, h = 1200, top + round(6.25 * u) + 40
        caps, n = [], 0
        for y, row in KEYS:
            for name, x, wide in row:
                px, py, pw, ph = left + x * u, top + y * u, wide * u - gap, u - gap
                ctrl, alone, held = CTRL.get(name), ALONE.get(name) or name in ARROWS, name == "Ctrl"
                color = GREEN if ctrl or held else C["warn"] if alone else ""
                fill = "url(#lit)" if ctrl or held else "url(#own)" if alone else "url(#cap)"
                cls = ""
                if color:
                    cls = f' class="glow" style="animation-delay:{x * .17 + y * .1:.2f}s"'
                    n += 1
                art = [f'<polygon points="{chamfer(0, 0, pw, ph, 9)}" fill="{fill}" stroke="{color or "#38423b"}" stroke-width="{2 if color else 1.4}"/>']
                if color:
                    art.append(f'<polygon{cls} points="{chamfer(0, 0, pw, ph, 9)}" fill="{color}" opacity=".1"/>')
                ink = "#8a978c" if not color else WHITE
                if name in ARROWS:
                    art.append(f'<path transform="translate({pw / 2:.1f} {ph / 2:.1f})" d="{ARROWS[name]}" fill="{color}"/>')
                elif ctrl or isinstance(alone, str):
                    art.append(text[name].place(pw / 2, 26, "middle", ink, title=False))
                    art.append(captions[ctrl or alone].place(pw / 2, 45, "middle", color, title=False))
                else:
                    art.append(text[name].place(pw / 2, 34, "middle", GREEN if held else ink, title=False))
                caps.append(f'<g transform="translate({px:.1f} {py:.1f})">{"".join(art)}</g>')
        key = lambda x, color, t: (f'<polygon points="{chamfer(x, 36, 26, 26, 6)}" fill="{color}" fill-opacity=".25" stroke="{color}" stroke-width="2"/>'     # noqa: E731
                                   + t.place(x + 38, 56, fill=color))
        second = w - 44 - hints[1].width - 38
        first = second - 48 - hints[0].width - 38
        body = f'''
  <defs>
    <clipPath id="frame"><polygon points="{chamfer(1, 1, w - 2, h - 2, 26)}"/></clipPath>{DEFS}
    <linearGradient id="cap" x2="0" y2="1"><stop stop-color="#232b26"/><stop offset="1" stop-color="#151b18"/></linearGradient>
    <linearGradient id="lit" x2="0" y2="1"><stop stop-color="#34501a"/><stop offset="1" stop-color="#1a2a0e"/></linearGradient>
    <linearGradient id="own" x2="0" y2="1"><stop stop-color="#4f3a1c"/><stop offset="1" stop-color="#2a1d0e"/></linearGradient>
  </defs>
  <g clip-path="url(#frame)">
    <rect width="{w}" height="{h}" fill="url(#case)"/><rect width="{w}" height="{h}" fill="url(#target)" opacity=".34"/>
    <path d="M0 0H{w}V78H0Z" fill="#0b110f" opacity=".75"/><path d="M0 78H{w}" stroke="{GREEN}" stroke-opacity=".45" stroke-width="2"/>
    {stripes(40, 41)}{head.place(104, 59, fill=WHITE)}
    {key(first, GREEN, hints[0])}{key(second, C["warn"], hints[1])}
    {"".join(caps)}
  </g>
  <polygon points="{chamfer(1, 1, w - 2, h - 2, 26)}" fill="none" stroke="#5b6654" stroke-width="2"/>'''
        css = '''@keyframes glow { 0%, 60%, 100% { opacity: .1; } 12% { opacity: .42; } }
.glow { animation: glow 5.5s ease-in-out infinite; }'''
        listed = "; ".join("Ctrl+%s %s" % (k, v.capitalize()) for k, v in CTRL.items())
        return svg_doc(w, h, body, "Keyboard shortcuts. " + listed, css)
    return "keyboard.svg", render


# ------------------------------------------------------------------ the data plate
PLATE = [
    ("MASS", "5.1 MB", "One file. No installer."),
    ("RUNTIME", "NONE", "C++20 with nothing to preinstall."),
    ("RATED FOR", "XP SP3 – 11", "32-bit and 64-bit Windows."),
    ("PROCESSOR", "ANY WITH SSE", "Newer ones are welcome too."),
    ("DRAWN BY", "THE CPU", "Interface, text and previews."),
    ("ORIGINALS", "INTACT", "Game archives and executable."),
    ("TRANSMITS", "WHEN ASKED", "No account and no tracking."),
    ("FUEL", "YOUR QUAKE 4", "GOG or Steam. Not included."),
]


def plate(bank):
    head = bank.t("QUAKE 4 REBORN", "display", 800, 30, 3)
    sub = bank.t("FIELD LAUNCHER, MODEL Q4-R", "mono", 400, 20, 2)
    cells = [(bank.t(a, "mono", 400, 17, 2), bank.t(b, "display", 800, 27, .5), bank.t(c, "body", 500, 18.5, .1)) for a, b, c in PLATE]

    def render():
        w, h = 1200, 372
        assert max(b.width for _, b, _ in cells) < 262 and max(c.width for _, _, c in cells) < 266, [c.width for _, _, c in cells]

        def stamped(t, x, y, fill, anchor="start"):         # pressed into the metal: a shadow above, light below
            return (t.place(x, y - 1.6, anchor, "#000", 'opacity=".75"', title=False) + t.place(x, y + 1.6, anchor, "#fff", 'opacity=".2"', title=False)
                    + t.place(x, y, anchor, fill))
        parts = []
        for i, (a, b, c) in enumerate(cells):
            x, y = 40 + 282 * (i % 4), 104 + 122 * (i // 4)
            parts.append(f'<rect x="{x}" y="{y}" width="272" height="112" fill="#0b0f0d" fill-opacity=".62" stroke="#000" stroke-opacity=".7"/>'
                         f'<path d="M{x} {y + 112.5}h272.500v-112" stroke="#fff" stroke-opacity=".13" fill="none"/>'
                         f'<path d="M{x} {y}h34" stroke="{GREEN}" stroke-width="4"/>'
                         + a.place(x + 16, y + 30, fill=GREEN) + stamped(b, x + 16, y + 65, WHITE) + c.place(x + 16, y + 93, fill=DIM))
        bolts = "".join(f'<g transform="translate({x} {y}) rotate({a})"><circle r="10" fill="#1a201c" stroke="#000" stroke-width="2"/><circle r="8.500" fill="url(#bolt)"/>'
                        f'<path d="M-6 0H6" stroke="#0c100e" stroke-width="2.600"/></g>' for x, y, a in ((24, 52, 24), (w - 24, 24, -38), (24, h - 24, 71), (w - 24, h - 52, 12)))
        body = f'''
  <defs>
    <linearGradient id="metal" x2="1" y2="1">
      <stop stop-color="#47524a"/><stop offset=".3" stop-color="#2b332e"/><stop offset=".52" stop-color="#3c463f"/>
      <stop offset=".75" stop-color="#262d29"/><stop offset="1" stop-color="#343d37"/>
    </linearGradient>
    <radialGradient id="bolt" cx=".35" cy=".3"><stop stop-color="#a9b5a5"/><stop offset="1" stop-color="#3f4942"/></radialGradient>
    <pattern id="brush" width="7" height="5" patternUnits="userSpaceOnUse">
      <path d="M0 .5H7" stroke="#fff" stroke-opacity=".035"/><path d="M0 3H7" stroke="#000" stroke-opacity=".1"/>
    </pattern>
    <linearGradient id="shine"><stop stop-color="#fff" stop-opacity="0"/><stop offset=".5" stop-color="#f1ffd8" stop-opacity=".16"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient>
    <clipPath id="frame"><polygon points="{chamfer(1, 1, w - 2, h - 2, 26)}"/></clipPath>
  </defs>
  <g clip-path="url(#frame)">
    <rect width="{w}" height="{h}" fill="url(#metal)"/><rect width="{w}" height="{h}" fill="url(#brush)"/>
    {stamped(head, 56, 66, WHITE)}{stamped(sub, w - 56, 64, "#c4d6a6", "end")}
    {"".join(parts)}{bolts}
    <g id="glint" opacity="0"><path d="M-260 0H-60L-200 {h}H-400Z" fill="url(#shine)"/></g>
  </g>
  <polygon points="{chamfer(2, 2, w - 4, h - 4, 26)}" fill="none" stroke="#7d8a7b" stroke-opacity=".7" stroke-width="2"/>'''
        css = '''@keyframes glint { 0%, 70% { transform: translateX(0); opacity: 1; } 92%, 100% { transform: translateX(1700px); opacity: 1; } }
#glint { animation: glint 9s ease-in infinite; }'''
        said = "; ".join(f"{a.lower()}: {b.lower()} ({c})" for a, b, c in PLATE)
        return svg_doc(w, h, body, "Data plate. " + said, css)
    return "data-plate.svg", render
