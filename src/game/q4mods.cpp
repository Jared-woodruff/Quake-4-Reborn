#include "game/q4mods.h"
#include "core/fs.h"
#include "core/pk4.h"
#include "core/ini.h"
#include "core/log.h"

void pack_library_init(PackLibrary& lib, const char* dataDir) {
    lib.root = path_join(dataDir, "mods");
    lib.onDir = path_join(lib.root.c(), "q4base");
    lib.offDir = path_join(lib.root.c(), "disabled");
    lib.incomingDir = path_join(lib.root.c(), "incoming");
    lib.packs.clear();
    lib.looseItems = 0;
    lib.switchedOff.clear();
    lib.scanned = false;
}

// ---------------------------------------------------------------- names
static Str strip_ext(const char* file) {
    Str s(file);
    int dot = s.rfind_char('.');
    if (dot > 0) s.truncate(dot);
    return s;
}

// "NNN_<id>" -> order (the id must not be empty)
static bool parse_order(const Str& base, int* order) {
    const char* f = base.c();
    if (base.len() < 5 || !is_digit(f[0]) || !is_digit(f[1]) || !is_digit(f[2]) || f[3] != '_') return false;
    *order = (f[0] - '0') * 100 + (f[1] - '0') * 10 + (f[2] - '0');
    return true;
}

static void split_name(PackInfo& p) {
    Str base = strip_ext(p.file.c());
    int order = 0;
    p.hasOrder = parse_order(base, &order);
    p.order = p.hasOrder ? order : 0;
    p.id = p.hasOrder ? base.sub(4) : base;
}

static Str order_name(int order, const char* id) { return Str::fmt("%03d_%s.pk4", order, id); }

Str pack_make_id(const char* fileName) {
    Str base = strip_ext(path_file(fileName).c());
    int order;
    if (parse_order(base, &order)) base = base.sub(4);   // numbered by another library
    Str id;
    bool lossy = base.len() > 60;
    for (int i = 0; i < base.len() && id.len() < 60; i++) {
        u8 c = (u8)base[i];
        lossy |= c >= 0x80;
        if (c >= 0x80 && c < 0xC0) continue;             // UTF-8 continuation: one '_' per character
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
        id.append_char(ok ? (char)c : '_');
    }
    while (id.len() && (id[id.len() - 1] == '.' || id[id.len() - 1] == '_')) id.truncate(id.len() - 1);
    while (id.len() && id[0] == '.') id = id.sub(1);
    if (id.empty()) id = "pack";
    // letters were lost or cut off: keep files that differ only in those apart
    if (lossy) id = id.sub(0, 51) + Str::fmt("_%08x", hash_istr(base.c()));
    return id;
}

static int find_id_except(const PackLibrary& lib, const char* id, int skip) {
    for (int i = 0; i < lib.packs.n; i++)
        if (i != skip && str_ieq(lib.packs[i].id.c(), id)) return i;
    return -1;
}

int pack_find_id(const PackLibrary& lib, const char* id) { return find_id_except(lib, id, -1); }

static Str unique_id(const PackLibrary& lib, const char* id, int skip) {
    if (find_id_except(lib, id, skip) < 0) return Str(id);
    for (int k = 2; k < 1000; k++) {
        Str c = Str::fmt("%s_%d", id, k);
        if (find_id_except(lib, c.c(), skip) < 0) return c;
    }
    return Str(id);
}

int pack_enabled_count(const PackLibrary& lib) {
    int n = 0;
    for (int i = 0; i < lib.packs.n; i++) if (lib.packs[i].enabled) n++;
    return n;
}

bool pack_any_dds(const PackLibrary& lib) {
    for (int i = 0; i < lib.packs.n; i++) if (lib.packs[i].enabled && lib.packs[i].dds) return true;
    return false;
}

bool pack_any_normals(const PackLibrary& lib) {
    for (int i = 0; i < lib.packs.n; i++) if (lib.packs[i].enabled && lib.packs[i].normals) return true;
    return false;
}

// ---------------------------------------------------------------- inspection
// Files that would replace the user's settings or the launcher's guard hook
// (every .cfg in fs_devpath overrides the install's) or the CD key.
static const char* const BLOCKED_ROOT[] = { "autoexec.cfg", "q4reborn.cfg", "quake4config.cfg", "config.spec", "quake4key" };

static bool ext_is(const Str& ext, const char* const* list, int n) {
    for (int i = 0; i < n; i++) if (ext.eq(list[i])) return true;
    return false;
}

static Str clean_field(const char* s, int maxLen) {
    Str r;
    for (const char* c = s; *c; c++) {
        if (r.len() >= maxLen && ((u8)*c & 0xC0) != 0x80) break;   // stop on a character boundary
        r.append_char((u8)*c < 0x20 ? ' ' : *c);
    }
    return r.trim();
}

bool pack_inspect(const char* path, PackInfo& p) {
    p.readable = p.addon = p.dds = p.normals = p.irregularPath = false;
    p.ddsFiles = p.tgaFiles = p.programFiles = 0;
    p.files = p.textures = p.sounds = p.models = p.materials = p.guis = p.maps = p.gameplay = 0;
    p.name.clear(); p.version.clear(); p.author.clear(); p.description.clear(); p.problem.clear();
    u64 size = 0;
    if (!fs_file_size(path, &size)) { p.problem = "The file can't be read."; return false; }
    p.size = size;
    if (size >= 0x80000000ull) {
        p.problem = "It is 2 GB or larger, and Quake 4 can't read a .pk4 that big. Split it into smaller packs.";
        return false;
    }
    Pk4 z;
    if (!z.open(path)) { p.problem = "It isn't a .pk4 (zip) file Quake 4 can read, or it is empty."; return false; }
    p.readable = true;

    static const char* const TEX[] = { ".dds", ".tga", ".jpg", ".png", ".bmp" };
    static const char* const SND[] = { ".ogg", ".wav" };
    static const char* const MDL[] = { ".md5mesh", ".md5anim", ".lwo", ".ase" };
    static const char* const MAP[] = { ".map", ".proc", ".cm", ".reverb" };
    static const char* const GAME[] = { ".def", ".script" };
    int manifest = -1;
    bool encrypted = false, method = false, nested = false, wrapped = false;
    Str code, blocked;
    for (int i = 0; i < z.entries.n; i++) {
        const Pk4::Entry& e = z.entries[i];
        Str n = e.name.lower();
        for (int k = 0; k < n.len(); k++) if (n.p[k] == '\\') n.p[k] = '/';
        if (n.empty() || n[0] == '/' || n.find_char(':') >= 0 || n.find("../") >= 0 ||
            n.find("//") >= 0 || n.starts_with("./") || n.find("/./") >= 0 ||
            n.starts_with("baseoq4/") || n.len() != str_len(n.c())) p.irregularPath = true;
        if (n.empty() || n[n.len() - 1] == '/') continue;   // folder entry
        if (n.eq("q4reborn/pack.ini")) { manifest = i; continue; }   // the launcher's, not the game's
        p.files++;
        if (e.flags & 1) encrypted = true;
        if (e.method != 0 && e.method != 8) method = true;
        if (n.starts_with("q4base/")) wrapped = true;
        if (n.find_char('/') < 0) {
            for (int b = 0; b < COUNTOF(BLOCKED_ROOT); b++)
                if (n.eq(BLOCKED_ROOT[b]) && blocked.empty()) blocked = e.name;
            if (n.eq("addon.conf")) p.addon = true;
        }
        Str ext = path_ext(n.c());
        if (ext_is(ext, TEX, COUNTOF(TEX))) {
            p.textures++;
            if (ext.eq(".tga")) ++p.tgaFiles;
            if (ext.eq(".dds")) {
                ++p.ddsFiles;
                if (n.starts_with("progimg/")) ++p.programFiles;
                p.dds = true;
                // the game's names for bump maps: x_local, and the programs that build them
                if (n.find("_local") >= 0 || n.find("progimg/heightmap") >= 0 || n.find("progimg/addnormals") >= 0) p.normals = true;
            }
        }
        else if (ext_is(ext, SND, COUNTOF(SND))) p.sounds++;
        else if (ext_is(ext, MDL, COUNTOF(MDL))) p.models++;
        else if (ext.eq(".mtr")) p.materials++;
        else if (ext.eq(".gui")) p.guis++;
        else if (ext_is(ext, MAP, COUNTOF(MAP)) || ext.starts_with(".aas")) p.maps++;
        else if (ext_is(ext, GAME, COUNTOF(GAME))) p.gameplay++;
        else if ((ext.eq(".dll") || ext.eq(".exe")) && code.empty()) code = path_file(e.name.c());
        else if (ext.eq(".pk4")) nested = true;
    }

    if (manifest >= 0 && z.entries[manifest].usize <= 64 * 1024) {
        Vec<u8> buf;
        if (z.read(manifest, buf)) {
            buf.push((u8)0);
            Ini ini;
            ini.parse((const char*)buf.d);
            p.name = clean_field(ini.get("pack", "name"), 80);
            p.version = clean_field(ini.get("pack", "version"), 24);
            p.author = clean_field(ini.get("pack", "author"), 80);
            p.description = clean_field(ini.get("pack", "description"), 600);
        }
    }

    if (encrypted) p.problem = "It is password-protected, and Quake 4 can't read that.";
    else if (method) p.problem = "It uses a kind of compression Quake 4 can't read. Make it again with Deflate or no compression.";
    else if (!code.empty()) p.problem = Str::fmt("It contains program files (%s). Packs may only hold game assets.", code.c());
    else if (nested) p.problem = "It holds other .pk4 files. Take those out and add them instead.";
    else if (wrapped) p.problem = "Its files are inside a q4base folder. Make the .pk4 from that folder's contents instead.";
    else if (!blocked.empty())
        p.problem = Str::fmt("It contains %s, which would replace your game settings or the launcher's guard. "
                             "Remove that file from the pack.", blocked.c());
    return true;
}

// ---------------------------------------------------------------- scanning
// Highest priority first. Quake 4 sorts a folder's pk4 names (case-insensitive)
// and a later one wins; with zero-padded order prefixes the name order is the
// number order, and packs without a prefix land where the game puts them.
static bool higher(const PackInfo& a, const PackInfo& b) { return str_icmp(a.file.c(), b.file.c()) > 0; }

static const char* const BAD_NAME = "Its file name has characters Quake 4 can't open, so it wouldn't load. "
                                    "Give it a name with plain letters and digits.";

static void scan_dir(PackLibrary& lib, const Str& dir, bool on) {
    Vec<Str> names;
    fs_list(dir.c(), names, false);
    for (int i = 0; i < names.n; i++) {
        // the in-game badge and its half-written copy are the launcher's own
        if (on && (names[i].ieq(PACK_BADGE_FILE) || names[i].ieq(PACK_BADGE_FILE ".part"))) continue;
        if (!path_ext(names[i].c()).eq(".pk4")) { if (on) lib.looseItems++; continue; }
        PackInfo& p = lib.packs.push();
        p.file = names[i];
        p.path = path_join(dir.c(), names[i].c());
        p.enabled = on;
        split_name(p);
        pack_inspect(p.path.c(), p);
        // Quake 4 gets pk4 names through the ANSI code page ("?" for what it can't spell)
        p.badName = !path_ansi_safe(p.file.c());
        if (p.badName && p.problem.empty()) p.problem = BAD_NAME;
        if (p.name.empty()) p.name = p.id;
    }
    if (on) {
        Vec<Str> dirs;
        fs_list(dir.c(), dirs, true);
        lib.looseItems += dirs.n;
    }
}

static bool move_pack(const PackLibrary& lib, PackInfo& p, bool on, const Str& file) {
    const Str& dir = on ? lib.onDir : lib.offDir;
    Str dst = path_join(dir.c(), file.c());
    if (str_eq(dst.c(), p.path.c())) return true;
    if (!fs_mkdirs(dir.c())) return false;
    if (!fs_move(p.path.c(), dst.c())) {
        log_write("packs: can't move %s to %s (error %u)", p.path.c(), dst.c(), (unsigned)GetLastError());
        return false;
    }
    p.path = dst;
    p.file = file;
    p.enabled = on;
    split_name(p);
    return true;
}

// Numbers every pack 1..n in its current order (lowest priority = 1).
static bool compact(PackLibrary& lib) {
    bool ok = true;
    int n = rt_min(lib.packs.n, PACK_MAX_ORDER);
    for (int k = 0; k < n; k++) {
        PackInfo& p = lib.packs[lib.packs.n - 1 - k];
        if (p.hasOrder && p.order == k + 1) continue;
        if (!move_pack(lib, p, p.enabled, order_name(k + 1, p.id.c()))) ok = false;
    }
    vec_sort(lib.packs, higher);
    return ok;
}

static int max_order(const PackLibrary& lib) {
    int mx = 0;
    for (int i = 0; i < lib.packs.n; i++) if (lib.packs[i].hasOrder && lib.packs[i].order > mx) mx = lib.packs[i].order;
    return mx;
}

static int next_order(PackLibrary& lib) {
    if (max_order(lib) >= PACK_MAX_ORDER) compact(lib);
    return rt_min(max_order(lib) + 1, PACK_MAX_ORDER);
}

static Str id_of(const Str& file) {
    PackInfo p;
    p.file = file;
    split_name(p);
    return p.id;
}

// A free name for a replaced pack that stays in the folder: <file>.old, .old2, ...
static Str kept_name(const Str& path) {
    Str s = path + ".old";
    for (int k = 2; fs_exists(s.c()) && k < 100; k++) s = path + Str::fmt(".old%d", k);
    return s;
}

// "Replace pack" renames the pack to <file>.replacing, moves the new copy in and only
// then makes the replaced one an .old copy. After a crash in between, that name tells
// which file was in use; an .old copy can be left from any earlier replacement.
static void undo_cut_replace(const PackLibrary& lib) {
    Vec<Str> cut, ids;
    for (int d = 0; d < 2; d++) {
        const Str& dir = d ? lib.offDir : lib.onDir;
        Vec<Str> files;
        fs_list(dir.c(), files, false);
        for (const Str& f : files) {
            Str ext = path_ext(f.c());
            if (ext == ".pk4") ids.push(id_of(f));
            else if (ext == PACK_REPLACING) cut.push(path_join(dir.c(), f.c()));
        }
    }
    for (const Str& c : cut) {
        Str was = c.sub(0, c.len() - str_len(PACK_REPLACING));
        if (path_ext(was.c()) != ".pk4") continue;   // not one of ours
        Str id = id_of(path_file(was.c()));
        bool have = false;
        for (const Str& i : ids) have |= i.ieq(id.c());
        Str to = have ? kept_name(was) : was;
        if (!fs_move(c.c(), to.c())) continue;       // in use: the next scan tries again
        log_write("packs: %s %s", have ? "kept the replaced copy as" : "put back", to.c());
        ids.push(id);
    }
}

static void fix_library(PackLibrary& lib) {
    // copies a crash or a power cut left unfinished
    Vec<Str> junk;
    fs_list(lib.incomingDir.c(), junk, false);
    for (int i = 0; i < junk.n; i++) fs_delete(path_join(lib.incomingDir.c(), junk[i].c()).c());

    // packs put in by hand with names Quake 4 can't open get the plain name
    // the Mods page would have given them
    for (int i = 0; i < lib.packs.n; i++) {
        PackInfo& p = lib.packs[i];
        if (!p.badName) continue;
        Str id = unique_id(lib, pack_make_id(p.file.c()).c(), i);
        Str file = p.hasOrder ? order_name(p.order, id.c()) : id + ".pk4";
        Str was = p.file;
        if (!move_pack(lib, p, p.enabled, file)) continue;   // stays with its problem, so it is switched off below
        log_write("packs: renamed %s to %s", was.c(), file.c());
        p.badName = false;
        if (p.problem.eq(BAD_NAME)) p.problem.clear();
    }

    // unique ids, so file names can never collide
    for (int i = 0; i < lib.packs.n; i++) {
        PackInfo& p = lib.packs[i];
        int first = find_id_except(lib, p.id.c(), i);
        if (first >= 0 && first < i) {   // a pack above has this id
            Str id = unique_id(lib, p.id.c(), i);
            Str file = p.hasOrder ? order_name(p.order, id.c()) : id + ".pk4";
            if (move_pack(lib, p, p.enabled, file)) log_write("packs: renamed a duplicate to %s", file.c());
        }
    }

    // packs without an order number go on top, in the order the game sees them
    int need = 0;
    for (int i = 0; i < lib.packs.n; i++) if (!lib.packs[i].hasOrder) need++;
    if (need) {
        if (max_order(lib) + need > PACK_MAX_ORDER) {
            // renumber the others first: unnumbered packs keep their places below the top
            Vec<PackInfo> numbered, rest;
            for (int i = 0; i < lib.packs.n; i++) (lib.packs[i].hasOrder ? numbered : rest).push(lib.packs[i]);
            lib.packs = mv(numbered);
            compact(lib);
            for (int i = 0; i < rest.n; i++) lib.packs.push(rest[i]);
        }
        int next = max_order(lib) + 1;
        for (int i = lib.packs.n - 1; i >= 0; i--) {
            PackInfo& p = lib.packs[i];
            if (p.hasOrder || next > PACK_MAX_ORDER) continue;
            if (move_pack(lib, p, p.enabled, order_name(next, p.id.c()))) {
                log_write("packs: numbered %s", p.file.c());
                next++;
            }
        }
    }

    // packs that would break the game are switched off
    for (int i = 0; i < lib.packs.n; i++) {
        PackInfo& p = lib.packs[i];
        if (!p.enabled || p.problem.empty()) continue;
        if (move_pack(lib, p, false, p.file)) {
            log_write("packs: switched off %s: %s", p.file.c(), p.problem.c());
            lib.switchedOff.push(p.name);
        }
    }
    vec_sort(lib.packs, higher);
}

void pack_scan(PackLibrary& lib, bool fix) {
    lib.packs.clear();
    lib.looseItems = 0;
    lib.switchedOff.clear();
    if (fix) undo_cut_replace(lib);
    scan_dir(lib, lib.onDir, true);
    scan_dir(lib, lib.offDir, false);
    vec_sort(lib.packs, higher);
    if (fix) fix_library(lib);
    lib.scanned = true;
}

// ---------------------------------------------------------------- changes
static bool discard(const PackLibrary& lib, const char* path, HWND owner) {
    return lib.recycle ? fs_recycle(path, owner) : fs_delete(path);
}

static const char* RENAME_FAILED = "The pack file couldn't be moved. Close Quake 4 or any program using it, then try again.";

bool pack_set_enabled(PackLibrary& lib, int idx, bool on, Str& err) {
    if (idx < 0 || idx >= lib.packs.n) return false;
    PackInfo& p = lib.packs[idx];
    if (p.enabled == on) return true;
    if (on && !p.problem.empty()) { err = p.problem; return false; }
    Str file = p.file;
    if (!move_pack(lib, p, on, file)) { err = RENAME_FAILED; return false; }
    log_write("packs: %s %s", on ? "switched on" : "switched off", p.file.c());
    return true;
}

bool pack_move(PackLibrary& lib, int idx, int delta, Str& err) {
    int j = idx + delta;
    if (idx < 0 || idx >= lib.packs.n || j < 0 || j >= lib.packs.n || j == idx) return false;
    {
        const PackInfo& a = lib.packs[idx];
        const PackInfo& b = lib.packs[j];
        if (!a.hasOrder || !b.hasOrder || a.order == b.order) {
            // shared or missing numbers can't be swapped: number everything first
            if (!compact(lib)) { err = RENAME_FAILED; return false; }
        }
    }
    PackInfo& a = lib.packs[idx];
    PackInfo& b = lib.packs[j];
    int oa = a.order, ob = b.order;
    if (!move_pack(lib, a, a.enabled, order_name(ob, a.id.c()))) { err = RENAME_FAILED; return false; }
    if (!move_pack(lib, b, b.enabled, order_name(oa, b.id.c()))) {
        move_pack(lib, a, a.enabled, order_name(oa, a.id.c()));
        err = RENAME_FAILED;
        return false;
    }
    vec_sort(lib.packs, higher);
    return true;
}

bool pack_remove(PackLibrary& lib, int idx, HWND owner, Str& err) {
    if (idx < 0 || idx >= lib.packs.n) return false;
    Str path = lib.packs[idx].path;
    if (!discard(lib, path.c(), owner) && fs_exists(path.c())) { err = "The pack wasn't removed."; return false; }
    log_write("packs: removed %s", path.c());
    lib.packs.remove(idx);
    return true;
}

bool pack_check_new(const PackLibrary& lib, const char* src, PackInfo& info, int* replace, Str& err) {
    *replace = -1;
    info = PackInfo();
    Str full = fs_full_path(src);
    if (fs_dir_exists(full.c())) { err = "Folders can't be added. Make a .pk4 (a zip file) from the folder's contents."; return false; }
    Str ext = path_ext(full.c());
    if (!ext.eq(".pk4") && !ext.eq(".zip")) { err = "Only .pk4 and .zip files can be added."; return false; }
    if (path_is_under(full.c(), lib.root.c())) { err = "That file is already in the pack library."; return false; }
    info.path = full;
    info.file = path_file(full.c());
    pack_inspect(full.c(), info);
    if (!info.problem.empty()) { err = info.problem; return false; }
    info.id = pack_make_id(full.c());
    if (info.name.empty()) info.name = info.id;
    *replace = pack_find_id(lib, info.id.c());
    return true;
}

bool pack_check_space(const PackLibrary& lib, u64 bytes, Str& err) {
    fs_mkdirs(lib.incomingDir.c());
    u64 avail = 0;
    if (!fs_free_space(lib.root.c(), &avail)) return true;   // unknown: the copy itself will find out
    if (avail < bytes + (64ull << 20)) {
        err = Str::fmt("There isn't enough free space: the pack needs %s and the drive has %s left.",
                       pack_size_text(bytes).c(), pack_size_text(avail).c());
        return false;
    }
    return true;
}

Str pack_incoming_path(const PackLibrary& lib, const char* id) {
    return path_join(lib.incomingDir.c(), (Str(id) + ".part").c());
}

bool pack_finish_add(PackLibrary& lib, const char* tempPath, const PackInfo& info, bool replacing, HWND owner, Str& err,
                     bool keepOnFail) {
    Str id = info.id;
    bool on = true;
    int order;
    int replace = replacing ? pack_find_id(lib, info.id.c()) : -1;
    PackInfo old;
    Str aside;   // the old copy, renamed out of the way until the new one is in place
    if (replace >= 0) {
        old = lib.packs[replace];
        aside = old.path + PACK_REPLACING;   // same folder: a rename that can't fail for lack of space
        if (!fs_move(old.path.c(), aside.c())) {
            log_write("packs: can't move %s aside (error %u)", old.path.c(), (unsigned)GetLastError());
            if (!keepOnFail) fs_delete(tempPath);
            err = "The old copy of the pack couldn't be moved (is Quake 4 or another program using it?), so it was kept.";
            return false;
        }
        lib.packs.remove(replace);
        on = old.enabled;
        order = old.hasOrder ? old.order : next_order(lib);
        id = old.id;
    } else {
        id = unique_id(lib, id.c(), -1);
        order = next_order(lib);
    }
    const Str& dir = on ? lib.onDir : lib.offDir;
    Str dst = path_join(dir.c(), order_name(order, id.c()).c());
    if (!fs_mkdirs(dir.c()) || !fs_move(tempPath, dst.c())) {
        log_write("packs: can't move %s to %s (error %u)", tempPath, dst.c(), (unsigned)GetLastError());
        if (!keepOnFail) fs_delete(tempPath);
        if (aside.empty()) { err = "The copied pack couldn't be moved into place."; return false; }
        if (fs_move(aside.c(), old.path.c())) {
            lib.packs.push(old);
            vec_sort(lib.packs, higher);
            err = "The new copy couldn't be moved into place, so the old one was kept.";
        } else {
            log_write("packs: can't put %s back (error %u)", old.path.c(), (unsigned)GetLastError());
            err = Str::fmt("The new copy couldn't be moved into place. The old one is in the packs folder as %s, "
                           "and Reborn puts it back the next time it starts.", path_file(aside.c()).c());
        }
        return false;
    }
    if (!aside.empty()) {
        Str kept = kept_name(old.path);   // never over an older copy the user chose to keep
        if (fs_move(aside.c(), kept.c())) aside = kept;
        if (!discard(lib, aside.c(), owner) && fs_exists(aside.c()))
            log_write("packs: can't remove the old copy %s", aside.c());
        log_write("packs: replaced %s", old.path.c());
    }
    log_write("packs: added %s", dst.c());
    pack_scan(lib, true);
    return true;
}

// ---------------------------------------------------------------- launch
Str pack_root_for_game(const PackLibrary& lib, bool* ok) {
    Str r = path_for_ansi(lib.root.c());
    if (ok) *ok = path_ansi_safe(r.c());
    return r;
}

bool pack_launch_args(const PackLibrary& lib, Str& args, Vec<Fix>& forced, Str& err, const char* game, bool badge) {
    if (!pack_enabled_count(lib) && !badge) return true;
    if (game && *game && fs_dir_exists(path_join(lib.root.c(), game).c())) {
        err = Str::fmt("Packs weren't loaded for the mod \"%s\": the packs folder has a folder of that name, which Quake 4 "
                       "would load as part of the mod. Rename the mod's folder.", game);
        return false;
    }
    for (int i = 0; i < lib.packs.n; i++) {
        const PackInfo& p = lib.packs[i];
        if (p.enabled && !p.problem.empty()) {
            err = Str::fmt("Packs weren't loaded: \"%s\" can't be used. %s", p.name.c(), p.problem.c());
            return false;
        }
    }
    bool ok = false;
    Str root = pack_root_for_game(lib, &ok);
    if (!ok) {
        err = "Packs weren't loaded: Quake 4 can't open the packs folder because its path has characters "
              "your system's language settings don't cover. Use portable mode from a simpler folder.";
        return false;
    }
    args += " +set fs_devpath ";
    args += q4_quote(root.c());
    if (pack_any_dds(lib)) {
        // overlay .dds files load only with precompressed textures on; bump maps
        // (RXGB) only with normal compression 2 (docs/quake4-notes.md), which a
        // pack without them (Menus HD) leaves as Texture Quality has it
        static const char* const CV[][2] = { { "image_usePrecompressedTextures", "1" }, { "image_useNormalCompression", "2" } };
        int n = pack_any_normals(lib) ? 2 : 1;
        for (int i = 0; i < n; i++) {
            args += Str::fmt(" +set %s %s", CV[i][0], CV[i][1]);
            Fix f;
            f.cvar = CV[i][0];
            f.value = CV[i][1];
            forced.push(f);
        }
    }
    return true;
}

// ---------------------------------------------------------------- text
Str pack_size_text(u64 b) {
    if (b < (1u << 20)) return Str::fmt("%u KB", (unsigned)(((u32)b + 1023) >> 10));
    u32 mb = (u32)(b >> 20);
    if (mb < 1024) return Str::fmt("%u MB", (unsigned)mb);
    return Str::fmt("%.1f GB", (double)((float)(int)(mb >> 4) / 64.0f));
}

static Str thousands(int v) {
    char buf[16];
    int n = fmt_buf(buf, sizeof(buf), "%d", v);
    Str r;
    for (int i = 0; i < n; i++) {
        if (i && buf[0] != '-' && (n - i) % 3 == 0) r += ',';
        r += buf[i];
    }
    return r;
}

Str pack_contents_text(const PackInfo& p) {
    struct Part { int n; const char* one; const char* many; };
    Part parts[] = {
        { p.textures, "texture", "textures" }, { p.materials, "material file", "material files" },
        { p.models, "model", "models" }, { p.sounds, "sound", "sounds" }, { p.guis, "GUI", "GUIs" },
        { p.maps, "map file", "map files" }, { p.gameplay, "gameplay file", "gameplay files" },
    };
    Str r;
    int known = 0;
    for (int i = 0; i < COUNTOF(parts); i++) {
        known += parts[i].n;
        if (!parts[i].n) continue;
        if (!r.empty()) r += ", ";
        r += thousands(parts[i].n) + " " + (parts[i].n == 1 ? parts[i].one : parts[i].many);
    }
    int other = p.files - known;
    if (other > 0) {
        if (!r.empty()) r += ", ";
        r += thousands(other) + (other == 1 ? " other file" : " other files");
    }
    if (r.empty()) r = "No files";
    return r;
}

// ---------------------------------------------------------------- mod folders
static bool valid_utf8(const char* s) {
    for (const u8* p = (const u8*)s; *p;) {
        u8 c = *p++;
        int more = c < 0x80 ? 0 : (c >= 0xC2 && c < 0xE0) ? 1 : (c >= 0xE0 && c < 0xF0) ? 2 : (c >= 0xF0 && c < 0xF5) ? 3 : -1;
        if (more < 0) return false;
        for (; more; more--, p++) if ((*p & 0xC0) != 0x80) return false;
    }
    return true;
}

// description.txt is the text Quake 4 shows in its own Mods menu: ANSI, or
// UTF-8 (or UTF-16) from a newer editor
static Str read_description(const char* path) {
    Str raw;
    if (!fs_read_text(path, raw)) return Str();   // drops a UTF-8 BOM
    const u8* b = (const u8*)raw.c();
    Str t;
    if (raw.len() >= 2 && b[0] == 0xFF && b[1] == 0xFE)
        t = str_from_wide((const wchar_t*)(raw.c() + 2), (raw.len() - 2) / 2);
    else
        t = valid_utf8(raw.c()) ? raw : str_from_acp(raw.c());
    Str out;
    for (int i = 0; i < t.len(); i++) {
        char ch = t[i];
        if (out.len() >= 1000 && ((u8)ch & 0xC0) != 0x80) break;   // stop between characters
        if (ch == '\r') continue;
        out.append_char((u8)ch < 0x20 && ch != '\n' ? ' ' : ch);
    }
    return out.trim();
}

bool mod_folder_read(const Q4Install& in, const char* folder, ModFolder& out) {
    out = ModFolder();
    if (!folder || !*folder || str_ieq(folder, "q4base") || str_ieq(folder, "q4mp")) return false;
    Str dir = path_join(in.dir.c(), folder);
    Vec<Str> files;
    if (!fs_dir_exists(dir.c()) || !fs_list(dir.c(), files, false)) return false;
    bool desc = false;
    for (int i = 0; i < files.n; i++) {
        if (path_ext(files[i].c()).eq(".pk4")) out.paks++;
        if (files[i].ieq("description.txt")) desc = true;
    }
    if (!out.paks && !desc) return false;
    out.folder = folder;
    if (desc) out.description = read_description(path_join(dir.c(), "description.txt").c());
    int nl = out.description.find_char('\n');
    out.title = (nl >= 0 ? out.description.sub(0, nl) : out.description).trim();
    if (out.title.empty()) out.title = out.folder;
    // Quake4.exe opens files with the ANSI functions, and reads "+..." as a new command
    if (!path_ansi_safe(folder))
        out.problem = "Its folder name has characters Quake 4 can't open. Give the folder a name with plain letters and digits.";
    else if (folder[0] == '+')
        out.problem = "Quake 4 can't be given a folder name that starts with \"+\". Rename the folder.";
    return true;
}

void mod_folders_scan(const Q4Install& in, Vec<ModFolder>& out) {
    out.clear();
    Vec<Str> dirs;
    if (!in.ok || !fs_list(in.dir.c(), dirs, true)) return;
    for (int i = 0; i < dirs.n; i++) {
        ModFolder m;
        if (mod_folder_read(in, dirs[i].c(), m)) out.push(mv(m));
    }
    vec_sort(out, [](const ModFolder& a, const ModFolder& b) {
        int c = str_icmp(a.title.c(), b.title.c());
        return c ? c < 0 : str_icmp(a.folder.c(), b.folder.c()) < 0;
    });
}

// Quake 4 splits its command line with the console's lexer (TokenizeString in
// the Doom 3 source): unquoted, a name ends at a space or most punctuation,
// and bytes above 127 count as spaces. Anything but letters, digits and "_"
// is quoted.
Str mod_launch_args(const char* folder) {
    bool plain = *folder != 0;
    for (const char* c = folder; *c; c++)
        if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_')) plain = false;
    return Str(" +set fs_game ") + (plain ? Str(folder) : q4_quote(folder));
}
