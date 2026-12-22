// selftest.cpp - `Quake4Reborn.exe --selftest <dir>`
//
// Exercises the config engine against the real Quake 4 config on this PC
// without touching the game: the config is only read, and everything else
// happens in a fake install under <dir>. Results go to <dir>\selftest.log;
// the exit code is the number of failed checks.
//
// After the basics come groups that need nothing from each other: --only
// packs,remaster runs just those, so they can also run side by side, each run
// in a folder of its own.
#include "app/app.h"
#include "app/tools.h"
#include "app/hub.h"
#include "core/fs.h"
#include "core/pk4.h"
#include "core/log.h"
#include "core/image.h"
#include "core/dds.h"
#include "core/resample.h"
#include "core/sha256.h"
#include "game/q4material.h"
#include "game/q4remaster.h"
#include "game/q4badge.h"
#include "game/q4atmosphere.h"
#include "resource.h"

static Str g_log, g_logPath;
static int g_fail = 0, g_pass = 0;

static void say(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    fmt_v(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    g_log += buf;
    g_log += "\r\n";
}

static void check(bool ok, const char* what, const char* detail = "") {
    if (ok) g_pass++; else g_fail++;
    say("%s  %s%s%s", ok ? "PASS" : "FAIL", what, *detail ? "  -- " : "", detail);
    if (!g_logPath.empty()) fs_write_text(g_logPath.c(), g_log);   // so a crash still leaves the log
}

static int count_kind(const Q4Cfg& c, int kind) {
    int n = 0;
    for (int i = 0; i < c.e.n; i++) if (c.e[i].kind == kind) n++;
    return n;
}

// ---- sample packs (made here; no game files)
static void add_file(Vec<Pk4File>& v, const char* name, const char* text) {
    Pk4File& f = v.push();
    f.name = name;
    int n = str_len(text);
    f.data.resize(n);
    memcpy(f.data.d, text, n);
}

// Sets a 16-bit field of the first central directory record (flags 8, method 10).
static bool patch_cd16(const char* path, int field, u16 value) {
    Vec<u8> d;
    if (!fs_read(path, d)) return false;
    for (int i = 0; i + 46 <= d.n; i++)
        if (d[i] == 0x50 && d[i + 1] == 0x4b && d[i + 2] == 1 && d[i + 3] == 2) {
            d[i + field] = (u8)value;
            d[i + field + 1] = (u8)(value >> 8);
            return fs_write(path, d.d, d.n);
        }
    return false;
}

static void wipe(const char* dir) {
    Vec<Str> names;
    fs_list(dir, names, false);
    for (int i = 0; i < names.n; i++) fs_delete(path_join(dir, names[i].c()).c());
}

static int pack_index(const PackLibrary& lib, const char* id) { return pack_find_id(lib, id); }

// Adds a pack the way the Mods page does (check, copy, move into place).
static bool add_pack(PackLibrary& lib, const char* src, Str& err, bool* replaced = 0) {
    PackInfo info;
    int replace = -1;
    if (!pack_check_new(lib, src, info, &replace, err)) return false;
    if (replaced) *replaced = replace >= 0;
    Str temp = pack_incoming_path(lib, info.id.c());
    volatile LONG pm = 0, cancel = 0;
    fs_mkdirs(lib.incomingDir.c());
    if (!fs_copy_progress(src, temp.c(), &pm, &cancel)) { err = "copy failed"; return false; }
    if (pm != 1000) { err = Str::fmt("progress ended at %d", (int)pm); return false; }
    return pack_finish_add(lib, temp.c(), info, replace >= 0, 0, err);
}

static void pack_checks(const Str& root, const Q4Install& in, Profile& p) {
    Str src = path_join(root.c(), "pack-src");
    Str data = path_join(root.c(), "pack-data");
    fs_mkdirs(src.c());
    wipe(src.c());
    PackLibrary lib;
    pack_library_init(lib, data.c());
    lib.recycle = false;   // test files are deleted, not sent to the Recycle Bin
    wipe(lib.onDir.c());
    wipe(lib.offDir.c());
    wipe(lib.incomingDir.c());
    pack_scan(lib, true);
    check(lib.packs.n == 0 && lib.looseItems == 0, "an empty pack library");

    // inspection
    Vec<Pk4File> v;
    add_file(v, "q4reborn/pack.ini", "[pack]\r\nname = Good Pack\r\nversion = 1.2\r\nauthor = Self-test\r\ndescription = Made by the self-test.\r\n");
    add_file(v, "textures/test/a.dds", "DDS ");
    add_file(v, "textures/test/a.tga", "tga");
    add_file(v, "materials/test.mtr", "textures/test/a { }");
    add_file(v, "sound/test/a.ogg", "OggS");
    Str good = path_join(src.c(), "good.pk4");
    pk4_write_stored(good.c(), v);
    PackInfo gi;
    pack_inspect(good.c(), gi);
    check(gi.readable && gi.problem.empty() && gi.name == "Good Pack" && gi.version == "1.2" && gi.author == "Self-test",
          "a pack's manifest is read", gi.name.c());
    check(gi.textures == 2 && gi.materials == 1 && gi.sounds == 1 && gi.files == 4 && gi.dds, "a pack's contents are counted",
          pack_contents_text(gi).c());

    struct Bad { const char* file; const char* entry; const char* expect; int patchField; };
    static const Bad BAD[] = {
        { "Bad Autoexec!.pk4", "autoexec.cfg", "autoexec.cfg", 0 },
        { "code.pk4", "gamex86.dll", "program files", 0 },
        { "wrapped.zip", "q4base/textures/x.tga", "q4base folder", 0 },
        { "nested.zip", "inner.pk4", "other .pk4", 0 },
        { "lzma.pk4", "textures/x.tga", "compression", 10 },
        { "locked.pk4", "textures/x.tga", "password", 8 },
    };
    bool allRefused = true;
    Str which;
    for (int i = 0; i < COUNTOF(BAD); i++) {
        Vec<Pk4File> bv;
        add_file(bv, BAD[i].entry, "x");
        Str path = path_join(src.c(), BAD[i].file);
        pk4_write_stored(path.c(), bv);
        if (BAD[i].patchField) patch_cd16(path.c(), BAD[i].patchField, BAD[i].patchField == 10 ? 14 : 1);
        PackInfo info;
        int rep;
        Str err;
        if (pack_check_new(lib, path.c(), info, &rep, err) || err.find(BAD[i].expect) < 0) {
            allRefused = false;
            which += Str::fmt("%s: %s; ", BAD[i].file, err.c());
        }
    }
    check(allRefused, "packs that would break the game are refused", which.c());
    Str junk = path_join(src.c(), "notazip.pk4");
    fs_write_text(junk.c(), Str("not a zip"));
    {
        PackInfo info;
        int rep;
        Str err;
        bool refused = !pack_check_new(lib, junk.c(), info, &rep, err);
        check(refused && err.find("can read") >= 0, "a file that isn't a zip is refused", err.c());
    }

    // adding and the load order
    Str err;
    bool first = add_pack(lib, good.c(), err);
    check(first && lib.packs.n == 1 && lib.packs[0].enabled && lib.packs[0].file == "001_good.pk4",
          "a pack is added, switched on and numbered", err.c());
    Vec<Pk4File> av;
    add_file(av, "addon.conf", "addonDef test { }");
    add_file(av, "maps/test/a.map", "Version 3");
    Str addon = path_join(src.c(), "addon.pk4");
    pk4_write_stored(addon.c(), av);
    Vec<Pk4File> sv;
    add_file(sv, "sound/test/b.wav", "RIFF");
    Str sounds = path_join(src.c(), "My Sounds (v2)!.zip");
    pk4_write_stored(sounds.c(), sv);
    bool added = add_pack(lib, addon.c(), err) && add_pack(lib, sounds.c(), err);
    check(added && lib.packs.n == 3 && lib.packs[0].id == "My_Sounds__v2" && lib.packs[0].file == "003_My_Sounds__v2.pk4" &&
          lib.packs[1].addon && lib.packs[2].id == "good", "new packs go on top; a .zip becomes a .pk4 with a plain name",
          Str::fmt("%s / %s / %s", lib.packs.n > 0 ? lib.packs[0].file.c() : "-", lib.packs.n > 1 ? lib.packs[1].file.c() : "-",
                   lib.packs.n > 2 ? lib.packs[2].file.c() : "-").c());
    int gidx = pack_index(lib, "good");
    bool moved = pack_move(lib, gidx, -1, err);
    check(moved && lib.packs[1].id == "good" && fs_exists(path_join(lib.onDir.c(), "002_good.pk4").c()) &&
          fs_exists(path_join(lib.onDir.c(), "001_addon.pk4").c()), "moving a pack up trades order numbers", err.c());
    gidx = pack_index(lib, "good");
    bool off = pack_set_enabled(lib, gidx, false, err);
    pack_scan(lib, true);
    gidx = pack_index(lib, "good");
    check(off && gidx == 1 && !lib.packs[gidx].enabled && fs_exists(path_join(lib.offDir.c(), "002_good.pk4").c()),
          "a pack switched off keeps its place", err.c());

    // launch arguments
    Str args;
    Vec<Fix> forced;
    bool ok = pack_launch_args(lib, args, forced, err);
    check(ok && args.find("+set fs_devpath \"") >= 0 && args.find(lib.root.c()) >= 0 && !forced.n,
          "the packs folder goes on the command line", args.c());
    pack_set_enabled(lib, pack_index(lib, "good"), true, err);
    args.clear();
    forced.clear();
    pack_launch_args(lib, args, forced, err);
    check(forced.n == 1 && args.find("+set image_usePrecompressedTextures 1") >= 0 && args.find("image_useNormalCompression") < 0,
          "a pack with .dds files turns precompressed textures on", args.c());
    {   // normal maps (x_local, and the heightmap and addnormals programs' images) need normal
        // compression 2 too; a pack without them (the menus) leaves it as Texture Quality has it
        Vec<Pk4File> nv, mv2;
        add_file(nv, "models/test/b_local.dds", "DDS ");
        add_file(mv2, "gfx/guis/mainmenu/test.dds", "DDS ");
        add_file(mv2, "progimg/makealpha/gfx/guis/test_mask.dds", "DDS ");
        Str normalsPk = path_join(src.c(), "normals.pk4"), menusPk = path_join(src.c(), "menus.pk4");
        pk4_write_stored(normalsPk.c(), nv);
        pk4_write_stored(menusPk.c(), mv2);
        PackInfo ni, mi;
        pack_inspect(normalsPk.c(), ni);
        pack_inspect(menusPk.c(), mi);
        int g = pack_index(lib, "good");
        lib.packs[g].normals = true;   // as if it had them
        Str nargs;
        Vec<Fix> nforced;
        pack_launch_args(lib, nargs, nforced, err);
        lib.packs[g].normals = false;
        check(ni.dds && ni.normals && mi.dds && !mi.normals && nforced.n == 2 && nargs.find("+set image_useNormalCompression 2") >= 0,
              "a pack with normal maps turns normal compression 2 on too; one with only menus doesn't",
              Str::fmt("%s; normals %d/%d", nargs.c(), (int)ni.normals, (int)mi.normals).c());
        fs_delete(normalsPk.c());
        fs_delete(menusPk.c());
    }
    // with fs_game Quake 4 also searches <fs_devpath>\<mod>: "disabled" holds the switched-off packs
    fs_mkdirs(lib.offDir.c());
    Str modArgs, clashErr;
    Vec<Fix> modForced;
    bool clash = !pack_launch_args(lib, modArgs, modForced, clashErr, "disabled") && modArgs.empty();
    bool other = pack_launch_args(lib, modArgs, modForced, err, "testmod") && modArgs.find("+set fs_devpath") >= 0;
    check(clash && other, "packs stay out of a mod named like a folder of the packs library", clashErr.c());
    PackLibrary none;
    pack_library_init(none, path_join(root.c(), "pack-none").c());
    args.clear();
    forced.clear();
    check(pack_launch_args(none, args, forced, err) && args.empty(), "no packs: nothing on the command line");

    // replacing keeps the place and state
    Str src2 = path_join(root.c(), "pack-src2");
    fs_mkdirs(src2.c());
    Vec<Pk4File> v2;
    add_file(v2, "q4reborn/pack.ini", "[pack]\nname = Good Pack\nversion = 2.0\n");
    add_file(v2, "textures/test/a.dds", "DDS ");
    Str good2 = path_join(src2.c(), "good.pk4");
    pk4_write_stored(good2.c(), v2);
    bool replaced = false;
    bool r2 = add_pack(lib, good2.c(), err, &replaced);
    gidx = pack_index(lib, "good");
    check(r2 && replaced && lib.packs.n == 3 && gidx == 1 && lib.packs[gidx].version == "2.0" && lib.packs[gidx].enabled &&
          lib.packs[gidx].order == 2, "replacing a pack keeps its place and state", err.c());
    {   // a replacement that can't be put in place leaves the old pack as it was
        PackInfo gone;
        gone.id = "good";
        gone.name = "Good Pack";
        Str before = gidx >= 0 ? lib.packs[gidx].path : Str();
        bool done = pack_finish_add(lib, path_join(root.c(), "missing.part").c(), gone, true, 0, err);
        int gi2 = pack_index(lib, "good");
        check(!done && gi2 >= 0 && lib.packs[gi2].path == before && fs_exists(before.c()) && lib.packs[gi2].enabled &&
              !fs_exists((before + ".old").c()) && !fs_exists((before + PACK_REPLACING).c()),
              "a replacement that fails keeps the old pack", err.c());
    }
    {   // a crash during a replacement, with older copies of the pack (1.2) still in the folder
        auto version = [&]() { int i = pack_index(lib, "good"); return i >= 0 ? lib.packs[i].version : Str("no pack"); };
        Str cur = path_join(lib.onDir.c(), "002_good.pk4"), other = path_join(lib.onDir.c(), "007_good.pk4.old");
        Str kept = cur + ".old", cut = cur + PACK_REPLACING, got;
        fs_copy(good.c(), kept.c(), true);
        fs_copy(good.c(), other.c(), true);
        fs_move(cur.c(), cut.c());                       // before the new copy moved in: back to the one in use
        pack_scan(lib, true);
        got = version();
        bool back = got == "2.0" && fs_exists(cur.c()) && !fs_exists(cut.c());
        fs_copy(good.c(), cut.c(), true);                // after it: the new copy stays, the replaced one is kept too
        pack_scan(lib, true);
        got += ", " + version();
        bool stays = version() == "2.0" && lib.packs.n == 3 && !fs_exists(cut.c()) && fs_exists((kept + "2").c());
        check(back && stays, "a crash while a pack is replaced brings back the one in use", got.c());
        err.clear();
        bool again = add_pack(lib, good2.c(), err);
        check(again && version() == "2.0" && fs_exists(kept.c()) && fs_exists((kept + "2").c()) && fs_exists(other.c()) &&
              !fs_exists((kept + "3").c()) && !fs_exists(cut.c()), "replacing a pack leaves the copies you kept alone", err.c());
        fs_delete(kept.c());
        fs_delete((kept + "2").c());
        fs_delete(other.c());
    }

    // removing
    bool rm = pack_remove(lib, pack_index(lib, "My_Sounds__v2"), 0, err);
    check(rm && lib.packs.n == 2 && !fs_exists(path_join(lib.onDir.c(), "003_My_Sounds__v2.pk4").c()), "a pack is removed", err.c());

    // the scan tidies what was put in the folder by hand
    fs_copy(path_join(src.c(), "Bad Autoexec!.pk4").c(), path_join(lib.onDir.c(), "bad.pk4").c(), true);
    fs_copy(sounds.c(), path_join(lib.onDir.c(), "zz_extra.pk4").c(), true);
    fs_copy(addon.c(), path_join(lib.offDir.c(), "005_addon.pk4").c(), true);
    fs_write_text(path_join(lib.onDir.c(), "notes.txt").c(), Str("loose"));
    fs_write_text(path_join(lib.incomingDir.c(), "left.part").c(), Str("unfinished"));
    pack_scan(lib, true);
    int bad = pack_index(lib, "bad"), extra = pack_index(lib, "zz_extra");
    bool idsUnique = true;
    for (int i = 0; i < lib.packs.n; i++)
        for (int k = i + 1; k < lib.packs.n; k++) if (lib.packs[i].id.ieq(lib.packs[k].id.c())) idsUnique = false;
    check(bad >= 0 && !lib.packs[bad].enabled && lib.switchedOff.n == 1 && fs_exists(path_join(lib.offDir.c(), lib.packs[bad].file.c()).c()),
          "a broken pack dropped in by hand is switched off");
    check(extra == 0 && lib.packs[extra].hasOrder && lib.packs[extra].enabled, "a pack without a number gets the top one",
          extra >= 0 ? lib.packs[extra].file.c() : "missing");
    check(idsUnique && pack_index(lib, "addon_2") >= 0, "two packs with one name are told apart");
    check(lib.looseItems == 1 && !fs_exists(path_join(lib.incomingDir.c(), "left.part").c()), "loose files are counted, unfinished copies removed");
    fs_delete(path_join(lib.onDir.c(), "notes.txt").c());
    {   // a name Quake 4 can't open (it lists pk4s through the ANSI code page) gets a plain one
        Str odd = path_join(lib.onDir.c(), "Texture\xF0\x9F\x98\x80 Pack.pk4");
        fs_copy(good.c(), odd.c(), true);
        bool needs = !path_ansi_safe(path_file(odd.c()).c());   // no ANSI code page has emoji, but UTF-8 has all
        pack_scan(lib, true);
        int oi = needs ? -1 : pack_index(lib, "Texture\xF0\x9F\x98\x80 Pack");
        for (int i = 0; needs && i < lib.packs.n; i++) if (lib.packs[i].id.starts_with("Texture__Pack_")) oi = i;   // and a hash of the full name
        check(oi >= 0 && lib.packs[oi].enabled && lib.packs[oi].problem.empty() && path_ansi_safe(lib.packs[oi].file.c()),
              "a pack whose name Quake 4 can't open is renamed",
              oi >= 0 ? lib.packs[oi].file.c() : "missing");
    }

    // order numbers run out: the library is renumbered
    int top = 0;
    if (lib.packs.n) {
        PackInfo& t = lib.packs[0];
        Str dst = path_join(t.enabled ? lib.onDir.c() : lib.offDir.c(), (Str("999_") + t.id + ".pk4").c());
        fs_move(t.path.c(), dst.c());
        pack_scan(lib, true);
        Vec<Pk4File> nv;
        add_file(nv, "textures/new.tga", "x");
        Str fresh = path_join(src.c(), "fresh.pk4");
        pk4_write_stored(fresh.c(), nv);
        add_pack(lib, fresh.c(), err);
        for (int i = 0; i < lib.packs.n; i++) top = rt_max(top, lib.packs[i].order);
    }
    check(lib.packs.n > 0 && lib.packs[0].id == "fresh" && top == lib.packs.n, "full order numbers are compacted",
          Str::fmt("top %d of %d packs", top, lib.packs.n).c());

    // names and text
    check(pack_make_id("C:\\x\\012_foo.pk4") == "foo" && pack_make_id("D:\\\xC3\x9C ber.zip").starts_with("__ber_"), "pack names from file names",
          pack_make_id("D:\\\xC3\x9C ber.zip").c());
    check(pack_size_text(3u << 20) == "3 MB" && pack_size_text((u64)1536 << 20) == "1.5 GB" && pack_size_text(100) == "1 KB",
          "pack sizes", pack_size_text((u64)1536 << 20).c());
    check(path_for_ansi(lib.root.c()) == lib.root || !path_ansi_safe(lib.root.c()), "an ASCII packs folder is passed unchanged");

    // the after-play report ignores what packs forced
    p.set("image_usePrecompressedTextures", "0");
    p.set("image_useNormalCompression", "0");
    ApplyOptions ao;
    bool applied = q4_apply(in, p, ao).ok;
    Vec<Fix> fc;
    Fix f1; f1.cvar = "image_usePrecompressedTextures"; f1.value = "1"; fc.push(f1);
    Fix f2; f2.cvar = "image_useNormalCompression"; f2.value = "2"; fc.push(f2);
    q4_snapshot_force(fc);
    Q4Cfg snap, game;
    snap.load(q4r_paths().snapshot.c());
    game.load(path_join(in.dir.c(), "q4base\\Quake4Config.cfg").c());
    game.set_cvar("image_usePrecompressedTextures", "1");   // what the game saves after a session with packs
    game.set_cvar("image_useNormalCompression", "2");
    game.set_cvar("sensitivity", "3.25");
    Vec<Change> ch;
    q4_diff(snap, game, p, ch);
    bool forcedShown = false, sens = false;
    for (int i = 0; i < ch.n; i++) {
        if (ch[i].id.ieq("image_usePrecompressedTextures") || ch[i].id.ieq("image_useNormalCompression")) forcedShown = true;
        if (ch[i].id.ieq("sensitivity")) sens = true;
    }
    const char* sv1 = snap.cvar("image_usePrecompressedTextures");
    check(applied && sv1 && q4_value_eq(sv1, "1") && !forcedShown && sens, "values packs forced are not reported as game changes",
          Str::fmt("%d changes", ch.n).c());
    game.set_cvar("image_usePrecompressedTextures", "0");   // a later session without the launcher (the guard puts 0 back)
    game.set_cvar("image_useNormalCompression", "0");
    q4_diff(snap, game, p, ch);
    forcedShown = false;
    for (int i = 0; i < ch.n; i++)
        if (ch[i].id.ieq("image_usePrecompressedTextures") || ch[i].id.ieq("image_useNormalCompression")) forcedShown = true;
    check(!forcedShown, "a value back at the profile's is not reported either");
}

// ---- mod folders (fs_game), made in the fake install
static void make_mod(const Str& gameDir, const char* folder, const char* pak, const char* desc) {
    Str d = path_join(gameDir.c(), folder);
    fs_mkdirs(d.c());
    wipe(d.c());
    if (pak) fs_write_text(path_join(d.c(), pak).c(), Str("fake"));
    if (desc) fs_write_text(path_join(d.c(), "description.txt").c(), Str(desc));
}

static void mod_checks(const Q4Install& in, const Profile& p) {
    const DataPaths& P = q4r_paths();
    make_mod(in.dir, "testmod", "pak000.pk4", "Test Mod\r\nMade by the self-test.\r\n");
    make_mod(in.dir, "maps only", "maps.pk4", "\xEF\xBB\xBF" "Caf\xC3\xA9 Maps\r\n");   // UTF-8 with a BOM
    make_mod(in.dir, "ansimod", 0, "ANSI Caf\xE9\r\n");                                // the system code page
    make_mod(in.dir, "+plus", "pak000.pk4", 0);
    const char* odd = "Emoji\xF0\x9F\x98\x80";   // no ANSI code page has emoji, but UTF-8 has all
    make_mod(in.dir, odd, "pak000.pk4", 0);
    make_mod(in.dir, "notes", 0, 0);
    fs_write_text(path_join(path_join(in.dir.c(), "notes").c(), "readme.txt").c(), Str("not a mod"));
    make_mod(in.dir, "q4mp", "pak000.pk4", 0);   // the game's own multiplayer folder
    fs_delete(path_join(P.backups.c(), "testmod\\Quake4Config-original.cfg").c());

    Vec<ModFolder> mods;
    mod_folders_scan(in, mods);
    Str names;
    for (int i = 0; i < mods.n; i++) {
        if (i) names += ", ";
        names += mods[i].folder;
    }
    bool order = mods.n == 5 && mods[0].folder == "+plus" && mods[1].folder == "ansimod" && mods[2].folder == "maps only" &&
                 mods[3].folder == odd && mods[4].folder == "testmod";
    check(order, "mod folders are found, the game's own and folders without paks or a description are left out", names.c());
    if (!order) return;
    check(mods[4].title == "Test Mod" && mods[4].paks == 1 && mods[4].problem.empty() &&
          mods[4].description == "Test Mod\nMade by the self-test.", "a mod's title is the first line of its description.txt",
          mods[4].title.c());
    check(mods[2].title == "Caf\xC3\xA9 Maps" && mods[1].title == str_from_acp("ANSI Caf\xE9"),
          "descriptions in UTF-8 and in the system code page are read", (mods[2].title + " / " + mods[1].title).c());
    check(!mods[0].problem.empty() && mods[0].title == "+plus" && mods[2].problem.empty(),
          "a folder name Quake 4 would read as a command can't be started");
    check(mods[3].problem.empty() == path_ansi_safe(odd), "a folder name Quake 4 can't open can't be started",
          mods[3].problem.empty() ? "UTF-8 code page: it can" : mods[3].problem.c());
    check(mod_launch_args("testmod") == " +set fs_game testmod" && mod_launch_args("maps only") == " +set fs_game \"maps only\"" &&
          mod_launch_args("a+b") == " +set fs_game \"a+b\"" && mod_launch_args("Caf\xC3\xA9") == " +set fs_game \"Caf\xC3\xA9\"",
          "a mod starts with +set fs_game, quoted unless the name is plain", mod_launch_args("maps only").c());

    // the profile goes into the mod's own config, made from q4base's
    Str modDir = path_join(in.dir.c(), "testmod");
    Str modCfg = path_join(modDir.c(), "Quake4Config.cfg");
    Str baseCfg = path_join(path_join(in.dir.c(), "q4base").c(), "Quake4Config.cfg");
    Str baseBefore, baseSnapBefore;
    fs_read_text(baseCfg.c(), baseBefore);
    fs_read_text(P.snapshot.c(), baseSnapBefore);
    Q4Cfg base;
    base.load(baseCfg.c());
    Profile mp = p;
    mp.set("sensitivity", "3.5");
    ApplyOptions ao;
    ao.game = "testmod";
    ApplyResult ar = q4_apply(in, mp, ao);
    Q4Cfg mc;
    bool loaded = ar.ok && mc.load(modCfg.c());
    check(loaded && path_ieq(ar.configPath.c(), modCfg.c()) && q4_value_eq(mc.cvar("sensitivity") ? mc.cvar("sensitivity") : "", "3.5") &&
          count_kind(mc, CfgEntry::CVAR) >= count_kind(base, CfgEntry::CVAR),
          "a mod without a config gets q4base's with the profile in it", ar.error.c());
    check(fs_exists(path_join(modDir.c(), "config.spec").c()), "the mod gets the config.spec marker that stops hardware detection");
    Str baseAfter, baseSnapAfter, modSnap, modText;
    fs_read_text(baseCfg.c(), baseAfter);
    fs_read_text(P.snapshot.c(), baseSnapAfter);
    check(baseAfter == baseBefore && baseSnapAfter == baseSnapBefore, "starting a mod leaves q4base's config and snapshot alone");
    fs_read_text(P.modSnapshot.c(), modSnap);
    fs_read_text(modCfg.c(), modText);
    check(q4_snapshot_game() == "testmod" && path_ieq(q4_snapshot_path().c(), P.modSnapshot.c()) && modSnap == modText,
          "the after-play check reads the mod's config", q4_snapshot_game().c());

    // the game changes a setting and adds one of its own; the next start puts the setting back
    mc.set_cvar("sensitivity", "9", "seta");
    mc.set_cvar("q4r_selftest_modcvar", "1", "seta");
    mc.save(modCfg.c());
    Q4Cfg snap, now;
    snap.load(q4_snapshot_path().c());
    now.load(q4_user_file(in, "Quake4Config.cfg", q4_snapshot_game().c()).c());
    Vec<Change> ch;
    q4_diff(snap, now, mp, ch);
    check(ch.n == 1 && ch[0].id.ieq("sensitivity") && ch[0].game == "9", "a setting changed in the mod is reported",
          Str::fmt("%d changes", ch.n).c());
    ar = q4_apply(in, mp, ao);
    Q4Cfg mc2;
    mc2.load(modCfg.c());
    Str orig;
    bool backedUp = fs_read_text(ar.backupPath.c(), orig) && orig.find("q4r_selftest_modcvar") >= 0;
    check(ar.ok && q4_value_eq(mc2.cvar("sensitivity") ? mc2.cvar("sensitivity") : "", "3.5") && mc2.cvar("q4r_selftest_modcvar"),
          "the next start restores the setting and keeps the mod's own");
    check(backedUp && path_ieq(path_dir(ar.backupPath.c()).c(), path_join(P.backups.c(), "testmod").c()),
          "the mod's config is backed up once, in a folder of its own", ar.backupPath.c());
    ar = q4_apply(in, mp, ao);
    check(ar.ok && ar.backupPath.empty(), "and only once");

    // Quake 4 itself again: its own snapshot, and the mod's is dropped
    ApplyOptions bo;
    ar = q4_apply(in, p, bo);
    check(ar.ok && q4_snapshot_game().empty() && !fs_exists(P.modSnapshot.c()) && path_ieq(q4_snapshot_path().c(), P.snapshot.c()),
          "starting Quake 4 itself checks q4base's config again");
}

// ---------------------------------------------------------------- texture remaster
static u32 test_pixel(int x, int y, bool alpha) {
    u32 r = (u32)(x * 255 / 63), g = (u32)(y * 255 / 47), b = (u32)(((x ^ y) & 15) * 9 + 60);
    u32 a = alpha ? (u32)((x + y) * 255 / 110) : 255;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

static float mean_error(const Image& a, const Image& b, bool alpha) {
    if (a.w != b.w || a.h != b.h) return 1e9f;
    i64 sum = 0;
    for (int i = 0; i < a.px.n; i++)
        for (int c = 0; c < (alpha ? 32 : 24); c += 8) {
            int d = (int)((a.px.d[i] >> c) & 255) - (int)((b.px.d[i] >> c) & 255);
            sum += d < 0 ? -d : d;
        }
    return (float)(int)(sum >> 2) * 4.0f / (float)(a.px.n * (alpha ? 4 : 3));
}

static bool dds_round_trip(const Image& src, int format, Image& back) {
    Vec<Image> levels;
    levels.push(src);
    while (levels.back().w > 1 || levels.back().h > 1) {
        Image next;
        downsample_half(levels.back(), next);
        levels.push(mv(next));
    }
    Vec<u8> dds;
    DdsInfo di;
    return dds_encode(levels, format, dds) && dds_info(dds.d, dds.n, di) && di.format == format && di.w == src.w &&
           di.h == src.h && di.mips == levels.n && (u64)dds.n == dds_bytes(src.w, src.h, format) && dds_decode(dds.d, dds.n, back);
}

static void image_checks(const Str& root, const Q4Install& in) {
    say("---- texture tools");
    // SHA-256 (FIPS 180-2 vectors)
    u8 h[32];
    Sha256 s1;
    s1.update((const u8*)"abc", 3);
    s1.finish(h);
    Str abc = sha256_hex(h);
    Sha256 s2;
    s2.finish(h);
    Str empty = sha256_hex(h);
    Sha256 s3;
    Vec<u8> as;
    as.resize(1000);
    memset(as.d, 'a', as.n);
    for (int i = 0; i < 1000; i++) s3.update(as.d, as.n);
    s3.finish(h);
    Str million = sha256_hex(h);
    check(abc == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" &&
          empty == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" &&
          million == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "SHA-256 gives the standard results", abc.c());

    // PNG writing and reading
    Image img;
    img.alloc(64, 48);
    for (int y = 0; y < 48; y++) for (int x = 0; x < 64; x++) img.row(y)[x] = test_pixel(x, y, true);
    Str pngA = path_join(root.c(), "rgba.png"), pngC = path_join(root.c(), "rgb.png");
    Vec<u8> d;
    Image back, back2;
    bool rgba = png_write_rgba(pngA.c(), img) && fs_read(pngA.c(), d) && png_decode(d.d, d.n, back) && mean_error(img, back, true) == 0;
    bool rgb = png_write(pngC.c(), img) && fs_read(pngC.c(), d) && png_decode(d.d, d.n, back2) && mean_error(img, back2, false) == 0 &&
               (back2.px[5] >> 24) == 255;
    check(rgba && rgb, "PNG images are written and read back unchanged");

    // TGA writing (the remaster's high quality images)
    Vec<u8> t24, t32;
    Image b24, b32;
    tga_encode(img, false, t24);
    tga_encode(img, true, t32);
    bool tga = t24.n == 18 + 64 * 48 * 3 && t32.n == 18 + 64 * 48 * 4 && tga_decode(t24.d, t24.n, b24) &&
               mean_error(img, b24, false) == 0 && (b24.px[5] >> 24) == 255 && tga_decode(t32.d, t32.n, b32) && mean_error(img, b32, true) == 0;
    check(tga, "TGA images are written and read back unchanged, with and without alpha");

    // decompression: the fast inflater agrees with the old one on the game's own files
    Vec<Str> paks;
    q4_paks(in, "english", paks);
    int compared = 0, same = 0;
    bool headOk = true;
    for (int pi = 0; pi < paks.n && compared < 40; pi++) {
        Pk4 pk;
        if (!pk.open(paks[pi].c())) continue;
        int taken = 0;
        for (int i = 0; i < pk.entries.n && compared < 40 && taken < 8; i += 7) {
            const Pk4::Entry& e = pk.entries[i];
            if (e.method != 8 || e.usize < 2000 || e.usize > (4u << 20)) continue;
            Vec<u8> full, comp, old;
            if (!pk.read(i, full)) continue;
            compared++;
            taken++;
            // the old inflater, on the raw compressed bytes
            u8 lh[30];
            DWORD got = 0;
            OVERLAPPED ov;
            memset(&ov, 0, sizeof(ov));
            ov.Offset = e.offset;
            if (!ReadFile(pk.f, lh, 30, &got, &ov) || got != 30) continue;
            u32 dataAt = e.offset + 30 + (lh[26] | (lh[27] << 8)) + (lh[28] | (lh[29] << 8));
            comp.resize((int)e.csize);
            memset(&ov, 0, sizeof(ov));
            ov.Offset = dataAt;
            if (!ReadFile(pk.f, comp.d, e.csize, &got, &ov) || got != e.csize) continue;
            old.resize((int)e.usize);
            int outLen = 0;
            if (inflate_raw(comp.d, comp.n, old.d, old.n, &outLen) && outLen == old.n && full.n == old.n && memcmp(full.d, old.d, old.n) == 0) same++;
            Vec<u8> head;
            if (!pk.read_head(i, 100, head) || head.n != 100 || memcmp(head.d, full.d, 100) != 0) headOk = false;
        }
    }
    check(compared >= 20 && same == compared && headOk, "the fast inflater matches the old one, also for the start of a file",
          Str::fmt("%d of %d files", same, compared).c());

    // resizing
    Image flat, up, down, half;
    flat.alloc(37, 21);
    for (int i = 0; i < flat.px.n; i++) flat.px.d[i] = 0x80C04020u;
    resample(flat, 74, 42, RS_LANCZOS, up);
    resample(up, 13, 9, RS_LANCZOS, down);
    downsample_half(img, half);
    bool constant = true;
    for (int i = 0; i < up.px.n; i++) if (up.px.d[i] != 0x80C04020u) constant = false;
    for (int i = 0; i < down.px.n; i++) if (down.px.d[i] != 0x80C04020u) constant = false;
    u32 p00 = img.row(0)[0], p01 = img.row(0)[1], p10 = img.row(1)[0], p11 = img.row(1)[1];
    u32 avg = 0;
    for (int c = 0; c < 32; c += 8)
        avg |= ((((p00 >> c) & 255) + ((p01 >> c) & 255) + ((p10 >> c) & 255) + ((p11 >> c) & 255) + 2) >> 2) << c;
    check(constant && half.w == 32 && half.h == 24 && half.row(0)[0] == avg, "resizing keeps flat colour flat; halving averages 2x2 pixels");

    // block compression
    dxt_init();
    Image opaque = img;
    for (int i = 0; i < opaque.px.n; i++) opaque.px.d[i] |= 0xFF000000u;
    Image b1, b5, bn;
    bool e1 = dds_round_trip(opaque, DDS_DXT1, b1), e5 = dds_round_trip(img, DDS_DXT5, b5);
    float err1 = mean_error(opaque, b1, false), err5 = mean_error(img, b5, true);
    // a normal map: RXGB keeps x in alpha; decoding puts it back
    Image nm;
    nm.alloc(32, 32);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float nx = (float)(x - 16) / 40.0f, ny = (float)(y - 16) / 40.0f, nz = f_sqrt(1.0f - nx * nx - ny * ny);
            u32 r = (u32)f_iround(nx * 127 + 128), g = (u32)f_iround(ny * 127 + 128), b = (u32)f_iround(nz * 127 + 128);
            nm.row(y)[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    Vec<Image> lv;
    Image sw;
    sw.alloc(32, 32);
    for (int i = 0; i < nm.px.n; i++) {
        u32 v = nm.px.d[i];
        sw.px.d[i] = (((v >> 16) & 255) << 24) | (v & 0xFFFF);   // (x, y, z) -> (0, y, z, x)
    }
    lv.push(sw);
    Vec<u8> rx;
    bool en = dds_encode(lv, DDS_RXGB, rx) && dds_decode(rx.d, rx.n, bn);
    float errN = mean_error(nm, bn, false);
    // a flat block comes back exactly
    u32 flatPx[16], dec[16];
    for (int i = 0; i < 16; i++) flatPx[i] = 0xFF3C8AD2u;
    u8 blk[8];
    dxt_color_block(flatPx, 0xFFFF, true, blk);
    dxt_decode_block(blk, DDS_DXT1, dec);
    int flatErr = 0;
    for (int c = 0; c < 24; c += 8) {
        int dd = (int)((dec[0] >> c) & 255) - (int)((flatPx[0] >> c) & 255);
        flatErr += dd < 0 ? -dd : dd;
    }
    // the test image's blue is noise, hard for 4 colours a block: ImageMagick's cluster fit gets 3.88 on DXT1
    check(e1 && e5 && en && err1 < 4.5f && err5 < 4.5f && errN < 3.0f && flatErr <= 3,
          "DXT1, DXT5 and RXGB textures are made with their mip maps and decode closely",
          Str::fmt("mean error %.2f, %.2f, %.2f of 255; a flat block is off by %d", (double)err1, (double)err5, (double)errN, flatErr).c());

    // the encoder against the game's own textures: re-encoding one loses little
    int tried = 0, close = 0;
    float worst = 0;
    for (int pi = 0; pi < paks.n && tried < 8; pi++) {
        Pk4 pk;
        if (!pk.open(paks[pi].c())) continue;
        int taken = 0;
        for (int i = 0; i < pk.entries.n && tried < 8 && taken < 2; i += 13) {
            Str n = pk.entries[i].name.lower();
            if (!n.ends_with(".dds") || pk.entries[i].usize > (1u << 20)) continue;
            Vec<u8> dd;
            DdsInfo di;
            Image ref, again;
            if (!pk.read(i, dd) || !dds_info(dd.d, dd.n, di) || (di.format != DDS_DXT1 && di.format != DDS_DXT5) || di.w < 64 || di.h < 64 ||
                !dds_decode(dd.d, dd.n, ref))
                continue;
            tried++;
            taken++;
            if (di.format == DDS_DXT1) for (int k = 0; k < ref.px.n; k++) ref.px.d[k] |= 0xFF000000u;
            if (!dds_round_trip(ref, di.format, again)) continue;
            float e = mean_error(ref, again, di.format == DDS_DXT5);
            if (e > worst) worst = e;
            if (e < 2.5f) close++;
        }
    }
    check(tried >= 4 && close == tried, "the game's textures survive being compressed again",
          Str::fmt("%d of %d, worst mean error %.2f of 255", close, tried, (double)worst).c());

    // a pack written file by file reads back
    Str zp = path_join(root.c(), "writer.pk4");
    Pk4Writer w;
    Vec<u8> big;
    big.resize(300000);
    for (int i = 0; i < big.n; i++) big.d[i] = (u8)(i * 7 + (i >> 9));
    bool wrote = w.open(zp.c()) && w.add("textures/a.dds", big.d, (u32)big.n) && w.add("q4reborn/pack.ini", "[pack]\nname=x\n", 14) && w.finish();
    Pk4 rd;
    Vec<u8> got1, got2;
    bool readOk = wrote && rd.open(zp.c()) && rd.entries.n == 2 && rd.read(rd.find("textures/a.dds"), got1) && got1.n == big.n &&
                  memcmp(got1.d, big.d, big.n) == 0 && rd.read(rd.find("q4reborn/pack.ini"), got2) && got2.n == 14;
    rd.close();
    check(readOk, "a pack written file by file reads back");
    fs_delete(zp.c());
    fs_delete(pngA.c());
    fs_delete(pngC.c());
}

// A template and materials that use it the ways Quake 4's do.
static const char* const TEST_GUIDES =
    "// as in guides/*.guide\n"
    "guide test_generic( TextureParm, BumpScale ) {\n"
    "\tqer_editorimage\tTextureParm_d\n"
    "\tdiffusemap\tTextureParm_d.tga\n"
    "\tbumpmap\taddnormals( TextureParm_local.tga, heightmap( TextureParm_h.tga, BumpScale ) )\n"
    "\tspecularmap\tTextureParm_s\n"
    "}\n"
    "inlineGuide test_glow( GlowParm ) {\n"
    "\t{\n\t\tblend add\n\t\tmap GlowParm_glow\n\t}\n"
    "}\n"
    "inlineGuide test_glow( GlowParm ) {   // defined again: the first one counts\n"
    "\t{\n\t\tblend add\n\t\tmap GlowParm_other\n\t}\n"
    "}\n";
static const char* const TEST_MATERIALS =
    "\xEF\xBB\xBF"   // a UTF-8 byte order mark: white space to the game
    "table test_table { { 0, 1 } }\n"
    "guide textures/test/wall test_generic( \"textures/test/wall\", 4 )\n"
    "textures/test/panel\n"
    "{\n"
    "\t/* a comment with { braces } */\n"
    "\tinlineGuide test_glow( \"textures/test/panel\" )\n"
    "\t{\n\t\tblend diffusemap\n\t\tmap textures/test/panel_d.tga\n\t}\n"
    "\t{\n\t\tblend add\n\t\tmap models/test/flare.tga\n\t\thighquality\n\t}\n"
    "\t{\n\t\tcubemap env/test_sky\n\t}\n"
    "\t{\n\t\tblend specularmap\n\t\tmap downsize( textures/test/panel_s, 1 )\n\t}\n"
    "\t{\n\t\tfragmentMap 0 forceHighQuality textures/test/panel_ramp\n\t}\n"
    "\t{\n\t\tfragmentMap 1 linear textures/test/haze_local\n\t}\n"           // unit 1: a normal map
    "\t{\n\t\tfragmentMap 2 mirroredrepeat dsdt textures/test/offsets\n\t}\n"   // offsets, not a picture
    "\t{\n\t\tblend add\n\t\tmap heightmap( textures/test/glass_h, 2 )\n\t}\n"   // a normal map in any stage
    "\t{\n\t\tblend add\n\t\tmap textures/test/upper_d.TGA\n\t}\n"
    "\t{\n\t\tfragmentMap\n\t}\n"   // broken: nothing after it in the stage
    "\tbumpmap textures/test/wall_d    // the same image again: the highest depth wins\n"
    "}\n"
    "material textures/test/glass {\n"
    "\t{\n\t\tmap textures/test/wall_h\n\t\tuncompressed\n\t}\n"
    "}\n";

static void material_checks() {
    say("---- materials");
    MtrScan ms;
    ms.add_guides(TEST_GUIDES, str_len(TEST_GUIDES));
    ms.add_materials(TEST_MATERIALS, str_len(TEST_MATERIALS));
    ms.finish();
    struct Want { const char* program; int depth; bool high, plain, input; const char* dds; };
    static const Want W[] = {
        { "textures/test/wall_d", TD_BUMP, false, true, false, "textures/test/wall_d.dds" },
        { "addnormals( textures/test/wall_local, heightmap( textures/test/wall_h, 4))", TD_BUMP, false, false, false,
          "progimg/addnormals/textures/test/wall_local_heightmap__textures_test_wall_h_4.dds" },
        { "textures/test/wall_s", TD_SPECULAR, false, true, false, "textures/test/wall_s.dds" },
        { "textures/test/panel_glow", TD_DEFAULT, false, true, false, "textures/test/panel_glow.dds" },
        { "textures/test/panel_d", TD_DIFFUSE, false, true, false, "textures/test/panel_d.dds" },
        { "models/test/flare", -1, true, true, false, "models/test/flare.dds" },
        { "downsize( textures/test/panel_s, 1)", TD_SPECULAR, false, false, false, "progimg/downsize/textures/test/panel_s_1.dds" },
        { "textures/test/panel_ramp", -1, true, true, false, "textures/test/panel_ramp.dds" },
        { "textures/test/haze_local", TD_BUMP, false, true, false, "textures/test/haze_local.dds" },
        { "heightmap( textures/test/glass_h, 2)", TD_BUMP, false, false, false, "progimg/heightmap/textures/test/glass_h_2.dds" },
        { "textures/test/upper_d", TD_DEFAULT, false, true, false, "textures/test/upper_d.dds" },
        { "textures/test/wall_h", -1, true, true, true, "textures/test/wall_h.dds" },
    };
    Str wrong;
    for (int i = 0; i < COUNTOF(W); i++) {
        int k = ms.imageIdx.get(W[i].program);
        const MtrImage* m = k >= 0 ? &ms.images[k] : 0;
        if (!m || m->depth != W[i].depth || m->high != W[i].high || m->plain != W[i].plain || m->input != W[i].input ||
            mtr_dds_name(W[i].program) != W[i].dds)
            wrong += Str::fmt("; %s", W[i].program);
    }
    bool subj = mtr_subject(W[1].program) == "textures/test/wall_local" && mtr_subject(W[0].program) == "textures/test/wall_d";
    // a program nested deeper than any material's is refused, not followed down the stack
    Str deep = "textures/test/deep { { map ";
    for (int i = 0; i < 40; i++) deep += "makealpha( ";
    deep += "textures/test/x";
    for (int i = 0; i < 40; i++) deep += " )";
    deep += " } }";
    MtrScan ds;
    ds.add_materials(deep.c(), deep.len());
    bool deepOk = ds.images.n == 0 && ds.unparsed == 1;
    // the broken fragmentMap stage is the one that doesn't parse
    check(ms.images.n == COUNTOF(W) && wrong.empty() && subj && ms.materials == 3 && ms.expanded == 2 && ms.unparsed == 1 &&
              ms.missing == 0 && deepOk,
          "materials, their templates and image programs are read the way the game reads them",
          Str::fmt("%d images, %d materials, %d templates used, %d unparsed%s%s", ms.images.n, ms.materials, ms.expanded, ms.unparsed,
                   deepOk ? "" : "; a deep program was followed", wrong.c()).c());
}

// In a plan dump ("job <target> <fmt> <game fmt> <game size> <size> <recipe>"),
// the jobs for .dds files the game ships (game fmt not "-") and how many of
// those have a recipe starting with op.
static void shipped_jobs(const Str& plan, const char* op, int& shipped, int& withOp) {
    shipped = withOp = 0;
    const char* s = plan.c();
    while (*s) {
        const char* e = s;
        while (*e && *e != '\n') e++;
        if (e - s > 4 && str_nicmp(s, "job ", 4) == 0) {
            const char* f[6];   // the fields after "job "
            const char* q = s + 4;
            int k = 0;
            for (; k < 6 && q < e; k++) {
                f[k] = q;
                while (q < e && *q != ' ') q++;
                q++;
            }
            if (k == 6 && !(f[2][0] == '-' && f[2][1] == ' ')) {
                shipped++;
                if (str_nicmp(f[5], op, str_len(op)) == 0) withOp++;
            }
        }
        s = *e ? e + 1 : e;
    }
}

static bool wait_preview(RmBrowser* b, Vec<RmEntry>& list, RmComparison& image, Str& err) {
    double start = sys_time();
    while (b && sys_time() - start < 40) {
        if (rm_poll(b, list, image, err)) return err.empty();
        Sleep(10);
    }
    return false;
}

static void engine_checks(const Str& root, const Q4Install& retail) {
    say("---- openQ4");
    const Str tmp = path_join(root.c(),Str::fmt("engine test %u-%u",GetCurrentProcessId(),(unsigned)sys_time()).c());
    const Str dir = path_join(tmp.c(),"Windows x64");
    const Str base = path_join(dir.c(),"baseoq4");
    const Str data = path_join(tmp.c(),"Reborn data");
    const Str home = oq_home(data.c());
    const Str startup = path_join(home.c(),"baseoq4\\autoexec.cfg");
    fs_mkdirs(base.c());
    auto add = [&](const char* file, const char* contents = "fixture") {
        return fs_write_text(path_join(dir.c(),file).c(),Str(contents));
    };

    OqInstall pkg = oq_inspect(base.c());
    check(!pkg.ok() && pkg.problem.find(OQ_CLIENT) >= 0, "missing openQ4 client identifies the right executable");
    add(OQ_CLIENT);
    add("VERSION.txt","openQ4 v0.15.0\n");
    add("OpenAL32.dll");
    add("renderer-gl_x64.dll");
    add("baseoq4\\game-mp_x64.dll");
    add("baseoq4\\game-sp_x64.dll");
    add("baseoq4\\mod.json");
    add("baseoq4\\pak0.pk4");
    add("baseoq4\\pak1.pk4");
    add("baseoq4\\pak2.pk4","");
    pkg = oq_inspect(dir.c());
    check(pkg.client && !pkg.modules && pkg.problem.find("renderer-vk") >= 0, "openQ4 checks both renderer modules");
    add("renderer-vk_x64.dll");
    pkg = oq_inspect(dir.c());
    check(pkg.modules && !pkg.content && pkg.problem.find("pak2.pk4") >= 0, "openQ4 flags empty or missing content");
    add("baseoq4\\pak2.pk4");
    pkg = oq_inspect(base.c());
    check(pkg.ok() && pkg.dir == dir && pkg.version == "0.15.0", "selecting baseoq4 finds the package root and version");

    OqInstall rechecked = oq_detect("",dir.c());
    check(rechecked.ok() && rechecked.dir == dir,"Detect rechecks a repaired custom openQ4 folder first");

    bool voices = false;
    Q4Install game;
    game.ok = true;
    game.dir = dir;
    fs_mkdirs(path_join(dir.c(),"q4base").c());
    for (int i = 1; i <= 21; ++i) add(Str::fmt("q4base\\pak%03d.pk4",i).c());
    check(oq_game_data(game,&voices).find("pak022.pk4") >= 0, "missing retail data identifies the specific game archive");
    add("q4base\\pak022.pk4");
    add("q4base\\zpak_english_01.pk4");
    check(oq_game_data(game,&voices).empty() && !voices, "a language patch alone is not a voice archive");
    add("q4base\\zpak_french.pk4");
    check(oq_game_data(game,&voices).empty() && voices, "retail data accepts a non-English voice archive");

    Ini ini;
    OqSettings s;
    oq_read(ini,s);
    Str cmd, err;
    check(!s.active && !oq_command(s,retail,data.c(),cmd,err) && cmd.empty(), "an existing retail setup stays on Quake 4");
    s.active = true;
    s.dir = base;
    Str expected = Str::fmt("\"%s\" +set fs_basepath \"%s\" +set fs_homepath \"%s\" +set fs_savepath \"%s\"",
                            pkg.exe.c(),retail.dir.c(),home.c(),home.c());
    check(oq_command(s,retail,data.c(),cmd,err) && cmd == expected && !fs_dir_exists(home.c()),
          "default openQ4 command quotes each path and leaves first-run settings alone",err.c());
    s.values[OQ_API] = 2;
    oq_set_look(s,OQ_ENHANCED);
    oq_write(ini,s);
    OqSettings loaded;
    oq_read(ini,loaded);
    check(loaded.active && loaded.dir == base && str_ieq(oq_look_name(loaded),"Enhanced") &&
          oq_command(loaded,retail,data.c(),cmd,err) && cmd == expected +
          " +set r_renderApi vulkan +set r_shadows 1 +set r_useShadowMap 1 +set r_shadowMapFilterMode 2"
          " +set r_shadowMapPointLights 1 +set r_shadowMapCSM 1 +set r_ssao 1 +set r_ssaoMethod 2"
          " +set r_postAA 3 +set r_bloom 1 +set r_motionBlur 0",
          "Enhanced round trip uses only openQ4 launch options and keeps the renderer");

    OqTest draft;
    draft.draft = loaded;
    draft.token = "Q4R_TEST_42_17";
    const Str init = "Q4R_TEST_42_17\n--- Common Initialization Complete ---\r\nGL_RENDERER: Example GPU\r\n";
    const Str api = "Renderer API: requested=vulkan active=vulkan disposition=module\n";
    const Str settings =
        "\"r_shadows\" is:\"1\"^7 default:\"1\"\n\"r_useShadowMap\" is:\"1\"^7 default:\"0\"\n"
        "\"r_shadowMapFilterMode\" is:\"2\"\n\"r_shadowMapPointLights\" is:\"1\"\n\"r_shadowMapCSM\" is:\"1\"\n"
        "\"r_ssao\" is:\"1\"\n\"r_ssaoMethod\" is:\"2\"\n\"r_postAA\" is:\"3\"\n\"r_bloom\" is:\"1\"\n";
    const Str finish = "\"r_motionBlur\" is:\"0\"^7 default:\"1\"\nQ4R_TEST_42_17 \r\n";
    OqTest report = draft;
    Str queries = oq_test_queries(draft);
    Str diagnostics = oq_test_args(draft);
    check(diagnostics.find("+set r_hiddenWindow 1") >= 0 && diagnostics.find("+gfxInfo +path") >= 0 &&
          queries.find("r_shadowMapCSM\r\nr_ssao\r\nr_ssaoMethod\r\n") >= 0 &&
          diagnostics.find("+exec Q4R_TEST_42_17.cfg") >= 0 &&
          diagnostics.ends_with("+echo Q4R_TEST_42_17 +quit") && cmd.find("+quit") < 0,
          "only diagnostic launches request a hidden window, active options and automatic exit");
    oq_test_read(report,init+api+settings+finish,0);
    check(report.status == OQT_OK && report.renderer == "Vulkan" && report.device == "Example GPU" &&
          report.matched == 5 && report.effects == 5,"startup check confirms all explicit visual arguments");
    report = draft;
    oq_test_read(report,init+"Renderer API: requested=vulkan active=gl disposition=module\n"+settings+finish,0);
    check(report.status == OQT_WARNING && report.renderer == "OpenGL","report the actual renderer on fallback");
    report = draft;
    oq_test_read(report,init+api+settings+"\"r_motionBlur\" is:\"1\"^7 default:\"0\"\nQ4R_TEST_42_17\n",0);
    check(report.status == OQT_WARNING && report.matched == 4 && report.note.find("Motion blur") >= 0 &&
          report.checks.back().actual == "1" && report.checks.back().expected == "0" && !report.checks.back().matches(),
          "check current settings independently of printed defaults");
    report = draft;
    oq_test_read(report,init+api+"+echo Q4R_TEST_42_17\nQ4R_TEST_42_170\n",0);
    check(report.status == OQT_FAILED && !report.completed, "stale or partial test markers cannot pass");
    report = draft;
    oq_test_read(report,init+api+settings+finish,1);
    check(report.status == OQT_FAILED, "even a complete report requires a clean process exit");
    report = OqTest();
    report.token = draft.token;
    oq_test_read(report,init+api+finish,0);
    check(report.status == OQT_OK && !report.effects,"In game leaves visual settings out of verification");
    OqSettings advanced = loaded;
    advanced.values[OQ_CAP] = 3;
    oq_set_detail(advanced,OQ_BALANCED);
    check(oq_visual_name(advanced) == "Enhanced + Balanced" && advanced.values[OQ_API] == 2 &&
          advanced.values[OQ_SCALE] == 2 && advanced.values[OQ_CAP] == 3 &&
          oq_command(advanced,retail,data.c(),cmd,err) && cmd.find("+set r_screenFraction 85") >= 0 &&
          cmd.find("+set r_rendererSSR 0") >= 0 && cmd.find("+set com_maxfps 144") >= 0,
          "Balanced sets 85 percent scale without touching the renderer, main look or frame cap");
    oq_set_detail(advanced,OQ_CINEMATIC);
    oq_write(ini,advanced);
    oq_read(ini,advanced);
    check(oq_visual_name(advanced) == "Enhanced + Cinematic" && oq_command(advanced,retail,data.c(),cmd,err) &&
          cmd.find("+set r_rendererSSR 1 +set r_rendererSSGI 1") >= 0 && cmd.find("+set r_temporalAA 1") >= 0 &&
          cmd.find("+set r_screenFraction 100") >= 0 && cmd.find("+set r_rendererModernQuality 1") >= 0 &&
          cmd.find("r_rendererModernQuality",cmd.find("r_rendererModernQuality")+1) < 0,
          "Cinematic survives a settings round trip with one shared lighting switch");
    advanced.values[OQ_SCALE] = 4;
    OqTest full;
    full.draft = advanced;
    full.token = draft.token;
    Str all = oq_test_queries(full);
    check(oq_detail(advanced) == OQ_TUNED && full.checks.n == 28 && all.find("r_dynamicResolutionMinScale\r\n") >= 0 &&
          all.find("com_maxfps\r\n") >= 0 && all.find("+") < 0 && all.find(" ") < 0 &&
          oq_test_args(full) == diagnostics, "all advanced queries fit in a single test-only command");
    Str values;
    for (const OqCheck& item : full.checks)
        values += Str::fmt("\"%s\" is:\"%s\"\n",item.key.c(),item.expected.c());
    oq_test_read(full,init+api+values+finish,0);
    check(full.status == OQT_OK && full.effects == 17 && full.matched == 17,
          "one check per option including multi-variable effects and duplicate client output");
    Str blockedLights;
    for (const OqCheck& item : full.checks)
        blockedLights += Str::fmt("\"%s\" is:\"%s\"\n",item.key.c(),item.lightingMaster() ? "0" : item.expected.c());
    report = full;
    oq_test_read(report,init+api+blockedLights+finish,0);
    check(report.status == OQT_WARNING && report.effects == 17 && report.matched == 14 &&
          report.note.find("Volumetrics, Reflections, Bounce light") >= 0,
          "an inactive shared lighting switch invalidates all three enabled effects");
    report = full;
    oq_test_read(report,init+api+settings+finish,0);
    check(report.status == OQT_WARNING && report.effects == 17 && report.matched == 5 &&
          !report.checks.back().reported && !report.checks.back().matches(),
          "the report distinguishes a missing advanced value from a confirmed setting");
    oq_set_detail(advanced,OQ_INHERIT);
    check(oq_detail(advanced) == OQ_INHERIT && advanced.values[OQ_CAP] == 0 &&
          oq_visual_name(advanced) == "Enhanced" && advanced.values[OQ_API] == 2,
          "advanced reset clears the cap and keeps main controls");
    advanced.values[OQ_BOUNCE] = 2;
    check(oq_option_args(advanced,OQ_BOUNCE) == " +set r_rendererModernQuality 1 +set r_rendererSSGI 1",
          "bounce light independently enables the lighting master");
    oq_set_look(advanced,OQ_DEFAULT);
    check(oq_command(advanced,retail,data.c(),cmd,err) && cmd == expected,
          "main Reset clears the renderer and both sets of overrides");
    oq_set_look(s,OQ_CLASSIC);
    check(oq_command(s,retail,data.c(),cmd,err) && cmd == expected +
          " +set r_renderApi vulkan +set r_shadows 1 +set r_useShadowMap 0 +set r_ssao 0"
          " +set r_postAA 2 +set r_bloom 0 +set r_motionBlur 0", "Classic keeps stencil shadows and high SMAA");
    oq_set_look(s,OQ_DEFAULT);
    oq_write(ini,s);
    ini.set_int("openQ4","renderer",99);
    ini.set_int("openQ4","occlusion",-1);
    ini.set_int("openQ4","renderScale",5);
    ini.set_int("openQ4","reflections",-2);
    oq_read(ini,s);
    check(oq_command(s,retail,data.c(),cmd,err) && cmd == expected, "Reset and invalid values defer to openQ4");
    s.dir = dir + "\" +exec bad.cfg";
    check(!oq_command(s,retail,data.c(),cmd,err) && cmd.empty(), "openQ4 rejects malformed paths");
    s.dir = dir;
    Str overlap = path_join(base.c(),"settings");
    check(!oq_command(s,retail,overlap.c(),cmd,err) && !oq_command(s,retail,path_join(retail.dir.c(),"q4base").c(),cmd,err),
          "openQ4 profile cannot overlap engine or retail content");
    Str contents;
    check(oq_prepare(data.c(),err) && fs_read_text(startup.c(),contents) && contents.find("//") == 0 &&
          contents.find("q4reborn.cfg") < 0, "openQ4 gets an independent startup file before first launch");
    Str mine = "// personal openQ4 settings\r\nseta sys_lang english\r\n";
    check(fs_write_text(startup.c(),mine) && oq_prepare(data.c(),err) && fs_read_text(startup.c(),contents) && contents == mine,
          "a player's existing openQ4 autoexec is preserved byte for byte");
}

static void visual_pack_checks(const Str& root, const Q4Install& retail) {
    say("---- openQ4 visual packs");
    Str data = path_join(root.c(),Str::fmt("visuals %u-%u",GetCurrentProcessId(),(unsigned)(sys_time()*1000)).c());
    if (!CreateDirectoryW(WBuf(data),0)) { check(false,"create a private visual pack fixture"); return; }
    PackLibrary lib;
    pack_library_init(lib,data.c());
    fs_mkdirs(lib.onDir.c());
    fs_mkdirs(lib.offDir.c());
    Str cache = oq_cache(data.c()), base = path_join(cache.c(),"baseoq4");
    Str a = path_join(lib.onDir.c(),"010_overlays.pk4");
    Str b = path_join(lib.offDir.c(),"004_surfaces.pk4");
    Str mixed = path_join(lib.onDir.c(),"020_mixed.pk4");
    Str broken = path_join(lib.offDir.c(),"030_wrapped.pk4");
    Vec<Image> mip;
    for (int size = 4; size; size /= 2) {
        Image& im = mip.push();
        im.alloc(size,size);
        for (int i = 0; i < im.px.n; i++) im.px[i] = rgba(25,115,182,133);
    }
    Vec<Pk4File> files;
    auto image = [&](const char* path,int fmt) {
        Pk4File& file = files.push();
        file.name = path;
        dds_encode(mip,fmt,file.data);
    };
    image("textures/panel.dds",DDS_DXT1);
    image("gfx/effects/steam.dds",DDS_DXT5);
    image("progimg/addnormals/panel_local.dds",DDS_RXGB);
    add_file(files,"q4reborn/pack.ini","[pack]\nname=Overlay surfaces\n");
    pk4_write_stored(a.c(),files);
    files.clear();
    Pk4File& file = files.push();
    file.name = "gfx/lights/pool.tga";
    tga_encode(mip[0],false,file.data);
    pk4_write_stored(b.c(),files);
    image("TEXTURES\\PANEL.dds",DDS_DXT5);
    Str extra = path_join(lib.offDir.c(),"001_detail.pk4");
    pk4_write_stored(extra.c(),files);
    add_file(files,"autoexec.cfg","// unintended config");
    pk4_write_stored(mixed.c(),files);
    files.clear();
    image("textures/../invalid.dds",DDS_DXT1);
    pk4_write_stored(broken.c(),files);
    pack_scan(lib,false);
    int i = pack_find_id(lib,"overlays");
    check(i >= 0 && !oq_pack_problem(lib.packs[i]) && lib.packs[i].ddsFiles == 3 && lib.packs[i].programFiles == 1,
          "texture-only DDS pack counts direct and precomputed images separately");
    OqSettings s;
    s.active = true;
    s.dir = path_join(data.c(),"client");
    OqPacks& sel = s.packs;
    sel.ids.push(Str("surfaces"));
    sel.ids.push(Str("overlays"));
    Str err,cmd;
    bool dds = false;
    check(oq_mount(sel,data.c(),dds,err) && !fs_dir_exists(cache.c()) &&
          oq_command(s,retail,data.c(),cmd,err) && cmd.find("fs_cachepath") < 0,
          "suspended visual packs leave the filesystem and launch command alone");
    sel.enabled = true;
    OqPacks order = sel;
    order.ids.push(Str("detail"));
    OqOverlap result;
    oq_pack_conflicts(order,lib,result);
    check(!result.partial && result.shared == 2 && result.rows.n == 3 && result.rows[2].overridden == 2 &&
          result.rows[2].winner == 0 && result.rows[2].path == "gfx/lights/pool.tga",
          "conflicts fold case and slash direction and identify the higher priority pack");
    order.ids.remove(2);
    order.ids.insert(0,Str("detail"));
    oq_pack_conflicts(order,lib,result);
    check(result.shared == 2 && result.rows[0].overridden == 0 && result.rows[1].winner == 0 &&
          result.rows[2].winner == 0 && result.rows[2].path == "textures/panel.dds",
          "changing the order updates both winners without renaming retail packs");
    Ini ini;
    oq_write(ini,s);
    OqSettings restored;
    oq_read(ini,restored);
    check(restored.packs.active() && restored.packs.ids.n == 2 && restored.packs.ids[0] == "surfaces" &&
          restored.packs.ids[1] == "overlays" && oq_command(restored,retail,data.c(),cmd,err) &&
          cmd.find((" +set fs_cachepath \"" + cache + "\"").c()) >= 0 && cmd.find("fs_devpath") < 0,
          "openQ4 remembers its own highest-first order and quotes the private cache");
    const char* invalid[] = {"mixed","wrapped","missing"};
    for (const char* id : invalid) {
        sel.ids.push(Str(id));
        check(!oq_mount(sel,data.c(),dds,err) && !err.empty() && !fs_dir_exists(cache.c()),
              "invalid selection rejected before mounting anything",id);
        sel.ids.pop();
    }
    if (oq_unsupported()) return;
    Str scratch = path_join(data.c(),"checks");
    OqTest draft;
    draft.requested = 2;
    draft.token = "DONE";
    if (oq_mount(sel,scratch.c(),dds,err,data.c(),&draft.paths) && draft.paths.n == 2) {
        Str header = "--- Common Initialization Complete ---\nGL_RENDERER: Test GPU\nRenderer API: requested=best active=gl disposition=module\nCurrent search path:\n";
        Str first = draft.paths[0]+" (1 files)\n", second = draft.paths[1]+" (4 files)\n";
        OqTest report = draft;
        oq_test_read(report,header+first+second+"DONE\n",0);
        check(report.status == OQT_OK && report.seen == 2 && report.ordered && !fs_dir_exists(cache.c()),
              "test links use a separate cache and the player's exact priority");
        report = draft;
        oq_test_read(report,header+second+first+"DONE\n",0);
        check(report.status == OQT_WARNING && !report.ordered,"warn when the client lists archives in reverse");
        report = draft;
        oq_test_read(report,header+first+first+"D:\\other\\"+path_file(draft.paths[1].c())+" (4 files)\nDONE\n",0);
        check(report.status == OQT_WARNING && report.seen == 1,"duplicate and unrelated paths cannot mask missing archives");
        check(oq_unmount(scratch.c()) && fs_exists(a.c()) && fs_exists(b.c()),"test cleanup keeps both source archives");
    } else check(false,"create scratch test links",err.c());
    bool ok = oq_mount(sel,data.c(),dds,err);
    Vec<Str> names;
    fs_list(base.c(),names,false);
    check(ok && dds && names.n == 2,"link a retail-disabled pack above a retail-enabled pack",err.c());
    if (!ok || names.n != 2) return;
    Pk4 pk;
    Vec<u8> bytes;
    Image decoded;
    ok = pk.open(path_join(base.c(),names[0].c()).c()) && pk.entries.n == 4 &&
         pk.read(pk.find("progimg/addnormals/panel_local.dds"),bytes) && dds_decode(bytes.d,bytes.n,decoded);
    pk.close();
    ok = ok && pk.open(path_join(base.c(),names[1].c()).c()) && pk.entries.n == 1 &&
         pk.read(pk.find("gfx/lights/pool.tga"),bytes) && tga_decode(bytes.d,bytes.n,decoded);
    pk.close();
    check(ok && fs_exists(a.c()) && fs_exists(b.c()),"cache order and decoded images match the selected sources");
    sel.ids.pop();
    check(oq_mount(sel,data.c(),dds,err) && !dds && fs_list(base.c(),names,false) && names.n == 1,
          "recover stale links after closing on Play and leave DDS settings alone for TGA");
    if (!names.n) return;
    Str linked = path_join(base.c(),names[0].c());
    Str sentinel = "a separate file at an old link name",read;
    ok = DeleteFileW(WBuf(linked)) && fs_write_text(linked.c(),sentinel);
    check(ok && !oq_unmount(data.c()) && !oq_mount(sel,data.c(),dds,err) &&
          fs_read_text(linked.c(),read) && read == sentinel && fs_exists(b.c()),
          "unrelated replacements survive cleanup and prevent a partial launch");
    if (ok) fs_delete(linked.c());
    check(oq_mount(sel,data.c(),dds,err) && oq_unmount(data.c()) && fs_list(base.c(),names,false) &&
          !names.n && fs_exists(a.c()) && fs_exists(b.c()),"unmount removes only temporary links");
    pk4_write_stored(b.c(),files);
    check(!oq_mount(sel,data.c(),dds,err),"re-check pack contents when an archive changes after selection");
}

static void atmosphere_checks(const Str& root, const Q4Install& game) {
    say("---- Atmosphere");
    Image ramp, result;
    ramp.alloc(256,1);
    for (int i = 0; i < 256; ++i) ramp.px[i] = rgba(i,i,i,255-i);
    light_grade(ramp,LightMix(),result);
    check(!memcmp(ramp.px.d,result.px.d,256*4),"neutral power, spread and warmth preserve every input level");
    bool pass = true;
    for (int s = -100; s <= 100; s += 50) for (int t = -100; t <= 100; t += 50) {
        light_grade(ramp,{100,s,t},result);
        pass &= result.px[0] == ramp.px[0];
        for (int i = 1; i < 256; i++) {
            u32 a = result.px[i-1], b = result.px[i];
            pass &= col_r(a) <= col_r(b) && col_g(a) <= col_g(b) && col_b(a) <= col_b(b) && col_a(b) == 255-i;
        }
    }
    check(pass,"spread and warmth preserve black cutouts, alpha and channel order");
    light_grade(ramp,LIGHT_LOOKS[0].mix,result);
    bool warm = col_r(result.px[128]) > col_b(result.px[128]);
    light_grade(ramp,LIGHT_LOOKS[1].mix,result);
    check(warm && col_r(result.px[128]) < col_b(result.px[128]),"Foundry and Cold Steel shift neutral light in opposite directions");

    Vec<LightMap> maps;
    Str err;
    volatile LONG stop = 1;
    check(!light_scan(game,"english",maps,err,&stop) && !maps.n,"a cancelled scan yields no partial list");
    bool ok = light_scan(game,"english",maps,err);
    check(ok && maps.n >= 8,"room and fixture projections found in the game archives",Str::fmt("%d maps",maps.n).c());
    if (!ok) return;
    Str folder = path_join(root.c(),Str::fmt("lights-%u-%u",GetCurrentProcessId(),(unsigned)(sys_time()*1000)).c());
    if (!CreateDirectoryW(WBuf(folder),0)) { check(false,"create an isolated lighting library"); return; }
    PackLibrary lib;
    pack_library_init(lib,folder.c());
    lib.recycle = false;
    LightMix mix = LIGHT_LOOKS[0].mix, read;
    check(!light_install(lib,maps,LightMix(),0,0,err) && !light_install(lib,maps,{150,0,0},0,0,err),
          "neutral and out-of-range recipes cannot overwrite a pack");
    ok = light_install(lib,maps,mix,0,0,err);
    check(ok && lib.packs.n == 1 && lib.packs[0].enabled && !lib.packs[0].dds &&
          lib.packs[0].textures == maps.n && light_recipe(lib.packs[0],read) && read == mix,
          "the lighting pack enables in the scratch library with its editable settings",err.c());
    if (!ok || lib.packs.n != 1) return;
    int order = lib.packs[0].order;
    Pk4 z;
    ok = z.open(lib.packs[0].path.c()) && z.entries.n == maps.n+1;
    for (int i = 0; ok && i < maps.n; i++) {
        Vec<u8> bytes;
        Image packed;
        const LightMap& m = maps[i];
        light_grade(m.original,mix,result);
        ok = z.read(z.find(m.path.c()),bytes) && tga_decode(bytes.d,bytes.n,packed) &&
            packed.w == result.w && packed.h == result.h && !memcmp(packed.px.d,result.px.d,result.px.n*4);
    }
    check(ok && z.find("gfx/lights/flashlight5.tga") < 0 && z.find("gfx/lights/fog_circle_01.tga") < 0 &&
          z.find("gfx/lights/squarelight1a.tga") < 0,"every packed light matches its preview and excludes fog, falloff strips and flashlight");
    z.close();
    Str args;
    Vec<Fix> forced;
    check(pack_launch_args(lib,args,forced,err) && args.find("fs_devpath") >= 0 && !forced.n,
          "Atmosphere loads through the library without forcing texture compression");
    if (!oq_unsupported()) {
        OqPacks lights;
        lights.enabled = true;
        lights.ids.push(Str(ATMOSPHERE_ID));
        bool dds = true;
        check(oq_mount(lights,folder.c(),dds,err) && !dds && oq_unmount(folder.c()) &&
              light_recipe(lib.packs[0],read) && read == mix,
              "Atmosphere links into openQ4 without changing the light recipe or forcing DDS",err.c());
    }
    LightMix edit{91,-73,29};
    ok = pack_set_enabled(lib,0,false,err) && light_install(lib,maps,edit,&mix,0,err);
    check(ok && lib.packs.n == 1 && !lib.packs[0].enabled && lib.packs[0].order == order &&
          light_recipe(lib.packs[0],read) && read == edit,"updating a disabled pack keeps its priority and saves a custom look",err.c());
    check(!light_install(lib,maps,mix,&mix,0,err) && lib.packs.n == 1 && light_recipe(lib.packs[0],read) && read == edit,
          "a stale editor cannot replace a newer recipe");
    args.clear();
    check(pack_launch_args(lib,args,forced,err) && args.empty() && !forced.n,"switching off the pack restores the original launch arguments");
    if (lib.packs.n == 1) pack_remove(lib,0,0,err);
    Vec<Pk4File> files;
    add_file(files,"textures/test.tga","third party");
    Str other = path_join(lib.onDir.c(),"001_" ATMOSPHERE_ID ".pk4");
    ok = pk4_write_stored(other.c(),files) && !light_install(lib,maps,mix,0,0,err) && !light_install(lib,maps,mix,&edit,0,err);
    check(ok && z.open(other.c()) && z.find("textures/test.tga") >= 0,"a third-party pack with the same file name stays intact");
    z.close();
    fs_delete(other.c());
    RemoveDirectoryW(WBuf(lib.onDir));
    RemoveDirectoryW(WBuf(lib.offDir));
    RemoveDirectoryW(WBuf(lib.incomingDir));
    RemoveDirectoryW(WBuf(lib.root));
    RemoveDirectoryW(WBuf(folder));
}

static void studio_checks(const Str& root, const Q4Install& in, const char* aiDir) {
    say("---- Material Studio");
    Image tile;
    tile.alloc(4,4);
    for (int i = 0; i < 16; i++) tile.px[i] = rgba(92,110,135,180);
    tile.px[5] = rgba(112,130,155,166);
    Image base = tile;
    rm_detail(tile, MAT_COLOUR, RM_CLASSIC, 1, true);
    rm_detail(tile, MAT_GUI, RM_STRONG, 1, false);
    rm_detail(tile, MAT_MASK, RM_STRONG, 1, false);
    check(!memcmp(tile.px.d, base.px.d, 16*4), "Classic, interface art and masks retain their pixels");
    rm_detail(tile, MAT_COLOUR, RM_REFINED, 1, true);
    check(col_r(tile.px[5]) > 112 && col_a(tile.px[5]) == 166 && tile.px[15] == base.px[15],
          "detail enhances local contrast and preserves alpha and flat areas");
    float n[] = {0.6f,0,0.8f, 0,0,0, 0,0,1};
    rm_relief(n,3,RM_STRONG);
    check(n[0] > 0.6f && f_abs(n[0]*n[0]+n[2]*n[2]-1)<0.0001f && n[5]==0 && n[8]==1,
          "relief preserves normal length, null and flat normals");
    Image sprite, half;
    sprite.alloc(2,2);
    sprite.px[0] = rgba(255,120,0);
    for (int i = 1; i < 4; i++) sprite.px[i] = rgba(0,0,0,0);
    rm_effect_half(sprite,half);
    check(col_r(half.px[0]) == 255 && col_g(half.px[0]) == 120 && col_a(half.px[0]) == 64,
          "sprite mipmaps keep bright edges over transparency");

    RemasterOptions o;
    o.gameDir = in.dir;
    o.lang = "english";
    o.workDir = path_join(root.c(),"studio");
    o.preset = RM_REFLECTIONS;
    RemasterPlanInfo info;
    Str err;
    bool ok = remaster_plan(o,info,err);
    check(ok && info.textures > 0, "environment maps are available as a standalone group", Str::fmt("%d textures",info.textures).c());
    o.preset = RM_EFFECTS;
    o.style = RM_STRONG;
    if (aiDir && *aiDir) {
        if (!esrgan_check_dir(aiDir, o.esrganExe, err)) { check(false, "AI test folder", err.c()); return; }
        say("---- comparing a Real-ESRGAN preview with a one-texture AI pack");
    }
    Vec<RmEntry> list;
    RmComparison sample;
    RmBrowser* b = rm_browse(o);
    bool scanned = wait_preview(b,list,sample,err);
    int pick = -1;
    for (int i = 0; i < list.n; i++) {
        const RmEntry& e = list[i];
        if (e.kind == MAT_EFFECT && e.path.ends_with(".dds") && e.w >= 128 && e.w <= 512 && e.h >= 128 && e.h <= 512) { pick = i; break; }
    }
    check(scanned && list.n>1 && pick>=0,"browse the effects group from the installed game",Str::fmt("%d textures  %s", list.n,err.c()).c());
    if (pick < 0 || list.n < 2) { rm_close(b); return; }
    check(!rm_preview(b,list.n,0) && rm_preview(b,pick,o.style) && !rm_preview(b,pick,RM_CLASSIC),
          "only one valid preview at a time");
    bool ready = wait_preview(b,list,sample,err);
    rm_close(b);
    const RmEntry& e = list[pick];
    check(ready && sample.index==pick && sample.style==o.style && sample.original.ok() && sample.result.w==e.w && sample.result.h==e.h,
          "the comparison decodes both the original and the finished texture",err.c());
    Str skip = list[pick == 0 ? 1 : 0].path;
    o.excluded.push(skip);
    o.include = e.path + ";" + skip;
    Remaster* r = remaster_start(o);
    double t0 = sys_time();
    while (!remaster_finished(r) && sys_time() - t0 < 60) Sleep(10);
    RemasterStatus rs;
    remaster_status(r,rs);
    remaster_free(r);
    RemasterSaved sv;
    check(remaster_saved(o.workDir.c(),sv) && sv.ai == !o.esrganExe.empty() && sv.style==RM_STRONG && sv.excluded.n==1 && sv.excluded[0]==skip,
          "the remaster records the upscaler, finish and exclusions");
    if (!o.esrganExe.empty()) check(rs.aiMpDone > 0, "the pack ran the GPU upscaler", rs.error.c());
    Pk4 pk;
    Vec<u8> encoded;
    Image unpacked;
    bool packed = rs.phase==RM_DONE && rs.packs.n==1 && pk.open(rs.packs[0].c()) && pk.find(skip.c())<0 &&
                  pk.read(pk.find(e.path.c()),encoded) && dds_decode(encoded.d,encoded.n,unpacked);
    check(packed && sample.memory+128==(u64)encoded.n && unpacked.w==sample.result.w && unpacked.h==sample.result.h &&
          !memcmp(unpacked.px.d,sample.result.px.d,unpacked.px.n*sizeof(u32)),
          "the decoded pack matches the Studio preview pixel for pixel and omits the skipped texture",rs.error.c());
    pk.close();
    if (packed && !oq_unsupported()) {
        Str data = path_join(root.c(),Str::fmt("studio-oq-%u-%u",GetCurrentProcessId(),(unsigned)(sys_time()*1000)).c());
        PackLibrary lib;
        pack_library_init(lib,data.c());
        lib.recycle = false;
        bool added = add_pack(lib,rs.packs[0].c(),err);
        OqPacks selection;
        selection.enabled = true;
        if (added && lib.packs.n) selection.ids.push(lib.packs[0].id);
        bool dds = false;
        Str baseDir = path_join(oq_cache(data.c()).c(),"baseoq4");
        Vec<Str> links;
        Vec<u8> mounted;
        bool same = selection.active() && oq_mount(selection,data.c(),dds,err) && dds &&
            fs_list(baseDir.c(),links,false) && links.n == 1 && pk.open(path_join(baseDir.c(),links[0].c()).c()) &&
            pk.find(skip.c()) < 0 && pk.read(pk.find(e.path.c()),mounted) && mounted.n == encoded.n &&
            !memcmp(mounted.d,encoded.d,encoded.n);
        pk.close();
        check(same && oq_unmount(data.c()),"the openQ4 link matches Material Studio output byte for byte",err.c());
    }
    remaster_discard(o.workDir.c());
    b = rm_browse(o);
    rm_cancel(b);
    rm_close(b);
    check(!fs_dir_exists(o.workDir.c()),"a cancelled preview leaves no work files");
}

static RemasterOptions weapons_remaster(const Str& root, const Q4Install& in) {
    RemasterOptions o;
    o.gameDir = in.dir;
    o.lang = "english";
    o.workDir = path_join(root.c(), "remaster");
    o.preset = RM_WEAPONS;
    return o;
}

static void remaster_plan_checks(const Str& root, const Q4Install& in) {
    say("---- texture remaster: what it finds in the game");
    RemasterOptions o = weapons_remaster(root, in);
    RemasterPlanInfo pi;
    Str err, planWeapons;
    bool plannedWeapons = remaster_plan(o, pi, err, &planWeapons);
    // the game's own .dds files: their progimg names are understood (only a few rebuilt from the .dds)
    int shipped = 0, shippedAdd = 0;
    shipped_jobs(planWeapons, "addnormals(", shipped, shippedAdd);
    check(plannedWeapons && shipped > 50 && pi.sources > 0 && shippedAdd >= 10 && pi.fallback * 10 < shipped,
          "the weapons' textures and how the game builds them are found",
          plannedWeapons ? Str::fmt("%d textures from %d images; of the game's %d .dds files, %d rebuilt from the .dds and %d made by addnormals",
                             pi.textures, pi.sources, shipped, pi.fallback, shippedAdd).c() : err.c());
    // the napalm gun ships only .tga files; the blaster's flare is high quality
    bool napalm = planWeapons.find("job models/weapons/napalmgun/flamegun_main_d.dds DXT1 - 1024x1024 ") >= 0 &&
                  planWeapons.find("job models/weapons/napalmgun/flamegun_main_local.dds RXGB - ") >= 0 &&
                  planWeapons.find("job progimg/makealpha/models/weapons/napalmgun/w_flamegun_glowmask.dds DXT1 - ") >= 0;
    bool flare = planWeapons.find("job models/weapons/blaster/flare.tga TGA - 128x128 256x256 ") >= 0;
    check(plannedWeapons && napalm && flare && pi.built >= 20 && pi.tgas >= 1,
          "images the game builds from .tga files at load are planned: a .dds each, a .tga for high quality ones",
          Str::fmt("%d of the textures, %d of them .tga%s%s", pi.built, pi.tgas, napalm ? "" : "; the napalm gun's are missing",
                   flare ? "" : "; the flare is missing").c());
    {   // menus at 4x: the level pictures the game ships as .dds, the ones only the GUIs name (the
        // multiplayer maps'), 1024 px ones at 4096, the high quality splash as a .tga, and nothing else
        RemasterOptions m = o;
        m.preset = RM_MENUS;
        m.scale = 4;
        m.maxSize = rm_max_size(4);
        RemasterPlanInfo mi;
        Str planMenus;
        bool ok = remaster_plan(m, mi, err, &planMenus);
        bool shippedLs = planMenus.find("job gfx/guis/loadscreens/airdefense.dds DXT1 DXT1 512x512 2048x2048 ") >= 0;
        bool guiOnly = planMenus.find("job gfx/guis/loadscreens/q4dm10.dds DXT1 - 512x512 2048x2048 ") >= 0;
        bool big = planMenus.find(" 1024x1024 4096x4096 image(gfx/guis/loadscreens/") >= 0;
        bool splash = planMenus.find("job gfx/guis/mainmenu/splash.tga TGA - 512x512 2048x2048 ") >= 0;
        // what the menus' GUIs name: their folders, the 4 pictures they take from guis/common (the
        // other 256 are in-level screens'), and what the game's code loads; a mask of one of them is
        // progimg/makealpha/<image>
        static const char* const MENU_IMAGES[] = { "gfx/guis/mainmenu/", "gfx/guis/loadscreens/", "gfx/guis/guicursor_",
            "gfx/guis/scrollbar", "gfx/mp/awards/", "gfx/guis/common/32_sqsolid.", "gfx/guis/common/arrow6.",
            "gfx/guis/common/gradient3.", "gfx/guis/common/static1." };
        int jobs = 0, stray = 0;
        Str firstStray;
        for (int at = planMenus.find("job "); at >= 0; at = planMenus.find("\njob ", at + 1)) {
            int s = at + (planMenus[at] == '\n' ? 5 : 4), e = planMenus.find(" ", s);
            Str target = planMenus.sub(s, (e < 0 ? planMenus.len() : e) - s);
            jobs++;
            bool menu = false;
            for (int k = 0; k < COUNTOF(MENU_IMAGES); k++) {
                int f = target.find(MENU_IMAGES[k]);
                if (f == 0 || (f > 0 && target.starts_with("progimg/"))) menu = true;
            }
            if (!menu && stray++ == 0) firstStray = target;
        }
        check(ok && shippedLs && guiOnly && big && splash && mi.guis >= 30 && stray == 0,
              "menus: every level's loading screen and the menus' pictures at 4x, those only GUIs name too",
              ok ? Str::fmt("%d textures, %d named only by GUIs, %d outside the menus%s%s%s%s%s", jobs, mi.guis, stray,
                            stray ? (Str(" (") + firstStray + ")").c() : "",
                            shippedLs ? "" : "; airdefense's is missing", guiOnly ? "" : "; q4dm10's is missing",
                            big ? "" : "; no 1024 px one at 4096", splash ? "" : "; the splash .tga is missing").c()
                 : err.c());
        // every GUI image: the GUI code sizes scroll bars, their thumbs and the sliders' thumbs by
        // their pixels, so they keep their size (the arrows it only loads); a HUD's makealpha mask
        // the game never loads as a plain image, only the mask made from it
        RemasterOptions ga = m;
        ga.scale = 2;
        ga.maxSize = rm_max_size(2);
        ga.include = "gfx/guis/*;gfx/mp/*";
        RemasterPlanInfo gai;
        Str planGuis;
        bool gok = remaster_plan(ga, gai, err, &planGuis);
        static const char* const KEEP[] = { "gfx/guis/scrollbarv.", "gfx/guis/scrollbarh.", "gfx/guis/scrollbar_thumb.",
                                            "gfx/guis/mainmenu/slider_bar.", "job gfx/guis/hud/ekg_mask.",
                                            "job gfx/mp/ctf_mask_flag." };
        Str planned;
        for (int i = 0; i < COUNTOF(KEEP); i++)
            if (planMenus.find(KEEP[i]) >= 0 || planGuis.find(KEEP[i]) >= 0) { planned += " "; planned += KEEP[i]; }
        bool arrows = planMenus.find("job gfx/guis/scrollbar_up.dds ") >= 0 && planGuis.find("job gfx/guis/scrollbar_up.dds ") >= 0;
        bool masks = planGuis.find("job progimg/makealpha/gfx/guis/hud/ekg_mask.dds ") >= 0;
        check(ok && gok && arrows && masks && planned.empty(), "images the GUIs size by their pixels, and masks, aren't enlarged",
              gok ? Str::fmt("%d GUI textures%s%s%s", gai.textures, arrows ? "" : "; the arrows are missing",
                             masks ? "" : "; the HUD's mask is missing", planned.empty() ? "" : (Str("; planned:") + planned).c()).c()
                  : err.c());
    }
    Str report;
    int bad = remaster_verify(o, 30, report);
    check(bad == 0, "rebuilt at the game's own size, they match the game's files", bad ? report.c() : "30 checked");
}

static void remaster_checks(const Str& root, const Q4Install& in) {
    say("---- texture remaster (Real-ESRGAN not used)");
    RemasterOptions o = weapons_remaster(root, in);
    Str err;
    // a small run from start to pack, stopped once on the way and carried on; packs of
    // 4 MB, so it's split into several
    o.include = "models/weapons/blaster/*;models/weapons/grenadelauncher/*";
    o.workers = 2;
    o.packLimit = 4ull << 20;
    RemasterPlanInfo small;
    Str planText;
    remaster_plan(o, small, err, &planText);
    Remaster* r = remaster_start(o);
    RemasterStatus st;
    double t0 = sys_time();
    bool stoppedEarly = false;
    while (!remaster_finished(r) && sys_time() - t0 < 120) {
        Sleep(20);
        remaster_status(r, st);
        if (st.texturesDone >= 2 && !stoppedEarly) { remaster_stop(r); stoppedEarly = true; }
    }
    remaster_status(r, st);
    int firstDone = st.texturesDone;
    bool stopped = st.phase == RM_STOPPED;
    remaster_free(r);
    RemasterSaved sv;
    bool saved = remaster_saved(o.workDir.c(), sv) && sv.preset == RM_WEAPONS && !sv.packed;
    r = remaster_start(o);
    t0 = sys_time();
    while (!remaster_finished(r) && sys_time() - t0 < 300) Sleep(50);
    remaster_status(r, st);
    remaster_free(r);
    check(stopped && saved && st.phase == RM_DONE && st.texturesKept >= 2 && st.texturesFailed == 0 && st.packs.n >= 2,
          "a remaster stops, carries on where it was and makes its packs, split by size",
          Str::fmt("phase %d, %d of %d textures, %d kept from the first run (%d done then), %d packs%s%s", st.phase,
                   st.texturesDone, st.textures, st.texturesKept, firstDone, st.packs.n, st.error.empty() ? "" : ": ",
                   st.error.c()).c());
    // every texture at its planned size; the .tga files in the first pack, as the game
    // ignores a .dds older than its .tga and each pack is dated when it's written
    int texCount = 0, tgaCount = 0, tgaLater = 0, atSize = 0, inis = 0, opened = 0;
    Str wrong;
    for (int p = 0; p < st.packs.n; p++) {
        Pk4 pk;
        Vec<u8> ini, dd;
        if (!pk.open(st.packs[p].c())) continue;
        opened++;
        if (pk.read(pk.find("q4reborn/pack.ini"), ini)) inis++;
        for (int i = 0; i < pk.entries.n; i++) {
            const Str& n = pk.entries[i].name;
            bool tga = n.ends_with(".tga");
            if (!n.ends_with(".dds") && !tga) continue;
            texCount++;
            int w = 0, h = 0;
            if (tga) {   // small: read it whole
                Image im;
                if (!pk.read(i, dd) || !tga_decode(dd.d, dd.n, im)) continue;
                w = im.w;
                h = im.h;
                tgaCount++;
                if (p > 0) tgaLater++;
            } else {
                DdsInfo mine;
                if (!pk.read_head(i, 128, dd) || !dds_info(dd.d, dd.n, mine)) continue;
                w = mine.w;
                h = mine.h;
            }
            // "job <target> <fmt> <game fmt> <game size> <size> <recipe>"
            int at = planText.find((Str("job ") + n + " ").c());
            if (at < 0) continue;
            int sp = at + 4 + n.len() + 1;
            for (int k = 0; k < 3; k++) sp = planText.find_char(' ', sp) + 1;
            Str size = Str::fmt("%dx%d ", w, h);
            if (planText.find(size.c(), sp) == sp) atSize++;
            else if (wrong.empty()) wrong = Str::fmt("; %s is %dx%d", n.c(), w, h);
        }
    }
    bool packOk = st.packs.n >= 2 && opened == st.packs.n && inis == st.packs.n && texCount == st.textures &&
                  atSize == texCount && tgaCount == small.tgas && small.tgas > 0 && tgaLater == 0;
    check(packOk, "the packs hold every texture at its planned size, the .tga files in the first, and a pack.ini each",
          Str::fmt("%d packs, %d textures (%d .tga, %d of them after the first pack), %d at the planned size%s", st.packs.n,
                   texCount, tgaCount, tgaLater, atSize, wrong.c()).c());
    RemasterSaved after;
    check(remaster_saved(o.workDir.c(), after) && after.packed && after.packs.n == st.packs.n && st.packs.n >= 2,
          "the finished packs wait in the work folder");
    bool recognized = after.packs.n >= 2;
    for (const Str& part : after.packs) {
        PackInfo p;
        p.id = pack_make_id(part.c());
        if (!pack_inspect(part.c(),p) || !rm_generated_pack(p,o.preset)) recognized = false;
        p.author = "Imported";
        if (rm_generated_pack(p,o.preset)) recognized = false;
    }
    check(recognized,"only matching Reborn manifests qualify for automatic multipart cleanup");
    Ini broken;
    Str checkpoint = path_join(o.workDir.c(),"remaster.ini");
    check(broken.load(checkpoint.c()),"read a multipart checkpoint");
    broken.set("packs","0","..\\unrelated.pk4");
    check(broken.save(checkpoint.c()) && !remaster_saved(o.workDir.c(),after),
          "reject a checkpoint with a file outside the expected part list");
    remaster_discard(o.workDir.c());
    check(!fs_dir_exists(o.workDir.c()), "the work folder is removed when discarded");

    // a run that fits in one pack (the usual case) gets the preset's own pack id and name
    o.include = "models/weapons/blaster/flare*;models/weapons/blaster/w_bp_*";
    o.packLimit = RemasterOptions().packLimit;
    r = remaster_start(o);
    t0 = sys_time();
    while (!remaster_finished(r) && sys_time() - t0 < 120) Sleep(50);
    remaster_status(r, st);
    remaster_free(r);
    const RmPreset& wp = rm_preset(RM_WEAPONS);
    Pk4 one;
    Vec<u8> oneIni;
    bool single = st.phase == RM_DONE && st.packs.n == 1 && path_file(st.packs[0].c()).ieq((Str(wp.packId) + ".pk4").c()) &&
                  one.open(st.packs[0].c()) && one.read(one.find("q4reborn/pack.ini"), oneIni) &&
                  Str((const char*)oneIni.d, oneIni.n).find((Str("\nname=") + wp.packName + "\n").c()) >= 0;
    one.close();
    PackInfo generated;
    generated.id = wp.packId;
    check(single && pack_inspect(st.packs[0].c(),generated) && rm_generated_pack(generated,RM_WEAPONS) &&
          !rm_generated_pack(generated,RM_EFFECTS),"a generated pack can replace only its matching group");
    generated.name = "Custom pack";
    check(!rm_generated_pack(generated,RM_WEAPONS),"a matching filename cannot authorize replacing another pack");
    check(single, "a remaster that fits in one pack gets the preset's pack name",
          Str::fmt("phase %d, %d packs%s%s", st.phase, st.packs.n, st.packs.n ? ": " : "", st.packs.n ? st.packs[0].c() : "").c());
    remaster_discard(o.workDir.c());

    // Real-ESRGAN's folder
    Str ed = path_join(root.c(), "esrgan");
    // A previous run can leave the populated fixture in place.
    Str emptyDir = path_join(root.c(), "esrgan-empty");
    fs_mkdirs(path_join(emptyDir.c(), "models").c());
    Str exe;
    bool missing = !esrgan_check_dir(emptyDir.c(), exe, err);
    fs_mkdirs(path_join(ed.c(), "models").c());
    const char* names[] = { "realesrgan-ncnn-vulkan.exe", "vcomp140.dll", "models\\realesrgan-x4plus.param", "models\\realesrgan-x4plus.bin" };
    for (int i = 0; i < 4; i++) fs_write_text(path_join(ed.c(), names[i]).c(), Str("x"));
    bool found = esrgan_check_dir(ed.c(), exe, err) && path_ieq(exe.c(), path_join(ed.c(), names[0]).c());
    check(missing && found, "Real-ESRGAN's folder is checked for the program and its model");
    const char* why = esrgan_unsupported();
    say("INFO  Real-ESRGAN on this PC: %s", why ? why : "can run");
}

// ---------------------------------------------------------------- in-game badge
static void badge_checks(const Str& root, const Q4Install& real) {
    say("---- in-game badge");
    BadgeInfo b;
    b.version = "9.9.9";
    b.packs = 2;
    b.hdTextures = true;
    b.width = 1920;
    b.height = 1080;
    b.hz = 144;
    b.msaa = 8;
    Str full = badge_status_text(b), line = badge_status_text(b, 34);
    // (Latin-1, like the game's files; the log is UTF-8)
    check(full == "ENHANCED  \xB7  HD TEXTURES  \xB7  1920\xD7" "1080  \xB7  144 HZ  \xB7  8X AA", "the badge lists what is enhanced",
          badge_utf8(full).c());
    check(line == "ENHANCED  \xB7  HD TEXTURES  \xB7  8X AA", "a short badge line keeps what matters most", badge_utf8(line).c());
    check(badge_utf8(Str("1920\xD7" "1080 \xB7")) == "1920\xC3\x97" "1080 \xC2\xB7", "badge text is logged as UTF-8");

    // a main menu shaped like the game's, with braces in a comment and a string
    Str m("windowDef Desktop\r\n{\r\n\tdefinevec4\t\"black\"\t\t0,0,0,1\r\n\tdefinevec4\t\"white\"\t1,1,1,1\r\n"
          "\tonNamedEvent go {\r\n\t\ttransition \"q4text::matcolor\" \"$desktop::black\" \"$desktop::white\" \"150\" ;\r\n\t}\r\n"
          "\twindowDef p_main\r\n\t{\r\n\t\t// } is not the end\r\n\t\ttext\t\"}{\"\r\n"
          "\t\twindowDef q4text\r\n\t\t{\r\n\t\t\trect\t6,119,376,92\r\n\t\t}\r\n\t}\r\n"
          "\twindowDef anim\r\n\t{\r\n\t\tonTime 0 {\r\n\t\t\ttransition \"q4text::matcolor\" \"1,1,1,1\" \"0.4,0.4,0.4,1\" \"200\" ;\r\n\t\t}\r\n\t}\r\n}\r\n");
    bool patched = badge_patch_menu(m, b);
    int pm = m.find("windowDef p_main"), st = m.find("windowDef q4r_status"), an = m.find("windowDef anim");
    check(patched && pm >= 0 && st > m.find("\"}{\"") && st < an && m.find("\"QUAKE 4 REBORN 9.9.9\"") >= 0,
          "the badge goes inside the main menu's front page");
    check(m.find("transition \"q4r_reborn::forecolor\" \"0.7,0.91,0.27,0\" \"0.7,0.91,0.27,1\" \"150\" ;") >= 0 &&
          m.find("transition \"q4r_emblem::matcolor\" \"1,1,1,1\" \"1,1,1,0.4\" \"200\" ;") >= 0,
          "the badge fades and dims with the game's title");
    bool crlf = true;
    for (int i = 0; i < m.len(); i++) if (m[i] == '\n' && (i == 0 || m[i - 1] != '\r')) crlf = false;
    check(m.find("rect\t44,449,16.5,22") >= 0 && crlf, "the emblem stays square on a wide screen, line ends kept");
    check(m.find("rect\t196,186,156,18") >= 0, "R E B O R N sits under the 4 of the game's title");
    Str moved("windowDef Desktop { windowDef p_main { windowDef q4text { rect 26, 139, 188, 46 // half size\n"
              "windowDef inner { rect 1,2,3,4 } } } }");
    check(badge_patch_menu(moved, b) && moved.find("rect\t121,172.5,78,9") >= 0 && moved.find("textscale\t0.15") >= 0,
          "R E B O R N moves and scales with a menu's own title");
    Str notitle("windowDef Desktop { windowDef q4text { rect 6,119,376,92 } onNamedEvent go { transition \"q4text::matcolor\" "
                "\"1,1,1,1\" \"0,0,0,1\" \"100\" ; } windowDef p_main { } }");
    Str square("windowDef Desktop { windowDef p_main { windowDef q4text { rect 0,0,640,480 } } }");
    check(badge_patch_menu(notitle, b) && notitle.find("q4r_reborn") < 0 && notitle.find("\"q4r_title::forecolor\"") >= 0 &&
          badge_patch_menu(square, b) && square.find("q4r_reborn") < 0,
          "no R E B O R N, or fades for it, without a title like the game's on the front page");
    Str other("windowDef Desktop { windowDef p_options { } }"), was = other;
    check(!badge_patch_menu(other, b) && other == was, "a menu without the front page is left alone");
    Str load("windowDef Desktop\n{\n\twindowDef loadimg\n\t{\n\t\tbackground\t\"gui::loading_bkgnd\"\n\t}\n\twindowDef button { }\n}\n");
    check(badge_patch_loading(load, b) && load.find("q4r_title") > load.find("windowDef button") && load.ends_with("}\n"),
          "the badge goes on top of a loading screen");

    // the game's own menus (only read), into a packs folder like the launcher's
    Str data = path_join(root.c(), "badge-data");
    wipe(data.c());
    PackLibrary lib;
    pack_library_init(lib, data.c());
    fs_mkdirs(lib.onDir.c());
    Str path = path_join(lib.onDir.c(), PACK_BADGE_FILE);
    Vec<Str> paks;
    badge_sources(lib, real, "english", paks);
    Image emblem;
    emblem_image(emblem, 128);
    Str err;
    int n = 0;
    double t0 = sys_time();
    bool wrote = badge_write(path.c(), paks, b, emblem, err, &n);
    check(wrote && n == 3, "the badge fits the game's main menu and both loading screens",
          wrote ? Str::fmt("%d in %.0f ms", n, (sys_time() - t0) * 1000).c() : err.c());
    Pk4 pk;
    Vec<u8> img, menu;
    Image back;
    bool read = pk.open(path.c()) && pk.entries.n == 4 && pk.read(pk.find(BADGE_EMBLEM), img) && tga_decode(img.d, img.n, back) &&
                pk.read(pk.find(BADGE_MENU_GUI), menu);
    check(read && back.w == 128 && (back.px[0] >> 24) == 0 && (back.px[64 * 128 + 64] >> 24) == 255,
          "the badge pack holds the menus and an emblem with alpha");
    Str mt = read ? Str((const char*)menu.d, menu.n) : Str();
    int fades = 0;
    for (int at = mt.find("\"q4r_title::forecolor\""); at >= 0; at = mt.find("\"q4r_title::forecolor\"", at + 1)) fades++;
    check(fades >= 4 && mt.find("R E B O R N") >= 0, "the game's title fades are followed", str_from_int(fades).c());
    pk.close();

    // a menu installed as loose files in q4base wins over the paks, as in the game
    Q4Install loose = real;
    loose.dir = path_join(root.c(), "badge-install");
    loose.protectedDir = false;
    wipe(loose.dir.c());
    fs_mkdirs(path_join(loose.dir.c(), "q4base\\guis").c());
    fs_write_text(path_join(loose.dir.c(), "q4base\\guis\\mainmenu.gui").c(),
                  Str("// a loose menu\r\nwindowDef Desktop\r\n{\r\n\twindowDef p_main\r\n\t{\r\n\t}\r\n}\r\n"));
    Vec<Str> src, more;
    badge_sources(lib, loose, "english", src);
    bool first = src.n == 1 && src[0].ieq(path_join(loose.dir.c(), "q4base").c());
    q4_paks(real, "english", more);   // the loading screens from the real game
    for (int i = 0; i < more.n; i++) src.push(more[i]);
    Str path2 = path_join(root.c(), "badge-loose.pk4");
    bool wrote2 = badge_write(path2.c(), src, b, emblem, err, &n);
    Vec<u8> menu2;
    Pk4 pk2;
    bool read2 = wrote2 && pk2.open(path2.c()) && pk2.read(pk2.find(BADGE_MENU_GUI), menu2);
    pk2.close();
    check(first && read2 && n == 3 && Str((const char*)menu2.d, menu2.n).starts_with("// a loose menu"),
          "loose menu files in q4base are read before the paks", wrote2 ? "" : err.c());

    // add-on packs load only with their own maps, so they aren't counted
    PackLibrary al;
    PackInfo& on1 = al.packs.push();
    on1.enabled = true;
    on1.addon = true;
    on1.dds = true;
    PackInfo& on2 = al.packs.push();
    on2.enabled = true;
    Profile prof;
    BadgeInfo bi;
    badge_info_for(prof, false, al, "1.0", bi);
    check(bi.packs == 1 && !bi.hdTextures, "add-on packs aren't counted as what is enhanced");

    // the packs library doesn't count it, and it still needs fs_devpath
    fs_write_text((path + ".part").c(), Str("left over"));
    pack_scan(lib, true);
    check(lib.packs.n == 0 && lib.looseItems == 0 && fs_exists(path.c()), "the badge isn't listed as a pack or a loose file");
    Str args;
    Vec<Fix> forced;
    bool withBadge = pack_launch_args(lib, args, forced, err, 0, true) && args.find("+set fs_devpath") >= 0 && !forced.n;
    Str args2;
    check(withBadge && pack_launch_args(lib, args2, forced, err, 0, false) && args2.empty(),
          "the badge alone is loaded with fs_devpath", args.c());
}

// An output folder for files holding the game's art: never inside an install
// or a source checkout.
static bool unsafe_output(const Str& dir, const Vec<Q4Install>& found) {
    for (int i = 0; i < found.n; i++)
        if (path_is_under(dir.c(), found[i].dir.c())) return true;
    for (Str d = dir; !d.empty();) {
        if (fs_exists(path_join(d.c(), "build.cmd").c()) && fs_exists(path_join(d.c(), "src\\app\\main.cpp").c())) return true;
        Str up = path_dir(d.c());
        if (up.len() >= d.len()) break;
        d = up;
    }
    return false;
}

// --badge <dir> [--data <launcher data>]
// Writes the in-game badge as the next launch would, from the launcher's
// profile and packs and the first Quake 4 install found (all only read), to
// <dir>\q4base\zzz_q4reborn.pk4: start the game with +set fs_devpath <dir>
// to see it. The log is <dir>\badge-cli.log.
int badge_cli_main(const char* dir) {
    Str out = fs_full_path(dir);
    Vec<Q4Install> found;
    q4_detect_all(found);
    if (unsafe_output(out, found)) return 103;
    fs_mkdirs(out.c());
    log_open(path_join(out.c(), "badge-cli.log").c());
    if (!found.n) { log_write("no Quake 4 install found"); return 101; }
    Str base = path_join(out.c(), "q4base");
    fs_mkdirs(base.c());
    const DataPaths& P = q4r_paths();
    Profile p;
    if (!p.load(P.profile.c())) log_write("no profile in %s: the game's defaults", P.dir.c());
    Ini ini;
    ini.load(P.ini.c());
    PackLibrary lib;
    pack_library_init(lib, P.dir.c());
    pack_scan(lib, false);
    Str lang = "english";
    Q4Cfg game;
    if (game.load(q4_user_file(found[0], "Quake4Config.cfg").c()) && game.cvar("sys_lang") && *game.cvar("sys_lang")) lang = game.cvar("sys_lang");
    BadgeInfo b;
    badge_info_for(p, ini.get_bool("display", "borderless", false), lib, Q4R_VERSION_STR, b);
    Vec<Str> paks;
    badge_sources(lib, found[0], lang.c(), paks);
    Image emblem;
    emblem_image(emblem, 128);
    Str err;
    int n = 0;
    double t0 = sys_time();
    bool ok = badge_write(path_join(base.c(), PACK_BADGE_FILE).c(), paks, b, emblem, err, &n);
    if (ok) log_write("badge: %d menus in %.0f ms; %dx%d, %d packs on: %s", n, (sys_time() - t0) * 1000, b.width, b.height, b.packs,
                      badge_utf8(badge_status_text(b)).c());
    else log_write("badge: %s", err.c());
    return ok ? 0 : 1;
}

// --remaster <work dir> [--preset key] [--include globs] [--esrgan exe] [--rscale 2|4] [--rmax n]
//                       [--finish classic|refined|strong] [--workers n] [--plan] [--verify n]
// Runs the texture remaster headless against the first Quake 4 install found
// (only read), for testing. The log is <work dir>\remaster-cli.log.
int remaster_cli_main(const Vec<Str>& args) {
    RemasterOptions o;
    Str work;
    bool plan = false;
    int verify = 0, maxSize = 0;
    for (int i = 0; i < args.n; i++) {
        const Str& a = args[i];
        bool more = i + 1 < args.n;
        if (a.ieq("--remaster") && more) work = args[++i];
        else if (a.ieq("--preset") && more) { if ((o.preset = rm_preset_find(args[++i].c())) < 0) return 100; }
        else if (a.ieq("--include") && more) o.include = args[++i];
        else if (a.ieq("--esrgan") && more) o.esrganExe = args[++i];
        else if (a.ieq("--finish") && more) {
            const Str& name = args[++i];
            if (name.ieq("classic")) o.style = RM_CLASSIC;
            else if (name.ieq("refined")) o.style = RM_REFINED;
            else if (name.ieq("strong")) o.style = RM_STRONG;
            else return 100;
        }
        else if (a.ieq("--rscale") && more) o.scale = args[++i].to_int();
        else if (a.ieq("--rmax") && more) maxSize = args[++i].to_int();
        else if (a.ieq("--workers") && more) o.workers = args[++i].to_int();
        else if (a.ieq("--plan")) plan = true;
        else if (a.ieq("--verify") && more) verify = args[++i].to_int();
    }
    o.maxSize = maxSize > 0 ? maxSize : rm_max_size(o.scale);   // as the Mods page picks it
    if (work.empty()) return 100;
    work = fs_full_path(work.c());
    Vec<Q4Install> found;
    q4_detect_all(found);
    // the remastered textures are the game's art
    if (unsafe_output(work, found)) return 103;
    fs_mkdirs(work.c());
    log_open(path_join(work.c(), "remaster-cli.log").c());
    if (!found.n) { log_write("no Quake 4 install found"); return 101; }
    o.gameDir = found[0].dir;
    o.lang = "english";
    Q4Cfg game;
    if (game.load(q4_user_file(found[0], "Quake4Config.cfg").c()) && game.cvar("sys_lang") && *game.cvar("sys_lang")) o.lang = game.cvar("sys_lang");
    o.workDir = path_join(work.c(), "remaster");
    // like the Mods page's Carry on: an unfinished run at this scale keeps its size
    // limit unless --rmax says otherwise, so a changed default doesn't start it over
    RemasterSaved saved;
    if (maxSize <= 0 && remaster_saved(o.workDir.c(), saved) && !saved.packed && saved.scale == o.scale &&
        saved.maxSize != o.maxSize) {
        log_write("carrying on the unfinished run in %s at max %d", o.workDir.c(), saved.maxSize);
        o.maxSize = saved.maxSize;
    }
    if (plan) {
        RemasterPlanInfo pi;
        Str err, dump;
        if (!remaster_plan(o, pi, err, &dump)) { log_write("plan failed: %s", err.c()); return 102; }
        fs_write_text(path_join(work.c(), "plan.txt").c(), dump);
        log_write("plan: %d textures from %d images (%d for Real-ESRGAN, %.1f MP), %d rebuilt from the game's .dds, %d cube faces",
                  pi.textures, pi.sources, pi.aiSources, (double)pi.aiMp, pi.fallback, pi.cubes);
        log_write("plan: %d of the textures the game builds at load from .tga files (%d of them as .tga, %d named only by GUIs)",
                  pi.built, pi.tgas, pi.guis);
        log_write("plan: recipes image %d, downsize %d, makealpha %d, heightmap %d, addnormals %d; %u MB in the game, %u MB remastered",
                  pi.ops[0], pi.ops[1], pi.ops[2], pi.ops[3], pi.ops[4], (unsigned)(u32)(pi.bytesGame >> 20), (unsigned)(u32)(pi.bytesOut >> 20));
        return 0;
    }
    if (verify > 0) {
        Str report;
        int bad = remaster_verify(o, verify, report);
        fs_write_text(path_join(work.c(), "verify.txt").c(), report);
        // a line per texture starts "ok" or "CHECK"; anything else says why none was compared
        if (report.starts_with("ok") || report.starts_with("CHECK")) log_write("verify: %d differ", bad);
        else log_write("verify: nothing compared. %s", report.sub(0, report.find_char('\r')).c());
        return bad;
    }
    Remaster* r = remaster_start(o);
    RemasterStatus st;
    double last = 0;
    while (!remaster_finished(r)) {
        Sleep(250);
        if (sys_time() - last < 5) continue;
        last = sys_time();
        remaster_status(r, st);
        log_write("status: phase %d, scanned %d/%d, textures %d/%d (kept %d, failed %d), Real-ESRGAN %.0f/%.0f MP, %u MB out, %.0fs, eta %.0fs",
                  st.phase, st.scanned, st.scanTotal, st.texturesDone, st.textures, st.texturesKept, st.texturesFailed, (double)st.aiMpDone,
                  (double)st.aiMp, (unsigned)(u32)(st.bytesOut >> 20), (double)st.seconds, (double)st.eta);
    }
    remaster_status(r, st);
    log_write("finished: phase %d, %d/%d textures (kept %d, failed %d) in %.0fs%s%s", st.phase, st.texturesDone, st.textures, st.texturesKept,
              st.texturesFailed, (double)st.seconds, st.error.empty() ? "" : ": ", st.error.c());
    for (int i = 0; i < st.packs.n; i++) log_write("pack: %s", st.packs[i].c());
    int rc = st.phase == RM_DONE ? 0 : 1;
    remaster_free(r);
    return rc;
}

// Faults are injected only into the self-test install under the requested root.
static void recovery_checks(const Q4Install& in) {
    const DataPaths& paths = q4r_paths();
    Str cfg = q4_user_file(in, "Quake4Config.cfg"), ae = q4_user_file(in, "autoexec.cfg");
    Str data, old = "seta r_gamma \"1.12\"\r\n", other = "seta r_gamma \"1.28\"\r\n";
    Profile p;
    p.set("r_gamma", "1.5");
    ApplyOptions o;
    fs_write_text(cfg.c(), old);
    ApplyResult first = q4_apply(in, p, o);
    fs_write_text(cfg.c(), other);
    ApplyResult second = q4_apply(in, p, o);
    check(first.ok && second.ok && !(first.backupPath == second.backupPath) &&
          fs_read_text(first.backupPath.c(), data) && data == old &&
          fs_read_text(second.backupPath.c(), data) && data == other, "consecutive backup writes keep both versions");
    Str current;
    fs_read_text(cfg.c(), current);
    Str name = path_file(first.backupPath.c());
    SetFileAttributesW(WBuf(cfg), FILE_ATTRIBUTE_READONLY);
    bool restored = q4_restore_backup(in, name.c());
    check(restored && fs_read_text(cfg.c(), data) && data == old && fs_is_readonly(cfg.c()),
          "restore selected copy and preserve the read-only flag");
    fs_clear_readonly(cfg.c());
    Vec<Str> names;
    q4_list_backups(names);
    check(names.n && fs_read_text(path_join(paths.backups.c(), names[0].c()).c(), data) && data == current,
          "restore backs up the outgoing config even when it matches the snapshot");
    check(!q4_restore_backup(in, "Quake4Config-missing.cfg") && fs_read_text(cfg.c(), data) && data == old,
          "a missing backup leaves the live file untouched");

    // Deny reads but allow replacement, so a careless empty-file fallback would succeed.
    HANDLE lock = CreateFileW(WBuf(cfg), GENERIC_READ, FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    bool blocked = lock != INVALID_HANDLE_VALUE && !q4_apply(in, p, o).ok;
    if (lock != INVALID_HANDLE_VALUE) CloseHandle(lock);
    check(blocked && fs_read_text(cfg.c(), data) && data == old, "unreadable config is never replaced by defaults");
    fs_write_text(ae.c(), Str("// user comment\r\nexec myvars.cfg\r\n"));
    Str guard = q4_user_file(in, "q4reborn.cfg"), prevGuard;
    fs_read_text(guard.c(), prevGuard);
    p.set("r_gamma", "1.6");
    lock = CreateFileW(WBuf(ae), GENERIC_READ, FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    blocked = lock != INVALID_HANDLE_VALUE && !q4_apply(in, p, o).ok && !q4_remove_hook(in);
    o.guardHook = false;
    check(blocked && !q4_apply(in, p, o).ok && fs_read_text(guard.c(), data) && data == prevGuard,
          "a locked autoexec leaves the previous guard intact and reports a failed disable");
    o.guardHook = true;
    if (lock != INVALID_HANDLE_VALUE) CloseHandle(lock);
    check(blocked && fs_read_text(ae.c(), data) && data == "// user comment\r\nexec myvars.cfg\r\n",
          "an inaccessible autoexec survives guard installation and removal");
    Str before;
    fs_read_text(cfg.c(), before);
    o.game = "..";
    check(!q4_apply(in, p, o).ok && fs_read_text(cfg.c(), data) && data == before,
          "a mod name must be a single folder");
    // what a virus scanner does with a file that was just written
    Str busy = path_join(paths.dir.c(), "busy.txt");
    fs_write_text(busy.c(), "old");
    HANDLE scan = CreateFileW(WBuf(busy), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    HANDLE closer = CreateThread(0, 0, [](LPVOID h) -> DWORD { Sleep(60); CloseHandle((HANDLE)h); return 0; }, scan, 0, 0);
    bool wrote = fs_write_text(busy.c(), "new");
    if (closer) { WaitForSingleObject(closer, INFINITE); CloseHandle(closer); }
    check(scan != INVALID_HANDLE_VALUE && wrote && fs_read_text(busy.c(), data) && data == "new", "a file another program has open for a moment is still written");
    Str why = sys_error_text(ERROR_BAD_EXE_FORMAT, "Quake4.exe");
    check(why.find("%1") < 0 && why.len() > 12, "Windows' error texts name the file", why.c());
    fs_delete(busy.c());
    Str probe = path_join(paths.dir.c(), ".q4r-write-test");
    if (!fs_exists(probe.c())) {
        fs_write_text(probe.c(), "keep");
        check(fs_dir_writable(paths.dir.c()) && fs_read_text(probe.c(), data) && data == "keep",
              "writability check preserves pre-existing files");
        fs_delete(probe.c());
    }
    app.profile = p;
    app.profileDirty = true;
    fs_write_text(paths.profile.c(), old);
    lock = CreateFileW(WBuf(paths.profile), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    bool failed = lock != INVALID_HANDLE_VALUE && !app_save_now() && app.profileDirty && app.profileSaveFailed;
    if (lock != INVALID_HANDLE_VALUE) CloseHandle(lock);
    check(failed && fs_read_text(paths.profile.c(), data) && data == old && app_save_now() &&
          !app.profileDirty && !app.profileSaveFailed, "locked profile keeps the original and can be retried after unlock");
    app.inst = in;
    app.modal = MODAL_REPORT;
    app.changes.clear();
    app.keep.clear();
    Change gamma; gamma.id = "r_gamma"; gamma.game = "1.9";
    app.changes.push(gamma);
    app.keep.push(true);
    lock = CreateFileW(WBuf(cfg), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    bool locked = lock != INVALID_HANDLE_VALUE;
    app_report_apply(2);
    if (locked) CloseHandle(lock);
    Profile saved;
    check(locked && app.modal == MODAL_REPORT && app.profile.value("r_gamma") == "1.6" &&
          saved.load(paths.profile.c()) && saved.value("r_gamma") == "1.6",
          "failed Keep all leaves the original report choices recoverable");
    app_report_apply(1);
    Q4Cfg retry;
    check(app.modal == MODAL_NONE && retry.load(cfg.c()) && Str(retry.cvar("r_gamma")) == "1.6" &&
          saved.load(paths.profile.c()) && saved.value("r_gamma") == "1.6",
          "Restore all after a failed Keep all restores the original profile and game");
    Q4Cfg empty;
    empty.parse("unbindall\r\n");
    q4_import(p, empty, 0);
    check(p.has_binds() && p.cfg.has_unbindall(), "an intentionally empty key table stays empty during import");
}

// Last test in the process. Drive the real dialogs on a memory canvas with
// synthetic input. The final save/load check uses the scratch data directory.
static void profile_tools_checks(const Str& root) {
    app.headless = true;
    app.inst = Q4Install();
    app.profile = Profile();
    app.borderless = false;
    Vec<KeyBind> keys;
    keys.push({ "SPACE", "_moveup" });
    app.profile.set_binds(keys);
    Setup original = current_setup();
    SavedPreset saved = { 1, "Wide / test", original };
    q4_display_set(saved.setup.profile, { 1920, 1080, 0, DM_BORDERLESS });
    saved.setup.borderless = true;
    saved.setup.profile.cfg.set_bind("SPACE", "_movedown");
    saved.setup.profile.set_int("g_fov", 108);
    saved.setup.profile.set("unknown_custom", "ignored");
    Str path = path_join(root.c(), "test-preset.q4r"), data;
    SavedPreset loaded;
    bool ok = fs_write_text(path.c(), encode_preset(saved)) && fs_read_text(path.c(), data) && decode_preset(data, loaded);
    check(ok && loaded.name == saved.name && loaded.setup.borderless && loaded.setup.profile.ivalue("g_fov") == 108,
          "preset round trip preserves the name, settings and window mode");
    check(!loaded.setup.profile.get("unknown_custom") && !decode_preset(data.sub(0, data.len() - 2), loaded) &&
          !decode_preset(data + "extra", loaded), "presets filter unmanaged values and reject truncated or corrupt data");
    Setup noKeys = resolve_setup(original, loaded.setup, false);
    Setup all = resolve_setup(original, loaded.setup, true);
    check(Str(noKeys.profile.cfg.bind("SPACE")) == "_moveup" && Str(all.profile.cfg.bind("SPACE")) == "_movedown",
          "load with or without preset bindings");
    saved.setup.profile.set_binds(Vec<KeyBind>());
    check(decode_preset(encode_preset(saved), loaded) && loaded.setup.profile.has_binds() &&
          !loaded.setup.profile.cfg.bind("SPACE"), "an explicitly empty binding table survives preset storage");

    history_reset();
    history_frame();
    use_setup(all, "Load preset");
    history_step(-1);
    check(!app.borderless && app.profile.get("g_fov") && app.profile.ivalue("g_fov") == 90 &&
          Str(app.profile.cfg.bind("SPACE")) == "_moveup", "undo a preset including a formerly absent field of view and a key");
    history_step(1);
    check(app.borderless && app.profile.ivalue("g_fov") == 108 && Str(app.profile.cfg.bind("SPACE")) == "_movedown",
          "redo a preset in one step");
    u32 edit = ui_id("g_fov", 3);
    for (int v = 109; v <= 120; v++) { app.profile.set_int("g_fov", v); app_mark_dirty("Field of View", edit); }
    history_step(-1);
    check(app.profile.ivalue("g_fov") == 108, "slider drag coalesces into one step");
    app.profile.set_int("g_fov", 97);
    app_mark_dirty("Field of View");
    history_step(1);
    check(app.profile.ivalue("g_fov") == 97, "editing after Undo clears Redo");
    for (int v = 80; v < 120; v++) { app.profile.set_int("g_fov", v); app_mark_dirty("Field of View"); }
    for (int i = 0; i < 40; i++) history_step(-1);
    check(app.profile.ivalue("g_fov") == 87, "history holds the last 32 edits");
    history_reset();
    history_frame();
    history_step(1);
    check(!history_visible() && app.profile.ivalue("g_fov") == 87, "history cannot cross an import boundary");

    Image screen;
    screen.alloc(1040, 640);
    app.canvas.bind(screen);
    ui.motion = false;
    auto dialog = [](const char* text, UINT vk, bool ctrl = false, float x = -1, int press = 0, float y = 505, bool repeat = false) {
        ui.in = Input();
        ui.in.mx = x;
        ui.in.my = y;
        ui.in.pressed[0] = ui.in.down[0] = press > 0;
        ui.in.released[0] = press < 0;
        while (*text) ui.in.chars.push(utf8_decode(text));
        if (vk) ui.in.keys.push({ vk, repeat ? (1 << 30) : 0, true, ctrl, false });
        ui.begin_frame(&app.canvas, 1.0f / 60);
        ui.layer = 1;
        if (app.modal == MODAL_FIND) draw_find(RectF(0, 0, 736, 536));
        else if (app.modal == MODAL_PRESETS) draw_presets(RectF(0, 0, 844, 548));
        else if (app.modal == MODAL_STUDIO) draw_studio(RectF(0, 0, 964, 554));
        else if (app.modal == MODAL_ENGINE) draw_engine(RectF(0, 0, 964, 554));
        else if (app.modal == MODAL_ATMOSPHERE) draw_atmosphere(RectF(0, 0, 964, 554));
        ui.end_frame();
    };
    // Text input, keyboard editing, and focus recovery after culling a row.
    Str input;
    auto type = [&](const char* text, UINT vk = 0, bool ctrl = false, bool shift = false, bool quotes = true) {
        ui.in = Input();
        while (*text) ui.in.chars.push(utf8_decode(text));
        if (vk) ui.in.keys.push({ vk, 0, true, ctrl, shift });
        ui.begin_frame(&app.canvas, 1.0f / 60);
        ui.focus = ui_id("type_test");
        ui_textbox(ui.focus, RectF(0, 0, 400, 40), &input, 80, false, "", quotes);
        ui.end_frame();
    };
    type("+set ui_name \"Space Marine\"");
    check(input == "+set ui_name \"Space Marine\"", "launch arguments keep quoted values");
    type("", 'A', true);
    type("abc \xC3\xA9");
    type("", VK_LEFT, false, true);
    type("Z");
    check(input == "abc Z", "select all and replace a selected UTF-8 character");
    type("", VK_BACK, true);
    type("\"X\"", 0, false, false, false);
    check(input == "abc X", "word deletion and quote filtering in game text fields");
    ui.begin_frame(&app.canvas, 1.0f / 60);
    ui.end_frame();
    check(!ui.focus, "a hidden textbox releases keyboard shortcuts");
    app_set_dpi(144);
    app_resize(1280, 680);
    check(app.s * MIN_W <= 1280 && app.s * MIN_H <= 680, "high-DPI layout fits a short desktop");
    app_resize(1920, 1080);
    check(app.s == 1.5f, "full DPI returns when the client area grows");
    app_set_dpi(96);
    app.docs = true;
    Str retailBefore = app.profile.cfg.text(), argsBefore = app.extraArgs;
    auto engine_click = [&](float x, float y) {
        dialog("",0,false,x,1,y);
        dialog("",0,false,x,-1,y);
    };
    open_tool(MODAL_ENGINE);
    dialog("",VK_RIGHT);
    engine_click(770,184);
    dialog("",VK_ESCAPE);
    check(!app.oq.active && app.modal == MODAL_NONE && app.oq.values[OQ_BLOOM] == 0,
          "Esc discards an engine switch and visual edits");
    open_tool(MODAL_ENGINE);
    engine_click(700,117);
    engine_click(760,225);
    engine_click(770,184);
    engine_click(480,32);  // Test setup
    engine_click(856,506); // simulated result in documentation mode
    dialog("",VK_LEFT);
    dialog("",VK_ESCAPE);
    check(!app.oq.active && app.modal == MODAL_ENGINE && !app.session.process,
          "test view keeps the engine draft private and returns without starting a game");
    dialog("",VK_ESCAPE,false,-1,0,505,true);
    check(app.modal == MODAL_ENGINE,"holding Escape after a test does not discard the draft");
    // Deny replacement of the scratch INI to simulate a failed atomic save.
    HANDLE lockedIni = CreateFileW(WBuf(q4r_paths().ini),GENERIC_READ,FILE_SHARE_READ,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    check(lockedIni != INVALID_HANDLE_VALUE,"lock the scratch settings for a failed Apply");
    if (lockedIni != INVALID_HANDLE_VALUE) {
        app.headless = false;
        engine_click(856,506);
        app.headless = true;
        CloseHandle(lockedIni);
        check(app.modal == MODAL_ENGINE && !app.oq.active && !app.ini.get_bool("openQ4","active",false) &&
              !app.oq.values[OQ_API] && !app.ini.get_int("openQ4","renderer"),
              "failed Apply leaves the previous engine and settings intact for Play and autosave");
    }
    engine_click(856,506);
    check(app.oq.active && app.ini.get_bool("openQ4","active",false) && app.oq.values[OQ_API] == 2 &&
          str_ieq(oq_look_name(app.oq),"Enhanced"), "Apply selects openQ4 with Vulkan and Enhanced");
    open_tool(MODAL_ENGINE);
    engine_click(300,32);  // Advanced
    engine_click(708,114); // Cinematic
    engine_click(480,32);
    engine_click(856,506);
    engine_click(480,32);  // View values
    dialog("",VK_ESCAPE);  // Summary
    dialog("",VK_ESCAPE);  // Advanced
    check(app.modal == MODAL_ENGINE && oq_detail(app.oq) == OQ_INHERIT,
          "the detailed test report returns to the unsaved advanced draft");
    engine_click(856,506);
    check(oq_detail(app.oq) == OQ_CINEMATIC && app.oq.values[OQ_API] == 2 &&
          app.ini.get_int("openQ4","reflections") == 2, "apply advanced settings from the test view");
    open_tool(MODAL_ENGINE);
    dialog("",'A');
    engine_click(561,114); // Balanced
    dialog("",VK_ESCAPE);
    dialog("",VK_ESCAPE);
    check(oq_detail(app.oq) == OQ_CINEMATIC && app.modal == MODAL_NONE,"cancelling a second advanced look preserves the first");
    open_tool(MODAL_ENGINE);
    engine_click(690,32);
    engine_click(532,150);  // Atmosphere
    engine_click(532,212);  // Effects HD
    engine_click(436,212);  // move Effects up
    engine_click(856,506);
    check(app.oq.packs.active() && app.oq.packs.ids.n == 2 && app.oq.packs.ids[0] == "effects_hd" &&
          app.oq.packs.ids[1] == "lights","visual packs can be added and reordered independently");
    open_tool(MODAL_ENGINE);
    dialog("",'P');
    engine_click(892,106);  // suspend, keep order
    dialog("",VK_ESCAPE);
    engine_click(856,506);
    check(!app.oq.packs.enabled && app.oq.packs.ids.n == 2 && app.oq.packs.ids[0] == "effects_hd" &&
          str_ieq(oq_look_name(app.oq),"Enhanced"),"suspend packs and return to Engine setup without losing settings");
    open_tool(MODAL_ENGINE);
    dialog("",'P');
    engine_click(547,94);   // Clear
    dialog("",VK_ESCAPE);
    dialog("",VK_ESCAPE);
    check(app.oq.packs.ids.n == 2,"Esc discards clearing a visual pack selection");
    open_tool(MODAL_ENGINE);
    engine_click(886,184);
    dialog("",VK_LEFT);
    engine_click(856,506);
    check(!app.oq.active && !app.ini.get_bool("openQ4","active",true) && app.oq.values[OQ_API] == 0 &&
          str_ieq(oq_look_name(app.oq),"In game") && app.profile.cfg.text() == retailBefore && app.extraArgs == argsBefore,
          "Reset and switching back leave the retail profile and arguments untouched");
    app.oq = OqSettings();
    int packsBefore = app.packs.packs.n;
    open_tool(MODAL_ATMOSPHERE);
    dialog("", '2');
    dialog("", VK_RIGHT);
    dialog("", 0, false, 453, 1, 237);
    dialog("", 0, false, 562, 1, 237);
    dialog("", 0, false, 562, -1, 237);
    dialog("", 0, false, 490, 1, 407);
    dialog("", 0, false, 490, -1, 407);
    dialog("", 0, false, 721, 1, 407);
    dialog("", 0, false, 721, -1, 407);
    dialog("", VK_DOWN);
    check(ui.popupId == ui_id("light_sample") && ui.popupHighlight == 2, "keyboard navigation in the light map list");
    dialog("", VK_ESCAPE);
    check(!ui.popupId && app.modal == MODAL_ATMOSPHERE, "Esc closes the light map list before the editor");
    dialog("", VK_ESCAPE);
    check(app.modal == MODAL_NONE && app.packs.packs.n == packsBefore, "Esc discards lighting edits without touching the pack library");
    app.rmStyle = RM_CLASSIC;
    open_tool(MODAL_STUDIO);
    dialog("normal", VK_DOWN);
    dialog("", 0, false, 484, 1, 397);   // sphere view
    dialog("", 0, false, 484, -1, 397);
    dialog("", 0, false, 620, 1, 244);
    dialog("", 0, false, 665, 1, 244);
    dialog("", 0, false, 665, -1, 244);
    dialog("", 0, false, 868, 1, 397);
    dialog("", 0, false, 868, -1, 397);
    dialog("", 0, false, 265, 1);
    dialog("", 0, false, 265, -1);
    dialog("", VK_ESCAPE);
    check(app.modal == MODAL_NONE && app.rmStyle == RM_CLASSIC && !app.rmExcluded.n, "Esc cancels Material Studio changes");
    open_tool(MODAL_STUDIO);
    dialog("", 0, false, 265, 1);
    dialog("", 0, false, 265, -1);
    dialog("", 0, false, 865, 1, 397);
    dialog("", 0, false, 865, -1, 397);
    dialog("", 0, false, 880, 1);
    dialog("", 0, false, 880, -1);
    check(app.modal == MODAL_NONE && app.rmStyle == RM_STRONG && app.ini.get_int("remaster", "style") == RM_STRONG,
          "Apply saves the selected finish without starting a remaster");
    Vec<Str> ignored;
    rm_read_exclusions(app.ini, ignored);
    check(ignored.n == 1 && ignored[0] == "textures/foundry/service_hatch.dds",
          "Apply persists the skipped archive path");
    app.rmExcluded.clear();
    if (app.modal == MODAL_STUDIO) close_tool();
    app.docs = false;
    open_tool(MODAL_FIND);
    dialog("space", 'D', true);
    check(app.ini.get_bool("pins", "_movedown", false), "search by bound key and pin the matching action");
    dialog("", VK_ESCAPE);
    open_tool(MODAL_FIND);
    dialog("", VK_RETURN);
    check(app.page == P_CONTROLS && app.findRow == ui_id("_movedown", 50), "pinned action leads the next search");
    app.ini.remove("pins", "_movedown");
    app.ini.set_bool("pins", "rm_esrgan", true);
    open_tool(MODAL_FIND);
    dialog("", VK_RETURN);
    check(app.page == P_MODS && app.findRow == ui_id("rm_esrgan"), "a v1.2 Real-ESRGAN pin opens the upscaler row");
    app.ini.remove("pins", "rm_esrgan");
    app.docs = true;
    int origin = app.page;
    open_tool(MODAL_FIND);
    dialog("openQ4", VK_RETURN);
    check(app.modal == MODAL_ENGINE && app.page == origin && !app.oq.active, "openQ4 search opens settings without switching engines");
    engine_click(480,32);   // Test setup is available only on the openQ4 draft.
    dialog("",VK_ESCAPE);
    check(app.modal == MODAL_ENGINE && !app.oq.active, "the direct shortcut selects the openQ4 draft");
    dialog("",VK_ESCAPE);
    check(app.modal == MODAL_NONE && !app.oq.active,"cancelling the openQ4 shortcut keeps retail selected");
    open_tool(MODAL_FIND);
    dialog("openQ4 TAA", VK_RETURN);
    dialog("",VK_ESCAPE);
    check(app.modal == MODAL_ENGINE && !app.oq.active, "search opens openQ4 advanced without applying a draft");
    dialog("",VK_ESCAPE);
    open_tool(MODAL_FIND);
    dialog("openQ4 packs", VK_RETURN);
    engine_click(532,150);
    dialog("",VK_ESCAPE);
    check(app.modal == MODAL_ENGINE && !app.oq.packs.ids.n, "pack search opens the draft order directly");
    dialog("",VK_ESCAPE);
    app.docs = false;
    open_tool(MODAL_FIND);
    dialog("game engine", VK_RETURN);
    check(app.page == P_SETTINGS && app.findRow == ui_id("set_engine"), "the Game Engine result still leads to Launcher");
    open_tool(MODAL_FIND);
    dialog("atmosphere", VK_RETURN);
    check(app.page == P_GRAPHICS && app.findRow == ui_id("light_pack"), "find the lighting editor in Graphics");
    open_tool(MODAL_FIND);
    dialog("material studio", VK_RETURN);
    check(app.page == P_MODS && app.findRow == ui_id("rm_style"), "find Material Studio in Mods");
    open_tool(MODAL_FIND);
    dialog("image_downSizeLimit", VK_RETURN);
    check(app.page == P_GRAPHICS && app.findRow == ui_id("image_downSizeLimit") && app.findAdvanced && !app.showAdvanced,
          "find a hidden advanced control by console name without changing the preference");
    open_tool(MODAL_FIND);
    dialog("nothing matches this", VK_RETURN);
    check(app.modal == MODAL_FIND && app.page == P_GRAPHICS, "empty search results cannot jump to a stale selection");
    dialog("", VK_ESCAPE);
    open_tool(MODAL_PRESETS);
    dialog("My setup", VK_RETURN);
    dialog("", VK_ESCAPE);
    app.profile.set_int("g_fov", 100);
    app_mark_dirty("Field of View");
    open_tool(MODAL_PRESETS);
    dialog("", VK_RETURN, true);
    check(app.modal == MODAL_NONE && app.profile.ivalue("g_fov") == 87, "save and reload a named setup through the dialogs");
    history_step(-1);
    check(app.profile.ivalue("g_fov") == 100, "undo the dialog's preset load");
    // Exercise the disk-backed dialog only in an empty test library. Never
    // update or delete an existing preset, even if a test path was reused.
    Str dir = path_join(q4r_paths().dir.c(), "presets");
    Vec<Str> files;
    if (!fs_dir_exists(dir.c()) || (fs_list(dir.c(), files, false) && !files.n)) {
        auto click = [&](float x) { dialog("", 0, false, x, 1); dialog("", 0, false, x, -1); };
        Str first = path_join(dir.c(), "preset-01.q4r");
        app.headless = false;
        app.profile.cfg.parse("// Imported profile\r\nseta g_fov \"100\"\r\n");
        open_tool(MODAL_PRESETS);
        dialog("Round trip", VK_RETURN);
        dialog("", VK_ESCAPE);
        bool wrote = fs_read_text(first.c(), data) && decode_preset(data, loaded) && loaded.name == "Round trip";
        check(wrote, "Save new uses the preset folder in the scratch data directory");
        if (wrote) {
            app.profile.set_int("g_fov", 110);
            open_tool(MODAL_PRESETS);
            dialog("", VK_RETURN, true);
            check(app.modal == MODAL_NONE && app.profile.ivalue("g_fov") == 100, "reopen Presets and load from disk");
            app.profile.set_int("g_fov", 105);
            open_tool(MODAL_PRESETS);
            dialog("round trip", VK_RETURN);
            check(!fs_exists(path_join(dir.c(), "preset-02.q4r").c()), "duplicate preset names are case insensitive");
            click(200);
            dialog("", VK_ESCAPE);
            Str current;
            check(fs_read_text(first.c(), current) && current == data, "cancel an update without changing the file");
            click(200);
            click(730);
            check(fs_read_text(first.c(), data) && decode_preset(data, loaded) && loaded.setup.profile.ivalue("g_fov") == 105,
                  "confirm an update and read the replaced file");
            click(80);
            check(fs_exists(first.c()), "delete waits for confirmation");
            click(730);
            check(!fs_exists(first.c()) && app.profile.ivalue("g_fov") == 105, "delete only the saved copy");
            close_tool();
        }
        app.headless = true;
    }
    app.canvas.bind(0, 0, 0);
}

static void hub_checks(const Str& root, const Q4Install& game) {
    using namespace library;
    Str dir = join(root, Str::fmt("hub-%u", GetTickCount()));
    fs_mkdirs(dir.c());
    check(!component("CON.txt") && !component("..") && !component("file:stream") && !validPath("a/../b") &&
              !slot("save +quit") && slot("Checkpoint 02"),
          "hub paths reject devices, escapes and console commands");
    check(newer("v1.10.0", "1.9.9") && !newer("1.5.0", "v1.5.0") && !newer("v2.x.0", "1.5.0"),
          "release comparison is numeric and stable only");
    Str digest = "1234567890abcdef1234567890abcdef1234567890abcdef1234567890abcdef";
    Str json = "{\"tag_name\":\"v0.15.0\",\"assets\":[{\"uploader\":{},\"digest\":\"sha256:" + digest +
               "\",\"browser_download_url\":\"https://github.com/themuffinator/openQ4/releases/download/v0.15.0/"
               "openq4-0.15.0-windows-x64.zip\"}]}";
    Vec<Release> feed;
    releases(json, feed);
    check(feed.n == 1 && feed[0].hash == digest, "engine feed requires the exact release and its digest");
    Str early = json.sub(0, 23) + "\"prerelease\": true," + json.sub(23);
    Str stable = json.sub(0, 23) + "\"prerelease\":false," + json.sub(23);
    releases(early, feed);
    int testing = feed.n;
    releases(stable, feed);
    check(!testing && feed.n == 1, "releases marked as early are not offered");
    json.p[json.find("github.com")] = 'x';
    releases(json, feed);
    check(!feed.n, "engine feed rejects alternate hosts");
    Str log = "frame: all:30000\nQ4R_START\n";
    for (int i = 0; i < 108; i++)
        log += i < 8 ? "frame: all:30000\n" : "frame: all: 20 gfr:0\n";
    check(!timings(log).frames, "benchmark ignores an interrupted run");
    Sample sample = timings(log + "Q4R_END\n");
    check(sample.frames == 100 && sample.fps == 50 && sample.average10 == 200 && sample.slow10 == 200,
          "benchmark excludes startup and reports measured timings");
    check(modId("TestMod_1.2") && !modId("q4base") && !modId("bad..name") && !modId("a/b") && !modId("test +exec") &&
              !slot("checkpoint.exe"),
          "mod versions allow dots without weakening save names");
    {
        Ini prev = app.ini;
        auto before = app.inst;
        auto previousEngine = app.oq;
        app.inst = game;
        app.oq.active = false;
        Str mod = "oldMod_1.2";
        app.ini.set("playMod", hub::folderKey().c(), mod.c());
        check(hub_mod() == mod && hub::saveDir(false, "Bravo") == q4_real_file(game, "savegames", mod.c()) &&
                  hub::saveDir(false, "../unsafe").empty(),
              "home and save copies share the versioned mod folder");
        app.oq.active = true;
        check(hub_mod().empty() && scope(game, true, "") != scope(game, false, "OpenQ4"),
              "a retail mod cannot alias the engine save backup folder");
        Str capture = join(hub::location("capture"), Str::fmt("case-%u", GetTickCount()));
        fs_mkdirs(capture.c());
        Str a = join(capture, "left.tga"), b = join(capture, "right.tga");
        fs_write_text(a.c(), "sample");
        app.ini.set("benchmark", "classic", a.c());
        app.ini.set("benchmark", "current", b.c());
        app.ini.set_int("classic", "frames", 100);
        app.ini.set_int("current", "frames", 120);
        hub::h.captures[0] = "old left";
        hub::h.captures[1] = "old right";
        hub::restoreBenchmark();
        check(hub::h.captures[0] == "old left" && hub::h.captures[1] == "old right",
              "partial captures preserve the previous pair");
        fs_write_text(b.c(), "sample");
        hub::restoreBenchmark();
        check(hub::h.captures[0] == a && hub::h.captures[1] == b && hub::h.samples[1].frames == 120,
              "benchmark restores a complete pair together");
        app.inst = before;
        app.oq = previousEngine;
        app.ini = prev;
    }
    Str mod = "HubDemo_1.2_" + Str::fmt("%u", GetTickCount());
    Str file = join(dir, "bundle.zip"), pk4 = join(dir, "local.pk4"), err;
    Vec<Pk4File> assets;
    add_file(assets, "textures/hub/demo.tga", "sample texture");
    check(pk4_write_stored(pk4.c(), assets) && !inspect(game, pk4).full,
          "standalone pack remains on the asset route");
    Vec<Pk4File> zip;
    Pk4File& pack = zip.push();
    pack.name = mod + "/pak001.pk4";
    fs_read(pk4.c(), pack.data);
    add_file(zip, (mod + "/description.txt").c(), "Hub test\nAn example campaign");
    add_file(zip, (mod + "/version.txt").c(), "1.0");
    auto package = [&]() {
        pk4_write_stored(file.c(), zip);
        return inspect(game, file);
    };
    auto m = package();
    check(m.full && !m.update && m.reason.empty() && m.packs == 1 && m.folder == mod && m.version == "1.0",
          "mod ZIP detection reads metadata and the unique root", m.reason.c());
    check(install(game, m, err), "install a complete data mod in the fixture", err.c());
    Str folder = join(game.dir, mod), saved = join(folder, "savegames"), cfg = join(folder, "Quake4Config.cfg");
    fs_mkdirs(saved.c());
    fs_write_text(cfg.c(), "fixture");
    fs_write_text(join(saved, "autosave_game_airdefense1.save").c(), "state");
    fs_write_text(join(saved, "autosave_game_airdefense1.txt").c(), "\"Fixture\"");
    fs_write_text(join(saved, "autosave_game_airdefense1.tga").c(), "thumbnail");
    Vec<Entry> saves;
    scan(game, dir, false, mod, false, saves);
    check(saves.n == 1 && saves[0].name == "Fixture" && hub::mission(saves[0].id) == 0,
          "scan the mod's saves and locate the mission");
    Str copies = join(dir, "copies");
    check(saves.n && copySave(saves[0], copies, "Alpha", err) && fs_exists(join(copies, "Alpha.tga").c()) &&
              !copySave(saves[0], copies, "Alpha", err) && !copySave(saves[0], copies, "../bad", err),
          "backups include thumbnails, never overwrite and reject traversal");
    Str namedText;
    check(saves.n && copySave(saves[0], copies, "Bravo", err, true) &&
              fs_read_text(join(copies, "Bravo.txt").c(), namedText) && namedText.starts_with("\"Bravo\""),
          "renamed playable copies also update the in-game label");
    check(scope(game, true, "") != scope(game, false, "") && scope(game, false, mod) != scope(game, false, ""),
          "save roots are unique per engine and mod");
    scan(game, dir, true, "", false, saves);
    check(!saves.n, "retail saves never leak into the openQ4 list");
    PackLibrary lib;
    auto& p = lib.packs.push();
    p.enabled = true;
    p.path = pk4;
    p.file = "pack.pk4";
    Conflict conflict = conflicts(game, mod, lib);
    check(conflict.count == 1 && conflict.winner == mod, "mod conflict reports the higher priority folder");
    err.clear();
    m = package();
    check(m.update && install(game, m, err) && fs_exists(cfg.c()) &&
              fs_exists(join(saved, "autosave_game_airdefense1.save").c()),
          "mod update preserves saves and config", err.c());
    add_file(zip, (mod + "/../escape.pk4").c(), "bad");
    check(!package().reason.empty() && !fs_exists(join(game.dir, "escape.pk4").c()),
          "mod ZIP rejects relative traversal");
    Str archived;
    check(retire(game, mod, archived) && !fs_dir_exists(folder.c()) &&
              fs_exists(join(archived, "Quake4Config.cfg").c()),
          "managed uninstall archives all user data");
    Vec<Archived> backups;
    archives(game, backups);
    bool restored = false;
    for (const auto& a : backups)
        if (a.path == archived) {
            restored = restore(game, a, err) && !restore(game, a, err) && fs_exists(cfg.c());
            break;
        }
    check(restored, "restore a managed archive without overwriting an existing mod");
    check(!retire(game, "q4base", archived), "retail folders cannot be uninstalled");
    Pk4 bad;
    check(patch_cd16(file.c(), 16, 0) && bad.open(file.c()) && !bad.extract(0, join(dir, "corrupt.pk4").c()) &&
              !fs_exists(join(dir, "corrupt.pk4").c()),
          "bad CRC aborts mapped extraction and leaves no output file");
    auto oq = app.oq;
    auto packs = app.packs;
    app.oq.active = false;
    app.oq.dir = "PrivateDirectory";
    app.oq.packs.ids.clear();
    app.oq.packs.ids.push("example");
    app.packs.packs.clear();
    auto& asset = app.packs.packs.push();
    asset.id = "example";
    asset.enabled = true;
    app.oq.values[OQ_FILTER] = 3;
    Ini ini;
    hub::profileWrite(ini, "Trial", mod);
    Str path = join(dir, "trial.q4r"), text;
    ini.save(path.c());
    fs_read_text(path.c(), text);
    ini.load(path.c());
    SavedPreset preset;
    Str chosen;
    OqSettings engine;
    Vec<Str> order;
    check(text.find("PrivateDirectory") < 0 && hub::profileRead(ini, preset, chosen, engine, order, err) &&
              order.n == 1 && order[0] == "1example" && engine.packs.index("example") == 0 &&
              engine.values[OQ_FILTER] == 3 && chosen == mod && engine.dir == "PrivateDirectory" &&
              !preset.setup.profile.has_binds(),
          "portable profile round trip preserves both orders without local paths or bindings", err.c());
    ini.set("play", "mod", "NewMod");
    check(!hub::profileRead(ini, preset, chosen, engine, order, err), "profiles reject modified payloads");
    const auto& pr = rm_preset(RM_EVERYTHING);
    hub::Group group;
    group.preset = RM_EVERYTHING;
    app.packs.packs.clear();
    for (int k = 1; k <= 8; k++) {
        auto& part = app.packs.packs.push();
        part.id = Str::fmt("%s_%d", pr.packId, k);
        group.ids.push(part.id);
        part.name = Str::fmt("%s (%d of 8)", pr.packName, k);
        part.author = "Quake 4 Reborn";
        part.version = "4x";
        part.readable = true;
        part.files = part.ddsFiles = 1;
        part.description = Str(pr.what) + ", rebuilt at 4x with Real-ESRGAN on this PC. Finish: Refined.";
    }
    check(hub::complete(group, 4) && !hub::complete(group, 2),
          "eight generated Ultra parts are one scale-specific collection");
    for (auto& part : app.packs.packs)
        part.description = Str(pr.what) + ", rebuilt at 4x with Real-ESRGAN on this PC.";
    check(hub::complete(group, 4), "wizard reuses older AI sets without a finish field");
    group.ids.remove(7);
    app.packs.packs.remove(7);
    check(!hub::complete(group), "an incomplete collection cannot be reused by the wizard");
    app.oq = oq;
    app.packs = packs;

    // ---- a play profile, loaded for real and taken back in one step
    {
        bool wasHeadless = app.headless;
        Ini wasIni = app.ini;
        Q4Install wasInst = app.inst;
        Profile wasProfile = app.profile;
        app.headless = false;                    // it writes to the made-up game and the test's data folder
        app.inst = game;
        app.modal = MODAL_NONE;
        app.oq.active = false;
        app_packs_refresh();
        app.profile.set("g_fov", "91");
        app.profile.set("sensitivity", "7");
        app.profile.set("ui_name", "Sender");
        app_save_now();
        history_reset();
        history_frame();
        hub::h.mod = Str();
        hub::h.tab = hub::PROFILES;
        hub::h.name = "Wide";
        app.profile.set("g_fov", "110");
        hub::profileSave(true);                  // for a friend
        Str sent = join(hub::location("Exports"), "Wide.q4r");
        Ini shared;
        SavedPreset theirs;
        bool ownLeftOut = shared.load(sent.c()) && hub::profileRead(shared, theirs, chosen, engine, order, err) &&
                          !theirs.setup.profile.get("ui_name") && !theirs.setup.profile.get("sensitivity") &&
                          !theirs.setup.profile.get("r_customWidth") && theirs.setup.profile.ivalue("g_fov") == 110;
        check(ownLeftOut, "a profile made to share leaves out the name, mouse and resolution", err.c());
        fs_mkdirs(hub::location("PlayProfiles").c());
        fs_copy(sent.c(), join(hub::location("PlayProfiles"), "Wide.q4r").c(), true);
        app.profile.set("g_fov", "91");
        app.profile.set("sensitivity", "3");
        app.profile.set("ui_name", "Friend");
        app_save_now();
        history_reset();
        history_frame();
        Vec<Str> packsBefore;
        for (const auto& p : app.packs.packs) packsBefore.push(Str(p.enabled ? "1" : "0") + p.id);
        hub::refresh();
        int at = -1;
        for (int i = 0; i < hub::h.profiles.n; i++) if (hub::h.profiles[i] == "Wide") at = i;
        Str note = at >= 0 && at < hub::h.profileNotes.n ? hub::h.profileNotes[at] : Str();
        check(note.starts_with("Quake 4") && note.find("AA") > 0 && note.find("\xC3\x97") < 0,
              "the list says what a profile holds, and a shared one names no resolution", note.c());
        hub::h.selected = rt_max(0, at);
        hub::profileLoad();
        bool loaded = at >= 0 && app.profile.ivalue("g_fov") == 110 && app.profile.value("ui_name") == "Friend" &&
                      app.profile.value("sensitivity") == "3" && hub::h.profiles[hub::h.selected] == "Wide";
        check(loaded, "loading it keeps the player's own name and mouse, and the profile stays selected",
              Str::fmt("%s, %s", app.profile.value("ui_name").c(), app.profile.value("g_fov").c()).c());
        hub::setMod("OtherMod");                 // whatever happened since, Undo brings back all of it
        history_step(-1);
        bool same = packsBefore.n == app.packs.packs.n;
        for (int i = 0; same && i < packsBefore.n; i++) same = packsBefore[i] == Str(app.packs.packs[i].enabled ? "1" : "0") + app.packs.packs[i].id;
        check(app.profile.ivalue("g_fov") == 91 && hub_mod().empty() && !app.oq.active && same,
              "Undo after loading a play profile brings back the settings, engine, mod and packs", hub_mod().c());
        history_reset();
        app.toasts.clear();
        app.headless = wasHeadless;
        app.ini = wasIni;
        app.inst = wasInst;
        app.profile = wasProfile;
        app.profileDirty = false;
        app.oq = oq;
        app.packs = packs;
    }
}

// ---------------------------------------------------------------- a made-up game for the remaster
// One gentle slope as a height map, and files made to break the reader. Nothing
// here comes from the game.
static void remaster_sample_checks(const Str& root) {
    say("---- texture remaster on made-up files");
    Str dir = path_join(root.c(), "sample-game"), base = path_join(dir.c(), "q4base");
    fs_mkdirs(base.c());
    const int N = 64;
    Image flat, slope;
    flat.alloc(N, N);
    slope.alloc(N, N);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        flat.row(y)[x] = 0xFF8080FFu;
        u32 g = 60 + rt_min(x, N - 1 - x);        // one level a pixel, up and down again
        slope.row(y)[x] = 0xFF000000u | g << 16 | g << 8 | g;
    }
    Vec<Pk4File> v;
    auto tga = [&](const char* name, const Image& im) { Pk4File& f = v.push(); f.name = name; tga_encode(im, false, f.data); };
    tga("textures/n_local.tga", flat);
    tga("textures/h.tga", slope);
    tga("textures/a.tga", slope);
    Vec<Image> one;
    one.push(flat);
    Pk4File& made = v.push();
    made.name = "progimg/addnormals/textures/n_local_heightmap__textures_h_4.dds";
    bool encoded = dds_encode(one, DDS_RXGB, made.data);
    // a height map of a program, and more programs in one another than the stack holds
    add_file(v, "progimg/heightmap/downsize/textures/a_1_4.dds", "x");
    Str deep = "progimg/";
    for (int i = 0; i < 6400; i++) deep += "makealpha/";
    add_file(v, (deep + "textures/a.dds").c(), "x");
    pk4_write_stored(path_join(base.c(), "pak001.pk4").c(), v);

    RemasterOptions o;
    o.gameDir = dir;
    o.lang = "english";
    o.workDir = path_join(root.c(), "sample-work");
    o.include = "*";
    o.scale = 4;
    o.maxSize = rm_max_size(4);
    o.workers = 2;
    RemasterPlanInfo info;
    Str err;
    check(encoded && remaster_plan(o, info, err) && info.textures > 0, "image programs nested without end or misused in a pack are skipped",
          err.empty() ? Str::fmt("%d textures", info.textures).c() : err.c());

    o.include = "*n_local*";
    Remaster* r = remaster_start(o);
    double t0 = sys_time();
    while (!remaster_finished(r) && sys_time() - t0 < 60) Sleep(5);
    RemasterStatus st;
    remaster_status(r, st);
    remaster_free(r);
    // the tilt across the rising half: the same everywhere, no steps between the grey levels
    int lo = 255, hi = 0;
    Pk4 pk;
    Vec<u8> data;
    Image big;
    if (st.packs.n && pk.open(st.packs[0].c()) && pk.read(pk.find(made.name.c()), data) && dds_decode(data.d, data.n, big) && big.w == N * 4)
        for (int x = big.w / 8; x < big.w * 3 / 8; x++) {
            int nx = (big.row(big.h / 2)[x] >> 16) & 255;
            lo = rt_min(lo, nx);
            hi = rt_max(hi, nx);
        }
    check(st.phase == RM_DONE && hi - lo <= 4 && hi < 128 && lo > 118, "a gentle slope in a height map stays even when it is enlarged",
          Str::fmt("%s, %d to %d", st.error.empty() ? "done" : st.error.c(), lo, hi).c());
    pk.close();
    remaster_discard(o.workDir.c());

    // carrying on needs the folder the run was made from; its language goes with it
    o.workers = 1;
    r = remaster_start(o);
    remaster_stop(r);
    while (!remaster_finished(r)) Sleep(5);
    remaster_free(r);
    r = remaster_start(o);
    while (!remaster_finished(r)) Sleep(5);
    remaster_free(r);
    RemasterSaved sv;
    check(remaster_saved(o.workDir.c(), sv) && path_ieq(sv.game.c(), dir.c()) && sv.lang == "english",
          "a remaster remembers its Quake 4 folder and language", sv.game.c());
    remaster_discard(o.workDir.c());

    // templates that use templates: a few hundred bytes that would unfold to gigabytes
    Str bomb = "guide t0 ( a ) { a a a a a a a a a a a a }\n";
    for (int i = 1; i < 8; i++) bomb += Str::fmt("guide t%d ( a ) { guide x t%d ( \"a a a a a a a a a a a a\" ) }\n", i, i - 1);
    Str use = "guide textures/bomb t7 ( \"textures/a textures/a textures/a\" )\n", open;
    for (int i = 0; i < 16000; i++) open += "guide a ( ";
    t0 = sys_time();
    MtrScan ms;
    ms.add_guides(bomb.c(), bomb.len());
    ms.add_guides(open.c(), open.len());
    ms.add_materials(use.c(), use.len());
    ms.finish();
    double sec = sys_time() - t0;
    check(sec < 8, "a template file made to unfold without end is given up on", Str::fmt("%.2f s", sec).c());
}

// ---------------------------------------------------------------- settings: import, change report, optimizer
// Made-up installs with a small config each. The app's own state is put back at the end.
static void settings_checks(const Str& root) {
    say("---- settings: import, the change report and the optimizer");
    const DataPaths& P = q4r_paths();
    static const char* const BASE =
        "unbindall\r\nbind \"w\" \"_forward\"\r\nbind \"SPACE\" \"_moveup\"\r\nbind \"MOUSE1\" \"_attack\"\r\n"
        "seta com_machineSpec \"3\"\r\nseta r_mode \"17\"\r\nseta r_displayRefresh \"120\"\r\nseta r_aspectRatio \"1\"\r\n"
        "seta r_fullscreen \"1\"\r\nseta r_multiSamples \"8\"\r\nseta sensitivity \"5\"\r\nseta s_volume \"0.5\"\r\nseta ui_name \"bob\"\r\n";
    bool wasHeadless = app.headless;
    int wasPolicy = app.policy;
    Q4Install wasInst = app.inst;
    Vec<KeyBind> wasBinds = app.defaultBinds;
    Str cfg, ae;
    auto start = [&](const char* name, const char* config, const char* autoexec) {
        // the launcher as on its first start, with an install of its own
        Str dir = path_join(root.c(), name), base = path_join(dir.c(), "q4base");
        fs_mkdirs(base.c());
        wipe(base.c());
        fs_write_text(path_join(dir.c(), "Quake4.exe").c(), Str("x"));
        fs_write_text(path_join(base.c(), "pak001.pk4").c(), Str("x"));
        cfg = path_join(base.c(), "Quake4Config.cfg");
        ae = path_join(base.c(), "autoexec.cfg");
        if (config) fs_write_text(cfg.c(), Str(config));
        if (autoexec) fs_write_text(ae.c(), Str(autoexec));
        Q4Install in;
        q4_validate(dir.c(), in, "Manual");
        in.protectedDir = in.runAsAdmin = false;
        app.profile = Profile();
        app.modal = MODAL_NONE;
        app.changes.clear();
        app.keep.clear();
        app.policy = POLICY_ASK;
        app.profileDirty = app.applyAfterPlay = app.externalPlay = false;
        app.ini = Ini();
        app.defaultBinds.clear();
        app.inst = in;
        const Str* const saved[] = { &P.snapshot, &P.modSnapshot, &P.snapshotGame, &P.profile, &P.ini };
        for (int i = 0; i < COUNTOF(saved); i++) fs_delete(saved[i]->c());
        return in;
    };
    auto in_game = [&](const char* id) { Q4Cfg c; c.load(cfg.c()); return Str(c.cvar(id) ? c.cvar(id) : "(none)"); };
    auto game_sets = [&](const char* id, const char* value) { Q4Cfg c; c.load(cfg.c()); c.set_cvar(id, value); c.save(cfg.c()); };
    app.headless = false;

    // ---- keys
    Str z = q4_key_from_vk('Z', 0x15 << 16), one = q4_key_from_vk('1', 0x02 << 16);     // Z where a US board has Y
    check(z == "z" && one == "1" && !q4_key_from_vk(VK_OEM_3, 0x29 << 16) && q4_key_display("SEMICOLON") == ";",
          "a key is named by what it types in the player's layout, as in Quake 4");
    Q4Cfg keys;
    keys.parse("unbindall\r\nbind \"F\" \"kill\"\r\nbind \"f\" \"_impulse50\"\r\n");
    Vec<KeyBind> kb;
    keys.binds(kb);
    check(kb.n == 2 && Str(keys.bind("f")) == "_impulse50" && q4_key_eq("SPACE", "space") && !q4_key_eq("F", "f"),
          "bind \"F\" is not the F key, which Quake 4 calls \"f\"");

    // ---- importing
    start("cfg-import", BASE, "seta sensitivity 3\r\nbind \"x\" \"vstr zoom\"\r\nseta net_serverDlBaseURL http://example.com/q4\r\n"
                              "seta ui_name 'Bob Smith' // mine\r\n");
    bool ok = app_import_from_game();
    const char* x = app.profile.cfg.bind("x");
    check(ok && app.profile.value("sensitivity") == "3" && app.profile.value("ui_name") == "Bob Smith" && x && Str(x) == "vstr zoom" &&
              Str(app.profile.cfg.bind("SPACE")) == "_moveup",
          "the first import takes settings and keys from autoexec.cfg as well", app.profile.value("ui_name").c());
    app.profile.set("g_fov", "105");
    app.profile.set("sensitivity", "6");
    ok = app_save_now();
    Str text;
    fs_read_text(ae.c(), text);
    check(ok && text.find("http://example.com/q4") >= 0 && text.find("exec q4reborn.cfg") >= 0 && in_game("sensitivity") == "6",
          "the guard's line leaves a web address in autoexec.cfg whole");
    ok = app_import_from_game();
    check(ok && app.profile.value("g_fov") == "105" && app.profile.value("sensitivity") == "6",
          "importing again keeps the field of view and passes over lines the guard overrides", app.profile.value("sensitivity").c());
    app_save_now();
    u8 zeros[600] = {};
    fs_write(cfg.c(), zeros, sizeof(zeros));       // what a power cut can leave
    ok = app_save_now();
    check(ok && app.modal == MODAL_NONE && in_game("sensitivity") == "6", "a config left full of zeros is written again");
    fs_delete(cfg.c());
    fs_delete(ae.c());
    ok = app_import_from_game();
    check(!ok && app.profile.value("sensitivity") == "6" && app.profile.cfg.bind("x"), "a missing game config never empties the profile");

    // ---- played without the launcher watching
    start("cfg-outside", BASE, 0);
    app_import_from_game();
    app_save_now();
    {
        Q4Cfg c;
        c.load(cfg.c());
        c.set_cvar("sensitivity", "7.5");
        c.set_bind("e", "_impulse50");
        c.save(cfg.c());
    }
    app.profile.set("s_volume", "0.8");
    app_mark_dirty("Volume");
    app_save_now();
    bool asked = app.modal == MODAL_REPORT && app.changes.n == 2 && in_game("sensitivity") == "7.5";
    app_report_apply(2);
    const char* e = app.profile.cfg.bind("e");
    check(asked && app.modal == MODAL_NONE && app.profile.value("sensitivity") == "7.5" && e && Str(e) == "_impulse50" && in_game("s_volume") == "0.8",
          "what changed in a game started elsewhere is offered before the next save", Str::fmt("%d changes", app.changes.n).c());
    fs_write_text(cfg.c(), Str("unbindall\r\nbind \"w\" \"_forward\"\r\nbind \"SPA"));
    ok = app_save_now();
    check(ok && app.modal == MODAL_NONE && Str(app.profile.cfg.bind("MOUSE1")) == "_attack" && in_game("sensitivity") == "7.5",
          "a config the game couldn't finish writing unbinds nothing");
    app.policy = POLICY_RESTORE;
    game_sets("sensitivity", "1");
    app_save_now();
    check(app.modal == MODAL_NONE && in_game("sensitivity") == "7.5", "\"always restore\" applies to a game started elsewhere too");
    start("cfg-new", 0, 0);                        // set up before Quake 4 ever ran
    app_import_from_game();
    app.profile.set("r_mode", "17");
    app_save_now();
    game_sets("s_volume", "0.5");                  // the first session writes the rest
    game_sets("in_alwaysRun", "1");
    app_save_now();
    bool learned = app.modal == MODAL_NONE && app.profile.value("s_volume") == "0.5" && app.profile.get("in_alwaysRun");
    game_sets("s_volume", "0.1");
    app_save_now();
    asked = app.modal == MODAL_REPORT;
    app_report_apply(1);
    check(learned && asked && in_game("s_volume") == "0.5", "a profile older than the game's config learns the rest and can restore it",
          in_game("s_volume").c());

    // ---- another Quake 4 folder
    Q4Install b = start("cfg-second", "unbindall\r\nbind \"w\" \"_back\"\r\nseta sensitivity \"2\"\r\nseta r_mode \"5\"\r\nseta r_multiSamples \"0\"\r\n", 0);
    Q4Install a = start("cfg-first", BASE, 0);
    app.ini.set("game", "dir", a.dir.c());
    app_import_from_game();
    app_save_now();
    bool guarded = q4_hook_installed(a), moved = app_set_install(b, false);
    app_save_now();
    check(guarded && moved && app.modal == MODAL_NONE && !q4_hook_installed(a) && q4_hook_installed(b),
          "changing the Quake 4 folder reports nothing, and the guard moves with it");

    // ---- what the report proposes
    Q4Cfg was, now;
    was.parse(BASE);
    Profile mine;
    q4_import(mine, was, 0);
    Vec<Change> ch;
    now.parse(BASE);
    now.set_cvar("r_mode", "3");                   // the game couldn't open its window
    now.set_cvar("r_multiSamples", "0");
    now.set_cvar("r_displayRefresh", "0");
    now.set_cvar("r_aspectRatio", "0");
    q4_diff(was, now, mine, ch);
    int restore = 0;
    for (int i = 0; i < ch.n; i++) if (ch[i].restore) restore++;
    check(ch.n >= 3 && restore == ch.n, "a window the game couldn't open is proposed for restore", Str::fmt("%d of %d", restore, ch.n).c());
    now.parse(BASE);
    now.set_cvar("ui_name", "Bob");
    q4_diff(was, now, mine, ch);
    check(ch.n == 1 && ch[0].id == "ui_name", "a name that differs only in case is a change");

    // ---- the optimizer
    SysInfo si;
    si.desktop.w = 2560; si.desktop.h = 1440; si.desktop.hz = 144; si.desktop.bpp = 32;
    static const int HZ[] = { 60, 120, 144, 240 };
    for (int i = 0; i < COUNTOF(HZ); i++) { DisplayMode& m = si.modes.push(); m.w = 2560; m.h = 1440; m.hz = HZ[i]; m.bpp = 32; }
    si.openal = true;
    Vec<int> rates;
    q4_refresh_rates(si, 2560, 1440, rates);
    check(rates.n == 3 && rates[2] == 144, "refresh rates Quake 4 can't set aren't offered", Str::fmt("%d rates", rates.n).c());
    auto finds = [&](const Profile& p, const char* id, const char* cvar) {
        Vec<Issue> is;
        q4_analyze(p, false, si, is);
        for (int i = 0; i < is.n; i++) {
            if (id && is[i].id == id) return true;
            for (int k = 0; cvar && k < is[i].fixes.n; k++) if (is[i].fixes[k].cvar.ieq(cvar)) return true;
        }
        return false;
    };
    Profile medium = mine, low = mine;
    q4_bundle_apply(medium, Q4_PRESETS[PRESET_MEDIUM]);
    q4_bundle_apply(low, Q4_PRESETS[PRESET_LOW]);
    check(!finds(medium, "textures", 0) && finds(low, "textures", 0), "Medium isn't reported as shrunken textures, Low is");
    Profile plain = mine;
    plain.set("r_multiSamples", "0");
    bool unknownCard = finds(plain, 0, "r_multiSamples");
    si.gpuKnown = si.gpu.ok = true;
    si.gpu.windowMsaa = si.gpu.maxSamples = 8;
    si.gpu.maxAniso = 16;
    si.gpu.vramMB = 4096;
    check(!unknownCard && finds(plain, 0, "r_multiSamples"), "anti-aliasing is only proposed for a card that is known to have it");
    Profile odd = mine;
    DisplaySel ds;
    ds.w = 1152; ds.h = 864; ds.mode = DM_FULLSCREEN;
    q4_display_set(odd, ds);
    odd.set("r_aspectRatio", "1");
    Vec<Issue> is;
    q4_analyze(odd, false, si, is);
    for (int i = 0; i < is.n; i++) q4_apply_fix(odd, is[i]);
    check(!finds(odd, "aspect", 0) && !finds(odd, "res_unsupported", 0) && odd.ivalue("r_aspectRatio") == 1,
          "fixing an unsupported resolution doesn't leave the old shape behind");

    // ---- backups while the clock is wrong
    start("cfg-clock", BASE, 0);
    app_import_from_game();
    Vec<Str> made;
    for (int i = 0; i < 31; i++) {
        made.push(path_join(P.backups.c(), Str::fmt("Quake4Config-20991201-0000%02d.cfg", i).c()));
        fs_write_text(made[i].c(), Str("seta a \"1\"\r\n"));
    }
    Profile next = app.profile;
    next.set("sensitivity", "9");
    ApplyResult res = q4_apply(app.inst, next, ApplyOptions());
    check(res.ok && !res.backupPath.empty() && fs_exists(res.backupPath.c()), "the newest backup is kept even when the clock is set back");
    for (int i = 0; i < made.n; i++) if (fs_exists(made[i].c())) fs_delete(made[i].c());

    app.headless = wasHeadless;
    app.policy = wasPolicy;
    app.inst = wasInst;
    app.defaultBinds = wasBinds;
    app.modal = MODAL_NONE;
    app.profile = Profile();
    app.ini = Ini();
    app.profileDirty = app.applyAfterPlay = false;
    history_reset();
}

// The whole window, driven by mouse and keyboard, with the made-up data of the README's pictures.
static void window_checks() {
    say("---- the window, driven by mouse and keyboard");
    app.headless = app.docs = true;
    app.modal = MODAL_NONE;
    app.toasts.clear();
    app.ini = Ini();
    ui.in = Input();
    Image screen;
    screen.alloc(BASE_W, BASE_H);
    app.canvas.bind(screen);
    app.bw = BASE_W;
    app.bh = BASE_H;
    app_set_dpi(96);
    app_init_state();
    app.animations = false;
    ui_key_name_fn = q4_key_from_vk;
    ui_mouse_name_fn = q4_key_from_mouse;
    auto frame = [&](int n = 1) {
        while (n-- > 0) {
            app_update(1 / 60.0f);
            app_frame(1 / 60.0f);
            for (int b = 0; b < 5; b++) ui.in.pressed[b] = ui.in.released[b] = false;
            ui.in.wheel = 0;
            ui.in.dbl = false;
            ui.in.keys.clear();
            ui.in.chars.clear();
        }
    };
    auto key = [&](UINT vk, bool ctrl = false, bool shift = false) {
        ui.in.keys.push({ vk, 0, true, ctrl, shift });
        frame();
        for (int i = 0; i < 12 && ui.keyWait; i++) frame();      // a list scrolls to the next control
    };
    auto type = [&](const char* text) {
        while (*text) ui.in.chars.push(utf8_decode(text));
        frame();
    };
    auto click = [&](float x, float y) {
        ui.in.mx = x;
        ui.in.my = y;
        frame();
        ui.in.down[0] = ui.in.pressed[0] = true;
        frame();
        ui.in.down[0] = false;
        ui.in.released[0] = true;
        frame();
    };
    auto go = [&](int page) {
        app.modal = MODAL_NONE;
        app.toasts.clear();
        app.scroll[page] = 0;
        app_go_to(page);
        ui.in.mx = ui.in.my = -1;
        ui.key = 0;
        frame(4);
    };
    auto stop = [&](u32 id) {
        for (int i = 0; i < ui.stops.n; i++) if (ui.stops[i].id == id) return ui.stops[i].r;
        return RectF();
    };
    auto press = [&](u32 id) { RectF r = stop(id); if (r.w > 0) click(r.cx(), r.cy()); return r.w > 0; };

    // ---- every control can be reached with Tab, and the settings one by one with the arrows
    Str lost;
    int reached = 0;
    for (int p = 0; p < P_COUNT; p++) {
        go(p);
        Vec<u32> seen;
        bool round = false;
        for (int i = 0; i < 400 && !round; i++) {
            key(VK_TAB);
            if (!ui.key) { lost += Str::fmt("page %d: the focus is lost after %d; ", p, seen.n); break; }
            for (u32 k : seen) if (k == ui.key) round = true;
            if (!round) seen.push(ui.key);
            if (ui.keyRect.y < 0 || ui.keyRect.b() > app.bh) frame(2);      // it scrolls into view
            if (ui.keyRect.x < 0 || ui.keyRect.y < 0 || ui.keyRect.x >= app.bw || ui.keyRect.y >= app.bh) {
                lost += Str::fmt("page %d: control %d is out of sight at %d,%d; ", p, seen.n, f_iround(ui.keyRect.x), f_iround(ui.keyRect.y));
                break;
            }
            if (ui.focus) key(VK_ESCAPE);                 // a text field starts to type
        }
        if (!round || seen.n < 14) lost += Str::fmt("page %d: %d controls; ", p, seen.n);
        reached += seen.n;
    }
    check(lost.empty(), "Tab visits every control of every page and comes round", lost.empty() ? Str::fmt("%d controls", reached).c() : lost.c());
    static const struct { int page, settings; } LISTS[] = { { P_GRAPHICS, PG_GRAPHICS }, { P_AUDIO, PG_AUDIO }, { P_CONTROLS, PG_CONTROLS }, { P_GAMEPLAY, PG_GAMEPLAY } };
    lost.clear();
    for (const auto& l : LISTS) {
        go(l.page);
        Vec<const Setting*> rows;
        for (int i = 0; i < Q4_SETTING_COUNT; i++) {
            const Setting& s = Q4_SETTINGS[i];
            if (s.page == l.settings && !(s.flags & (SF_ADVANCED | SF_HIDDEN)) && s.kind != SK_COLOR) rows.push(&s);
        }
        ui.key = ui_id(rows[0]->id, 3);
        ui.keyNav = true;
        frame();
        int at = 1;
        for (int i = 0; i < 60 && at < rows.n; i++) {
            key(VK_DOWN);
            if (ui.key == ui_id(rows[at]->id, 3)) at++;
        }
        if (at < rows.n) lost += Str::fmt("page %d stops before %s, at %d,%d; ", l.page, rows[at]->id, f_iround(ui.keyRect.x), f_iround(ui.keyRect.y));
    }
    check(lost.empty(), "the Down key walks through the settings in their order", lost.c());

    // ---- a value only changes when it is meant to
    go(P_CONTROLS);
    app.profile.set("sensitivity", "3.75");
    ui.key = ui_id("sensitivity", 3);
    ui.keyNav = true;
    frame(3);
    bool kept = app.profile.value("sensitivity") == "3.75";
    key(VK_RIGHT);
    check(kept && ui.key == ui_id("sensitivity", 3) && f_abs(app.profile.fvalue("sensitivity") - 3.85f) < 0.06f,
          "the focus leaves a slider's value alone, the arrows move it by a step", app.profile.value("sensitivity").c());

    // ---- notices
    go(P_GRAPHICS);
    app_toast("A notice that is long enough to lie over some of the switches of the list on this page, as after Reset everything", th::good);
    frame(20);
    int covered = 0;
    Str before = app.profile.cfg.text();
    RectF notice = ui.over.n ? ui.over[0] : RectF();
    for (int i = 0; i < ui.stops.n && notice.w > 0; i++) {
        RectF r = ui.stops[i].r;
        float x = rt_max(r.x, notice.x) + 4, y = rt_max(r.y, notice.y) + 4;
        if (r.contains(x, y) && notice.contains(x, y)) { covered++; click(x, y); break; }
    }
    int up = 0;
    while (app.toasts.n && up < 120) { frame(); up++; }        // the pointer stays on it
    check(covered && before == app.profile.cfg.text() && up < 60, "a click on a notice puts it away and presses nothing beneath it",
          Str::fmt("%d control beneath, gone after %d frames", covered, up).c());
    go(P_GRAPHICS);
    app_toast("Nothing changed", th::good, true);
    bool plain = !app.toasts[0].undo;
    app.profile.set("g_decals", app.profile.ivalue("g_decals") ? "0" : "1");
    app_mark_dirty("Decals");
    app_toast("Something changed", th::good, true);
    check(plain && app.toasts[1].undo == history_mark(), "a notice offers Undo only for a change that was made");
    app.toasts.clear();

    // ---- text fields
    go(P_GAMEPLAY);
    ui.key = ui_id("g_gun_x", 3);
    app.scroll[P_GAMEPLAY] = 1e5f;
    frame(3);
    u32 name = ui_id("ui_name", 3);
    press(name);
    float at = app.scroll[P_GAMEPLAY];
    key(VK_HOME);
    type("X");
    check(at > 0 && ui.focus == name && app.scroll[P_GAMEPLAY] == at && app.profile.value("ui_name").starts_with("X"),
          "Home in a text field moves the caret, not the page", app.profile.value("ui_name").c());
    key(VK_ESCAPE);

    // ---- key bindings
    go(P_CONTROLS);
    u32 slot = 0;
    for (int i = 0; i < 60 && !slot; i++) {
        key(VK_NEXT);
        frame(2);
        if (stop(ui_id2(ui_id("_forward", 50), 100)).w > 0) slot = ui_id2(ui_id("_forward", 50), 100);
    }
    ui.key = slot;
    ui.keyNav = true;
    frame();
    key(VK_RETURN);
    bool waiting = ui.capturing == slot;
    ui.in.keys.push({ 'J', 0x24 << 16, true });
    frame(2);
    const char* bound = app.profile.cfg.bind("j");
    check(slot && waiting && bound && Str(bound) == "_forward" && ui.key == slot, "a new key is bound and the keyboard keeps its place",
          Str::fmt("slot %d, waiting %d, bound to %s, place kept %d", slot != 0, waiting, bound ? bound : "nothing", ui.key == slot).c());
    key(VK_RETURN);
    ui.in.keys.push({ VK_CONTROL, 0x1D << 16, true, true });
    ui.in.keys.push({ VK_MENU, (0x38 << 16) | (1 << 24), true, false });
    frame(2);
    bool ctrl = false;
    Vec<KeyBind> binds;
    app.profile.binds(binds);
    for (const KeyBind& b : binds) if (b.cmd == "_forward" && b.key.upper().find("CTRL") >= 0) ctrl = true;
    check(!ctrl && !ui.capturing, "Right Alt with AltGr isn't taken for Ctrl");

    // ---- lists that open, and lists that scroll
    hub_open(hub::PROFILES);
    frame(4);
    u32 list = ui_id("profile_mod");
    press(list);
    frame(5);
    bool open = ui.popupId == list && ui.popupItems.n > 2;
    key(VK_DOWN);
    key(VK_DOWN);
    key(VK_RETURN);
    frame(2);
    check(open && !ui.popupId && !hub::h.mod.empty(), "a list in the Play Hub stays open and takes the choice", hub::h.mod.c());
    hub_open(hub::HELP);
    frame(4);
    ui.in.mx = 700;
    ui.in.my = 500;
    for (int i = 0; i < 8; i++) { ui.in.wheel = -3; frame(2); }
    float down = hub::h.scroll;
    press(ui_id("help_filter"));
    type("the");
    frame(6);
    check(down > 0 && hub::h.scroll == 0, "a new filter shows the first match", Str::fmt("%d, then %d", f_iround(down), f_iround(hub::h.scroll)).c());
    key(VK_ESCAPE);
    app.ini.set("playMod", hub::folderKey().c(), "nightops");
    hub_open(hub::MODS);
    frame(3);
    int sel = hub::h.selected;
    check(sel > 0 && sel <= hub::h.mods.n && hub::h.mods[sel - 1].folder == "nightops", "the Mods tab selects the mod that Play starts",
          Str::fmt("%d of %d", sel, hub::h.mods.n).c());
    app.ini.set("playMod", hub::folderKey().c(), "");

    // ---- the search
    go(P_HOME);
    key('K', true);
    frame(3);
    bool found = app.modal == MODAL_FIND;
    type("muzzle flash");
    frame(2);
    key(VK_RETURN);
    frame(6);
    check(found && app.modal == MODAL_NONE && app.page == P_GRAPHICS && stop(ui_id("g_muzzleFlash", 3)).w > 0, "Ctrl+K finds a setting and shows its row");
    key('K', true);
    type("aqueducts annex");
    frame(2);
    key(VK_RETURN);
    frame(4);
    check(app.modal == MODAL_NONE && app.page == P_HUB && hub::h.tab == hub::LEVELS && str_ieq(hub::levels[hub::h.map], "Aqueducts Annex"),
          "Ctrl+K finds a mission and selects it", hub::levels[hub::h.map]);
    key('K', true);
    type("interiorhangar");
    frame(2);
    key(VK_RETURN);
    frame(4);
    check(app.modal == MODAL_NONE && str_ieq(hub::levels[hub::h.map], "Interior Hangar"), "a name written as one word is found as well",
          hub::levels[hub::h.map]);
    key('K', true);
    frame(2);
    key(VK_ESCAPE);
    check(app.modal == MODAL_NONE && app.page == P_HUB, "Esc closes the search and stays on the page");

    // ---- questions
    auto reset = [&](UINT answer) {
        app.profile.set("r_multiSamples", "0");
        app_open_confirm("Reset everything", "Every setting goes back to the recommended value.", "Reset", CONFIRM_RESET_ALL);
        frame(4);
        key(answer);
        frame(2);
        return app.modal == MODAL_NONE;
    };
    app.sys.gpu.windowMsaa = 4;
    bool no = reset(VK_ESCAPE) && app.profile.ivalue("r_multiSamples") == 0;
    bool yes = reset(VK_RETURN) && app.profile.ivalue("r_multiSamples") == 4;
    check(no && yes, "Esc leaves a question, Enter answers it, and Reset asks for no more anti-aliasing than the card has",
          app.profile.value("r_multiSamples").c());
    app.sys.gpuKnown = false;
    yes = reset(VK_RETURN) && !app.profile.get("r_multiSamples");
    check(yes, "Reset leaves the anti-aliasing of an unknown card to the game", app.profile.value("r_multiSamples").c());
    app.sys.gpuKnown = true;
    app.sys.gpu.windowMsaa = 8;

    // ---- the size of the window
    app_resize(2480, 1520);
    bool large = app.s == 1.5f;
    app_resize(1040, 640);
    bool small = app.s == 1;
    app_resize(BASE_W, BASE_H);
    check(large && small && app.s == 1, "the interface grows by half of the room a large window has");
    ui.in = Input();
}

// Starting Quake 4 without a UAC prompt: a copy of Quake4.exe is started
// suspended and ended at once, so none of the game's code runs.
static void launch_checks(const Str& root, const Q4Install& game) {
    check(q4_invoker_layers("HighDpiAware", "~ HIGHDPIAWARE RUNASADMIN") == "RunAsInvoker HighDpiAware" &&
          q4_invoker_layers("", "WINXPSP3  DISABLEDXMAXIMIZEDWINDOWEDMODE") == "RunAsInvoker WINXPSP3 DISABLEDXMAXIMIZEDWINDOWEDMODE",
          "starting as the user keeps the game's compatibility layers", q4_invoker_layers("HighDpiAware", "~ HIGHDPIAWARE RUNASADMIN").c());
    say("INFO  compatibility layers on Quake4.exe: %s%s", game.compatLayers.empty() ? "none" : game.compatLayers.c(),
        game.runAsAdmin ? " (run as administrator)" : "");
    {   // the user's own layers and the ones for all users both count; the same value isn't repeated
        Q4Install ca, cb;
        q4_set_compat(ca, "~ HIGHDPIAWARE", " ~ RUNASADMIN ");
        q4_set_compat(cb, "HIGHDPIAWARE", "highdpiaware");
        check(ca.runAsAdmin && ca.compatLayers == "~ HIGHDPIAWARE ~ RUNASADMIN" && !cb.runAsAdmin && cb.compatLayers == "HIGHDPIAWARE",
              "\"Run as administrator\" set for all users is seen", ca.compatLayers.c());
    }
    {
        Str dirL = path_join(root.c(), "launch");
        fs_mkdirs(dirL.c());
        Q4Install li = game;
        li.dir = dirL;
        li.exe = path_join(dirL.c(), "Quake4.exe");
        li.runAsAdmin = false;
        bool copied = fs_copy(game.exe.c(), li.exe.c(), true);
        PROCESS_INFORMATION pi;
        DWORD le = 0;
        bool invoker = false;
        bool started = copied && q4_create_process(li, Str("\"") + li.exe + "\"", true, CREATE_SUSPENDED, pi, le, &invoker);
        if (started) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 5000);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        Str how = !copied ? Str("Quake4.exe couldn't be copied")
                : !started ? Str::fmt("error %u", (unsigned)le)
                : Str(invoker ? "Windows asked for administrator rights; started as the user" : "no rights asked for");
        check(started, "Quake4.exe starts without a UAC prompt", how.c());
        fs_delete(li.exe.c());
    }
    {   // Play in a headless run (screenshots, recordings, the --docs pictures) starts nothing.
        // This install's Quake4.exe isn't there, so a Play that went on could only fail.
        bool wasHeadless = app.headless;
        Q4Install wasInst = app.inst;
        app.headless = true;
        app.inst = game;
        app.inst.dir = path_join(root.c(), "noexe");
        app.inst.exe = path_join(app.inst.dir.c(), "Quake4.exe");
        app_launch();
        Str said = app.toasts.n ? app.toasts[app.toasts.n - 1].text : Str();
        check(!q4_session_active(app.session) && said.find("test run") >= 0, "Play doesn't start the game in a headless run",
              said.c());
        app.oq.active = true;
        app_launch();
        check(!app.session.process && app.modal != MODAL_ENGINE && app.toasts.n &&
              app.toasts[app.toasts.n-1].text.find("test run") >= 0, "headless openQ4 Play stops before setup or launch");
        app.oq.active = false;
        app.inst = wasInst;
        app.headless = wasHeadless;
    }

    {
        // A newly started game must win over a cached negative process
        // check, including the interval before the exit handler runs.
        bool headless = app.headless;
        app.headless = false;
        app.gameRunning = false;
        app.gameRunningAt = sys_time();
        app.session.process = GetCurrentProcess();
        app.session.openQ4 = true;
        check(app_packs_blocked() != 0,"a new openQ4 session blocks pack edits immediately");
        app.session.openQ4 = false;
        app.session.process = 0;
        app.gameRunningAt = -100;
        app.headless = headless;
    }
}

int selftest_main(const char* dir, const char* aiDir, const char* only) {
    if (!dir || !*dir) return 100;
    // Groups can run side by side, each in a process of its own. "launch" has a process called
    // Quake4.exe for a moment, and the launcher rightly saves nothing while the game runs, so
    // that group and the ones that save take turns.
    HANDLE turn = CreateMutexW(0, FALSE, L"Quake4Reborn-selftest");
    auto group = [&](const char* name, auto run) {
        Str key = Str(",") + name + ",";
        if (only && *only && (Str(",") + only + ",").find(key.c()) < 0) return;
        bool takesTurns = Str(",packs,launch,openq4,mods,visuals,studio,settings,recovery,tools,hub,").find(key.c()) >= 0;
        if (takesTurns) {
            WaitForSingleObject(turn, 120000);
            if (q4_game_running() || q4_game_running(0, OQ_CLIENT))
                say("INFO  a game is running: close it, or the checks that save settings will fail");
        }
        double since = sys_time();
        run();
        say("TIME  %s: %.1f s", name, sys_time() - since);
        if (takesTurns) ReleaseMutex(turn);
    };
    Str root = fs_full_path(dir);
    fs_mkdirs(root.c());
    g_logPath = path_join(root.c(), "selftest.log");
    q4r_set_data_dir(path_join(root.c(), "data").c());
    const DataPaths& P = q4r_paths();
    say("Quake 4 Reborn %s self-test, data in %s", Q4R_VERSION_STR, P.dir.c());

    // ---- find the real game (read only)
    Vec<Q4Install> found;
    q4_detect_all(found);
    check(found.n > 0, "detect Quake 4", found.n ? found[0].dir.c() : "none found");
    Str srcCfg = found.n ? q4_user_file(found[0], "Quake4Config.cfg") : Str();
    Str original;
    bool haveCfg = !srcCfg.empty() && fs_read_text(srcCfg.c(), original);
    check(haveCfg, "read the game config", srcCfg.c());
    if (!haveCfg) { fs_write_text(path_join(root.c(), "selftest.log").c(), g_log); return 100 + g_fail; }

    // ---- 1. parse / write round trip
    Q4Cfg a;
    a.parse(original.c());
    Str t1 = a.text();
    Q4Cfg b;
    b.parse(t1.c());
    Str t2 = b.text();
    check(t1 == t2, "config text is stable after a round trip");
    int cvA = count_kind(a, CfgEntry::CVAR), bdA = count_kind(a, CfgEntry::BIND);
    check(cvA > 100 && cvA == count_kind(b, CfgEntry::CVAR), "every cvar survives", Str::fmt("%d cvars", cvA).c());
    check(bdA > 10 && bdA == count_kind(b, CfgEntry::BIND), "every bind survives", Str::fmt("%d binds", bdA).c());
    bool valuesSame = true;
    for (int i = 0; i < a.e.n; i++) {
        if (a.e[i].kind != CfgEntry::CVAR) continue;
        const char* v = b.cvar(a.e[i].name.c());
        if (!v || !(a.e[i].value == Str(v))) { valuesSame = false; say("      differs: %s", a.e[i].name.c()); }
    }
    check(valuesSame, "every cvar value is identical after writing");
    Str norm = original;
    {   // compare ignoring line endings and trailing blank lines
        Str x;
        for (int i = 0; i < norm.len(); i++) if (norm.c()[i] != '\r') x.append_char(norm.c()[i]);
        while (x.len() && (x.c()[x.len() - 1] == '\n' || x.c()[x.len() - 1] == ' ')) x.truncate(x.len() - 1);
        Str y;
        for (int i = 0; i < t1.len(); i++) if (t1.c()[i] != '\r') y.append_char(t1.c()[i]);
        while (y.len() && (y.c()[y.len() - 1] == '\n' || y.c()[y.len() - 1] == ' ')) y.truncate(y.len() - 1);
        say("INFO  byte-identical to the game's own file (ignoring line endings): %s", x == y ? "yes" : "no");
    }

    // ---- 2. fake install with copies of the user's files
    Str fake = path_join(root.c(), "Quake 4");
    Str base = path_join(fake.c(), "q4base");
    fs_mkdirs(base.c());
    fs_write_text(path_join(fake.c(), "Quake4.exe").c(), Str("fake"));
    fs_write_text(path_join(base.c(), "pak001.pk4").c(), Str("fake"));
    fs_write_text(path_join(base.c(), "Quake4Config.cfg").c(), original);
    Str ae;
    if (fs_read_text(q4_user_file(found[0], "autoexec.cfg").c(), ae)) fs_write_text(path_join(base.c(), "autoexec.cfg").c(), ae);
    else fs_delete(path_join(base.c(), "autoexec.cfg").c());
    fs_delete(path_join(base.c(), "config.spec").c());
    fs_delete(path_join(base.c(), "q4reborn.cfg").c());
    Q4Install in;
    check(q4_validate(fake.c(), in, "Test") && in.ok, "validate the fake install", in.problem.c());
    in.protectedDir = false;

    // ---- 3. import
    Profile p;
    Q4Cfg aeCfg;
    aeCfg.parse(ae.c());
    q4_import(p, a, ae.empty() ? 0 : &aeCfg);
    int pcv = count_kind(p.cfg, CfgEntry::CVAR);
    Vec<KeyBind> pb;
    p.binds(pb);
    check(pcv > 40, "import picks up the managed settings", Str::fmt("%d settings", pcv).c());
    check(pb.n == bdA, "import keeps every key binding", Str::fmt("%d of %d", pb.n, bdA).c());
    check(q4_value_eq(p.value("r_mode").c(), a.cvar("r_mode") ? a.cvar("r_mode") : ""), "import keeps r_mode");
    check(p.save(P.profile.c()), "profile saves");
    Profile p2;
    check(p2.load(P.profile.c()) && count_kind(p2.cfg, CfgEntry::CVAR) == pcv, "profile loads back");

    // ---- 4. apply to the fake install
    p.set("g_fov", "105");
    p.set("r_multiSamples", "8");
    p.set("image_downSize", "0");
    ApplyOptions ao;
    ApplyResult ar = q4_apply(in, p, ao);
    check(ar.ok, "apply succeeds", ar.error.c());
    Q4Cfg written;
    check(written.load(path_join(base.c(), "Quake4Config.cfg").c()), "written config loads");
    bool allThere = true;
    for (int i = 0; i < p.cfg.e.n; i++) {
        const CfgEntry& e = p.cfg.e[i];
        if (e.kind != CfgEntry::CVAR) continue;
        const Setting* st = q4_setting(e.name.c());
        if (st && (st->flags & SF_NOARCHIVE)) continue;
        const char* v = written.cvar(e.name.c());
        if (!v || !q4_value_eq(v, e.value.c())) { allThere = false; say("      missing or different: %s", e.name.c()); }
    }
    check(allThere, "every profile setting is in the game config");
    check(count_kind(written, CfgEntry::CVAR) >= cvA, "settings the launcher does not manage are kept");
    Vec<KeyBind> wb;
    written.binds(wb);
    check(wb.n == pb.n, "binds written", Str::fmt("%d", wb.n).c());
    check(fs_exists(path_join(base.c(), "config.spec").c()), "config.spec marker blocks hardware detection");
    check(q4_hook_installed(in), "autoexec guard installed");
    Str hook;
    check(fs_read_text(path_join(base.c(), "q4reborn.cfg").c(), hook) && hook.find("g_fov") >= 0, "guard file carries g_fov");
    Str args = q4_cmdline_args(p, "");
    check(args.find("+set g_fov 105") >= 0 || args.find("+set g_fov \"105\"") >= 0, "command line carries g_fov", args.c());
    {   // the game keeps the first 64 words of its command line, in at most 2048 bytes,
        // split by its lexer (docs/quake4-notes.md, "The command line holds 64 words")
        int openKept = 0;
        bool open = false, closed = true;
        // "/*/" is a whole comment, and the lexer skips the byte after "*/"; "$ name" is one
        // (empty) word, the cvar's value
        bool split = q4_cmdline_words("+set fs_devpath \"C:\\My Packs\" +set r_mode -1 +set g_fov 100.5", 0, &closed) == 9 &&
                     q4_cmdline_words("+set fs_game a+b") == 4 && q4_cmdline_words("+set fs_game Caf\xC3\xA9s") == 4 &&
                     q4_cmdline_words("+set g_fov 100 // +set r_mode 5") == 3 &&
                     q4_cmdline_words("+set a /*/ b */ c") == 5 && q4_cmdline_words("+set a /* x */d e") == 3 &&
                     q4_cmdline_words("+set a $ b c") == 4 && q4_cmdline_words("+set a \"$\" b") == 3 &&
                     q4_cmdline_words("+set a $") == 2 &&
                     q4_cmdline_words("+set a \"b c +set d 1", &openKept, &open) == 3 && openKept == 2 && open && !closed;
        check(split, "the command line's words are counted the way the game splits them");
        // the game reads its command line in the ANSI code page: a snowman, three bytes over 127
        // (spaces to the lexer) in UTF-8, is a '?' there, a word of its own (unless that code page is UTF-8)
        bool utf8Acp = str_to_acp("\xE2\x98\x83").len() == 3;
        int snow = q4_launch_words("+set a \xE2\x98\x83");
        check(utf8Acp ? snow == 2 : snow == 3, "the words are counted in the code page the game reads them in",
              Str::fmt("%d words%s", snow, utf8Acp ? " (UTF-8 code page)" : "").c());
        Str line, longWord;
        for (int i = 0; i < 23; i++) line += " +set com_a 1";   // 69 words
        line += " x";
        for (int i = 0; i < 1000; i++) longWord.append_char('x');
        Str longLine = longWord + " " + longWord + " " + longWord;
        int k1 = 0, k2 = 0, w1 = q4_cmdline_words(line.c(), &k1), w2 = q4_cmdline_words(longLine.c(), &k2);
        check(w1 == 70 && k1 == 64 && w2 == 3 && k2 == 2, "the game keeps 64 words of its command line, in 2048 bytes",
              Str::fmt("%d of %d words; %d of %d long ones", k1, w1, k2, w2).c());
        // the most the launcher adds itself: every setting it passes on the command line, Ultra
        // textures (r_skipDownsize), a mod, packs with normal maps and borderless
        Profile wp = p;
        for (int i = 0; i < Q4_SETTING_COUNT; i++)
            if ((Q4_SETTINGS[i].flags & (SF_CMDLINE | SF_NOARCHIVE)) && Q4_SETTINGS[i].kind != SK_BUNDLE) wp.set(Q4_SETTINGS[i].id, "1");
        wp.set("image_usePrecompressedTextures", "0");
        LaunchOptions lo;
        lo.extraArgs = mod_launch_args("testmod") + " +set fs_devpath \"C:\\Quake 4 Reborn\\mods\""
                       " +set image_usePrecompressedTextures 1 +set image_useNormalCompression 2";
        lo.borderless = true;
        Str own = q4_launch_args(wp, lo);
        int ownWords = q4_cmdline_words(own.c());
        for (int i = 0; i < 30; i++) lo.userArgs += Str::fmt(" +set com_test%d %d", i, i);   // 90 words: too many
        int lost = 0;
        bool open1 = false;
        Str all = q4_launch_args(wp, lo, &lost, &open1);
        int kept = 0, allWords = q4_cmdline_words(all.c(), &kept);
        int room = 64 - ownWords;
        check(all.starts_with(own.c()) && own.find("+set win_ypos 0") >= 0 && own.find("+set r_skipDownsize 1") >= 0 &&
              ownWords == 45 && kept == allWords && allWords == ownWords + room / 3 * 3 && lost == 90 - room / 3 * 3 && !open1,
              "the launcher's own arguments come first, 45 words at most, and the user's fill the other 19",
              Str::fmt("%d words of its own, %d of %d kept, %d left out", ownWords, kept, allWords, lost).c());
        // the game still runs a command it got part of ("+set name" without its value empties the
        // cvar), so the user's words end with the last whole command: after "+exec mine.cfg" the
        // 64th word is a +set's name. From a quote that isn't closed, that command and the rest go.
        LaunchOptions lo2 = lo;
        lo2.userArgs = Str("+exec mine.cfg") + lo.userArgs;
        int lost2 = 0;
        Str cut = q4_launch_args(wp, lo2, &lost2);
        int kept2 = 0, cutWords = q4_cmdline_words(cut.c(), &kept2), sets = (room - 2) / 3;
        LaunchOptions lo3 = lo;
        lo3.userArgs = "+set com_a 1 +set com_b \"x y";
        int lost3 = 0;
        bool open3 = false;
        Str quoted = q4_launch_args(wp, lo3, &lost3, &open3);
        bool cutOk = kept2 == cutWords && cutWords == ownWords + 2 + sets * 3 &&
                     cut.ends_with(Str::fmt(" +set com_test%d %d", sets - 1, sets - 1).c()) && lost2 == 92 - 2 - sets * 3;
        bool quoteOk = open3 && quoted.ends_with(" +set com_a 1") && q4_cmdline_words(quoted.c()) == ownWords + 3;
        check(cutOk && quoteOk, "a command the game would get only part of is left out with the rest",
              Str::fmt("%d words sent, %d left out; ends \"%s\"%s", cutWords, lost2, cut.sub(rt_max(0, cut.len() - 24)).c(),
                       quoteOk ? "" : "; the open quote's command was sent").c());
    }
    ApplyResult ar2 = q4_apply(in, p, ao);
    check(ar2.ok && ar2.backupPath.empty(), "applying twice makes no new backup");
    // Ultra builds textures from the .tga files, so r_skipDownsize can keep what
    // downsize() halves (weapons, monsters) full size; with .dds files it can't
    Profile up = p;
    q4_bundle_apply(up, Q4_TEXTURE_LEVELS[PRESET_ULTRA]);
    Str hookUp;
    bool upApplied = q4_apply(in, up, ao).ok && fs_read_text(path_join(base.c(), "q4reborn.cfg").c(), hookUp);
    Q4Cfg hookCfg;
    hookCfg.parse(hookUp.c());
    const char* sd = hookCfg.cvar("r_skipDownsize");
    bool sdArg = q4_cmdline_args(up, "").find("+set r_skipDownsize 1") >= 0;
    check(upApplied && sd && q4_value_eq(sd, "1") && sdArg, "Ultra textures keep weapons and monsters full size",
          Str::fmt("guard: %s, command line: %s", sd ? sd : "missing", sdArg ? "1" : "missing").c());
    Profile hp = p;
    q4_bundle_apply(hp, Q4_TEXTURE_LEVELS[PRESET_HIGH]);
    check(q4_cmdline_args(hp, "").find("r_skipDownsize") < 0, "other texture levels leave r_skipDownsize alone");
    ApplyResult back = q4_apply(in, p, ao);   // the next steps compare against this profile
    check(back.ok, "the profile goes back on after the texture checks", back.error.c());

    // ---- 5. the game changes things; diff against the snapshot
    Q4Cfg game;
    game.load(path_join(base.c(), "Quake4Config.cfg").c());
    game.set_cvar("r_mode", "5");
    game.set_cvar("r_multiSamples", "0");
    game.set_cvar("com_machineSpec", "1");
    game.set_cvar("image_downSize", "1");
    game.set_cvar("sensitivity", "7.5");
    Q4Cfg snap;
    check(snap.load(P.snapshot.c()), "snapshot written");
    Vec<Change> ch;
    q4_diff(snap, game, p, ch);
    bool sawMode = false, sawAA = false, sawDown = false, sawSens = false;
    for (int i = 0; i < ch.n; i++) {
        if (ch[i].id.ieq("r_mode")) sawMode = ch[i].restore;
        if (ch[i].id.ieq("r_multiSamples")) sawAA = ch[i].restore;
        if (ch[i].id.ieq("image_downSize")) sawDown = ch[i].restore;
        if (ch[i].id.ieq("sensitivity")) sawSens = !ch[i].restore;
    }
    check(sawMode && sawAA, "Video Quality resets are flagged for restore");
    check(sawDown, "texture downsizing is flagged for restore");
    check(sawSens, "an ordinary change is offered as keep");
    Vec<bool> keep;
    for (int i = 0; i < ch.n; i++) keep.push(!ch[i].restore);
    q4_adopt(p, ch, keep);
    check(q4_value_eq(p.value("sensitivity").c(), "7.5") && q4_value_eq(p.value("r_multiSamples").c(), "8"), "adopt keeps chosen changes only");

    // ---- 6. remove the guard
    check(q4_remove_hook(in) && !q4_hook_installed(in), "guard removal");

    // ---- 7. max out, on made-up hardware (nothing here reads this PC)
    SysInfo si;
    si.desktop.w = 2560; si.desktop.h = 1440; si.desktop.hz = 144; si.desktop.bpp = 32;
    static const int MODES[][3] = { { 1920, 1080, 60 }, { 1920, 1080, 144 }, { 2560, 1440, 60 }, { 2560, 1440, 120 }, { 2560, 1440, 144 },
                                    { 3440, 1440, 60 }, { 3440, 1440, 100 }, { 3840, 2160, 60 } };
    for (int i = 0; i < COUNTOF(MODES); i++) {
        DisplayMode& m = si.modes.push();
        m.w = MODES[i][0]; m.h = MODES[i][1]; m.hz = MODES[i][2]; m.bpp = 32;
    }
    si.gpuKnown = true;
    si.gpu.ok = true;
    si.gpu.maxAniso = 16;
    si.gpu.maxSamples = 32;
    si.gpu.windowMsaa = 16;
    si.gpu.vramMB = 8192;
    si.openal = true;
    Profile mp = p;   // the imported settings, after the game's Video Quality and memory misread
    DisplaySel low;
    low.w = 1024; low.h = 768; low.mode = DM_FULLSCREEN;
    q4_display_set(mp, low);
    mp.set("r_multiSamples", "0");
    mp.set("image_downSize", "1");
    mp.set("r_shadows", "0");
    mp.set("bse_scale", "1.5");
    mp.set("g_fov", "110");
    mp.set("sensitivity", "4.25");
    Vec<KeyBind> kb0;
    mp.binds(kb0);
    MaxPlan plan;
    q4_max_plan(mp, false, si, MAX_ALL, plan);
    check(plan.fixes.n > 0, "max out finds settings to raise", Str::fmt("%d changes", plan.fixes.n).c());
    for (int i = 0; i < plan.fixes.n; i++) mp.set(plan.fixes[i].cvar.c(), plan.fixes[i].value.c());
    DisplaySel md;
    q4_display_get(mp, false, md);
    check(md.w == 2560 && md.h == 1440 && md.mode == DM_FULLSCREEN && md.hz == 120, "max out: native resolution at an even refresh rate",
          Str::fmt("%dx%d at %d Hz", md.w, md.h, md.hz).c());
    check(mp.ivalue("r_multiSamples") == 16 && mp.ivalue("image_anisotropy") == 16 && mp.ivalue("r_aspectRatio") == 1,
          "max out: the card's 16x MSAA, 16x filtering, 16:9");
    check(q4_bundle_match(mp, Q4_TEXTURE_LEVELS) == PRESET_ULTRA && mp.ivalue("r_shadows") == 1 && mp.ivalue("com_purgeAll") == 1,
          "max out: Ultra textures, shadows, memory purge");
    check(q4_value_eq(mp.value("bse_scale").c(), "1.5"), "max out keeps a setting that is already higher");
    Vec<KeyBind> kb1;
    mp.binds(kb1);
    check(q4_value_eq(mp.value("g_fov").c(), "110") && q4_value_eq(mp.value("sensitivity").c(), "4.25") && kb1.n == kb0.n,
          "max out leaves field of view, mouse and binds alone");
    MaxPlan again;
    q4_max_plan(mp, false, si, MAX_ALL, again);
    check(again.fixes.n == 0, "max out is complete after one click", again.fixes.n ? again.fixes[0].cvar.c() : "");
    Vec<Issue> left;
    q4_analyze(mp, false, si, left);
    Str leftIds;
    for (int i = 0; i < left.n; i++) if (left[i].severity >= 1) leftIds += left[i].id + " ";
    check(leftIds.empty(), "the optimizer has nothing left after max out", leftIds.c());

    // the card's limits
    SysInfo big = si;
    big.desktop.w = 3840; big.desktop.h = 2160; big.desktop.hz = 60;
    big.gpu.vramMB = 1024;   // 16x at 4K needs 1 GB for the screen buffers alone, 4x a quarter of that
    q4_max_plan(mp, false, big, MAX_ALL, plan);
    check(plan.msaa == 4 && plan.hz == 60, "4K on a 1 GB card steps anti-aliasing down", Str::fmt("%dx at %d Hz", plan.msaa, plan.hz).c());
    // the texture level the video memory holds, for a player on Medium textures
    Profile medTex = mp;
    q4_bundle_apply(medTex, Q4_TEXTURE_LEVELS[PRESET_MEDIUM]);
    auto texFor = [&](int vramMB, bool known) {
        SysInfo s = si;
        s.gpu.vramMB = vramMB;
        s.gpuKnown = known;
        q4_max_plan(medTex, false, s, MAX_ALL, plan);
        return plan.textures;
    };
    int t200 = texFor(200, true), t384 = texFor(384, true), tUnknown = texFor(8192, false);
    check(t200 == PRESET_MEDIUM && t384 == PRESET_HIGH && tUnknown == PRESET_HIGH, "small or unknown cards get compressed textures",
          Str::fmt("200 MB: %s, 384 MB: %s, unknown: %s", Q4_TEXTURE_LEVELS[t200].label, Q4_TEXTURE_LEVELS[t384].label,
                   Q4_TEXTURE_LEVELS[tUnknown].label).c());
    int t1536 = texFor(1536, true), t1980 = texFor(1980, true);   // a 2 GB card may report a little less
    check(t1536 == PRESET_HIGH && t1980 == PRESET_ULTRA, "Ultra textures need a 2 GB card",
          Str::fmt("1536 MB: %s, 1980 MB: %s", Q4_TEXTURE_LEVELS[t1536].label, Q4_TEXTURE_LEVELS[t1980].label).c());
    // a player who chose Ultra keeps it on a smaller card; the optimizer says it may not fit
    SysInfo mid = si;
    mid.gpu.vramMB = 768;
    q4_max_plan(mp, false, mid, MAX_ALL, plan);
    bool texLowered = false;
    for (int i = 0; i < plan.fixes.n; i++) if (plan.fixes[i].cvar.istarts_with("image_use")) texLowered = true;
    check(plan.textures == PRESET_ULTRA && !texLowered, "max out never lowers the texture level the player chose");
    q4_analyze(mp, false, mid, left);
    Profile fitted = mp;
    int texIssue = -1;
    for (int i = 0; i < left.n; i++) if (left[i].id == "tex_vram") texIssue = i;
    if (texIssue >= 0) q4_apply_fix(fitted, left[texIssue]);
    check(texIssue >= 0 && left[texIssue].severity == 1 && q4_bundle_match(fitted, Q4_TEXTURE_LEVELS) == PRESET_HIGH,
          "the optimizer points out Ultra textures on a 768 MB card");
    SysInfo noAA = si;
    noAA.gpu.windowMsaa = 0;
    q4_analyze(mp, false, noAA, left);
    bool flagged = false;
    for (int i = 0; i < left.n; i++)
        if (left[i].id == "msaa_max" && left[i].fixes.n && left[i].fixes[0].value == "0") flagged = true;
    q4_max_plan(mp, false, noAA, MAX_ALL, plan);
    check(flagged && plan.msaa == 0, "MSAA the card cannot give the game's window is flagged and dropped");
    SysInfo unknown = si;
    unknown.gpuKnown = false;   // the probe failed or timed out
    Profile aa2 = mp;
    aa2.set("r_multiSamples", "2");
    q4_max_plan(aa2, false, unknown, MAX_ALL, plan);
    bool touchesAA = false;
    for (int i = 0; i < plan.fixes.n; i++) if (plan.fixes[i].cvar.ieq("r_multiSamples")) touchesAA = true;
    check(!touchesAA && plan.msaa == 2, "an unknown card keeps the player's anti-aliasing", Str::fmt("%dx", plan.msaa).c());

    // window modes and a new display
    Profile wm = mp;
    DisplaySel wd;
    wd.w = 1280; wd.h = 720; wd.mode = DM_WINDOWED;
    q4_display_set(wm, wd);
    q4_max_plan(wm, false, si, MAX_ALL, plan);
    check(plan.display.mode == DM_FULLSCREEN && plan.display.w == 2560, "max out turns a window into fullscreen");
    wd.w = 1920; wd.h = 1080; wd.mode = DM_BORDERLESS;
    q4_display_set(wm, wd);
    q4_max_plan(wm, true, si, MAX_ALL, plan);
    check(plan.display.mode == DM_BORDERLESS && plan.display.w == 2560 && plan.display.h == 1440, "borderless stays borderless, at the new size");
    SysInfo wide = si;
    wide.desktop.w = 3440; wide.desktop.h = 1440; wide.desktop.hz = 100;
    q4_max_plan(mp, false, wide, MAX_DISPLAY, plan);
    bool onlyDisplay = plan.fixes.n > 0;
    for (int i = 0; i < plan.fixes.n; i++) {
        bool disp = false;
        for (int k = 0; k < Q4_DISPLAY_CVAR_COUNT; k++) if (plan.fixes[i].cvar.ieq(Q4_DISPLAY_CVARS[k])) disp = true;
        if (!disp) onlyDisplay = false;
    }
    check(onlyDisplay && plan.display.w == 3440 && plan.hz == 60, "a new display changes only the display settings",
          Str::fmt("%d changes, %dx%d at %d Hz", plan.fixes.n, plan.display.w, plan.display.h, plan.hz).c());

    // ---- 8. asset packs (sample packs made here), and starting the game
    group("packs", [&] { pack_checks(root, in, p); });
    group("launch", [&] { launch_checks(root, found[0]); });

    // ---- 9. openQ4, and full mods in folders next to q4base (fs_game)
    group("openq4", [&] { engine_checks(root, in); });
    group("mods", [&] { mod_checks(in, p); });

    // ---- 10. remastering the game's textures (the game's paks are only read)
    group("images", [&] { image_checks(root, found[0]); });
    group("visuals", [&] { visual_pack_checks(root, in); });
    group("materials", [&] { material_checks(); });
    group("plans", [&] { remaster_plan_checks(root, found[0]); });
    group("remaster", [&] { remaster_checks(root, found[0]); });
    group("samples", [&] { remaster_sample_checks(root); });
    group("studio", [&] { studio_checks(root, found[0], aiDir); });
    group("atmosphere", [&] { atmosphere_checks(root, found[0]); });

    // ---- 11. the in-game badge (the game's menus are only read), then the launcher itself
    group("badge", [&] { badge_checks(root, found[0]); });
    group("settings", [&] { settings_checks(root); });
    group("recovery", [&] { recovery_checks(in); });
    group("tools", [&] { profile_tools_checks(root); });
    group("hub", [&] { hub_checks(root, in); });
    group("window", [&] { window_checks(); });      // last: what follows would see the made-up data

    say("%d passed, %d failed", g_pass, g_fail);
    fs_write_text(path_join(root.c(), "selftest.log").c(), g_log);
    return g_fail;
}
