"""Generate res/app.ico - the Quake 4 Reborn emblem, the Plate (original artwork).

The design is in tools/logo.py; src/app/emblem.cpp draws the same plate in the launcher, so keep
them in step. What shows depends on the plate's size in pixels (logo.detail()): small plates get
a bigger 4, a one-pixel rim and no grid or edge glow.

ICO entries up to 128 px are stored as classic 32-bit DIBs (Windows XP cannot decode
PNG-compressed icon entries); only the 256 px entry is PNG, which Vista+ uses and XP ignores.

Usage: python tools/make_icon.py [preview.png]
       (the optional preview is a 256 px PNG for checking the design; keep it out of the repo)
"""
import io
import math
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import logo  # noqa: E402

OUT = os.path.join(HERE, "..", "res", "app.ico")
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]


def spec(size):
    """The margin, in whole pixels so the plate's edges stay sharp (the launcher snaps it the same
    way), and what shows on the plate that leaves (logo.detail()). From 64 px the margin leaves
    room for the edge's glow."""
    pad = 0 if size <= 24 else 1 if size < 64 else round(size * 0.04)
    cap, top, full, grid = logo.detail(size - 2 * pad)
    return dict(pad=pad, cap=cap, top=top, full=full, grid=grid)


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def falloff(n=256):
    """An n x n mask fading linearly from 255 at the centre to 0 at n / 2 pixels away."""
    h = n / 2
    im = Image.new("L", (n, n))
    im.putdata([max(0, round(255 * (1 - math.hypot(x + 0.5 - h, y + 0.5 - h) / h)))
                for y in range(n) for x in range(n)])
    return im


class Plate:
    def __init__(self, size):
        self.size = size
        self.sp = spec(size)
        self.ss = 8 if size <= 64 else 4
        self.S = size * self.ss
        self.u = (size - 2 * self.sp["pad"]) * self.ss / 100.0     # pixels per design unit
        self.o = self.sp["pad"] * self.ss
        # ImageDraw fills every pixel a shape touches, which makes a shape about a pixel too wide;
        # straight-sided outlines are drawn half a pixel in, so they cover what they really cover
        self.h = 0.5 / self.u
        self.img = Image.new("RGBA", (self.S, self.S), (0, 0, 0, 0))

    def pts(self, poly):
        return [(self.o + x * self.u, self.o + y * self.u) for x, y in poly]

    def mask(self, outer, inner=None):
        m = Image.new("L", (self.S, self.S), 0)
        d = ImageDraw.Draw(m)
        d.polygon(self.pts(outer), fill=255)
        if inner:
            d.polygon(self.pts(inner), fill=0)
        return m

    def plate(self, d=0.0):
        """The plate's outline moved in by d units, for a mask."""
        return logo.plate(d + self.h)

    def ring(self, d0, d1):
        """A mask of the band between the outline moved in by d0 and by d1."""
        return self.mask(self.plate(d0), self.plate(d1))

    def box(self, x0, y0, x1, y1):
        """A rectangle's corners, for a mask."""
        h = self.h
        return [(x0 + h, y0 + h), (x1 - h, y0 + h), (x1 - h, y1 - h), (x0 + h, y1 - h)]

    def put(self, colour, mask, alpha=1.0):
        """Composite a flat colour, or a vertical gradient (stops, y0, y1 in units), through a mask."""
        if alpha < 1:
            mask = mask.point(lambda v: int(v * alpha + 0.5))
        if isinstance(colour, str):
            layer = Image.new("RGBA", (self.S, self.S), rgb(colour) + (255,))
        else:
            stops, y0, y1 = colour
            col = Image.new("RGBA", (1, self.S))
            for y in range(self.S):
                t = min(1.0, max(0.0, ((y + 0.5 - self.o) / self.u - y0) / (y1 - y0)))
                for (c0, p0), (c1, p1) in zip(stops, stops[1:]):
                    if t <= p1:
                        f = (t - p0) / (p1 - p0)
                        a, b = rgb(c0), rgb(c1)
                        col.putpixel((0, y), tuple(int(a[i] + (b[i] - a[i]) * f + 0.5) for i in range(3)) + (255,))
                        break
            layer = col.resize((self.S, self.S), Image.Resampling.NEAREST)
        layer.putalpha(mask)
        self.img = Image.alpha_composite(self.img, layer)

    def blur(self, mask, sigma):
        return mask.filter(ImageFilter.GaussianBlur(sigma * self.u))

    def draw(self):
        sp, u = self.sp, self.u
        plate = self.mask(self.plate())
        self.put((logo.PLATE_STOPS, 0, 100), plate)
        # olive light behind the 4, fading out r units away, clipped to the plate
        col, a, (cx, cy), r = logo.BAND
        d = max(2, round(2 * r * u))
        rad = falloff().resize((d, d), Image.Resampling.BILINEAR)
        band = Image.new("L", (self.S, self.S), 0)
        band.paste(rad, (round(self.o + cx * u - d / 2), round(self.o + cy * u - d / 2)))
        band = Image.composite(band, Image.new("L", (self.S, self.S), 0), plate)
        self.put(col, band, a)
        if sp["grid"]:
            col, a, _, arm, w = logo.GRID
            g = Image.new("L", (self.S, self.S), 0)
            gd = ImageDraw.Draw(g)
            for x, y in logo.grid_crosses():
                gd.polygon(self.pts(self.box(x - arm, y - w / 2, x + arm, y + w / 2)), fill=255)
                gd.polygon(self.pts(self.box(x - w / 2, y - arm, x + w / 2, y + arm)), fill=255)
            self.put(col, g, a)
        outer, inner = logo.shade_ring()
        self.put("#000000", self.mask(outer, inner), logo.SHADE[0])
        px1 = self.ss / u                 # one output pixel in units
        if sp["full"]:
            col, w = logo.EDGE
            w = max(w, 1.5 * px1)
            self.put(col, self.ring(-w / 2, w / 2))
            col, a, w, sigma = logo.HALO
            self.put(col, self.blur(self.ring(-w / 2, w / 2), sigma), a)
            col, w = logo.RIM
            w = max(w, px1)
            self.put(col, self.ring(-w / 2, w / 2))
            col, a, w, x0, x1, y = logo.HILITE
            self.put(col, self.mask(self.box(x0, y - w / 2, x1, y + w / 2)), a)
        else:
            # one bright pixel of rim just inside the edge, the plate's own edge dark under it
            self.put(logo.RIM[0], self.ring(0, px1), 0.9)
        # the 4: glow, then each piece with its own gradient
        x0, top, k = logo.four_placement(sp["cap"], sp["top"])
        shapes, _ = logo.pieces("4", x0, top, k)
        union = Image.new("L", (self.S, self.S), 0)
        ud = ImageDraw.Draw(union)
        for conts in shapes:
            ud.polygon(self.pts(conts[0]), fill=255)
        col, a, sigma = logo.GLOW
        self.put(col, self.blur(union, sigma * (1.0 if sp["full"] else 0.6)), a * (1.0 if sp["full"] else 0.7))
        for conts in shapes:
            ys = [p[1] for p in conts[0]]
            self.put((logo.WARM_STOPS, min(ys), max(ys)), self.mask(conts[0]))
        # each pixel the average of what covers it, as the launcher's canvas draws
        return self.img.resize((self.size, self.size), Image.Resampling.BOX)


def render(size):
    return Plate(size).draw()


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
    blobs = []
    for s in SIZES:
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
