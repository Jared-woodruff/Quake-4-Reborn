"""Screenshots and GIFs for the README and the guides, made with the launcher's --docs mode.

    python tools/docs/make_media.py shots               everything
    python tools/docs/shots.py [name ...]               only some: home, tour, fix-all, ...
    python tools/docs/shots.py --out some/folder home   to look at before replacing one

--docs runs the launcher headless on a made-up PC and Quake 4 install with the
bundled illustrations, so the pictures hold no game art and no details of the
machine that made them. Nothing is written outside the temp folder and
docs/media/screens.

Needs build/Quake4Reborn.exe, ffmpeg on PATH and Pillow.

Recordings drive the real UI: a pointer glides to a control and clicks it (see
run_script_event in src/app/main.cpp). Controls are named, not placed: "nav/3"
is the fourth page in the sidebar and "g_fov/3:0.8" a spot 80% across a slider.
A new layout therefore changes the pictures but not the scripts, and a control
that is gone stops the run with a message.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
import shutil
import subprocess
import sys
import tempfile

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXE = os.path.join(ROOT, "build", "Quake4Reborn.exe")
OUT = os.path.join(ROOT, "docs", "media", "screens")

STILL_SCALE = 1.0       # 1240 x 760
GIF_SCALE = 0.8         # 995 x 610 after rounding to 77 DPI, about the width of a README column
FPS = 20                # GIF delays are in 1/100 s, so 20 fps is exact (5 cs)
SETTLED = 440           # frames until the notice about the last change is gone

NAV = {name: "nav/%d" % i for i, name in enumerate(
    "home hub optimize display graphics audio controls gameplay mods openq4 presets launcher".split())}


# ------------------------------------------------------------------ stills
def press(*names):
    out = []
    for n in names:
        out += ["mouse=@" + n, "click"]
    return out


def still(*actions, page="home", modal="none", frames=0):
    """Arguments for a picture: where to start and what to do first, a few frames apart."""
    flat = []
    for a in actions:
        flat += a if isinstance(a, list) else [a]
    script = ";".join("%d:%s" % (3 + i * 6, a) for i, a in enumerate(flat))
    return ["--page", page, "--modal", modal, "--frames", str(frames or 60 + 6 * len(flat)), "--script", script]


AWAY = "mouse=640,745"                          # the pointer where it points at nothing
TUNED = press("home_max")                       # what Max out makes of the sample PC
OPENQ4 = press("engine_card/1", "oq_option/0:0.62", "oq_look/2")     # Vulkan and the Enhanced look


def setting(page, row, at="0.5"):
    """A settings page, tuned, with one setting under the pointer so the side panel shows it."""
    return still(TUNED, "page=" + page, "row=" + row, "mouse=@%s/3:%s" % (row, at), frames=SETTLED)


STILLS = {
    "home": still(TUNED, AWAY, frames=SETTLED),
    "shortcuts": still(modal="help"),
    "find": still("text=light", modal="find"),
    "presets": still("key=40", modal="presets"),
    "optimize": still(page="optimize"),
    "session-report": still(modal="report"),
    "new-display": still(modal="newdisplay"),
    "welcome": still(modal="welcome"),

    "display": setting("display", "r_multiSamples", "0.7"),
    "graphics": setting("graphics", "r_skipBump"),
    "audio": setting("audio", "s_numberOfSpeakers"),
    "controls": setting("controls", "sensitivity"),
    "gameplay": setting("gameplay", "g_crosshairSize", "0.6"),
    "launcher": still("row=set_guard", "mouse=380,300", page="launcher"),

    "play-hub": still(OPENQ4, press("oq_apply"), "modal=hub7", AWAY, modal="engine", frames=SETTLED),
    "saves": still(modal="hub4"),
    "gallery": still(modal="hub5"),
    "mod-library": still(modal="hub1"),
    "play-profiles": still(modal="hub3"),
    "build-remaster": still(modal="hub0"),
    "benchmark": still(OPENQ4, press("oq_apply"), "modal=hub6", AWAY, modal="engine", frames=SETTLED),
    "engines": still(modal="hub8"),

    "atmosphere": still(page="graphics", modal="atmosphere"),
    "studio": still("mouse=@studio_split:0.5:0.9", page="mods", modal="studio"),
    "remaster": still("row=rm_start", press("rm_start_b"), page="mods"),        # a run in progress
    "mods": still("row=pack_add", "mouse=@pack_add_b:-1:2.4", page="mods"),
    "mod-folders": still(page="mods") + ["--scroll", "2000", "--mouse", "420,420"],

    "engine": still(OPENQ4, "mouse=@oq_option/1:0.8", modal="engine"),
    "advanced": still(OPENQ4, press("oq_advanced_tab", "oq_detail/2"), "mouse=@oq_option/7:0.8", modal="engine"),
    "visual-packs": still(press("oq_pack_add/0", "oq_pack_add/1", "oq_pack_add/2"), "mouse=@oq_pack_dn/0", modal="visualpacks"),
    # "oq_pack_tab" also leads back from the dialog's other tabs
    "diagnostics": still(OPENQ4, press("oq_pack_tab", "oq_pack_add/0", "oq_pack_add/1", "oq_pack_tab", "oq_test_tab",
                                       "oq_run"), modal="engine"),
    "startup-values": still(OPENQ4, press("oq_advanced_tab", "oq_detail/2", "oq_test_tab", "oq_run", "oq_details"),
                            modal="engine"),
    "openq4": still(OPENQ4, press("oq_apply"), AWAY, modal="engine", frames=SETTLED),
}


# ------------------------------------------------------------------ recordings
class Script:
    """Builds a --script timeline. Times are in seconds, turned into frames."""

    def __init__(self, page="home", modal="none"):
        self.f = self.first = 0
        self.ev = []
        self.start = ["--page", page, "--modal", modal]

    def frames(self, sec):
        return max(1, round(sec * FPS))

    def add(self, *cmds):
        for cmd in cmds:
            self.ev.append("%d:%s" % (self.f, cmd))

    def wait(self, sec):
        self.f += self.frames(sec)

    def begin(self):
        """The recording starts here; what came before only prepared it."""
        self.first = self.f

    def spot(self, at):
        return "@" + at if isinstance(at, str) else "%d,%d" % at

    def mouse(self, at):
        self.add("mouse=" + self.spot(at))

    def move(self, at, sec=0.55):
        n = self.frames(sec)
        self.add("move=%s,%d" % (self.spot(at), n))
        self.f += n

    def click(self, settle=0.08):
        self.add("click")
        self.wait(settle)

    def go(self, at, sec=0.55, hold=1.2):
        """Glide there, click, then let the result show."""
        self.move(at, sec)
        self.wait(0.12)
        self.click()
        self.wait(hold)

    def drag(self, start, *stops, sec=0.8, hold=0.5):
        """Press at one spot and pull through the others."""
        self.move(start)
        self.wait(0.12)
        self.add("click=%d" % (self.frames(sec) * len(stops) + 2))
        for at in stops:
            self.move(at, sec)
        self.wait(hold)

    def nav(self, page, hold=1.2, sec=0.55):
        self.go(NAV[page], sec=sec, hold=hold)

    def row(self, name):
        self.add("row=" + name)
        self.wait(0.35)

    def type(self, text):
        for ch in text:
            self.add("text=" + ch)
            self.wait(0.08)

    def key(self, vk, ctrl=False, hold=1.0):
        self.add("key=%d%s" % (vk, ",1" if ctrl else ""))
        self.wait(hold)

    def text(self):
        return ";".join(self.ev)


ENTER, DOWN, RIGHT = 13, 40, 39


def tour():
    """Every part of the launcher, a moment each."""
    s = Script()
    s.mouse((870, 380))
    s.wait(1.2)
    for page, at in (("optimize", "fix_all"), ("display", "g_fov/3:0.4"), ("graphics", "r_shadows/3"),
                     ("mods", "rm_studio")):
        s.nav(page, hold=0.5)
        s.move(at, sec=0.5)
        s.wait(1.1)
    s.nav("hub", hold=0.6)
    s.move("route/6", sec=0.5)
    s.wait(1.1)
    s.nav("home", hold=1.4)
    return s


def previews():
    """Settings with a picture of what they do: change one and watch."""
    s = Script(page="display")
    s.add("row=g_fov")
    s.mouse((870, 380))
    s.wait(0.6)
    s.begin()
    s.wait(0.4)
    s.drag("g_fov/3:0.34", "g_fov/3:0.95", "g_fov/3:0.55", sec=1.0, hold=0.9)
    s.row("r_multiSamples")
    for at in ("0.3", "0.5", "0.7"):
        s.go("r_multiSamples/3:" + at, sec=0.35, hold=0.6)
    s.nav("graphics", hold=0.4)
    for name in ("r_shadows", "r_skipBump"):
        s.row(name)
        s.move(name + "/3", sec=0.45)
        s.wait(0.5)
        s.click(0.9)
        s.click(0.8)
    s.nav("gameplay", hold=0.4)
    s.go("g_gunViewStyle/3:0.75", sec=0.4, hold=1.6)
    return s


def hub():
    """Along the campaign, then through saves and screenshots."""
    s = Script(modal="engine")
    for at in ("engine_card/1", "oq_option/0:0.62", "oq_look/2", "oq_apply"):
        s.wait(0.2)
        s.mouse(at)
        s.wait(0.1)
        s.click(0.1)
    s.add("modal=hub7")
    s.mouse((640, 700))
    s.wait(8)
    s.begin()
    s.wait(0.8)
    s.move("route/0", sec=0.5)
    s.move("route/6", sec=1.1)
    s.click(0.9)
    s.go("levelLighting:0.88", sec=0.5, hold=0.7)
    s.move("playmap", sec=0.4)
    s.wait(0.9)
    s.go("hub_tabs/1", sec=0.5, hold=1.0)
    s.go("hub_tabs/2", sec=0.4, hold=0.8)
    s.go("galleryPair", sec=0.5, hold=1.5)
    return s


def palette():
    """Ctrl+K: straight to a setting, then something done, all by typing."""
    s = Script()
    s.add(AWAY)
    s.add("hide")
    s.wait(0.9)
    for words in ("muzzle", "max out"):
        s.key(75, ctrl=True, hold=0.4)
        s.type(words)
        s.wait(0.8)
        s.key(ENTER, hold=2.0)
    return s


def fix_all():
    s = Script()
    s.mouse((700, 600))
    s.wait(1.0)
    s.nav("optimize", hold=1.4)
    s.go("fix_all", sec=0.7, hold=1.8)
    s.nav("home", hold=2.2)
    return s


def max_out():
    """First run: one click on the welcome screen, then nothing is left to fix."""
    s = Script(modal="welcome")
    s.mouse((640, 745))
    s.wait(2.2)
    s.go("welcome_max", sec=0.8, hold=2.6)
    s.nav("optimize", hold=2.6)
    return s


def after_play():
    """What you see when you quit the game."""
    s = Script(modal="report")
    s.mouse((640, 745))
    s.wait(1.8)
    s.go("report_choice/2:0.75", sec=0.8, hold=1.0)
    s.go("rep_apply", sec=0.6, hold=2.4)
    return s


def materials():
    """Wipe between the two surfaces, then turn both under the same light."""
    s = Script(page="mods", modal="studio")
    s.mouse((640, 745))
    s.wait(0.5)
    s.drag("studio_split:0.5:0.6", "studio_split:0.86:0.6", "studio_split:0.18:0.6", sec=1.0, hold=0.6)
    s.go("studio_view:0.75", hold=0.45)
    s.drag("studio_turn:0.2:0.4", "studio_turn:0.42:0.3", sec=1.4, hold=0.3)
    s.move("studio_turn:0.12:0.2", sec=0.6)         # the light follows the pointer
    s.move("studio_turn:0.86:0.25", sec=0.8)
    s.wait(1.0)
    return s


def lighting():
    """The same bay under warm and cool lamps, then the light map itself."""
    s = Script(page="graphics", modal="atmosphere")
    s.mouse((640, 745))
    s.wait(0.5)
    s.drag("light_split:0.37:0.6", "light_split:0.85:0.6", "light_split:0.2:0.6", sec=0.9, hold=0.4)
    s.go("light_look/1", hold=0.85)
    s.go("light_mode:0.75", hold=0.55)
    s.key(RIGHT, hold=0.9)
    s.go("light_mode:0.25", hold=0.7)
    s.go("light_look/3", hold=1.0)
    return s


def switch_engine():
    """From the sidebar to openQ4 with Vulkan, Enhanced and Cinematic, and what Home says then."""
    s = Script()
    s.mouse((870, 380))
    s.wait(0.55)
    s.nav("openq4", hold=0.8)
    s.go("engine_card/1", hold=0.45)
    s.go("oq_option/0:0.62", hold=0.6)
    s.go("oq_look/2", hold=0.9)
    s.go("oq_advanced_tab", hold=0.6)
    s.go("oq_detail/2", hold=1.4)
    s.go("oq_apply", hold=0.4)
    s.move((870, 380), sec=0.4)
    s.wait(1.6)
    return s


def pack_order():
    """Three packs that share files: the top one wins."""
    s = Script(modal="visualpacks")
    s.mouse((640, 745))
    s.wait(0.7)
    for i in range(3):
        s.go("oq_pack_add/%d" % i, sec=0.4, hold=0.35)
    s.go("oq_pack_up/2", hold=1.0)
    s.go("oq_pack_up/1", hold=1.0)
    s.go("oq_apply", hold=1.6)
    return s


GIFS = {"previews": previews, "tour": tour, "hub": hub, "palette": palette, "fix-all": fix_all, "max-out": max_out,
        "after-play": after_play, "materials": materials, "lighting": lighting, "switch-engine": switch_engine,
        "pack-order": pack_order}


# ------------------------------------------------------------------ running it
def run(args, tmp):
    data = os.path.join(tmp, "data")
    r = subprocess.run([EXE, "--docs", "--data", data] + args, capture_output=True, text=True)
    if r.returncode != 0:
        why = ""
        log = os.path.join(data, "launcher.log")
        if os.path.exists(log):
            with open(log, encoding="utf-8", errors="replace") as f:
                why = "\n".join(line.strip() for line in f if "script:" in line)
        raise RuntimeError("the launcher ended with code %d. %s" % (r.returncode, why))


def capture(args, png, scale=STILL_SCALE):
    """One picture as a PNG."""
    with tempfile.TemporaryDirectory(prefix="q4r_shots_") as tmp:
        run(["--screenshot", png, "--scale", str(scale)] + args, tmp)


def save_still(src, dst):
    """JPEG at 4:4:4: a tenth of the PNG (the background has film grain) and the text stays crisp."""
    img = Image.open(src).convert("RGB")
    img.save(dst, "JPEG", quality=92, subsampling=0, optimize=True, progressive=True)


def make_still(name, tmp):
    png = os.path.join(tmp, name + ".png")
    run(["--screenshot", png, "--scale", str(STILL_SCALE)] + STILLS[name], tmp)
    dst = os.path.join(OUT, name + ".jpg")
    save_still(png, dst)
    return dst


def make_gif(name, tmp):
    s = GIFS[name]()
    frames_dir = os.path.join(tmp, "rec")
    run(["--record", frames_dir, "--fps", str(FPS), "--frames", str(s.f + 1), "--scale", str(GIF_SCALE),
         "--script", s.text()] + s.start, tmp)
    palette_png = os.path.join(tmp, "palette.png")
    dst = os.path.join(OUT, name + ".gif")
    ff = ["ffmpeg", "-v", "error", "-y", "-framerate", str(FPS), "-start_number", str(s.first),
          "-i", os.path.join(frames_dir, "frame_%05d.png")]
    # Ordered (Bayer) dither keeps unchanged pixels identical from frame to frame,
    # so each frame stores only what moved.
    subprocess.run(ff + ["-vf", "palettegen=max_colors=256:stats_mode=full", palette_png], check=True)
    subprocess.run(ff + ["-i", palette_png, "-lavfi", "paletteuse=dither=bayer:bayer_scale=5:diff_mode=rectangle",
                         "-gifflags", "+transdiff+offsetting", "-loop", "0", dst], check=True)
    return dst


def make(name):
    tmp = tempfile.mkdtemp(prefix="q4r_shots_")
    try:
        path = make_still(name, tmp) if name in STILLS else make_gif(name, tmp)
        return True, "  %-20s %7.1f KB" % (os.path.basename(path), os.path.getsize(path) / 1024)
    except (RuntimeError, subprocess.CalledProcessError) as e:
        return False, "  %-20s FAILED: %s" % (name, e)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main(argv=None):
    global EXE, OUT
    ap = argparse.ArgumentParser(description="Make the pictures in docs/media/screens.")
    ap.add_argument("names", nargs="*", metavar="name", help="only these: " + ", ".join(list(STILLS) + list(GIFS)))
    ap.add_argument("--exe", default=EXE, help="the launcher to use (build/Quake4Reborn.exe)")
    ap.add_argument("--out", default=OUT, help="where to put the pictures (docs/media/screens)")
    a = ap.parse_args([] if argv is None else argv)
    EXE, OUT = os.path.abspath(a.exe), os.path.abspath(a.out)
    unknown = [n for n in a.names if n not in STILLS and n not in GIFS]
    if unknown:
        sys.exit("unknown picture: " + ", ".join(unknown))
    if not os.path.isfile(EXE):
        sys.exit("build the launcher first: build.cmd")
    if shutil.which("ffmpeg") is None:
        sys.exit("ffmpeg is not on PATH")
    os.makedirs(OUT, exist_ok=True)
    names = a.names or list(GIFS) + list(STILLS)            # the long ones first
    bad = 0
    with ThreadPoolExecutor(max(2, min(6, (os.cpu_count() or 4) // 4))) as pool:
        for ok, line in pool.map(make, names):
            print(line, flush=True)
            bad += not ok
    if bad:
        sys.exit("%d of %d pictures failed" % (bad, len(names)))


if __name__ == "__main__":
    main(sys.argv[1:])
