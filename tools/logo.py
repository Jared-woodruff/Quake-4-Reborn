"""Original SVG artwork for Quake 4 Reborn. All lettering is drawn here.

Run tools/make_icon.py to export the transparent artwork shared by the app,
badge, taskbar and README. The Q and 4 also form a compact, square monogram.
"""
import random


# Depth, polished edge, metal face, then the facets cut into each face.
STEEL = """<linearGradient id="steel" x2="0" y2="100%">
    <stop stop-color="#f7f4de"/>
    <stop offset=".17" stop-color="#c3c6b8"/>
    <stop offset=".35" stop-color="#f7f5e3"/>
    <stop offset=".48" stop-color="#c0c3b6"/>
    <stop offset=".56" stop-color="#828578"/>
    <stop offset=".76" stop-color="#b8b7ac"/>
    <stop offset="1" stop-color="#e6d8b3"/>
  </linearGradient>
  <linearGradient id="reflection" gradientUnits="userSpaceOnUse" x1="0" x2="173" y1="0" y2="82" spreadMethod="reflect">
    <stop stop-color="#fafadf" stop-opacity=".4"/>
    <stop offset=".25" stop-color="#252a21" stop-opacity=".29"/>
    <stop offset=".65" stop-color="#1c2419" stop-opacity=".05"/>
    <stop offset=".85" stop-color="#fff" stop-opacity=".48"/>
    <stop offset="1" stop-color="#fffffa" stop-opacity=".2"/>
  </linearGradient>
  <linearGradient id="edge" x2="0" y2="100%">
    <stop stop-color="#fffce8"/>
    <stop offset=".36" stop-color="#bcbbae"/>
    <stop offset=".55" stop-color="#40483e"/>
    <stop offset=".78" stop-color="#e9dfbd"/>
    <stop offset="1" stop-color="#635644"/>
  </linearGradient>
  <linearGradient id="side">
    <stop stop-color="#151813"/>
    <stop offset=".3" stop-color="#736b55"/>
    <stop offset=".32" stop-color="#191c17"/>
    <stop offset=".86" stop-color="#3c3d33"/>
    <stop offset="1" stop-color="#0a0c0a"/>
  </linearGradient>
  <linearGradient id="green" x2="0" y2="100%">
    <stop stop-color="#f2ffbc"/>
    <stop offset=".32" stop-color="#d4ff6d"/>
    <stop offset=".49" stop-color="#b4f441"/>
    <stop offset=".56" stop-color="#72a81a"/>
    <stop offset=".76" stop-color="#c5fa44"/>
    <stop offset="1" stop-color="#648920"/>
  </linearGradient>
  <linearGradient id="lime" x2="0" y2="100%">
    <stop stop-color="#e6ff9b"/>
    <stop offset=".6" stop-color="#bcf33d"/>
    <stop offset="1" stop-color="#8aca23"/>
  </linearGradient>
  <radialGradient id="glow">
    <stop stop-color="#baff1b" stop-opacity=".58"/>
    <stop offset=".38" stop-color="#94e10d" stop-opacity=".23"/>
    <stop offset="1" stop-color="#81cd03" stop-opacity="0"/>
  </radialGradient>"""


def wear():
    """A repeatable tile of pitting, fine grain and score marks on the metal."""
    rng = random.Random(43)
    marks = []
    for color, opacity, n, length in (("#272c27", .44, 385, 3.2), ("#141807", .72, 57, 5.2),
                                      ("#fff9cf", .67, 100, 2.7), ("#030904", .55, 22, 19)):
        d = []
        for _ in range(n):
            x, y = rng.randrange(97), rng.randrange(93)
            w = rng.uniform(.5, length)
            h = rng.uniform(.4, 1.9)
            slope = rng.choice((-.5, 1.25, -.08)) * w
            d.append(f"M{x} {y}l{w:.1f} {slope:.1f}l{-w*.8:.1f} {h-slope:.1f}Z")
        marks.append(f'<path fill="{color}" opacity="{opacity}" d="{"".join(d)}"/>')
    return '<pattern id="wear" patternUnits="userSpaceOnUse" width="97" height="93">' + "".join(marks) + '</pattern>'


def metal(d, light="", dark="", *, green=False):
    """Cut rim and lower edge lit separately from the main planes."""
    face = "green" if green else "steel"
    rim = "#d3ff70" if green else "url(#edge)"
    shade = "#304908" if green else "#212722"
    return f"""
  <g stroke-linejoin="round" fill-rule="evenodd">
    <path d="{d}" transform="translate(1 6)" stroke="#030600" stroke-width="7" fill="#030600" opacity=".85"/>
    <path d="{d}" transform="translate(0 4)" stroke="#090c08" stroke-width="3" fill="url(#side)"/>
    <path d="{d}" stroke="{rim}" stroke-width="2" fill="url(#{face})"/>
    <path d="{d}" fill="url(#reflection)" opacity="{.38 if green else 1}"/>
    <path d="{dark}" fill="{shade}" opacity=".68"/>
    <path d="{light}" fill="#ffffea" opacity=".8"/>
    <path d="{d}" fill="url(#wear)" opacity="{.52 if green else 1}"/>
  </g>"""


# Both arcs have their own highlights, with a split at the top and a socket at the foot.
ARC = ("M94 18 C43 27 15 67 15 109 C15 161 52 194 93 202 L89 177 "
       "C62 167 49 139 49 110 C49 76 61 42 94 18Z")
ARC_LIGHT = ("M94 18 C43 27 15 67 15 109 C20 69 41 39 81 25Z "
             "M43 118 Q49 164 89 177 L88 183 Q51 170 43 118Z")
ARC_DARK = ("M94 18 C61 42 49 76 49 110 Q49 154 89 177 C39 157 29 71 94 18Z "
            "M15 109 C15 161 52 194 93 202 L87 193 Q27 176 15 109Z")

FOUR = "M841 15 L750 128 H805 L807 85 L840 41 L839 128 H863 L879 113 L873 155 H839 L836 208 L819 273 L807 210 L805 155 H714 L722 132 L806 26Z"
FOUR_LIGHT = "M841 15 L727 136 L722 132 L806 26Z M807 85 L840 41 L813 90 L811 134 L805 128Z M714 155 L722 132 L728 137 L722 150Z M839 128 H863 L879 113 L865 135 H832Z M805 155 L811 150 L819 273 L807 210Z"
FOUR_DARK = "M841 15 L750 128 L738 134Z M840 41 L839 128 L832 135 L833 57Z M879 113 L873 155 H839 L836 208 L819 273 L830 203 L832 148 H868Z M714 155 L722 148 H811 L805 155Z"


def ring():
    arc = metal(ARC, ARC_LIGHT, ARC_DARK)
    return arc + '<g transform="translate(214 0) scale(-1 1)">' + arc + '</g>'


def quake():
    spike = metal(
        "M107 273 L91 165 L91 114 L76 89 L138 89 L123 114 L123 165Z",
        "M76 89 H138 L124 96 H90Z M91 114 L99 109 V166 L107 273 L91 165Z",
        "M138 89 L123 114 V165 L107 273 L115 164 V110Z M76 89 L90 96 L99 109 L91 114Z")
    u = metal(
        "M209 54 H258 L250 68 V154 L261 166 H287 L298 155 V68 L290 54 H333 L325 68 V163 L301 188 H244 L218 162 V68Z",
        "M209 54 H258 L246 61 H220Z M218 68 L225 66 V159 L247 182 L244 188 L218 162Z M290 54 H333 L320 61 H302Z M298 68 L304 66 V157 L290 172 H258 L261 166 H287 L298 155Z",
        "M258 54 L250 68 V154 L261 166 L243 157 V66Z M333 54 L325 68 V163 L301 188 H244 L247 182 H298 L319 160 V66Z")
    a = metal(
        "M335 188 L345 173 L386 54 H417 L457 174 L468 188 H416 L422 175 L416 155 H374 L368 176 L373 188Z M381 133 H409 L395 85Z",
        "M335 188 L345 173 L386 54 H417 L411 60 H391 L350 179Z M381 133 H409 L416 139 H373Z M395 85 L409 133 L416 139 L396 68Z",
        "M417 54 L457 174 L468 188 H416 L428 181 H448 L411 60Z M335 188 L350 179 H362 L369 149 H420 L416 155 H374 L368 176 L373 188Z M381 133 L395 85 L396 68 L373 139Z")
    k = metal(
        "M468 54 H517 L509 68 V112 L559 54 H599 L539 118 L586 176 L601 188 H550 L509 131 V174 L517 188 H468 L477 174 V68Z",
        "M468 54 H517 L505 61 H480Z M477 68 L484 65 V178 L468 188 L477 174Z M509 112 L559 54 H599 L583 61 H562 L502 124Z M539 118 L586 176 L601 188 L574 179 L531 119Z",
        "M517 54 L509 68 V112 L502 124 V66Z M599 54 L539 118 L531 119 L583 61Z M468 188 L484 178 H501 L502 124 H512 L554 181 H586 L601 188 H550 L509 131 V174 L517 188Z")
    e = metal(
        "M602 54 H716 L708 91 L696 76 H643 V107 H678 L690 99 V137 L677 129 H643 V166 H694 L712 148 L716 188 H602 L611 174 V68Z",
        "M602 54 H716 L707 61 H615Z M611 68 L618 65 V178 L602 188 L611 174Z M643 107 H678 L690 99 L684 114 H636Z M643 166 H694 L712 148 L699 173 H636Z",
        "M716 54 L708 91 L696 76 H643 V107 L636 114 V69 H700 L707 78 L707 61Z M690 99 V137 L677 129 H643 V166 L636 173 V122 H680 L684 125 V114Z M712 148 L716 188 H602 L618 178 H707Z")
    return (ring() + spike + """
    <path fill="#273413" d="M99 103 H115 L111 165 L107 208 L103 165Z"/>
    <path fill="url(#lime)" d="M102 106 H112 L107 190Z"/>
    <ellipse cx="107" cy="110" rx="62" ry="16" fill="url(#glow)"/>
    <ellipse cx="107" cy="114" rx="15" ry="44" fill="url(#glow)"/>
    """ + u + f"""
    <g transform="translate(17 0) scale(.94 1)">{a}</g>
    <g transform="translate(25 0) scale(.94 1)">{k}</g>
    <g transform="translate(33 0) scale(.94 1)">{e}</g>
    <g transform="translate(9 0)">{metal(FOUR, FOUR_LIGHT, FOUR_DARK, green=True)}</g>""")


# Squared counters and small diagonal cuts echo the controls in the launcher.
R = "M0 40 V0 H42 L49 7 V21 L42 28 H37 L51 40 H35 L22 28 H10 V40Z M10 9 V19 H37 L39 17 V11 L37 9Z"
E = "M0 40 V0 H48 L44 9 H11 V16 H40 L36 24 H11 V31 H48 L44 40Z"
B = "M0 40 V0 H42 L49 7 V16 L45 20 L50 24 V33 L43 40Z M11 8 V16 H36 L38 14 V10 L36 8Z M11 24 V32 H37 L39 30 V26 L37 24Z"
O = "M0 32 V8 L8 0 H43 L51 8 V32 L43 40 H8Z M11 28 L14 31 H37 L40 28 V12 L37 9 H14 L11 12Z"
N = "M0 40 V0 H11 L41 26 V0 H51 V40 H40 L10 14 V40Z"


def reborn():
    letters = "".join(f'<path transform="translate({251 + 73*i} 215)" d="{d}"/>'
                      for i, d in enumerate((R, E, B, O, R, N)))
    return f"""
  <ellipse cx="459" cy="236" rx="360" ry="44" fill="url(#glow)" opacity=".38"/>
  <path d="M141 235 L224 230 L232 235 L224 240Z M777 235 L694 230 L686 235 L694 240Z" fill="url(#lime)"/>
  <g fill-rule="evenodd">
    <g fill="#040a02" stroke="#040a02" stroke-width="4" transform="translate(0 3)">{letters}</g>
    <g fill="url(#lime)">{letters}</g>
  </g>"""


def svg(title, size, body):
    w, h = size
    body = "\n".join(line for line in body.splitlines() if line.strip())
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}">
  <title>{title}</title>
  <defs>
  {STEEL}
  {wear()}
  </defs>
{body}
</svg>
"""


def wordmark():
    return svg("Quake 4 Reborn", (900, 290), """
  <ellipse cx="821" cy="133" rx="80" ry="145" fill="url(#glow)" opacity=".8"/>"""
               + quake() + reborn())


def emblem():
    # The 4 passes through the gap at the foot of the Q.
    return svg("Q4", (214, 214), """
  <ellipse cx="107" cy="107" rx="96" ry="94" fill="url(#glow)"/>
  <g transform="translate(-11 -5) scale(1.1 .93)">""" + ring() + """</g>
  """ + metal(
        "M116 15 L77 101 H94 V77 L120 48 V101 H146 L160 86 L155 124 H120 L117 167 L107 204 L97 167 L94 124 H50 L54 105 L94 22Z",
        "M116 15 L59 109 L54 105 L94 22Z M94 77 L120 48 L99 80 V106 L94 101Z M50 124 L54 105 L59 109 L56 119Z M120 101 H146 L160 86 L148 107 H115Z M94 124 L99 119 L107 204 L97 167Z",
        "M116 15 L77 101 L67 107Z M120 48 V101 L115 107 V61Z M160 86 L155 124 H120 L117 167 L107 204 L111 166 L115 118 H150Z M50 124 L56 118 H99 L94 124Z",
        green=True))


def small_emblem():
    # At 16-24 px, leave a full dark pixel between the 4 and the crescent.
    # Align the crossbar and stem to whole pixels at the smallest size.
    arc = "M6.5 1 C-1 3 -1.3 12 6.6 14 L6.3 11.6 C2 10 2 5 6.5 1Z"
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16" width="16" height="16">
  <title>Q4</title>
  <defs>{STEEL}</defs>
  <ellipse cx="8" cy="7.15" rx="5" ry="6.05" fill="#0b0f05"/>
  <g fill="url(#steel)" stroke="#0b0f05" stroke-width=".65" stroke-linejoin="round">
    <path d="{arc}"/><path d="{arc}" transform="translate(16 0) scale(-1 1)"/>
  </g>
  <path d="M8.9 .6 L4.75 8 H7 V6.25 L9 3 V8 H12 V10 H9 L8 15.5 L7 10 H3 L3.5 7 L6.9 1.6Z"
        fill="url(#lime)" stroke="#0b0f05" stroke-width="1.25" stroke-linejoin="round" paint-order="stroke fill"/>
</svg>
"""
