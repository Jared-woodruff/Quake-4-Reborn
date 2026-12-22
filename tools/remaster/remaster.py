"""Remaster Quake 4's textures with Real-ESRGAN and package them as a launcher pack.

It reads the game's paks (never writes to the install) and rebuilds every
precompressed texture the game ships, at a higher resolution and in the format
the game used. The results are zipped into a .pk4 for the launcher's Mods page.
See README.md in this folder.

  remaster.py scan    --game DIR --work DIR [--include GLOB ...] [--scale 2] [--max 2048]
  remaster.py verify  --work DIR            check the image programs against the game's files
  remaster.py upscale --work DIR --esrgan EXE
  remaster.py build   --work DIR            write the DDS files
  remaster.py compare --work DIR            before/after sheets for review
  remaster.py pack    --work DIR --out FILE.pk4 --name NAME
  remaster.py all     (scan, upscale, build, pack with the options above)
"""

import argparse
import fnmatch
import json
import os
import random
import shutil
import subprocess
import sys
import time
import zipfile
from concurrent.futures import ProcessPoolExecutor, as_completed

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import q4assets as qa  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# gfx/lights/: the game keeps light images uncompressed and builds the first ones from the
# .tga whatever a pack holds (see quake4-notes.md); soft light shapes gain little.
# fonts/: glyph pages pair with metrics files; leave them alone.
# The menus draw scroll bars and slider thumbs as big as their images: enlarged ones would
# be 2x or 4x too big. The launcher leaves out the same (q4remaster.cpp).
DEFAULT_EXCLUDE = ["gfx/lights/*", "fonts/*", "gfx/guis/scrollbarv", "gfx/guis/scrollbarh",
                   "gfx/guis/scrollbar_thumb", "gfx/guis/mainmenu/slider_bar"]
BYTES_PER_PIXEL = {"DXT1": 0.5, "DXT5": 1.0, "RXGB": 1.0, "RGBA": 4.0}
PACK_LIMIT = 1900 << 20    # the launcher refuses packs of 2 GB or more


# ------------------------------------------------------------ helpers

def inside(path, folder):
    path, folder = os.path.normcase(os.path.abspath(path)), os.path.normcase(os.path.abspath(folder))
    return path == folder or path.startswith(folder.rstrip("\\/") + os.sep)


def guard(game_root, *paths):
    for p in paths:
        if p and inside(p, game_root):
            raise SystemExit("%s is inside the Quake 4 install. Use a folder outside it." % p)
        if p and inside(p, REPO):
            raise SystemExit("%s is inside the repository. Remastered game art must stay out of it." % p)


def doc_path(work):
    return os.path.join(work, "jobs.json")


def load_doc(work):
    try:
        with open(doc_path(work), encoding="utf-8") as f:
            return json.load(f)
    except FileNotFoundError:
        raise SystemExit("No jobs.json in %s: run scan first." % work)


def factor(w, h, scale, cap):
    """Power-of-two upscale factor, at most `scale`, keeping the larger side within `cap`."""
    f = 1
    while f * 2 <= scale and max(w, h) * f * 2 <= cap:
        f *= 2
    return f


def dds_bytes(w, h, fmt):
    total = 0
    while True:
        bw, bh = (max(1, (w + 3) // 4) * 4, max(1, (h + 3) // 4) * 4) if fmt != "RGBA" else (w, h)
        total += bw * bh * BYTES_PER_PIXEL[fmt]
        if w == 1 and h == 1:
            return int(total)
        w, h = max(1, w // 2), max(1, h // 2)


def mb(n):
    return "%.1f MB" % (n / 1048576.0)


def matches(job_subject, target, patterns):
    return any(fnmatch.fnmatchcase(job_subject, p) or fnmatch.fnmatchcase(target, p) for p in patterns)


def hd_path(work, node):
    return os.path.join(work, "hd", node["role"], node["src"] + ".png")


def find_orient(game, node, target):
    """Cube faces are stored rotated or flipped: find how, by comparing the source with the game's file."""
    ref = qa.decode(target, game.read(target))[..., :3].astype(np.int16)
    src = qa.resize_rgba(game.image(node["src"]), (ref.shape[1], ref.shape[0]))
    errs = []
    for k in range(8):
        o = qa.orient(src, k)
        errs.append(np.abs(o[..., :3].astype(np.int16) - ref).mean() if o.shape[:2] == ref.shape[:2] else 1e9)
    k = int(np.argmin(errs))
    return k, float(errs[k])


# ------------------------------------------------------------ scan

def cmd_scan(a):
    game = qa.Game(a.game)
    guard(game.root, a.work)
    if os.path.exists(doc_path(a.work)):
        # hd/ and out/ are reused by file name, so they must have been made at the same sizes
        prev = load_doc(a.work)
        made = [d for d in ("hd", "out") if os.path.isdir(os.path.join(a.work, d)) and os.listdir(os.path.join(a.work, d))]
        if made and (prev.get("scale"), prev.get("max")) != (a.scale, a.max):
            raise SystemExit("%s holds images made with --scale %s --max %s. Use a new working folder, or delete its %s "
                             "folder%s first." % (a.work, prev.get("scale"), prev.get("max"), " and ".join(made),
                                                  "s" if len(made) > 1 else ""))
    include =[p.lower() for p in (a.include or ["*"])]
    exclude = [p.lower() for p in DEFAULT_EXCLUDE + (a.exclude or [])]
    jobs, sources, fallback = [], {}, []
    game_total = out_total = 0
    for target in sorted(n for n in game.files if n.endswith(".dds")):
        subj = qa.subject(target)
        if not matches(subj, target, include) or matches(subj, target, exclude):
            continue
        w, h, fmt, _ = qa.dds_info(game.head(target))
        node = qa.recipe(game, target)
        if node and node.get("cube"):
            k, err = find_orient(game, node, target)
            if err > 12:
                node = None
            elif k:
                node["orient"] = k
        if node is None:   # rebuild from the game's own compressed file
            node = {"op": "image", "src": target, "size": [w, h]}
            fallback.append(target)
        for img, role in qa.walk_images(node):
            img["role"] = "normal" if (role == "color" and fmt == "RXGB") else role
            sw, sh = img["size"]
            sf = factor(sw, sh, a.scale, a.max)
            sources["%s|%s" % (img["role"], img["src"])] = {
                "src": img["src"], "role": img["role"], "size": [sw, sh], "hd": [sw * sf, sh * sf]}
        nw, nh = qa.natural_size(node)
        f = factor(nw, nh, a.scale, a.max)
        out = "RXGB" if fmt == "RXGB" else "RGBA" if fmt.startswith("RGB") else "DXT5" if fmt in ("DXT3", "DXT5") else "DXT1"
        jobs.append({"target": target, "fmt": out, "game_fmt": fmt, "game_size": [w, h],
                     "size": [nw * f, nh * f], "recipe": node})
        game_total += dds_bytes(w, h, out)
        out_total += dds_bytes(nw * f, nh * f, out)
    os.makedirs(a.work, exist_ok=True)
    doc = {"game": game.root, "scale": a.scale, "max": a.max, "include": include, "exclude": exclude,
           "jobs": jobs, "sources": sources}
    with open(doc_path(a.work), "w", encoding="utf-8") as f:
        json.dump(doc, f, indent=1)
    kinds = {}
    for j in jobs:
        kinds[j["recipe"]["op"]] = kinds.get(j["recipe"]["op"], 0) + 1
    up = [s for s in sources.values() if s["hd"] != s["size"]]
    print("%d textures to rebuild (%s)" % (len(jobs), ", ".join("%d %s" % (n, k) for k, n in sorted(kinds.items()))))
    print("%d source images, %d to upscale (%.0f megapixels in)" % (
        len(sources), len(up), sum(s["size"][0] * s["size"][1] for s in up) / 1e6))
    print("texture memory for these: %s in the game, about %s remastered" % (mb(game_total), mb(out_total)))
    if fallback:
        print("%d have no uncompressed source and are rebuilt from the game's DDS, e.g. %s" % (
            len(fallback), ", ".join(fallback[:3])))
    print("wrote", doc_path(a.work))


# ------------------------------------------------------------ verify

def cmd_verify(a):
    """Rebuild a sample at the game's own resolution and compare with the files the game ships."""
    doc = load_doc(a.work)
    game = qa.Game(doc["game"])
    progs = [j for j in doc["jobs"] if j["recipe"]["op"] != "image" or j["recipe"].get("orient")]
    plain = [j for j in doc["jobs"] if j["recipe"]["op"] == "image" and j["recipe"]["src"] != j["target"]]
    rnd = random.Random(a.seed)
    rnd.shuffle(progs)
    rnd.shuffle(plain)
    pick = progs[: a.sample] + plain[: max(4, a.sample // 4)]
    bad = 0
    for j in pick:
        node = j["recipe"]
        nat = qa.natural_size(node)
        kind, out = qa.evaluate(node, nat, lambda n: game.image(n["src"]), exact=True)
        ref = qa.decode(j["target"], game.read(j["target"]))
        gw, gh = j["game_size"]
        if j["fmt"] == "RXGB":
            mine = out if kind == "normal" else qa.unit_or_null(qa.to_vectors(out))
            while mine.shape[1] > gw:
                mine = qa.normal_mips(mine)[1]
            theirs = qa.unit_or_null(qa.to_vectors(ref))
            used = ((mine * mine).sum(-1) > 0.25) & ((theirs * theirs).sum(-1) > 0.25)   # skip unused texels
            ang = np.degrees(np.arccos(np.clip((mine * theirs).sum(-1), -1, 1)))[used]
            if not ang.size:
                ang = np.zeros(1)
            # block compression alone costs 1-3 degrees, up to 6 on small grainy textures
            score, ok = "normals off by %.2f deg on average (95%%: %.1f)" % (ang.mean(), np.percentile(ang, 95)), ang.mean() < 8
        else:
            mine = out if (out.shape[1], out.shape[0]) == (gw, gh) else np.array(Image.fromarray(out).resize((gw, gh), Image.BOX))
            err = np.abs(mine.astype(np.int16) - ref.astype(np.int16))
            score, ok = "colour off by %.2f, alpha by %.2f (of 255)" % (err[..., :3].mean(), err[..., 3].mean()), err[..., :3].mean() < 6
        bad += not ok
        print("%-5s %-80s %s" % ("ok" if ok else "CHECK", j["target"][-80:], score))
    print("%d of %d match the game's own files" % (len(pick) - bad, len(pick)))
    return 1 if bad else 0


# ------------------------------------------------------------ upscale

def find_esrgan(arg):
    exe = arg or os.environ.get("REALESRGAN_EXE") or shutil.which("realesrgan-ncnn-vulkan")
    if not exe or not os.path.isfile(exe):
        raise SystemExit("Real-ESRGAN (realesrgan-ncnn-vulkan) not found: pass --esrgan or set REALESRGAN_EXE.")
    return exe


def prepare(game, s, method):
    """Pixels of a source for its role: RGB to upscale, plus alpha when it has one."""
    a = game.image(s["src"])
    if s["role"] == "height":
        g = ((a[..., 0].astype(np.int32) + a[..., 1] + a[..., 2]) // 3).astype(np.uint8)
        return np.stack([g, g, g], -1), None
    alpha = a[..., 3] if s["role"] == "color" and qa.has_alpha(a) else None
    return a[..., :3], alpha


def finish(work, s, rgb, alpha):
    w, h = s["hd"]
    rgb = np.array(Image.fromarray(rgb).resize((w, h), Image.LANCZOS)) if rgb.shape[:2] != (h, w) else rgb
    if alpha is None:
        alpha = np.full((h, w), 255, np.uint8)
    elif alpha.shape != (h, w):
        alpha = np.array(Image.fromarray(alpha).resize((w, h), Image.LANCZOS))
    out = hd_path(work, s)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    Image.fromarray(np.dstack([rgb, alpha])).save(out + ".part.png", compress_level=1)
    os.replace(out + ".part.png", out)


def cmd_upscale(a):
    doc = load_doc(a.work)
    game = qa.Game(doc["game"])
    guard(game.root, a.work)
    todo = [s for s in doc["sources"].values() if not os.path.exists(hd_path(a.work, s))]
    todo.sort(key=lambda s: s["size"][0] * s["size"][1])
    methods = {"color": "esrgan", "normal": a.normals, "height": a.heights}
    ai = [s for s in todo if s["hd"] != s["size"] and methods[s["role"]] == "esrgan" and min(s["size"]) >= 16]
    plain = [s for s in todo if s not in ai]
    for s in plain:   # same size, tiny, or Lanczos by choice
        rgb, alpha = prepare(game, s, "lanczos")
        finish(a.work, s, rgb, alpha)
    if plain:
        print("%d sources copied or resized without the AI model" % len(plain))
    if not ai:
        return
    exe = find_esrgan(a.esrgan)
    models = os.path.join(os.path.dirname(exe), "models")
    tmp_in, tmp_out = os.path.join(a.work, "tmp", "in"), os.path.join(a.work, "tmp", "out")
    batches, cur, px = [], [], 0
    for s in ai:   # keep each batch's 4x output to a few hundred MB on disk
        cur.append(s)
        px += s["size"][0] * s["size"][1]
        if px >= a.batch_mp * 1e6:
            batches.append(cur)
            cur, px = [], 0
    if cur:
        batches.append(cur)
    start = time.time()
    for bi, batch in enumerate(batches, 1):
        for d in (tmp_in, tmp_out):
            shutil.rmtree(d, ignore_errors=True)
            os.makedirs(d)
        plan = []
        for k, s in enumerate(batch):
            rgb, alpha = prepare(game, s, "esrgan")
            h, w = rgb.shape[:2]
            pad = min(16, max(1, min(h, w) // 2))
            mode = "wrap" if s["src"].startswith("textures/") else "reflect"
            Image.fromarray(np.pad(rgb, ((pad, pad), (pad, pad), (0, 0)), mode)).save(os.path.join(tmp_in, "%d_c.png" % k), compress_level=1)
            if alpha is not None:
                g = np.pad(alpha, ((pad, pad), (pad, pad)), mode)
                Image.fromarray(np.stack([g, g, g], -1)).save(os.path.join(tmp_in, "%d_a.png" % k), compress_level=1)
            plan.append((k, s, pad, w, h, alpha is not None))
        cmd = [exe, "-i", tmp_in, "-o", tmp_out, "-n", a.model, "-s", "4", "-m", models, "-f", "png"]
        if a.gpu is not None:
            cmd += ["-g", str(a.gpu)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            raise SystemExit("Real-ESRGAN failed: %s" % (r.stderr.strip()[-400:] or r.returncode))
        for k, s, pad, w, h, has_a in plan:
            def crop(name):
                im = np.array(Image.open(os.path.join(tmp_out, name)).convert("RGB"))
                return im[4 * pad: 4 * pad + 4 * h, 4 * pad: 4 * pad + 4 * w]
            rgb = crop("%d_c.png" % k)
            alpha = crop("%d_a.png" % k)[..., 0] if has_a else None
            finish(a.work, s, rgb, alpha)
        print("batch %d/%d: %d images, %.0fs so far" % (bi, len(batches), len(batch), time.time() - start), flush=True)
    shutil.rmtree(os.path.join(a.work, "tmp"), ignore_errors=True)


# ------------------------------------------------------------ build

def build_one(job, work, fast):
    out = os.path.join(work, "out", job["target"])
    if os.path.exists(out):
        return job["target"], os.path.getsize(out), "kept"
    kind, img = qa.evaluate(job["recipe"], job["size"], lambda n: np.array(Image.open(hd_path(work, n)).convert("RGBA")))
    fmt = job["fmt"]
    if fmt == "RXGB":
        n = img if kind == "normal" else qa.unit_or_null(qa.to_vectors(img))
        levels = [qa.rxgb(m) for m in qa.normal_mips(n)]
    else:
        if kind == "normal":
            img = np.dstack([qa.to_bytes(img), np.full(img.shape[:2], 255, np.uint8)])
        if fmt == "DXT1" and qa.has_alpha(img):
            fmt = "DXT5"
        levels = qa.color_mips(img)
    qa.write_dds(out, levels, fmt, fast)
    return job["target"], os.path.getsize(out), fmt


def cmd_build(a):
    doc = load_doc(a.work)
    guard(doc["game"], a.work)
    missing = [s["src"] for s in doc["sources"].values() if not os.path.exists(hd_path(a.work, s))]
    if missing:
        raise SystemExit("%d sources are not upscaled yet (e.g. %s): run upscale first." % (len(missing), missing[0]))
    jobs = sorted(doc["jobs"], key=lambda j: -j["size"][0] * j["size"][1])
    os.environ["MAGICK_THREAD_LIMIT"] = "1"
    workers = min(61, a.jobs or max(1, (os.cpu_count() or 2) - 1))     # Windows waits for 61 at most
    start, done, total, errors = time.time(), 0, 0, []
    with ProcessPoolExecutor(workers) as pool:
        futs = {pool.submit(build_one, j, a.work, a.fast): j["target"] for j in jobs}
        for fut in as_completed(futs):
            try:
                _, size, _ = fut.result()
                total += size
            except Exception as e:   # keep going; report at the end
                errors.append("%s: %s" % (futs[fut], e))
            done += 1
            if done % 100 == 0 or done == len(jobs):
                print("%d/%d textures, %s, %.0fs" % (done, len(jobs), mb(total), time.time() - start), flush=True)
    for e in errors:
        print("FAILED", e)
    return 1 if errors else 0


# ------------------------------------------------------------ compare

def cmd_compare(a):
    doc = load_doc(a.work)
    game = qa.Game(doc["game"])
    jobs = [j for j in doc["jobs"] if os.path.exists(os.path.join(a.work, "out", j["target"]))]
    if a.match:
        jobs = [j for j in jobs if matches(qa.subject(j["target"]), j["target"], [a.match.lower()])]
    random.Random(a.seed).shuffle(jobs)
    jobs = jobs[: a.sample]
    tile = a.tile
    out_dir = os.path.join(a.work, "compare")
    os.makedirs(out_dir, exist_ok=True)
    rows = []
    for j in jobs:
        new = qa.decode(j["target"], open(os.path.join(a.work, "out", j["target"]), "rb").read())
        old = qa.decode(j["target"], game.read(j["target"]))
        h, w = new.shape[:2]
        old = qa.resize_rgba(old, (w, h))
        c = min(tile, w, h)
        x, y = (w - c) // 2, (h - c) // 2
        pair = [np.array(Image.fromarray(im[y:y + c, x:x + c]).convert("RGB").resize((tile, tile), Image.NEAREST)) for im in (old, new)]
        label = "%s  %dx%d -> %dx%d %s (centre %d px, shown at %d%%)" % (
            j["target"], j["game_size"][0], j["game_size"][1], w, h, j["fmt"], c, 100 * tile // c)
        rows.append((label, pair))
    per = 4
    for i in range(0, len(rows), per):
        chunk = rows[i:i + per]
        sheet = Image.new("RGB", (tile * 2 + 12, len(chunk) * (tile + 26)), (32, 34, 38))
        d = ImageDraw.Draw(sheet)
        for r, (label, pair) in enumerate(chunk):
            y = r * (tile + 26)
            d.text((4, y + 6), label[-150:], fill=(230, 230, 230))
            sheet.paste(Image.fromarray(pair[0]), (0, y + 22))
            sheet.paste(Image.fromarray(pair[1]), (tile + 12, y + 22))
        path = os.path.join(out_dir, "compare_%02d.png" % (i // per + 1))
        sheet.save(path)
        print("wrote", path)


# ------------------------------------------------------------ pack

def cmd_pack(a):
    doc = load_doc(a.work)
    guard(doc["game"], a.work, a.out)
    root = os.path.join(a.work, "out")
    files = []
    for j in doc["jobs"]:
        p = os.path.join(root, j["target"])
        if os.path.exists(p):
            files.append((j["target"], os.path.getsize(p)))
    if not files:
        raise SystemExit("Nothing built yet: run build first.")
    parts, cur, size = [], [], 0
    for name, n in sorted(files):
        if cur and size + n > PACK_LIMIT:
            parts.append(cur)
            cur, size = [], 0
        cur.append(name)
        size += n
    parts.append(cur)
    when = time.localtime()[:6]   # newer than the game's .tga files, or the game ignores the .dds
    stem, ext = os.path.splitext(a.out)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    for k, names in enumerate(parts, 1):
        path = a.out if len(parts) == 1 else "%s_%d%s" % (stem, k, ext or ".pk4")
        title = a.name if len(parts) == 1 else "%s (%d of %d)" % (a.name, k, len(parts))
        ini = "[pack]\nname=%s\nversion=%s\nauthor=%s\ndescription=%s\n" % (
            title, a.version, a.author, a.description or "Textures rebuilt at %dx with Real-ESRGAN." % doc["scale"])
        with zipfile.ZipFile(path + ".part", "w", zipfile.ZIP_DEFLATED) as z:
            for name in names:
                with open(os.path.join(root, name), "rb") as f:
                    z.writestr(zipfile.ZipInfo(name, when), f.read(), zipfile.ZIP_DEFLATED)
            z.writestr(zipfile.ZipInfo("q4reborn/pack.ini", when), ini, zipfile.ZIP_DEFLATED)
        os.replace(path + ".part", path)
        print("wrote %s (%d files, %s)" % (path, len(names), mb(os.path.getsize(path))))


# ------------------------------------------------------------ command line

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    def add(name, fn, **kw):
        p = sub.add_parser(name, **kw)
        p.add_argument("--work", required=True, help="working folder (outside the game and the repo)")
        p.set_defaults(fn=fn)
        return p

    def scan_args(p):
        p.add_argument("--game", required=True, help="Quake 4 install folder (read only)")
        p.add_argument("--include", action="append", help="only textures matching this glob, e.g. models/weapons/*")
        p.add_argument("--exclude", action="append", help="skip textures matching this glob")
        p.add_argument("--scale", type=int, default=2, help="upscale factor: 2 (default) or 4")
        p.add_argument("--max", type=int, default=2048, help="largest side in pixels (default 2048)")

    def upscale_args(p):
        p.add_argument("--esrgan", help="realesrgan-ncnn-vulkan executable (or set REALESRGAN_EXE)")
        p.add_argument("--model", default="realesrgan-x4plus")
        p.add_argument("--normals", choices=("esrgan", "lanczos"), default="esrgan", help="how to enlarge normal maps")
        p.add_argument("--heights", choices=("esrgan", "lanczos"), default="esrgan", help="how to enlarge height maps")
        p.add_argument("--gpu", type=int)
        p.add_argument("--batch-mp", type=float, default=16, help="megapixels per Real-ESRGAN run")

    def build_args(p):
        p.add_argument("--jobs", type=int, help="parallel encoders (default: CPU count - 1)")
        p.add_argument("--fast", action="store_true", help="faster, slightly worse DXT compression")

    def pack_args(p):
        p.add_argument("--out", required=True, help="the .pk4 to write")
        p.add_argument("--name", required=True, help="pack name shown in the launcher")
        p.add_argument("--version", default="1.0")
        p.add_argument("--author", default="")
        p.add_argument("--description", default="")

    scan_args(add("scan", cmd_scan, help="list the textures to rebuild"))
    p = add("verify", cmd_verify, help="check the image programs against the game's files")
    p.add_argument("--sample", type=int, default=40)
    p.add_argument("--seed", type=int, default=1)
    upscale_args(add("upscale", cmd_upscale, help="enlarge the source images"))
    build_args(add("build", cmd_build, help="write the DDS files"))
    p = add("compare", cmd_compare, help="before/after sheets")
    p.add_argument("--sample", type=int, default=12)
    p.add_argument("--match", help="only textures matching this glob")
    p.add_argument("--tile", type=int, default=320)
    p.add_argument("--seed", type=int, default=1)
    pack_args(add("pack", cmd_pack, help="zip the results into a .pk4"))
    p = add("all", None, help="scan, upscale, build and pack")
    scan_args(p)
    upscale_args(p)
    build_args(p)
    pack_args(p)

    a = ap.parse_args()
    if a.cmd == "all":
        for fn in (cmd_scan, cmd_upscale, cmd_build, cmd_pack):
            rc = fn(a)
            if rc:
                return rc
        return 0
    return a.fn(a) or 0


if __name__ == "__main__":
    sys.exit(main())
