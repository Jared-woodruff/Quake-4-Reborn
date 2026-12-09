"""Read-only access to a Quake 4 install's textures, plus the image programs the
engine runs on them, so remastered files are built the way the game builds its
own. Nothing here writes to the install: paks are only opened for reading.

Image programs follow id Tech 4 (R_HeightmapToNormalMap, R_AddNormalMaps,
R_MakeAlpha); `remaster.py verify` checks them against the files the game ships.
"""

import io
import os
import struct
import subprocess
import tempfile
import zipfile

import numpy as np
from PIL import Image

PROGRAMS = ("downsize", "addnormals", "heightmap", "makealpha")
CUBE_FACES = ("forward", "back", "left", "right", "up", "down")
SOURCE_EXTS = (".tga", ".png", ".jpg")
DDPF_ALPHAPIXELS, DDPF_FOURCC = 0x1, 0x4


class Game:
    """An install's q4base files, in the order the game searches them (a later pak wins)."""

    def __init__(self, root):
        self.root = os.path.abspath(root)
        self.base = os.path.join(self.root, "q4base")
        if not os.path.isdir(self.base):
            raise SystemExit("There is no q4base folder in %s" % self.root)
        regular, addons = [], []
        for name in sorted((f for f in os.listdir(self.base) if f.lower().endswith(".pk4")), key=str.lower):
            with zipfile.ZipFile(os.path.join(self.base, name)) as z:
                entries = [e.filename for e in z.infolist() if not e.is_dir()]
            addon = any(n.lower() == "addon.conf" for n in entries)
            (addons if addon else regular).append((name, entries))
        # add-on paks only load for their own maps, so every regular pak wins over them
        self.paks = []
        self.files = {}
        for i, (name, entries) in enumerate(addons + regular):
            self.paks.append(name)
            for n in entries:
                self.files[n.replace("\\", "/").lower()] = (i, n)
        self._zips = {}
        self._flat = None
        self._dims = {}

    def _zip(self, i):
        z = self._zips.get(i)
        if z is None:
            z = self._zips[i] = zipfile.ZipFile(os.path.join(self.base, self.paks[i]))
        return z

    def read(self, name):
        i, entry = self.files[name]
        return self._zip(i).read(entry)

    def head(self, name, n=128):
        i, entry = self.files[name]
        with self._zip(i).open(entry) as f:
            return f.read(n)

    def source(self, stem):
        """The file the game would build an image path from: an uncompressed one first."""
        for ext in SOURCE_EXTS:
            if stem + ext in self.files:
                return stem + ext
        return stem + ".dds" if stem + ".dds" in self.files else None

    def unflatten(self, flat):
        """The image path whose '/' -> '_' form is `flat` (names inside program images lose their slashes)."""
        if self._flat is None:
            self._flat = {}
            for name in self.files:
                stem, ext = os.path.splitext(name)
                if ext in SOURCE_EXTS or ext == ".dds":
                    self._flat.setdefault(stem.replace("/", "_"), stem)
        return self._flat.get(flat)

    def dims(self, name):
        d = self._dims.get(name)
        if d is None:
            if name.endswith(".tga"):
                d = struct.unpack_from("<HH", self.head(name, 18), 12)
            elif name.endswith(".dds"):
                d = dds_info(self.head(name))[:2]
            else:
                d = Image.open(io.BytesIO(self.read(name))).size
            d = self._dims[name] = (int(d[0]), int(d[1]))
        return d

    def image(self, name):
        return decode(name, self.read(name))


# ------------------------------------------------------------ DDS files

def dds_info(head):
    """(width, height, format, mip count) of a DDS file; format is DXT1/DXT3/DXT5/RXGB or RGBA."""
    if head[:4] != b"DDS ":
        raise ValueError("not a DDS file")
    h, w = struct.unpack_from("<II", head, 12)
    mips = struct.unpack_from("<I", head, 28)[0] or 1
    pf_flags, fourcc, bits = struct.unpack_from("<I4sI", head, 80)
    if pf_flags & DDPF_FOURCC:
        fmt = fourcc.decode("latin-1")
    else:
        fmt = "RGBA" if bits == 32 else "RGB%d" % bits
    return w, h, fmt, mips


def decode(name, data):
    """RGBA uint8 array of an image file. RXGB normal maps come back as plain RGB normals."""
    if name.endswith(".dds") and dds_info(data)[2] == "RXGB":
        d = bytearray(data)
        d[84:88] = b"DXT5"
        a = np.array(Image.open(io.BytesIO(bytes(d))).convert("RGBA"))
        out = a.copy()
        out[..., 0] = a[..., 3]
        out[..., 3] = 255
        return out
    return np.array(Image.open(io.BytesIO(data)).convert("RGBA"))


def has_alpha(rgba):
    return bool(rgba[..., 3].min() < 250)


def write_dds(path, levels, fmt, fast=False, magick="magick"):
    """Write a DDS from a mip chain (RGBA uint8 arrays, biggest first).

    fmt: DXT1, DXT5, RXGB (levels already swizzled: 0, y, z, x) or RGBA (uncompressed).
    Compressed formats go through ImageMagick with our own mips (dds:mipmaps=fromlist);
    the header then gets the flags the game's own files carry."""
    folder = os.path.dirname(path)
    os.makedirs(folder, exist_ok=True)
    part = path + ".part"
    if fmt == "RGBA":
        with open(part, "wb") as f:
            f.write(rgba_header(levels))
            for a in levels:
                f.write(a[..., [2, 1, 0, 3]].tobytes())
    else:
        with tempfile.TemporaryDirectory(prefix="q4r_") as tmp:
            files = []
            for i, a in enumerate(levels):
                f = os.path.join(tmp, "%02d.png" % i)
                Image.fromarray(a[..., :3] if fmt == "DXT1" else a).save(f, compress_level=1)
                files.append(f)
            comp = "dxt1" if fmt == "DXT1" else "dxt5"
            cmd = [magick] + files + ["-define", "dds:compression=" + comp, "-define", "dds:mipmaps=fromlist",
                                      "-define", "dds:cluster-fit=" + ("false" if fast else "true"), "DDS:" + part]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode != 0:
                raise RuntimeError("ImageMagick failed on %s: %s" % (path, r.stderr.strip()[:300]))
        with open(part, "r+b") as f:
            head = bytearray(f.read(128))
            mips = struct.unpack_from("<I", head, 28)[0]
            if mips != len(levels):
                raise RuntimeError("%s has %d mip levels, expected %d" % (path, mips, len(levels)))
            if fmt != "DXT1":
                flags = struct.unpack_from("<I", head, 80)[0]
                struct.pack_into("<I", head, 80, flags | DDPF_ALPHAPIXELS)
            if fmt == "RXGB":
                head[84:88] = b"RXGB"
            f.seek(0)
            f.write(head)
    os.replace(part, path)


def rgba_header(levels):
    """Uncompressed 32-bit DDS header laid out like the game's own."""
    h, w = levels[0].shape[:2]
    head = struct.pack("<4sIIIIIII", b"DDS ", 124, 0x2100F, h, w, w * 4, 0, len(levels))
    head += b"\0" * 44
    head += struct.pack("<IIIIIIII", 32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    head += struct.pack("<IIIII", 0x401008, 0, 0, 0, 0)
    return head


# ------------------------------------------------------------ pixels

def _resize(a, size, method):
    """Colour and alpha resized apart: Pillow premultiplies RGBA, which would darken textures
    that keep something other than coverage in alpha."""
    rgb = Image.fromarray(np.ascontiguousarray(a[..., :3])).resize(size, method)
    alpha = Image.fromarray(np.ascontiguousarray(a[..., 3])).resize(size, method)
    return np.dstack([np.array(rgb), np.array(alpha)])


def resize_rgba(a, size):
    if (a.shape[1], a.shape[0]) == tuple(size):
        return a
    return _resize(a, tuple(size), Image.LANCZOS)


def dropsample(a, size):
    """R_Dropsample: nearest pixel with the engine's integer steps."""
    w, h = size
    ys = (np.arange(h) * a.shape[0]) // h
    xs = (np.arange(w) * a.shape[1]) // w
    return a[ys][:, xs]


def normalize(n):
    length = np.sqrt((n * n).sum(-1, keepdims=True))
    return n / np.maximum(length, 1e-8)


def unit_or_null(n):
    """Unit vectors, except that unused (grey, near-zero) texels stay zero as in the game's files:
    upscaling noise there would otherwise become random directions."""
    n = n.copy()
    n[..., 2] = np.maximum(n[..., 2], 0.0)
    keep = np.sqrt((n * n).sum(-1, keepdims=True)) >= 0.5
    return np.where(keep, normalize(n), 0.0).astype(np.float32)


def to_vectors(rgb):
    return (rgb[..., :3].astype(np.float32) - 128.0) / 127.0


def to_bytes(n):
    """Vectors to bytes the way the engine stores them: (byte)(v * 127 + 128)."""
    return np.clip(n * 127.0 + 128.0, 0, 255).astype(np.uint8)


def resize_normals(n, size, exact=False):
    if (n.shape[1], n.shape[0]) == tuple(size):
        return n
    if exact:
        return dropsample(n, size)
    chans = [np.array(Image.fromarray(np.ascontiguousarray(n[..., c])).resize(tuple(size), Image.LANCZOS))
             for c in range(3)]
    return normalize(np.stack(chans, -1))


def heightmap_normals(rgba, scale):
    """R_HeightmapToNormalMap: grey = (r + g + b) / 3, two three-point gradients, wrapping at the edges."""
    d = ((rgba[..., 0].astype(np.int32) + rgba[..., 1] + rgba[..., 2]) // 3).astype(np.float32)
    s = scale / 256.0
    d2 = np.roll(d, -1, axis=1)
    d3 = np.roll(d, -1, axis=0)
    d4 = np.roll(d3, -1, axis=1)
    one = np.ones_like(d)
    n1 = normalize(np.stack([-(d2 - d) * s, -(d3 - d) * s, one], -1))
    n2 = normalize(np.stack([-(d4 - d3) * s, (d - d3) * s, one], -1))
    return normalize(n1 + n2)


def add_normals(base, add):
    """R_AddNormalMaps: bend `base` by the x/y of `add` (stored as bytes first, as the engine does)."""
    n = base.copy()
    short = (n * n).sum(-1) < 1.0
    n[..., 2] = np.where(short, np.sqrt(np.clip(1.0 - n[..., 0] ** 2 - n[..., 1] ** 2, 0, None)), n[..., 2])
    add = to_vectors(to_bytes(add))
    n[..., 0] += add[..., 0]
    n[..., 1] += add[..., 1]
    return normalize(n)


def make_alpha(rgba):
    """R_MakeAlpha: alpha = (r + g + b) / 3, colour white."""
    out = np.full_like(rgba, 255)
    out[..., 3] = (rgba[..., 0].astype(np.int32) + rgba[..., 1] + rgba[..., 2]) // 3
    return out


ORIENTS = (
    lambda a: a,
    lambda a: np.rot90(a, 1),
    lambda a: np.rot90(a, 2),
    lambda a: np.rot90(a, 3),
    lambda a: a[:, ::-1],
    lambda a: a[::-1],
    lambda a: np.swapaxes(a, 0, 1),
    lambda a: np.rot90(a, 2).swapaxes(0, 1),
)


def orient(a, k):
    return np.ascontiguousarray(ORIENTS[k](a))


def color_mips(a):
    levels = [a]
    while levels[-1].shape[:2] != (1, 1):
        h, w = levels[-1].shape[:2]
        levels.append(_resize(levels[-1], (max(1, w // 2), max(1, h // 2)), Image.BOX))
    return levels


def normal_mips(n):
    """Box-filtered, renormalized mip chain of unit vectors."""
    levels = [n]
    while n.shape[0] > 1 or n.shape[1] > 1:
        h, w = n.shape[:2]
        if h > 1:
            n = (n[0:h - h % 2:2] + n[1::2])[: h // 2] * 0.5
        if w > 1:
            n = (n[:, 0:w - w % 2:2] + n[:, 1::2])[:, : w // 2] * 0.5
        n = normalize(n)
        levels.append(n)
    return levels


def rxgb(n):
    """Unit vectors to the RXGB layout the game stores normal maps in: (0, y, z, x)."""
    b = to_bytes(n)
    out = np.zeros(b.shape[:2] + (4,), np.uint8)
    out[..., 1] = b[..., 1]
    out[..., 2] = b[..., 2]
    out[..., 3] = b[..., 0]
    return out


# ------------------------------------------------------------ what the game loads

def _strip_num(s):
    stem, _, num = s.rpartition("_")
    return (stem, int(num)) if stem and num.isdigit() else (None, None)


def _image(game, stem):
    src = game.source(stem)
    return {"op": "image", "src": src, "size": list(game.dims(src))} if src else None


def _program(game, chain, rest):
    f = chain[0]
    inner = (lambda r: _program(game, chain[1:], r)) if len(chain) > 1 else (lambda r: _image(game, r))
    if f in ("downsize", "heightmap"):
        stem, n = _strip_num(rest)
        sub = inner(stem) if stem else None
        if not sub:
            return None
        return {"op": f, ("n" if f == "downsize" else "scale"): n, "of": sub}
    if f == "makealpha":
        sub = inner(rest)
        return {"op": "makealpha", "of": sub} if sub else None
    if f == "addnormals":
        a, sep, b = rest.partition("_heightmap__")
        bflat, n = _strip_num(b) if sep else (None, None)
        if not bflat:
            return None
        stem = game.unflatten(bflat)
        first, height = inner(a), (_image(game, stem) if stem else None)
        if not first or not height:
            return None
        return {"op": "addnormals", "a": first, "b": {"op": "heightmap", "scale": n, "of": height}}
    return None


def recipe(game, target):
    """How the game builds a precompressed file it ships, from the file's name.

    progimg/<program>/.../<args>.dds names come from the material's image program, e.g.
    downsize(addnormals(a_local, heightmap(a_h, 2)), 1) ->
    progimg/downsize/addnormals/a_local_heightmap__a_h_2_1.dds (inner paths lose their '/').
    Other .dds files are the image of the same path. Returns None when no source is found."""
    stem = target[:-4]
    if not stem.startswith("progimg/"):
        return _image(game, stem)   # the .tga of the same name, or the .dds itself when there is none
    rest = stem[len("progimg/"):]
    chain = []
    while True:
        head, _, tail = rest.partition("/")
        if head in PROGRAMS and tail:
            chain.append(head)
            rest = tail
        else:
            break
    if not chain:   # a cube map face: progimg/<path>_<face>
        base, _, face = rest.rpartition("_")
        node = _image(game, rest) if face in CUBE_FACES else None
        if node:
            node["cube"] = True
        return node
    return _program(game, chain, rest)


def subject(target):
    """The image path a target is about, without progimg/<programs>/ in front."""
    stem = target[:-4]
    if stem.startswith("progimg/"):
        stem = stem[len("progimg/"):]
        while True:
            head, _, tail = stem.partition("/")
            if head in PROGRAMS and tail:
                stem = tail
            else:
                break
    return stem


def natural_size(node):
    """Size of a recipe's result at the source's resolution, ignoring downsize()."""
    if node["op"] == "image":
        return tuple(node["size"])
    if node["op"] == "addnormals":
        return natural_size(node["a"])
    return natural_size(node["of"])


def walk_images(node, role="color"):
    """(image node, role) pairs: role is color, normal or height."""
    op = node["op"]
    if op == "image":
        yield node, role
    elif op == "addnormals":
        yield from walk_images(node["a"], "normal")
        yield from walk_images(node["b"], role)
    elif op == "heightmap":
        yield from walk_images(node["of"], "height")
    else:
        yield from walk_images(node["of"], role)


def evaluate(node, size, load, exact=False):
    """Run a recipe at `size` (w, h). `load(image node)` gives the pixels of a source.

    Returns ("color", HxWx4 uint8) or ("normal", HxWx3 float unit vectors). exact=True
    resamples normals the way the engine does (nearest pixel), for checking against
    the game's own files."""
    op = node["op"]
    if op == "image":
        a = load(node)
        if node.get("orient"):
            a = orient(a, node["orient"])
        return "color", resize_rgba(a, size)
    if op == "downsize":
        return evaluate(node["of"], size, load, exact)
    if op == "makealpha":
        _, a = evaluate(node["of"], size, load, exact)
        return "color", make_alpha(a)
    if op == "heightmap":
        h = load(node["of"])
        scale = node["scale"] * h.shape[1] / node["of"]["size"][0]   # same slope at any resolution
        return "normal", resize_normals(heightmap_normals(h, scale), size, exact)
    if op == "addnormals":
        _, a = evaluate(node["a"], size, load, exact)
        _, b = evaluate(node["b"], size, load, exact)
        return "normal", add_normals(to_vectors(a), b)
    raise ValueError("unknown image program %r" % op)
