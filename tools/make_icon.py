"""Generate res/app.ico - the Quake 4 Reborn emblem (original artwork).

The emblem is an octagonal olive-drab plate with an orange rim and an angular
"4". The same polygons are drawn at runtime by src/app/emblem.cpp, so keep the
two in sync if the design changes.

ICO entries up to 128 px are stored as classic 32-bit DIBs (Windows XP cannot
decode PNG-compressed icon entries); only the 256 px entry is PNG, which
Vista+ uses and XP ignores.

Usage: python tools/make_icon.py [preview.png]
       (the optional preview is a 256 px PNG for checking the design; keep it
       out of the repo)
"""
import io
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "res", "app.ico")

# Design space is 100 x 100.
OCTAGON = [(14, 0), (86, 0), (100, 14), (100, 86), (86, 100), (14, 100), (0, 86), (0, 14)]
FOUR = [
    [(52, 17), (68, 17), (37, 57), (21, 57)],     # diagonal
    [(55, 17), (70, 17), (70, 84), (55, 84)],     # stem
    [(21, 57), (81, 57), (81, 69), (21, 69)],     # crossbar
]


def inset(poly, d):
    cx, cy = 50.0, 50.0
    out = []
    for x, y in poly:
        vx, vy = x - cx, y - cy
        ln = (vx * vx + vy * vy) ** 0.5 or 1.0
        # octagon vertices: move toward centre so edges move by ~d
        out.append((x - vx / ln * d * 1.08, y - vy / ln * d * 1.08))
    return out


def render(size):
    ss = 8 if size <= 64 else 4
    S = size * ss
    k = S / 100.0
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    sc = lambda poly: [(x * k, y * k) for x, y in poly]
    # rim
    d.polygon(sc(OCTAGON), fill=(255, 138, 30, 255))
    # plate with vertical gradient
    plate = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    pd = ImageDraw.Draw(plate)
    pd.polygon(sc(inset(OCTAGON, 5.5)), fill=(255, 255, 255, 255))
    grad = Image.new("RGBA", (S, S))
    gp = grad.load()
    for yy in range(S):
        t = yy / (S - 1)
        r = int(46 * (1 - t) + 13 * t)
        g = int(52 * (1 - t) + 15 * t)
        b = int(28 * (1 - t) + 8 * t)
        for xx in range(S):
            gp[xx, yy] = (r, g, b, 255)
    img.paste(grad, (0, 0), plate)
    # glow behind the 4
    glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    for p in FOUR:
        gd.polygon(sc(p), fill=(255, 120, 20, 200))
    glow = glow.filter(ImageFilter.GaussianBlur(radius=S * 0.05))
    img = Image.alpha_composite(img, glow)
    d = ImageDraw.Draw(img)
    for p in FOUR:
        d.polygon(sc(p), fill=(255, 170, 60, 255))
    return img.resize((size, size), Image.Resampling.LANCZOS)


def dib_entry(im):
    w, h = im.size
    px = im.load()
    rows = []
    for y in range(h - 1, -1, -1):          # bottom-up
        row = bytearray()
        for x in range(w):
            r, g, b, a = px[x, y]
            row += bytes((b, g, r, a))
        rows.append(bytes(row))
    xor = b"".join(rows)
    mask_stride = ((w + 31) // 32) * 4
    and_mask = b"\x00" * (mask_stride * h)  # alpha channel is authoritative
    header = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, len(xor) + len(and_mask), 0, 0, 0, 0)
    return header + xor + and_mask


def main():
    sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    blobs = []
    for s in sizes:
        im = render(s)
        if s >= 256:
            buf = io.BytesIO()
            im.save(buf, format="PNG", optimize=True)
            blobs.append((s, buf.getvalue()))
        else:
            blobs.append((s, dib_entry(im)))
    out = bytearray(struct.pack("<HHH", 0, 1, len(blobs)))
    offset = 6 + 16 * len(blobs)
    for s, data in blobs:
        out += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for _, data in blobs:
        out += data
    with open(OUT, "wb") as f:
        f.write(out)
    print("wrote", os.path.normpath(OUT), len(out), "bytes")
    if len(sys.argv) > 1:
        render(256).save(sys.argv[1])
        print("wrote", sys.argv[1])


if __name__ == "__main__":
    main()
