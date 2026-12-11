"""Export the logo, badge and app icon from tools/logo.py with Inkscape and Pillow.

Usage: python tools/make_icon.py [preview.png]

Only the 256 px icon entry uses PNG. XP expects classic 32-bit DIBs.
The generated transparent PNGs in assets/ go into the Windows resources,
so building the application itself needs neither Python nor Inkscape.
"""
import io
from pathlib import Path
import struct
import subprocess
import sys

from PIL import Image

from docs.svgkit import inkscape
import logo


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "res" / "app.ico"
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]


def export(name, svg, width, folder="assets"):
    build = ROOT / "build"
    build.mkdir(exist_ok=True)
    source = build / (name + ".svg")
    source.write_text(svg, encoding="utf-8")
    dest = ROOT / folder / (name + ".png")
    render = subprocess.run([inkscape(), str(source), "--export-width=" + str(width),
                             "--export-filename=" + str(dest), "--export-background-opacity=0"],
                            capture_output=True)
    if render.returncode:
        sys.exit(render.stderr.decode("utf-8", errors="replace"))
    print("wrote", source, "and", dest)
    return dest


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
    export("logo", logo.wordmark(), 1350)
    with Image.open(export("emblem", logo.emblem(), 512)) as image:
        master = image.convert("RGBA")
    with Image.open(export("emblem-small", logo.small_emblem(), 256, "build")) as image:
        small = image.convert("RGBA")
    blobs = []
    for s in SIZES:
        im = (small if s <= 24 else master).resize((s, s), Image.Resampling.LANCZOS)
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
    print("wrote", OUT, len(out), "bytes")
    if len(sys.argv) > 1:
        master.save(sys.argv[1])
        print("wrote", sys.argv[1])


if __name__ == "__main__":
    main()
