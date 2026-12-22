#include "game/q4profile.h"
#include "core/fs.h"
#include "core/log.h"
#include <shlobj.h>

// ============================================================ data folder
static Str g_dataOverride;

void q4r_set_data_dir(const char* dir) { g_dataOverride = fs_full_path(dir); }

const DataPaths& q4r_paths() {
    static DataPaths p;
    static bool init = false;
    if (init) return p;
    init = true;
    Str exeDir = fs_exe_dir();
    Str portableDir = path_join(exeDir.c(), "Q4R-Data");
    if (!g_dataOverride.empty()) {
        p.dir = g_dataOverride;
        p.portable = true;
    } else if (fs_exists(path_join(exeDir.c(), "portable.txt").c()) || fs_dir_exists(portableDir.c())) {
        p.dir = portableDir;
        p.portable = true;
    } else {
        Str appdata = fs_known_folder(CSIDL_APPDATA);
        p.dir = appdata.empty() ? portableDir : path_join(appdata.c(), "Quake 4 Reborn");
    }
    fs_mkdirs(p.dir.c());
    p.ini = path_join(p.dir.c(), "launcher.ini");
    p.profile = path_join(p.dir.c(), "profile.cfg");
    p.snapshot = path_join(p.dir.c(), "snapshot.cfg");
    p.modSnapshot = path_join(p.dir.c(), "snapshot-mod.cfg");
    p.snapshotGame = path_join(p.dir.c(), "snapshot-game.txt");
    p.backups = path_join(p.dir.c(), "backups");
    p.log = path_join(p.dir.c(), "launcher.log");
    p.gpu = path_join(p.dir.c(), "gpu.ini");
    fs_mkdirs(p.backups.c());
    return p;
}

// ============================================================ profile
bool Profile::load(const char* path) { return cfg.load(path); }

bool Profile::save(const char* path) const {
    Q4Cfg out;
    CfgEntry h;
    h.kind = CfgEntry::RAW;
    h.raw = "// Quake 4 Reborn profile: the Quake 4 settings the launcher enforces.";
    out.e.push(h);
    h.raw = "// Edit them in the launcher. Format: Quake 4 console commands.";
    out.e.push(h);
    for (int i = 0; i < cfg.e.n; i++)
        if (cfg.e[i].kind != CfgEntry::RAW) out.e.push(cfg.e[i]);
    return out.save(path);
}

const char* Profile::get(const char* cvar) const { return cfg.cvar(cvar); }

Str Profile::value(const char* cvar) const {
    const char* v = cfg.cvar(cvar);
    if (v) return Str(v);
    const Setting* s = q4_setting(cvar);
    return Str(s ? s->def : "");
}

void Profile::set(const char* cvar, const char* v) { cfg.set_cvar(cvar, v, "seta"); }
void Profile::unset(const char* cvar) { cfg.remove_cvar(cvar); }

bool Profile::has_binds() const {
    for (int i = 0; i < cfg.e.n; i++)
        if (cfg.e[i].kind == CfgEntry::BIND || cfg.e[i].kind == CfgEntry::UNBINDALL) return true;
    return false;
}
void Profile::binds(Vec<KeyBind>& out) const { cfg.binds(out); }
void Profile::set_binds(const Vec<KeyBind>& t) { cfg.set_binds(t); }

static bool is_hook_line(const CfgEntry& e);

void q4_import(Profile& p, const Q4Cfg& game, const Q4Cfg* autoexec) {
    // autoexec.cfg runs after the config, so its settings and keys win. Not those above the
    // guard's line, though: the guard has set everything again since.
    Q4Cfg all = game;
    if (autoexec) {
        int from = 0;
        for (int i = 0; i < autoexec->e.n; i++) if (is_hook_line(autoexec->e[i])) from = i + 1;
        for (int i = from; i < autoexec->e.n; i++) all.e.push(autoexec->e[i]);
    }
    Profile old = mv(p);
    p.cfg.e.clear();
    Vec<const char*> managed;
    q4_managed_cvars(managed);
    for (int i = 0; i < managed.n; i++) {
        const char* v = all.cvar(managed[i]);
        const Setting* s = q4_setting(managed[i]);
        if (!v && s && (s->flags & SF_NOARCHIVE)) v = old.get(managed[i]);   // g_fov: the game never saves it
        if (v) p.set(managed[i], v);
    }
    Vec<KeyBind> b;
    all.binds(b);
    if (b.n || all.has_unbindall()) p.set_binds(b);
}

// ============================================================ settings helpers
bool q4_toggle_on(const Setting& s, const Profile& p) {
    Str v = p.value(s.id);
    bool nz = v.to_float() != 0.0f;
    return (s.flags & SF_INVERT) ? !nz : nz;
}

void q4_toggle_set(const Setting& s, Profile& p, bool on) {
    if (s.flags & SF_INVERT) on = !on;
    p.set(s.id, on ? "1" : "0");
}

int q4_bundle_match(const Profile& p, const BundleOpt* opts) {
    for (int i = 0; opts[i].label; i++) {
        bool all = true;
        for (const CvarPair* c = opts[i].pairs; c->cvar; c++)
            if (!q4_value_eq(p.value(c->cvar).c(), c->value)) { all = false; break; }
        if (all) return i;
    }
    return -1;
}

void q4_bundle_apply(Profile& p, const BundleOpt& o) {
    for (const CvarPair* c = o.pairs; c->cvar; c++) p.set(c->cvar, c->value);
}

// Cvars that follow from other settings and are never chosen on their own.
// downsize() halves 184 of Quake 4's materials at every texture level, among
// them every first-person weapon and many monsters. r_skipDownsize 1 keeps
// them full size, but only where textures are built from the .tga files at
// load time (precompressed DDS off, as at Ultra); otherwise the shipped
// half-size .dds files load anyway. The game never saves it, so like g_fov it
// goes on the command line and into the guard file. ivalue() reads the switch
// the way the game does (atoi), so an empty or odd value counts as off there too.
static void derived_cvars(const Profile& p, Vec<Fix>& out) {
    out.clear();
    if (p.ivalue("image_usePrecompressedTextures") == 0) out.push({ "r_skipDownsize", "1" });
}

// ============================================================ display
void q4_display_get(const Profile& p, bool borderless, DisplaySel& d) {
    int mode = p.ivalue("r_mode");
    int w = 0, h = 0;
    if (mode == -1) { w = p.ivalue("r_customWidth"); h = p.ivalue("r_customHeight"); }
    else if (!q4_mode_size(mode, w, h)) { w = 640; h = 480; }
    if (w < 320 || h < 200) { w = 640; h = 480; }
    d.w = w; d.h = h;
    d.hz = p.ivalue("r_displayRefresh");
    bool fs = p.ivalue("r_fullscreen") != 0;
    d.mode = fs ? DM_FULLSCREEN : (borderless ? DM_BORDERLESS : DM_WINDOWED);
}

static void display_pairs(const DisplaySel& d, Vec<Fix>& out) {
    int m = q4_mode_for_size(d.w, d.h);
    out.push({ "r_mode", str_from_int(m) });
    out.push({ "r_customWidth", str_from_int(d.w) });
    out.push({ "r_customHeight", str_from_int(d.h) });
    out.push({ "r_aspectRatio", str_from_int(q4_aspect_for_size(d.w, d.h)) });
    out.push({ "r_fullscreen", d.mode == DM_FULLSCREEN ? "1" : "0" });
    out.push({ "r_displayRefresh", str_from_int(d.mode == DM_FULLSCREEN ? d.hz : 0) });
}

void q4_display_set(Profile& p, const DisplaySel& d) {
    Vec<Fix> f;
    display_pairs(d, f);
    for (int i = 0; i < f.n; i++) p.set(f[i].cvar.c(), f[i].value.c());
}

// ============================================================ apply
static const char* HOOK_FILE = "q4reborn.cfg";

static bool is_hook_line(const CfgEntry& e) {
    if (e.kind != CfgEntry::RAW) return false;
    Vec<Str> t;
    q4_tokenize(e.raw.c(), t);
    return t.n == 2 && t[0].ieq("exec") && t[1].ieq(HOOK_FILE);
}

static bool is_hook_comment(const CfgEntry& e) {
    return e.kind == CfgEntry::RAW && e.raw.istarts_with("// Quake 4 Reborn");
}

// Windows can redirect writes to VirtualStore. Use the physical file as
// the source only when there is no redirected file yet. A locked or
// unreadable config must never be treated as a clean install.
bool q4_read_config(const Q4Install& in, const char* name, const char* mod, Str& text) {
    text.clear();
    Str path = q4_user_file(in, name, mod);
    for (int i = 0; i < 2; i++) {
        WBuf wide(path);
        if (GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES) {
            if (!fs_read_text(path.c(), text)) return false;
            // a power cut can leave a file of zeros: nothing in it to protect, and the game starts without it too
            int k = 0;
            while (k < text.len() && !text[k]) k++;
            if (k == text.len()) text.clear();
            return text.len() == str_len(text.c());
        }
        DWORD err = GetLastError();
        if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND) return false;
        Str real = q4_real_file(in, name, mod);
        if (path_ieq(path.c(), real.c())) return true;
        path = real;
    }
    return true;
}

static const char* ORIGINAL_BACKUP = "Quake4Config-original.cfg";

static bool dated_backup(const Str& name) {
    if (!name.istarts_with("Quake4Config-") || !name.lower().ends_with(".cfg")) return false;
    if (name.len() != 32 && name.len() != 36) return false;
    for (int i = 13; i < name.len() - 4; i++) {
        if (i == 21 ? name[i] != '-' : i == 28 ? name[i] != '_' : (name[i] < '0' || name[i] > '9')) return false;
    }
    return true;
}

static bool backup_config(const Str& cur, Str& dst, bool restoring = false) {
    if (cur.empty()) return true;
    const DataPaths& P = q4r_paths();
    Str orig = path_join(P.backups.c(), ORIGINAL_BACKUP);
    if (!fs_exists(orig.c()) && !fs_write_text(orig.c(), cur)) return false;
    // Restore always leaves a way back, even when replacing our last save.
    Str snap;
    if (!restoring && fs_read_text(P.snapshot.c(), snap) && snap == cur) return true;
    Vec<Str> names;
    q4_list_backups(names);
    if (names.n && dated_backup(names[0])) {
        Str last;
        if (fs_read_text(path_join(P.backups.c(), names[0].c()).c(), last) && last == cur) return true;
    }
    Str stamp = sys_timestamp_file();
    for (int i = 0; i <= 999; i++) {
        Str suffix = i ? Str::fmt("_%03d", i) : Str();
        Str name = "Quake4Config-" + stamp + suffix + ".cfg";
        dst = path_join(P.backups.c(), name.c());
        if (!fs_exists(dst.c())) return fs_write_text(dst.c(), cur);
    }
    return false;
}

static void trim_backups(const Str& fresh) {   // never the copy just made: with the clock set back it sorts last
    Vec<Str> names;
    q4_list_backups(names);
    int count = 0;
    for (int i = 0; i < names.n; i++) {
        Str path = path_join(q4r_paths().backups.c(), names[i].c());
        if (dated_backup(names[i]) && ++count > 30 && !path_ieq(path.c(), fresh.c())) fs_delete(path.c());
    }
}

static bool write_hook(const Q4Install& in, const Profile& p) {
    // the guard file: every profile value (including cvars the game never saves)
    Q4Cfg g;
    CfgEntry c;
    c.kind = CfgEntry::RAW;
    c.raw = "// Quake 4 Reborn settings guard: re-applies your launcher settings at every start.";
    g.e.push(c);
    c.raw = "// Generated file, rewritten before each launch. Change settings in Quake 4 Reborn.";
    g.e.push(c);
    for (int i = 0; i < p.cfg.e.n; i++) {
        const CfgEntry& x = p.cfg.e[i];
        if (x.kind != CfgEntry::CVAR) continue;
        const Setting* s = q4_setting(x.name.c());
        g.set_cvar(x.name.c(), x.value.c(), (s && (s->flags & SF_NOARCHIVE)) ? "set" : "seta");
    }
    Vec<Fix> derived;
    derived_cvars(p, derived);
    for (int i = 0; i < derived.n; i++) g.set_cvar(derived[i].cvar.c(), derived[i].value.c(), "set");
    if (p.has_binds()) {
        Vec<KeyBind> b;
        p.binds(b);
        g.set_binds(b);
    }
    // set_binds puts the block first; move the header comments back on top
    Vec<CfgEntry> head, rest;
    for (int i = 0; i < g.e.n; i++) (is_hook_comment(g.e[i]) || g.e[i].raw.istarts_with("// Generated") ? head : rest).push(g.e[i]);
    g.e.clear();
    for (int i = 0; i < head.n; i++) g.e.push(head[i]);
    for (int i = 0; i < rest.n; i++) g.e.push(rest[i]);
    // Read the user's autoexec before touching the guard it may already run.
    Str ae = q4_user_file(in, "autoexec.cfg"), text;
    if (!q4_read_config(in, "autoexec.cfg", 0, text)) return false;
    Str guard = q4_user_file(in, HOOK_FILE);
    fs_mkdirs(path_dir(guard.c()).c());
    if (!g.save(guard.c())) return false;
    Q4Cfg a;
    a.parse(text.c());
    for (int i = 0; i < a.e.n; i++) if (is_hook_line(a.e[i])) return true;
    CfgEntry line;
    line.kind = CfgEntry::RAW;
    line.raw = "// Quake 4 Reborn: re-applies your launcher settings (remove both lines to disable)";
    a.e.push(line);
    line.raw = Str("exec ") + HOOK_FILE;
    a.e.push(line);
    return a.save(ae.c());
}

bool q4_hook_installed(const Q4Install& in) {
    Str text;
    if (!q4_read_config(in, "autoexec.cfg", 0, text)) return false;
    Q4Cfg a;
    a.parse(text.c());
    for (int i = 0; i < a.e.n; i++) if (is_hook_line(a.e[i])) return true;
    return false;
}

static bool remove_hook(const Q4Install& in, bool onlyInstalled) {
    Str ae = q4_user_file(in, "autoexec.cfg"), text;
    if (!q4_read_config(in, "autoexec.cfg", 0, text)) return false;
    Q4Cfg a;
    a.parse(text.c());
    bool changed = false;
    for (int i = a.e.n - 1; i >= 0; i--)
        if (is_hook_line(a.e[i]) || a.e[i].raw.istarts_with("// Quake 4 Reborn: re-applies your launcher settings")) {
            a.e.remove(i);
            changed = true;
        }
    if (!changed && onlyInstalled) return true;
    if (changed && (!fs_mkdirs(path_dir(ae.c()).c()) || !a.save(ae.c()))) return false;
    Str guard = q4_user_file(in, HOOK_FILE);
    return !fs_exists(guard.c()) || fs_delete(guard.c());
}

bool q4_remove_hook(const Q4Install& in) { return remove_hook(in, false); }

static bool backup_mod_config(const Str& cur, const char* mod, Str& dst) {
    Str dir = path_join(q4r_paths().backups.c(), mod);
    Str orig = path_join(dir.c(), ORIGINAL_BACKUP);
    if (fs_exists(orig.c()) || cur.empty()) return true;
    dst = orig;
    return fs_mkdirs(dir.c()) && fs_write_text(orig.c(), cur);
}

static bool single_folder(const Str& name) {
    if (name.empty() || name.len() != str_len(name.c()) || name[name.len() - 1] == '.' || name[name.len() - 1] == ' ') return false;
    for (int i = 0; i < name.len(); i++)
        if ((u8)name[i] < 32 || name[i] == '/' || name[i] == '\\' || name[i] == ':') return false;
    return true;
}

Str q4_snapshot_game() {
    Str g;
    if (!fs_read_text(q4r_paths().snapshotGame.c(), g) || !single_folder(g)) return Str();
    return g;   // exactly as written: a folder name may start with a space
}

Str q4_snapshot_path() {
    return q4_snapshot_game().empty() ? q4r_paths().snapshot : q4r_paths().modSnapshot;
}

ApplyResult q4_apply(const Q4Install& in, const Profile& p, const ApplyOptions& o) {
    ApplyResult r;
    if (!in.ok) { r.error = "No valid Quake 4 installation selected."; return r; }
    const char* mod = o.game.empty() ? 0 : o.game.c();
    if (mod && !single_folder(o.game)) { r.error = "Invalid mod folder."; return r; }
    Str cfgPath = q4_user_file(in, "Quake4Config.cfg", mod);
    r.configPath = cfgPath;
    Str current;
    if (!q4_read_config(in, "Quake4Config.cfg", mod, current)) {
        r.error = "Cannot read Quake4Config.cfg. Close the game and check file permissions.";
        return r;
    }
    if (o.backup && !(mod ? backup_mod_config(current, mod, r.backupPath) : backup_config(current, r.backupPath))) {
        r.error = "Cannot back up Quake4Config.cfg. Check free space and the launcher data folder.";
        return r;
    }
    if (mod && current.empty() && !fs_exists(cfgPath.c()) && !fs_exists(q4_real_file(in, "Quake4Config.cfg", mod).c()) &&
        !q4_read_config(in, "Quake4Config.cfg", 0, current)) {
        r.error = "Cannot read the base game config to initialise this mod.";
        return r;
    }
    Q4Cfg game;
    game.parse(current.c());

    for (int i = 0; i < p.cfg.e.n; i++) {
        const CfgEntry& x = p.cfg.e[i];
        if (x.kind != CfgEntry::CVAR) continue;
        const Setting* s = q4_setting(x.name.c());
        if (s && (s->flags & SF_NOARCHIVE)) continue;    // the game would drop it anyway
        game.set_cvar(x.name.c(), x.value.c(), "seta");
        r.cvarsWritten++;
    }
    if (p.has_binds()) {
        Vec<KeyBind> b;
        p.binds(b);
        game.set_binds(b);
        r.bindsWritten = b.n;
    }
    fs_mkdirs(path_dir(cfgPath.c()).c());
    if (!game.save(cfgPath.c())) {
        r.error = Str::fmt("Could not write %s (error %u).", cfgPath.c(), (unsigned)GetLastError());
        return r;
    }
    if (!mod && !r.backupPath.empty()) trim_backups(r.backupPath);
    // q4base's snapshot stays for its own backups and checks while a mod is played
    const DataPaths& P = q4r_paths();
    bool recorded = mod
        ? fs_write_text(P.modSnapshot.c(), game.text()) && fs_write_text(P.snapshotGame.c(), o.game)
        : fs_write_text(P.snapshot.c(), game.text()) && (!fs_exists(P.snapshotGame.c()) || fs_delete(P.snapshotGame.c()));
    if (!recorded) {
        r.error = "Game config written. Cannot save the session snapshot in the launcher data folder.";
        return r;
    }
    if (!mod && fs_exists(P.modSnapshot.c())) fs_delete(P.modSnapshot.c());

    // An empty config.spec tells Quake 4 its hardware detection already ran.
    // Without it the game re-detects at startup (and misreads modern VRAM).
    // With fs_game it only looks in the mod's folder.
    Str spec = q4_user_file(in, "config.spec");
    if (!fs_exists(spec.c())) fs_write(spec.c(), "", 0);
    if (mod) {
        Str modSpec = q4_user_file(in, "config.spec", mod);
        if (!fs_exists(modSpec.c())) {
            fs_mkdirs(path_dir(modSpec.c()).c());
            fs_write(modSpec.c(), "", 0);
        }
    }

    if (o.guardHook ? !write_hook(in, p) : !remove_hook(in, true)) {
        r.error = "Game config written. Cannot update Settings Guard. Check autoexec.cfg and q4reborn.cfg.";
        return r;
    }
    log_write("Applied profile: %d cvars, %d binds -> %s", r.cvarsWritten, r.bindsWritten, cfgPath.c());
    r.ok = true;
    return r;
}

Str q4_cmdline_args(const Profile& p, const char* extra) {
    Str a;
    for (int i = 0; i < Q4_SETTING_COUNT; i++) {
        const Setting& s = Q4_SETTINGS[i];
        if (!(s.flags & (SF_CMDLINE | SF_NOARCHIVE)) || s.kind == SK_BUNDLE) continue;
        const char* v = p.get(s.id);
        // All of these are numbers. Anything else could end the word early for the game and start a command.
        bool number = v && *v;
        for (const char* c = v; number && *c; c++) number = is_digit(*c) || *c == '.' || *c == '-';
        if (!number) continue;
        a += " +set ";
        a += s.id;
        a += " ";
        a += v;
    }
    Vec<Fix> derived;
    derived_cvars(p, derived);
    for (int i = 0; i < derived.n; i++) a += Str::fmt(" +set %s %s", derived[i].cvar.c(), derived[i].value.c());
    if (extra && *extra) { a += " "; a += extra; }
    return a;
}

void q4_snapshot_force(const Vec<Fix>& forced) {
    if (!forced.n) return;
    Str path = q4_snapshot_path();
    Q4Cfg snap;
    if (!snap.load(path.c())) return;
    for (int i = 0; i < forced.n; i++) snap.set_cvar(forced[i].cvar.c(), forced[i].value.c());
    fs_write_text(path.c(), snap.text());
}

void q4_list_backups(Vec<Str>& names) {
    Vec<Str> all;
    names.clear();
    fs_list(q4r_paths().backups.c(), all, false);
    for (int i = 0; i < all.n; i++)
        if (all[i].istarts_with("Quake4Config-") && all[i].lower().ends_with(".cfg")) names.push(all[i]);
    // newest first; the permanent original copy last
    vec_sort(names, [](const Str& a, const Str& b) {
        bool ao = a.ieq(ORIGINAL_BACKUP), bo = b.ieq(ORIGINAL_BACKUP);
        if (ao != bo) return bo;
        return str_cmp(a.c(), b.c()) > 0;
    });
}

bool q4_restore_backup(const Q4Install& in, const char* name) {
    if (!in.ok || !name || !single_folder(name) || !Str(name).istarts_with("Quake4Config-") ||
        !Str(name).lower().ends_with(".cfg")) return false;
    Str src = path_join(q4r_paths().backups.c(), name);
    Str dst = q4_user_file(in, "Quake4Config.cfg");
    Str saved, current, backup;
    // Read first. Rotation may otherwise remove the very copy being restored.
    if (!fs_read_text(src.c(), saved) || saved.empty() || saved.len() != str_len(saved.c())) return false;
    if (!q4_read_config(in, "Quake4Config.cfg", 0, current) || !backup_config(current, backup, true)) return false;
    if (!fs_mkdirs(path_dir(dst.c()).c()) || !fs_write_text(dst.c(), saved)) return false;
    if (!backup.empty()) trim_backups(backup);
    return true;
}

// ============================================================ session diff
static bool in_list(const char* v, const char* const* list) {
    for (int i = 0; list[i]; i++) if (str_ieq(v, list[i])) return true;
    return false;
}

static Str bind_label(const char* cmd) {
    if (!cmd || !*cmd) return Str("(unbound)");
    const Q4Action* a = q4_action_for(cmd);
    return Str(a ? a->label : cmd);
}

void q4_diff(const Q4Cfg& snap, const Q4Cfg& game, const Profile& p, Vec<Change>& out) {
    out.clear();
    static const char* const shrink[] = { "image_downSize", "image_downSizeBump", "image_downSizeSpecular", "image_ignoreHighQuality", 0 };
    static const char* const display[] = { "r_mode", "r_multiSamples", "r_customWidth", "r_customHeight", "r_aspectRatio", "r_displayRefresh", 0 };
    auto changed = [&](const char* id) {
        const char* a = snap.cvar(id);
        const char* b = game.cvar(id);
        return a && b && !q4_value_eq(a, b);
    };
    bool specChanged = changed("com_machineSpec");
    // Choosing the same tier again, or a window the game couldn't open, leaves com_machineSpec
    // alone but always ends at 640x480 to 1024x768 without anti-aliasing.
    if (!specChanged && changed("r_mode") && changed("r_multiSamples"))
        specChanged = Str(game.cvar("r_multiSamples")).to_int() == 0 && Str(game.cvar("r_mode")).to_int() >= 3 && Str(game.cvar("r_mode")).to_int() <= 5;
    auto same = [](const char* id, const char* a, const char* b) {
        return str_eq(id, "ui_name") ? str_eq(a, b) : q4_value_eq(a, b);     // a name keeps its case
    };
    Vec<const char*> managed;
    q4_managed_cvars(managed);
    bool cutOff = false;   // the game writes every setting, after the keys: one missing means it never got to the end
    for (int i = 0; i < managed.n; i++) {
        const char* id = managed[i];
        const Setting* s = q4_setting(id);
        if (s && (s->flags & SF_NOARCHIVE)) continue;
        const char* a = snap.cvar(id);
        const char* b = game.cvar(id);
        if (a && !b) cutOff = true;
        if (!a || !b || same(id, a, b)) continue;
        // the game ended where the profile wants it: nothing to decide (the
        // snapshot can hold a value packs forced, or an older profile value)
        const char* want = p.get(id);
        if (want && same(id, want, b)) continue;
        Change c;
        c.id = id;
        c.label = (s && s->label && *s->label) ? Str(s->label) : Str(id);
        c.mine = a;
        c.game = b;
        if (in_list(id, shrink) && Str(b).to_float() != 0.0f) {
            c.restore = true;
            c.why = "Quake 4 misreads the memory of modern graphics cards and shrinks textures.";
        } else if (specChanged && in_list(id, display)) {
            c.restore = true;
            c.why = "Quake 4 resets resolution and anti-aliasing when you choose a Video Quality or it can't open its window.";
        } else if (specChanged) {
            c.why = "Changed by the in-game Video Quality option.";
        }
        out.push(mv(c));
    }
    if (p.has_binds() && !cutOff) {
        Vec<KeyBind> sa, ga;
        snap.binds(sa);
        game.binds(ga);
        Vec<Str> keys;
        for (int i = 0; i < sa.n; i++) keys.push(sa[i].key);
        for (int i = 0; i < ga.n; i++) {
            bool f = false;
            for (int j = 0; j < keys.n; j++) if (q4_key_eq(keys[j].c(), ga[i].key.c())) { f = true; break; }
            if (!f) keys.push(ga[i].key);
        }
        for (int k = 0; k < keys.n; k++) {
            Str ca, cb;
            for (int i = 0; i < sa.n; i++) if (q4_key_eq(sa[i].key.c(), keys[k].c())) ca = sa[i].cmd;
            for (int i = 0; i < ga.n; i++) if (q4_key_eq(ga[i].key.c(), keys[k].c())) cb = ga[i].cmd;
            if (ca == cb || cb == Str(p.cfg.bind(keys[k].c()))) continue;   // unchanged, or what the profile has
            Change c;
            c.id = keys[k];
            c.isBind = true;
            c.label = Str("Key ") + q4_key_display(keys[k].c());
            c.mine = bind_label(ca.c());
            c.game = bind_label(cb.c());
            c.gameRaw = cb;
            out.push(mv(c));
        }
    }
}

void q4_adopt(Profile& p, const Vec<Change>& changes, const Vec<bool>& keep) {
    Vec<KeyBind> b;
    bool bindsChanged = false;
    if (p.has_binds()) p.binds(b);
    for (int i = 0; i < changes.n && i < keep.n; i++) {
        if (!keep[i]) continue;
        const Change& c = changes[i];
        if (!c.isBind) { p.set(c.id.c(), c.game.c()); continue; }
        int f = -1;
        for (int j = 0; j < b.n; j++) if (q4_key_eq(b[j].key.c(), c.id.c())) { f = j; break; }
        if (c.gameRaw.empty()) { if (f >= 0) b.remove(f); }
        else if (f >= 0) b[f].cmd = c.gameRaw;
        else { KeyBind& kb = b.push(); kb.key = c.id; kb.cmd = c.gameRaw; }
        bindsChanged = true;
    }
    if (bindsChanged) p.set_binds(b);
}

// ============================================================ optimizer
static bool has_rate(const Vec<int>& r, int hz) {
    for (int i = 0; i < r.n; i++) if (r[i] == hz) return true;
    return false;
}

static bool mode_listed(const SysInfo& si, int w, int h) {
    if (si.modes.empty()) return true;
    for (int i = 0; i < si.modes.n; i++) if (si.modes[i].w == w && si.modes[i].h == h) return true;
    return false;
}

void q4_refresh_rates(const SysInfo& si, int w, int h, Vec<int>& out) {
    out.clear();
    if (si.modes.empty()) sys_refresh_rates(w, h, out);
    for (int i = 0; i < si.modes.n; i++) {
        const DisplayMode& m = si.modes[i];
        if (m.w != w || m.h != h || m.hz <= 1 || has_rate(out, m.hz)) continue;
        out.push(m.hz);
    }
    // r_displayRefresh ends at 200: the game turns 240 into 200, which no display has, and sets no rate at all
    for (int i = out.n - 1; i >= 0; i--) if (out[i] > 200) out.remove(i);
    vec_sort(out, [](const int& a, const int& b) { return a < b; });
}

static int pow2_floor(int v, int cap) {   // largest power of two <= v and <= cap (1 when v < 2)
    int r = 1;
    while (r * 2 <= v && r * 2 <= cap) r *= 2;
    return r;
}

int q4_max_msaa(const SysInfo& si) {
    if (!si.gpuKnown) return -1;
    if (si.gpu.windowMsaa >= 0) return si.gpu.windowMsaa;
    return si.gpu.maxSamples > 0 ? si.gpu.maxSamples : -1;   // render-buffer limit from an older probe
}

// Video memory Ultra textures take with full-size weapons and monsters
// (r_skipDownsize): about 1.2 GB on airdefense1, the heaviest level measured.
static const int ULTRA_TEX_MB = 1200;

// The texture level a graphics card's video memory holds (0 MB = unknown).
// Ultra needs a 2 GB card: room for its textures, the screen buffers (up to a
// quarter of the memory with anti-aliasing), the desktop and bigger levels.
// Cards report a little less than they are sold with, so each limit allows
// 1/16 below it. Unknown memory gets High: the player can still choose Ultra.
static int vram_textures(int vramMB) {
    auto holds = [&](int mb) { return vramMB >= mb - mb / 16; };
    if (vramMB <= 0) return PRESET_HIGH;
    return holds(2048) ? PRESET_ULTRA : (holds(256) ? PRESET_HIGH : PRESET_MEDIUM);
}

void q4_analyze(const Profile& p, bool borderless, const SysInfo& si, Vec<Issue>& out) {
    out.clear();
    auto add = [&](const char* id, int sev, const char* title, const Str& detail) -> Issue& {
        Issue& is = out.push();
        is.id = id;
        is.severity = sev;
        is.title = title;
        is.detail = detail;
        return is;
    };

    // ---- textures shrunk by the VRAM misdetection
    // (image_ignoreHighQuality alone is the Medium level: compressed, at full size)
    bool shrink = p.ivalue("image_downSize") || p.ivalue("image_downSizeBump") || p.ivalue("image_downSizeSpecular");
    bool smallCard = si.gpuKnown && si.gpu.vramMB > 0 && si.gpu.vramMB < 256;
    if (shrink && !smallCard) {
        Str d = "Quake 4 reads the video memory of any card with 2 GB or more as a negative number, "
                "then shrinks every texture to as little as 128 pixels.";
        if (si.gpuKnown && si.gpu.vramMB > 0) d += Str::fmt(" Your graphics card has %d MB.", si.gpu.vramMB);
        Issue& is = add("textures", 2, "Textures are being shrunk", d);
        is.fixes.push({ "image_downSize", "0" });
        is.fixes.push({ "image_downSizeBump", "0" });
        is.fixes.push({ "image_downSizeSpecular", "0" });
        is.fixes.push({ "image_ignoreHighQuality", "0" });
    }

    // ---- display
    bool manageDisplay = p.get("r_mode") != 0;
    DisplaySel d;
    q4_display_get(p, borderless, d);
    if (manageDisplay && si.desktop.w > 0) {
        bool fullscreen = d.mode == DM_FULLSCREEN;
        if (fullscreen && !mode_listed(si, d.w, d.h)) {
            DisplaySel n = d; n.w = si.desktop.w; n.h = si.desktop.h; n.hz = 0;
            Issue& is = add("res_unsupported", 2, "Resolution not supported by your display",
                Str::fmt("%dx%d is not a mode your monitor reports. Quake 4 would fall back to 640x480.", d.w, d.h));
            display_pairs(n, is.fixes);
        } else if (d.mode != DM_WINDOWED && (d.w != si.desktop.w || d.h != si.desktop.h)) {
            DisplaySel n = d; n.w = si.desktop.w; n.h = si.desktop.h;
            if (n.hz) { Vec<int> rates; q4_refresh_rates(si, n.w, n.h, rates); if (!has_rate(rates, n.hz)) n.hz = 0; }
            Issue& is = add("native_res", 1, "Not using your display's native resolution",
                Str::fmt("Quake 4 is set to %dx%d; your display is %dx%d. Native resolution gives the sharpest picture.",
                         d.w, d.h, si.desktop.w, si.desktop.h));
            display_pairs(n, is.fixes);
        }
        int want = q4_aspect_for_size(d.w, d.h);
        // (the fix for an unsupported mode sets the aspect of the new one; this one would undo it)
        if (p.ivalue("r_aspectRatio") != want && !(fullscreen && !mode_listed(si, d.w, d.h))) {
            Issue& is = add("aspect", 2, "Picture will be stretched",
                Str::fmt("The aspect ratio is set to %s but %dx%d is %s.", q4_aspect_label(p.ivalue("r_aspectRatio")),
                         d.w, d.h, q4_aspect_label(want)));
            is.fixes.push({ "r_aspectRatio", str_from_int(want) });
        }
        if (d.w * 9 > d.h * 17) {
            add("ultrawide", 0, "Ultrawide displays are stretched",
                Str("Quake 4 has no 21:9 support: it draws a 16:9 view stretched to the full width. "
                    "A 16:9 resolution with black bars avoids the distortion."));
        }
        if (fullscreen) {
            Vec<int> rates;
            q4_refresh_rates(si, d.w, d.h, rates);
            if (d.hz && rates.n && !has_rate(rates, d.hz)) {
                Issue& is = add("hz_unsupported", 2, "Refresh rate not supported",
                    Str::fmt("%d Hz is not available at %dx%d.", d.hz, d.w, d.h));
                is.fixes.push({ "r_displayRefresh", "0" });
            } else {
                int best = has_rate(rates, 120) ? 120 : (has_rate(rates, 60) ? 60 : 0);
                int eff = d.hz ? d.hz : si.desktop.hz;
                if (best && eff != best && eff % 60 != 0) {
                    Issue& is = add("hz", 0, Str::fmt("Use %d Hz for smoother motion", best).c(),
                        Str::fmt("Quake 4's single player runs at a fixed 60 frames per second. At %d Hz frames are shown "
                                 "for uneven lengths of time (judder); %d Hz shows every frame for exactly the same time.", eff, best));
                    is.fixes.push({ "r_displayRefresh", str_from_int(best) });
                }
            }
        }
    }

    // ---- anti-aliasing / filtering
    int maxS = q4_max_msaa(si);   // -1 = unknown
    int ms = p.ivalue("r_multiSamples");
    if (maxS >= 0 && ms > 1 && ms > maxS) {
        int fix = maxS >= 2 ? pow2_floor(maxS, 16) : 0;
        Issue& is = add("msaa_max", 2, "Anti-aliasing level not supported",
            maxS >= 2 ? Str::fmt("Your graphics card gives Quake 4 at most %dx MSAA. Asked for %dx, the game cannot open its window "
                                 "and falls back to 640x480 without anti-aliasing.", maxS, ms)
                      : Str::fmt("Your graphics card gives Quake 4 no anti-aliasing. Asked for %dx, the game cannot open its window "
                                 "and falls back to 640x480.", ms));
        is.fixes.push({ "r_multiSamples", str_from_int(fix) });
    } else if (ms == 0 && maxS >= 4) {   // unknown card: more than it has would end at 640x480
        int v = maxS >= 8 ? 8 : 4;
        Issue& is = add("msaa", 1, "Anti-aliasing is off",
            Str::fmt("Jagged edges everywhere. %dx MSAA costs nothing measurable on a modern graphics card.", v));
        is.fixes.push({ "r_multiSamples", str_from_int(v) });
        is.fixes.push({ "r_alphaToCoverage", "1" });
    }
    int an = p.ivalue("image_anisotropy");
    int maxA = (si.gpuKnown && si.gpu.maxAniso > 0) ? si.gpu.maxAniso : 16;
    int wantA = rt_min(16, maxA);
    if (an < wantA) {
        Issue& is = add("aniso", 1, "Texture filtering is low",
            Str::fmt("Floors and walls blur at a distance. %dx anisotropic filtering keeps them sharp.", wantA));
        is.fixes.push({ "image_anisotropy", str_from_int(wantA) });
    }

    // ---- lighting and effects switched off
    {
        Issue tmp;
        if (!p.ivalue("r_shadows")) tmp.fixes.push({ "r_shadows", "1" });
        if (p.ivalue("r_skipSpecular")) tmp.fixes.push({ "r_skipSpecular", "0" });
        if (p.ivalue("r_skipBump")) tmp.fixes.push({ "r_skipBump", "0" });
        if (p.ivalue("r_skipNewAmbient")) tmp.fixes.push({ "r_skipNewAmbient", "0" });
        if (!p.ivalue("g_projectileLights")) tmp.fixes.push({ "g_projectileLights", "1" });
        if (!p.ivalue("g_muzzleFlash")) tmp.fixes.push({ "g_muzzleFlash", "1" });
        if (!p.ivalue("g_decals")) tmp.fixes.push({ "g_decals", "1" });
        if (tmp.fixes.n) {
            Issue& is = add("lighting", 1, "Lighting or effects are switched off",
                Str::fmt("%d lighting and effect options are disabled, probably by an old low-quality preset. "
                         "Any graphics card from the last 15 years runs them all.", tmp.fixes.n));
            is.fixes = tmp.fixes;
        }
    }
    if (p.fvalue("bse_rateLimit") < 3.0f) {
        Issue& is = add("bse_rate", 1, "Effects limit from before patch 1.4.2",
            Str("Your config still limits how many effects can spawn at once, so shotgun pellet impacts and sparks go missing. "
                "Patch 1.4.2 raised the default to 3."));
        is.fixes.push({ "bse_rateLimit", "3" });
    }
    if (!p.ivalue("image_useCompression") && !p.ivalue("com_purgeAll")) {
        Issue& is = add("purge", 1, "Memory use with uncompressed textures",
            Str("Uncompressed textures take a lot of the 32-bit game's 2 GB of memory. Purging between levels "
                "(as the game's own Ultra setting does) prevents out-of-memory crashes."));
        is.fixes.push({ "com_purgeAll", "1" });
    }
    // Max out never lowers the texture level, so Ultra on a small card is pointed out here
    int vram = si.gpuKnown ? si.gpu.vramMB : 0;
    int fit = vram_textures(vram);
    if (vram > 0 && fit < PRESET_ULTRA && q4_bundle_match(p, Q4_TEXTURE_LEVELS) == PRESET_ULTRA) {
        Issue& is = add("tex_vram", vram < ULTRA_TEX_MB ? 1 : 0, "Ultra textures may not fit in video memory",
            Str::fmt("Ultra textures can take 1.2 GB of video memory, plus the screen buffers. Your graphics card has %d MB, "
                     "so the game may stutter while it moves textures in and out. %s textures fit and load faster.",
                     vram, Q4_TEXTURE_LEVELS[fit].label));
        for (const CvarPair* c = Q4_TEXTURE_LEVELS[fit].pairs; c->cvar; c++) is.fixes.push({ c->cvar, c->value });
    }

    // ---- sound
    if (p.ivalue("s_useOpenAL") && !si.openal) {
        Issue& is = add("openal", 2, "OpenAL selected but not installed",
            Str("Quake 4 is set to use OpenAL, but no OpenAL runtime was found, so the game may have no sound. "
                "Install OpenAL (OpenAL Soft works well) or switch OpenAL off."));
        is.fixes.push({ "s_useOpenAL", "0" });
        is.fixes.push({ "s_useEAXReverb", "0" });
    }

    // ---- tips
    if (!p.ivalue("r_swapInterval")) {
        Issue& is = add("vsync", 0, "Screen tearing",
            Str("Vertical sync is off. Quake 4 never renders faster than 60 frames per second in single player, "
                "so v-sync removes tearing without costing frame rate."));
        is.fixes.push({ "r_swapInterval", "1" });
    }
    if (p.ivalue("m_smooth") > 1) {
        Issue& is = add("msmooth", 0, "Mouse smoothing adds input lag",
            Str::fmt("Mouse movement is averaged over %d frames, which delays your aim.", p.ivalue("m_smooth")));
        is.fixes.push({ "m_smooth", "1" });
    }

    // problems first
    vec_sort(out, [](const Issue& a, const Issue& b) { return a.severity > b.severity; });
}

void q4_apply_fix(Profile& p, const Issue& is) {
    for (int i = 0; i < is.fixes.n; i++) p.set(is.fixes[i].cvar.c(), is.fixes[i].value.c());
}

// ============================================================ max out
struct Want { Str cvar, value; bool atLeast; };

static void want(Vec<Want>& w, const char* cvar, const char* v, bool atLeast = false) {
    for (int i = 0; i < w.n; i++)
        if (w[i].cvar.ieq(cvar)) { w[i].value = v; w[i].atLeast = atLeast; return; }
    Want& x = w.push();
    x.cvar = cvar;
    x.value = v;
    x.atLeast = atLeast;
}

// Fullscreen refresh rate at w x h: the highest one that is a multiple of 60,
// because Quake 4 draws 60 frames per second and at such a rate every frame
// stays on screen equally long. The desktop's own rate when none is, or when
// the desktop's rate is that one.
static int max_refresh(int w, int h, const SysInfo& si) {
    Vec<int> rates;
    q4_refresh_rates(si, w, h, rates);
    int best = 0;
    for (int i = 0; i < rates.n; i++) if (rates[i] % 60 == 0 && rates[i] > best) best = rates[i];
    int desk = si.desktop.hz;
    if (desk > 0 && desk % 60 == 0 && desk >= best) return desk;
    return best ? best : desk;
}

void q4_max_plan(const Profile& p, bool borderless, const SysInfo& si, int parts, MaxPlan& out) {
    out = MaxPlan();
    out.parts = parts;
    Vec<Want> w;

    // ---- display: native resolution; windowed becomes fullscreen, borderless stays
    DisplaySel cur;
    q4_display_get(p, borderless, cur);
    out.display = cur;
    out.hz = cur.mode == DM_FULLSCREEN && cur.hz ? cur.hz : si.desktop.hz;
    if ((parts & MAX_DISPLAY) && si.desktop.w > 0) {
        DisplaySel n;
        n.mode = cur.mode == DM_BORDERLESS ? DM_BORDERLESS : DM_FULLSCREEN;
        n.w = si.desktop.w;
        n.h = si.desktop.h;
        n.hz = 0;
        if (n.mode == DM_FULLSCREEN) {
            int t = max_refresh(n.w, n.h, si);
            int curEff = cur.hz ? cur.hz : si.desktop.hz;
            bool sameSize = cur.mode == DM_FULLSCREEN && cur.w == n.w && cur.h == n.h;
            n.hz = (sameSize && curEff == t) ? cur.hz : (t == si.desktop.hz ? 0 : t);   // same rate, same value
        }
        out.display = n;
        out.hz = n.hz ? n.hz : si.desktop.hz;
        bool same = cur.mode == n.mode && cur.w == n.w && cur.h == n.h && cur.hz == (n.mode == DM_FULLSCREEN ? n.hz : cur.hz) &&
                    p.ivalue("r_aspectRatio") == q4_aspect_for_size(n.w, n.h);
        if (!same) {
            Vec<Fix> f;
            display_pairs(n, f);
            for (int i = 0; i < f.n; i++) want(w, f[i].cvar.c(), f[i].value.c());
        }
    }

    // ---- picture quality: the Ultra preset within what the graphics card offers
    if (parts & MAX_QUALITY) {
        const GpuInfo& g = si.gpu;
        int msaa = q4_max_msaa(si);
        // unknown card (the probe failed): keep the player's level, since more than
        // the window can get makes Quake 4 fall back to 640x480
        if (msaa < 0) { int ms = p.ivalue("r_multiSamples"); msaa = ms > 1 ? ms : 0; }
        else if (g.windowMsaa < 0) msaa = pow2_floor(msaa, 8);     // render-buffer limit only: stay at 8x or below
        else msaa = pow2_floor(msaa, 16);
        int vram = si.gpuKnown ? g.vramMB : 0;
        // keep the multisampled screen buffers (colour, depth and stencil: 8 bytes a
        // sample) within a quarter of the video memory, so 4K on a small card steps down
        if (vram > 0)
            while (msaa > 2 && (float)out.display.w * out.display.h * msaa * 8.0f > vram * 262144.0f) msaa /= 2;
        if (msaa < 2) msaa = 0;
        int aniso = (si.gpuKnown && g.maxAniso > 0) ? pow2_floor(g.maxAniso, 16) : 16;
        // the texture level the card's memory holds, but never below the one the
        // player chose (the Optimize page says when Ultra is more than the card holds)
        int tex = vram_textures(vram);
        int chosen = q4_bundle_match(p, Q4_TEXTURE_LEVELS);
        if (chosen > tex) tex = chosen;
        for (const CvarPair* c = Q4_PRESETS[PRESET_ULTRA].pairs; c->cvar; c++) want(w, c->cvar, c->value);
        for (const CvarPair* c = Q4_TEXTURE_LEVELS[tex].pairs; c->cvar; c++) want(w, c->cvar, c->value);
        want(w, "com_machineSpec", str_from_int(tex).c());
        want(w, "image_anisotropy", str_from_int(aniso).c());
        want(w, "r_multiSamples", str_from_int(msaa).c());
        if (msaa) want(w, "r_alphaToCoverage", "1");
        want(w, "r_swapInterval", "1");
        want(w, "r_shadows", "1");
        want(w, "r_skipSpecular", "0");
        want(w, "r_skipBump", "0");
        want(w, "r_skipNewAmbient", "0");
        want(w, "g_projectileLights", "1");
        want(w, "g_muzzleFlash", "1");
        want(w, "g_decals", "1");
        want(w, "bse_scale", "1.2", true);     // more is fine: the slider goes to 2
        want(w, "bse_rateLimit", "3", true);
        want(w, "g_brassTime", "2", true);
        want(w, "image_lodbias", "0");
        want(w, "r_skipSky", "0");
        if (tex == PRESET_ULTRA) want(w, "com_purgeAll", "1");   // uncompressed textures need the memory
        out.msaa = msaa;
        out.aniso = aniso;
        out.textures = tex;
    }

    for (int i = 0; i < w.n; i++) {
        Str v = p.value(w[i].cvar.c());
        bool ok = w[i].atLeast ? v.to_float() >= w[i].value.to_float() : q4_value_eq(v.c(), w[i].value.c());
        if (!ok) out.fixes.push({ w[i].cvar, w[i].value });
    }
}
