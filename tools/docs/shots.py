"""Screenshots and GIFs for the README, made with the launcher's --docs mode.

    python tools/docs/make_media.py shots      everything
    python tools/docs/shots.py [name ...]      only some: home, tour, fix-all, ...

--docs runs the launcher headless on a made-up PC and Quake 4 install with the
bundled illustrations, so the pictures hold no game art and no details of the
machine that made them. Nothing is written outside the temp folder and
docs/media/screens.

Needs build/Quake4Reborn.exe, ffmpeg on PATH and Pillow.

Scripted recordings drive the real UI: a pointer glides to a control and
clicks it (see run_script_event in src/app/main.cpp). Positions are in the
launcher's 96-DPI units, so they hold at any --scale.
"""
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

# Where things are, in 96-DPI units (scale 1)
NAV_X = 100
NAV = {"home": 90, "optimize": 140, "display": 225, "graphics": 274, "audio": 323,
       "controls": 372, "gameplay": 421, "mods": 506, "openq4": 558, "launcher": 719}
FIX_ALL = (777, 179)
WELCOME_MAX = (550, 628)            # first run: "Max out" on the welcome screen
REPORT_RESTORE_SENS = (919, 435)    # session report: "Restore mine" on Mouse Sensitivity
REPORT_APPLY = (896, 606)

# Pick Vulkan and the Enhanced look in the sample openQ4 setup.
OPENQ4 = "2:key=39;3:mouse=899,350;4:click;6:mouse=903,309;7:click"

# The stills the README shows. Settings pages hover one setting, so the Intel
# panel explains it.
STILLS = {
    "home": ["--page", "home"],
    "play-hub": ["--page", "home", "--modal", "hub0"],
    "shortcuts": ["--modal", "help"],
    "find": ["--modal", "find", "--script", "2:text=mouse;4:key=68,1"],
    "presets": ["--modal", "presets", "--script", "2:key=40"],
    "optimize": ["--page", "optimize"],
    "session-report": ["--modal", "report"],
    "display":  ["--page", "display", "--mouse", "370,476"],     # Anti-Aliasing (MSAA)
    "graphics": ["--page", "graphics", "--mouse", "370,266"],    # Texture Quality
    "audio":    ["--page", "audio", "--mouse", "370,424"],       # OpenAL 3D Audio
    "controls": ["--page", "controls", "--mouse", "370,266"],    # Mouse Smoothing
    "gameplay": ["--page", "gameplay", "--mouse", "370,266"],    # Weapon Position
    "atmosphere": ["--page", "graphics", "--modal", "atmosphere"],
    "studio": ["--page", "mods", "--modal", "studio", "--script", "2:mouse=676,351;3:click"],
    "remaster": ["--page", "mods", "--mouse", "704,474", "--click", "5"],   # Start remaster pressed: a run in progress
    "mods":     ["--page", "mods", "--scroll", "446", "--mouse", "420,324"],   # past Remaster Textures: the first asset pack
    "mod-folders": ["--page", "mods", "--scroll", "2000", "--mouse", "420,420"],   # the page's end: the first mod
    "visual-packs": ["--page", "launcher", "--modal", "engine", "--script",
                     "2:key=39;4:key=80;6:mouse=665,275;7:click;10:mouse=665,337;11:click;"
                     "14:mouse=665,398;15:click;18:mouse=885,385"],
    "diagnostics": ["--page", "launcher", "--modal", "engine", "--script",
                    OPENQ4 + ";9:key=80;10:mouse=665,275;11:click;13:mouse=665,337;14:click;"
                    "16:key=80;17:mouse=620,156;18:click;20:mouse=990,632;21:click;23:mouse=250,266"],
    "startup-values": ["--page", "home", "--modal", "engine", "--script",
                       OPENQ4 + ";10:key=65;12:mouse=880,238;13:click;16:key=84;18:mouse=990,632;19:click;"
                       "22:mouse=620,156;23:click;25:mouse=800,453;26:wheel=-4;28:hide"],
    "advanced": ["--page", "home", "--modal", "engine", "--script",
                 OPENQ4 + ";10:key=65;12:mouse=880,238;13:click;16:mouse=1084,388;17:hide"],
    "engine": ["--page", "launcher", "--modal", "engine", "--script", OPENQ4 + ";10:mouse=805,274"],
    "openq4": ["--page", "home", "--modal", "engine", "--script", OPENQ4 + ";10:mouse=1002,630;11:click"],
    "launcher": ["--page", "launcher", "--mouse", "380,476"],    # Guard Outside the Launcher
    "welcome":  ["--page", "home", "--modal", "welcome"],
    "new-display": ["--page", "home", "--modal", "newdisplay"],
}


class Script:
    """Builds a --script timeline. Times are in seconds, turned into frames."""

    def __init__(self, fps=FPS, page="home", modal="none"):
        self.fps = fps
        self.f = 0
        self.ev = []
        self.start = ["--page", page, "--modal", modal]

    def frames(self, sec):
        return max(1, round(sec * self.fps))

    def add(self, cmd):
        self.ev.append("%d:%s" % (self.f, cmd))

    def wait(self, sec):
        self.f += self.frames(sec)

    def mouse(self, x, y):
        self.add("mouse=%d,%d" % (x, y))

    def move(self, x, y, sec=0.55):
        n = self.frames(sec)
        self.add("move=%d,%d,%d" % (x, y, n))
        self.f += n

    def click(self, settle=0.08):
        self.add("click")
        self.wait(settle)

    def go(self, x, y, sec=0.55, hold=1.6):
        """Glide to (x, y), click, then let the result show."""
        self.move(x, y, sec)
        self.wait(0.12)
        self.click()
        self.wait(hold)

    def nav(self, page, hold=1.6):
        self.go(NAV_X, NAV[page], hold=hold)

    def modal(self, name):
        self.add("modal=" + name)

    def text(self):
        return ";".join(self.ev)


def tour():
    """Each page, resting on one setting so the Intel panel explains it."""
    s = Script()
    s.mouse(640, 560)
    s.wait(1.2)
    for page in ("display", "graphics", "controls", "gameplay", "launcher"):
        s.nav(page, hold=0.45)
        x, y = (int(v) for v in STILLS[page][3].split(","))
        s.move(x, y, sec=0.6)
        s.wait(1.3)
    s.nav("home", hold=1.4)
    return s


def fix_all():
    s = Script()
    s.mouse(700, 600)
    s.wait(1.0)
    s.nav("optimize", hold=1.4)
    s.go(*FIX_ALL, sec=0.7, hold=1.8)
    s.nav("home", hold=2.2)
    return s


def max_out():
    """First run: one click on the welcome screen, then nothing is left to fix."""
    s = Script(modal="welcome")
    s.mouse(640, 700)
    s.wait(2.2)
    s.go(*WELCOME_MAX, sec=0.8, hold=2.6)
    s.nav("optimize", hold=2.6)
    return s


def after_play():
    s = Script(modal="report")     # what you see when you quit the game
    s.mouse(640, 700)
    s.wait(1.8)
    s.go(*REPORT_RESTORE_SENS, sec=0.8, hold=1.0)
    s.go(*REPORT_APPLY, sec=0.6, hold=2.4)
    return s


def materials():
    """Wipe between the two surfaces, then inspect both under the same light."""
    s = Script(page="mods", modal="studio")
    s.mouse(772, 351)
    s.wait(0.65)
    s.add("click=44")
    s.move(972, 351, sec=0.8)
    s.move(665, 351, sec=1.25)
    s.wait(0.6)
    s.go(620, 518, hold=0.45)
    s.move(583, 279)
    s.wait(0.45)
    s.add("click=28")
    s.move(701, 279, sec=1.3)
    s.wait(0.65)
    return s


def lighting():
    """Compare the neutral bay under warm and cool lamps, then inspect a map."""
    s = Script(page="graphics", modal="atmosphere")
    s.mouse(693, 356)
    s.wait(0.6)
    s.add("click=37")
    s.move(943, 356, sec=0.8)
    s.move(644, 356, sec=0.95)
    s.wait(0.45)
    s.go(308, 319, hold=0.85)
    s.go(639, 533, hold=0.55)
    s.add("key=39")
    s.wait(0.95)
    s.go(520, 530, hold=0.8)
    s.go(310, 427, hold=0.9)
    return s


def switch_engine():
    """Use the sidebar, combine Enhanced with Cinematic and show the result on Home."""
    s = Script()
    s.mouse(485, 455)
    s.wait(0.55)
    s.nav("openq4", hold=1.0)
    s.go(899, 350, hold=0.45)
    s.go(784, 309, hold=0.95)
    s.go(903, 309, hold=1.0)
    s.go(456, 157, hold=0.65)
    s.go(877, 238, hold=1.55)
    s.go(1002, 630, hold=0.45)
    s.move(901, 545, sec=0.4)
    s.add("hide")
    s.wait(1.1)
    return s


def pack_order():
    """A shared decal changes priority without changing the retail library."""
    s = Script(page="home", modal="engine")
    s.add("key=39")
    s.mouse(758, 241)
    s.wait(0.65)
    s.go(827, 156, hold=0.6)
    s.go(667, 275, hold=0.3)
    s.go(667, 337, hold=0.3)
    s.go(667, 400, hold=0.55)
    s.move(412, 400)
    s.wait(1.15)
    s.go(574, 399, hold=1.1)
    s.move(406, 399)
    s.wait(0.8)
    s.go(1000, 634, hold=1.45)
    return s


GIFS = {"pack-order": pack_order, "switch-engine": switch_engine, "lighting": lighting, "materials": materials, "tour": tour, "max-out": max_out, "fix-all": fix_all, "after-play": after_play}


def run(args, data):
    cmd = [EXE, "--docs", "--data", data] + args
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("launcher failed (%d): %s" % (r.returncode, " ".join(cmd)))


def save_still(src, dst):
    """JPEG at 4:4:4: a tenth of the PNG (the background has film grain) and the text stays crisp."""
    img = Image.open(src).convert("RGB")
    img.save(dst, "JPEG", quality=92, subsampling=0, optimize=True, progressive=True)


def make_still(name, tmp):
    png = os.path.join(tmp, name + ".png")
    run(["--screenshot", png, "--frames", "40", "--scale", str(STILL_SCALE)] + STILLS[name], tmp)
    dst = os.path.join(OUT, name + ".jpg")
    save_still(png, dst)
    return dst


def make_gif(name, tmp):
    s = GIFS[name]()
    frames_dir = os.path.join(tmp, "rec_" + name)
    shutil.rmtree(frames_dir, ignore_errors=True)
    total = s.f + 1
    run(["--record", frames_dir, "--fps", str(FPS), "--frames", str(total), "--scale", str(GIF_SCALE),
         "--script", s.text()] + s.start, tmp)
    pattern = os.path.join(frames_dir, "frame_%05d.png")
    palette = os.path.join(tmp, name + "_palette.png")
    dst = os.path.join(OUT, name + ".gif")
    ff = ["ffmpeg", "-v", "error", "-y", "-framerate", str(FPS), "-i", pattern]
    # Ordered (Bayer) dither keeps unchanged pixels identical from frame to frame,
    # so each frame stores only what moved.
    subprocess.run(ff + ["-vf", "palettegen=max_colors=256:stats_mode=full", palette], check=True)
    subprocess.run(ff + ["-i", palette, "-lavfi", "paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle",
                         "-gifflags", "+transdiff+offsetting", "-loop", "0", dst], check=True)
    shutil.rmtree(frames_dir, ignore_errors=True)
    return dst


def main(names=None):
    if not os.path.isfile(EXE):
        sys.exit("build the launcher first: build.cmd")
    if shutil.which("ffmpeg") is None:
        sys.exit("ffmpeg is not on PATH")
    names = names or list(STILLS) + list(GIFS)
    os.makedirs(OUT, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="q4r_shots_")
    try:
        for n in names:
            if n in STILLS:
                path = make_still(n, tmp)
            elif n in GIFS:
                path = make_gif(n, tmp)
            else:
                sys.exit("unknown picture: " + n)
            print("  %-36s %7.1f KB" % (os.path.relpath(path, os.path.join(ROOT, "docs", "media")).replace("\\", "/"),
                                         os.path.getsize(path) / 1024))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main(sys.argv[1:])
