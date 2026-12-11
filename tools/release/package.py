"""Packs a release into build/release/.

    python tools/release/package.py [--tag v1.0.0]

Makes:
  Quake4Reborn-<version>.zip         the exe, README.txt, LICENSE.txt and the font licences
  Quake4Reborn-<version>.zip.sha256  its checksum
  notes.md                           release notes: the version's CHANGELOG.md section and the checksum

The version comes from res/resource.h. With --tag the tag must be v<version>,
so a release can't ship with a different version inside.

The zip has no top folder: Windows' "Extract All" already makes one. Text
files get CRLF line endings, because Notepad before Windows 10 shows LF-only
files as one long line.
"""
import argparse
import glob
import hashlib
import os
import re
import sys
import time
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BUILD = os.path.join(ROOT, "build")
OUT = os.path.join(BUILD, "release")


def define(name):
    text = open(os.path.join(ROOT, "res", "resource.h"), encoding="utf-8").read()
    m = re.search(r'#define\s+%s\s+"([^"]+)"' % name, text)
    if not m:
        sys.exit("res/resource.h has no %s" % name)
    return m.group(1)


def changelog(version):
    text = open(os.path.join(ROOT, "CHANGELOG.md"), encoding="utf-8").read()
    m = re.search(r"^## \[%s\][^\n]*\n(.*?)(?=^## |^\[[^\]]+\]: |\Z)" % re.escape(version), text, re.S | re.M)
    return m.group(1).strip() if m else None


def crlf(text):
    return text.replace("\r\n", "\n").replace("\n", "\r\n").encode("utf-8")


def read_text(path):
    return open(path, encoding="utf-8").read()


def main():
    ap = argparse.ArgumentParser(description="Pack a release zip.")
    ap.add_argument("--tag", default="", help="the git tag being released, e.g. v1.0.0")
    args = ap.parse_args()

    version = define("Q4R_VERSION_STR")
    repo = define("Q4R_REPO_URL")
    if args.tag and args.tag != "v" + version:
        sys.exit("tag %s does not match version %s in res/resource.h" % (args.tag, version))
    exe = os.path.join(BUILD, "Quake4Reborn.exe")
    if not os.path.isfile(exe):
        sys.exit("build first: build.cmd")
    # Local previews can use the working notes. Publishing a tag still
    # requires its own dated release entry.
    notes = changelog("Unreleased" if version.endswith("-dev") and not args.tag else version)
    if not notes:
        sys.exit("CHANGELOG.md has no section for %s" % version)

    os.makedirs(OUT, exist_ok=True)
    name = "Quake4Reborn-%s.zip" % version
    zpath = os.path.join(OUT, name)
    readme = read_text(os.path.join(ROOT, "tools", "release", "readme-template.txt"))
    readme = readme.replace("{version}", version).replace("{repo}", repo)
    stamp = time.localtime()[:6]

    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        def add(arcname, data):
            info = zipfile.ZipInfo(arcname, date_time=stamp)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 0      # MS-DOS attributes: plain files on every unzipper
            z.writestr(info, data)

        add("Quake4Reborn.exe", open(exe, "rb").read())
        add("README.txt", crlf(readme))
        add("LICENSE.txt", crlf(read_text(os.path.join(ROOT, "LICENSE"))))
        for f in sorted(glob.glob(os.path.join(ROOT, "assets", "fonts", "OFL-*.txt"))):
            add("licenses/" + os.path.basename(f), crlf(read_text(f)))

    sha = hashlib.sha256(open(zpath, "rb").read()).hexdigest()
    with open(zpath + ".sha256", "w", newline="\n") as f:
        f.write("%s  %s\n" % (sha, name))

    body = notes + (
        "\n\n### Download\n\n"
        "Extract **%s** anywhere and run `Quake4Reborn.exe`. "
        "The launcher runs on 32-bit and 64-bit Windows XP SP3 through Windows 11. "
        "You need an installed copy of Quake 4.\n\n"
        "**ZIP SHA-256**  \n`%s`\n" % (name, sha))
    with open(os.path.join(OUT, "notes.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write(body)

    gh_out = os.environ.get("GITHUB_OUTPUT")
    if gh_out:
        with open(gh_out, "a", encoding="utf-8") as f:
            f.write("version=%s\nzip=%s\n" % (version, zpath))
    print("%s  %.1f KB\nsha256 %s" % (os.path.relpath(zpath, ROOT), os.path.getsize(zpath) / 1024, sha))


if __name__ == "__main__":
    main()
