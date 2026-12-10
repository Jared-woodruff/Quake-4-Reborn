"""The Quake 4 Reborn logo (original artwork): the Plate emblem and the chiseled letters.

The Plate is a black plate with two corners cut, like the launcher's panels, an olive rim with a
soft glow, a faint cross grid and a warm "4" with an orange glow: the game's menu chrome. The
letters are an original chiseled, flared alphabet drawn as polygons.

Design space: the plate is 100 x 100 units, y down. Letters have a cap height of 100 (0 = cap
line, 100 = baseline). Each glyph is (advance, [shape, ...]): a shape is ("poly", points) or
("ring", outer, inner) for a letter with a counter.

tools/make_icon.py draws res/app.ico from this, tools/docs/svgkit.py the README art, and
src/app/emblem.cpp draws the same design in the launcher: keep the three in step.
"""
import math

# ------------------------------------------------------------------ the plate
CUT = 14.0                    # the cut corners (top left, bottom right)
PLATE_STOPS = (("#232a12", 0.0), ("#11150a", 0.5), ("#070805", 1.0))
BAND = ("#6f7f2c", 0.55, (50.0, 42.0), 60.0)   # olive light behind the 4: colour, alpha, centre, radius
GRID = ("#7d8c3a", 0.22, 10.0, 1.6, 0.45)      # crosses: colour, alpha, step, arm, line width
SHADE = (0.5, 0.9, 5.0)                        # dark ring inside: alpha, scale about the centre, width
EDGE = ("#050603", 3.4)                        # dark outer border, on the plate's edge
HALO = ("#6f7f2c", 0.55, 2.6, 1.6)             # olive glow on the edge: colour, alpha, width, blur
RIM = ("#b9c86a", 0.9)                         # the thin olive rim
HILITE = ("#c9d58c", 0.45, 0.7, 16.5, 98.0, 1.9)   # light along the top: colour, alpha, width, x0, x1, y

# ------------------------------------------------------------------ the 4 on the plate
FOUR_CAP, FOUR_TOP = 62.0, 19.0               # cap height and cap line of the 4, centred across
WARM_STOPS = (("#fffaf0", 0.0), ("#f4dcae", 0.5), ("#d48c45", 1.0))   # each piece of the 4, top to bottom
GLOW = ("#ff7418", 0.95, 3.2)                  # glow of the 4: colour, alpha, blur

# ------------------------------------------------------------------ the wordmark
WORD = "QUAKE 4"
WORD_TRACK, WORD_SPACE = 40.0, 60.0            # in letter units
WORD_STOPS = (("#fffaf0", 0.0), ("#f4dcae", 0.55), ("#d48c45", 1.0))  # across the whole word
WORD_GLOW = ("#ff7418", 0.8, 0.06)             # colour, alpha, blur as a share of the cap height
REBORN = "#ff8a1e"                             # R E B O R N under the 4, in Orbitron: the launcher's accent


def chamfer(x0, y0, x1, y1, c):
    """A square with its top-left and bottom-right corners cut by c."""
    return [(x0 + c, y0), (x1, y0), (x1, y1 - c), (x1 - c, y1), (x0, y1), (x0, y0 + c)]


def plate(d=0.0):
    """The plate's outline moved inward by d (outward when negative), keeping the 45 degree cuts
    exactly d away from the original."""
    return chamfer(d, d, 100 - d, 100 - d, CUT - (2 - math.sqrt(2)) * d)


def shade_ring():
    """The dark ring inside the plate: the outline scaled about the centre, stroked (outer, inner)."""
    _, k, w = SHADE
    o = 50 * (1 - k)                  # the scaled outline's offset
    c = CUT * k
    half = w * k / 2
    f = 2 - math.sqrt(2)
    return (chamfer(o - half, o - half, 100 - o + half, 100 - o + half, c + f * half),
            chamfer(o + half, o + half, 100 - o - half, 100 - o - half, c - f * half))


def grid_crosses():
    """(x, y) of each cross that sits inside the plate."""
    _, _, step, arm, _ = GRID
    out = []
    v = step / 2
    while v < 100:
        u = step / 2
        while u < 100:
            if u + v - arm > CUT and u + v + arm < 200 - CUT:
                out.append((u, v))
            u += step
        v += step
    return out


def detail(px):
    """What shows on a plate px pixels across: (cap height of the 4, its cap line, the full design,
    the grid). The full design adds the dark edge, the edge's glow, the fine rim and the light along
    the top; small plates get a bigger 4 and a plain one-pixel rim instead. make_icon.py and
    svgkit.py pick with this, and emblem.cpp's plate_spec() is the same."""
    if px >= 128:
        return FOUR_CAP, FOUR_TOP, True, True
    if px >= 48:
        return 64.0, 18.0, True, px >= 64
    cap = 66.0 if px >= 40 else 68.0 if px >= 32 else 70.0 if px > 16 else 72.0
    return cap, (100 - cap) / 2 - 2, False, False


# ------------------------------------------------------------------ letters
T = 9      # thin stroke
S = 17     # thick stroke


def stem(x0, x1, y0=0.0, y1=100.0, f=3.0, k=8.0, top=True, bot=True):
    """A vertical stem x0..x1 that flares by f at its ends (cut at k from each end)."""
    ft = f if top else 0.0
    fb = f if bot else 0.0
    return ("poly", [(x0 - ft, y0), (x1 + ft, y0), (x1, y0 + k), (x1, y1 - k), (x1 + fb, y1), (x0 - fb, y1),
                     (x0, y1 - k), (x0, y0 + k)])


def P(*pts):
    return ("poly", list(pts))


def octa(x0, y0, x1, y1, c):
    return [(x0 + c, y0), (x1 - c, y0), (x1, y0 + c), (x1, y1 - c), (x1 - c, y1), (x0 + c, y1), (x0, y1 - c),
            (x0, y0 + c)]


def ring(outer, inner):
    return ("ring", outer, inner)


G = {}

# E: flared stem, beak serifs on the top and bottom arms, an arrow-cut middle arm
G["E"] = (62, [
    stem(0, S),
    P((8, 0), (60, 0), (56, 19), (51, T), (8, T)),
    P((8, 45), (43, 45), (49, 49.5), (43, 54), (8, 54)),
    P((8, 100 - T), (51, 100 - T), (56, 81), (60, 100), (8, 100)),
])

# K: thin upper arm, thick lower leg
G["K"] = (74, [
    stem(0, S),
    P((S - 1, 50), (56, 0), (72, 0), (S - 1, 67)),
    P((26, 52), (39, 42), (77, 100), (54, 100)),
])

# A: flat-topped apex, thin left leg, thick right leg, low crossbar
G["A"] = (80, [
    P((33, 0), (47, 0), (82, 100), (61, 100)),
    P((33, 0), (41, 0), (11, 100), (-2, 100)),
    P((17, 63), (55, 63), (57.5, 71), (14.5, 71)),
])

# U: thick left stem, thin right stem running to a spurred foot, chamfered bowl
G["U"] = (76, [
    P((-3, 0), (S + 3, 0), (S, 8), (S, 73), (S + 9, 83), (56, 83), (56, 8), (53, 0), (69, 0), (66, 8),
      (66, 92), (70, 100), (22, 100), (0, 81), (0, 8)),
])

# Q and O: octagonal rings, heavy at the sides; Q has a blade tail
_O_OUT = octa(0, 0, 90, 100, 27)
_O_IN = octa(S, 8, 90 - S, 92, 21)
G["O"] = (90, [ring(_O_OUT, _O_IN)])
G["Q"] = (90, [ring(_O_OUT, _O_IN), P((49, 79), (62, 72), (95, 115), (79, 115))])

# 4: thin diagonal into a flared stem, beaked crossbar
G["4"] = (78, [
    stem(47, 47 + S, y0=0, f=3.5, top=False),
    P((47, 0), (47 + S, 0), (12, 67), (-1, 67)),
    P((-1, 65), (68, 65), (77, 56), (75, 75), (-1, 75)),
])

# R: octagonal bowl, thick diagonal leg
G["R"] = (76, [
    stem(0, S),
    ring([(8, 0), (52, 0), (67, 15), (67, 38), (52, 53), (8, 53)],
         [(8, T), (48, T), (57, 18), (57, 35), (48, 44), (8, 44)]),
    P((30, 50), (45, 46), (79, 100), (57, 100)),
])

# B: two octagonal bowls, the lower one wider
G["B"] = (74, [
    stem(0, S),
    ring([(8, 0), (50, 0), (62, 12), (62, 36), (52, 46), (8, 46)],
         [(8, T), (46, T), (53, 16), (53, 33), (48, 38), (8, 38)]),
    ring([(8, 45), (55, 45), (70, 60), (70, 86), (56, 100), (8, 100)],
         [(8, 54), (51, 54), (60, 63), (60, 83), (52, 91), (8, 91)]),
])

# N: thin flared stems, thick diagonal
G["N"] = (80, [
    stem(0, T, bot=True),
    stem(80 - T, 80, top=True),
    P((0, 0), (S + 2, 0), (80, 100), (80 - S - 2, 100)),
])

G[" "] = (34, [])


def layout(text, track=30.0, space=None):
    """Glyph placements [(x, shapes)] and the total width, for a string at cap height 100."""
    x = 0.0
    out = []
    for i, ch in enumerate(text):
        adv, shapes = G[ch]
        if ch == " " and space is not None:
            adv = space
        out.append((x, shapes))
        x += adv + (track if i < len(text) - 1 and ch != " " else 0)
    return out, x


def area(pts):
    return sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1]
               for i in range(len(pts))) / 2


def wound(pts, positive=True):
    """The points turning the given way, so outer contours add and counters cut."""
    return list(pts) if (area(pts) > 0) == positive else list(reversed(pts))


def pieces(text, x0, y0, scale, track=30.0, space=None):
    """Each shape of a string as a list of contours (an outline and, for a ring, its counter wound
    the other way), placed with the cap line at y0."""
    placed, width = layout(text, track, space)
    out = []
    for gx, shapes in placed:
        for sh in shapes:
            conts = [wound(sh[1])] + ([wound(sh[2], False)] if sh[0] == "ring" else [])
            out.append([[(x0 + (gx + px) * scale, y0 + py * scale) for px, py in c] for c in conts])
    return out, width * scale


def svg_paths(text, x0, y0, scale, track=30.0, space=None, attrs=""):
    """SVG <path> elements for a string with its cap line at y0, and its width."""
    shapes, width = pieces(text, x0, y0, scale, track, space)
    parts = []
    for conts in shapes:
        d = " ".join("M" + " L".join("%.2f,%.2f" % p for p in c) + " Z" for c in conts)
        parts.append('<path d="%s" %s/>' % (d, attrs))
    return "\n".join(parts), width


def four_placement(cap=FOUR_CAP, top=FOUR_TOP):
    """Left edge, cap line and scale of the 4 on the plate, centred across."""
    k = cap / 100.0
    return 50 - G["4"][0] * k / 2, top, k


def word_size(cap):
    """Width of the wordmark at a cap height."""
    return layout(WORD, WORD_TRACK, WORD_SPACE)[1] * cap / 100.0
