// selftest.cpp - `Quake4Reborn.exe --selftest <dir>`
//
// Exercises the config engine against the real Quake 4 config on this PC
// without touching the game: the config is only read, and everything else
// happens in a fake install under <dir>. Results go to <dir>\selftest.log;
// the exit code is the number of failed checks.
#include "app/app.h"
#include "app/tools.h"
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
              !fs_exists((before + ".old").c()), "a replacement that fails keeps the old pack", err.c());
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
        int oi = pack_index(lib, needs ? "Texture__Pack" : "Texture\xF0\x9F\x98\x80 Pack");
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
    check(pack_make_id("C:\\x\\012_foo.pk4") == "foo" && pack_make_id("D:\\\xC3\x9C ber.zip") == "__ber", "pack names from file names",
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

static void remaster_checks(const Str& root, const Q4Install& in) {
    say("---- texture remaster (Real-ESRGAN not used)");
    RemasterOptions o;
    o.gameDir = in.dir;
    o.lang = "english";
    o.workDir = path_join(root.c(), "remaster");
    o.preset = RM_WEAPONS;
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
//                       [--workers n] [--plan] [--verify n]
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
        else if (a.ieq("--preset") && more) o.preset = rt_max(0, rm_preset_find(args[++i].c()));
        else if (a.ieq("--include") && more) o.include = args[++i];
        else if (a.ieq("--esrgan") && more) o.esrganExe = args[++i];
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
    auto dialog = [](const char* text, UINT vk, bool ctrl = false, float x = -1, int press = 0) {
        ui.in = Input();
        ui.in.mx = x;
        ui.in.my = 505;
        ui.in.pressed[0] = ui.in.down[0] = press > 0;
        ui.in.released[0] = press < 0;
        while (*text) ui.in.chars.push(utf8_decode(text));
        if (vk) ui.in.keys.push({ vk, 0, true, ctrl, false });
        ui.begin_frame(&app.canvas, 1.0f / 60);
        ui.layer = 1;
        if (app.modal == MODAL_FIND) draw_find(RectF(0, 0, 736, 536));
        else if (app.modal == MODAL_PRESETS) draw_presets(RectF(0, 0, 844, 548));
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
    open_tool(MODAL_FIND);
    dialog("space", 'D', true);
    check(app.ini.get_bool("pins", "_movedown", false), "search by bound key and pin the matching action");
    dialog("", VK_ESCAPE);
    open_tool(MODAL_FIND);
    dialog("", VK_RETURN);
    check(app.page == P_CONTROLS && app.findRow == ui_id("_movedown", 50), "pinned action leads the next search");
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

int selftest_main(const char* dir) {
    if (!dir || !*dir) return 100;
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

    // ---- 8. asset packs (sample packs made here)
    pack_checks(root, in, p);

    // ---- 9. starting Quake 4 without a UAC prompt: a copy of Quake4.exe is
    // started suspended and ended at once, so none of the game's code runs
    check(q4_invoker_layers("HighDpiAware", "~ HIGHDPIAWARE RUNASADMIN") == "RunAsInvoker HighDpiAware" &&
          q4_invoker_layers("", "WINXPSP3  DISABLEDXMAXIMIZEDWINDOWEDMODE") == "RunAsInvoker WINXPSP3 DISABLEDXMAXIMIZEDWINDOWEDMODE",
          "starting as the user keeps the game's compatibility layers", q4_invoker_layers("HighDpiAware", "~ HIGHDPIAWARE RUNASADMIN").c());
    say("INFO  compatibility layers on Quake4.exe: %s%s", found[0].compatLayers.empty() ? "none" : found[0].compatLayers.c(),
        found[0].runAsAdmin ? " (run as administrator)" : "");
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
        Q4Install li = found[0];
        li.dir = dirL;
        li.exe = path_join(dirL.c(), "Quake4.exe");
        li.runAsAdmin = false;
        bool copied = fs_copy(found[0].exe.c(), li.exe.c(), true);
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
        app.inst = found[0];
        app.inst.dir = path_join(root.c(), "noexe");
        app.inst.exe = path_join(app.inst.dir.c(), "Quake4.exe");
        app_launch();
        Str said = app.toasts.n ? app.toasts[app.toasts.n - 1].text : Str();
        check(!q4_session_active(app.session) && said.find("test run") >= 0, "Play doesn't start the game in a headless run",
              said.c());
        app.inst = wasInst;
        app.headless = wasHeadless;
    }

    // ---- 10. full mods in folders next to q4base (fs_game)
    mod_checks(in, p);

    // ---- 11. remastering the game's textures (the game's paks are only read)
    image_checks(root, found[0]);
    material_checks();
    remaster_checks(root, found[0]);

    // ---- 12. the in-game badge (the game's menus are only read)
    badge_checks(root, found[0]);
    recovery_checks(in);
    profile_tools_checks(root);

    say("%d passed, %d failed", g_pass, g_fail);
    fs_write_text(path_join(root.c(), "selftest.log").c(), g_log);
    return g_fail;
}
