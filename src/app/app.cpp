// app.cpp - launcher state, persistence, launch/session flow, background art,
// window chrome, dialogs and toasts.
#include "app/app.h"
#include "core/prof.h"
#include "core/fs.h"
#include "core/log.h"
#include "core/pk4.h"
#include "game/q4badge.h"
#include "resource.h"

static float S(float v) { return v * app.s; }
static Font* F(int face, float sz, int weight = 0) { return font_get(face, f_iround(sz * app.s), weight); }

static const float TITLE_H = 46, NAV_W = 236, FOOTER_H = 68;

// ============================================================ options
// Screenshot and test runs (headless) never write anything: not the game
// folder, not the profile, not launcher.ini.
bool app_writes_allowed() { return !app.headless; }

static void save_profile() {
    if (app_writes_allowed()) app.profile.save(q4r_paths().profile.c());
}

static void load_options() {
    Ini& i = app.ini;
    app.policy = rt_clamp(i.get_int("launcher", "policy", POLICY_ASK), 0, 2);
    app.afterLaunch = rt_clamp(i.get_int("launcher", "afterLaunch", AFTER_MINIMIZE), 0, 2);
    app.guardHook = i.get_bool("launcher", "guardHook", true);
    app.dpiFix = i.get_bool("launcher", "dpiFix", true);
    app.badge = i.get_bool("launcher", "badge", true);
    app.animations = i.get_bool("launcher", "animations", true);
    app.showAdvanced = i.get_bool("launcher", "showAdvanced", false);
    app.borderless = i.get_bool("display", "borderless", false);
    app.extraArgs = i.get("launcher", "extraArgs", "");
}

void app_save_options() {
    Ini& i = app.ini;
    i.set_int("launcher", "policy", app.policy);
    i.set_int("launcher", "afterLaunch", app.afterLaunch);
    i.set_bool("launcher", "guardHook", app.guardHook);
    i.set_bool("launcher", "dpiFix", app.dpiFix);
    i.set_bool("launcher", "badge", app.badge);
    i.set_bool("launcher", "animations", app.animations);
    i.set_bool("launcher", "showAdvanced", app.showAdvanced);
    i.set_bool("display", "borderless", app.borderless);
    i.set("launcher", "extraArgs", app.extraArgs.c());
    i.set("remaster", "preset", rm_preset(app.rmPreset).key);
    i.set_int("remaster", "scale", app.rmScale);
    if (app.inst.ok) {
        i.set("game", "dir", app.inst.dir.c());
        i.set("game", "source", app.inst.source.c());
    }
    if (app_writes_allowed()) i.save(q4r_paths().ini.c());
}

void app_toast(const char* text, u32 col) {
    Toast t;
    t.text = text;
    t.col = col ? col : th::accent;
    t.t = 0;
    app.toasts.push(mv(t));
    if (app.toasts.n > 3) app.toasts.remove(0);
    log_write("Toast: %s", text);
}

// ============================================================ profile apply
static bool apply_profile(bool quiet, const char* game = 0) {
    if (!app.inst.ok || q4_session_active(app.session)) return false;
    if (!app_writes_allowed()) return true;
    ApplyOptions o;
    o.guardHook = app.guardHook;
    if (game && *game) o.game = game;
    ApplyResult r = q4_apply(app.inst, app.profile, o);
    if (!r.ok && !quiet) app_toast(r.error.c(), th::bad);
    return r.ok;
}

void app_mark_dirty() {
    app.profileDirty = true;
    app.saveTimer = 0.6f;
    app.issuesDirty = true;
}

void app_save_now() {
    save_profile();
    app.profileDirty = false;
    if (apply_profile(false)) app.lastSaved = "Saved and applied";
    else app.lastSaved = "Saved";
}

void app_refresh_issues() {
    if (!app.docs) app.sys.openal = app.inst.ok && q4_openal_present(app.inst);
    q4_analyze(app.profile, app.borderless, app.sys, app.issues);
    q4_max_plan(app.profile, app.borderless, app.sys, MAX_ALL, app.maxPlan);
    app.issuesDirty = false;
}

// ============================================================ max out
Str app_max_summary(const MaxPlan& m) {
    Str s;
    if (m.parts & MAX_DISPLAY) {
        s = Str::fmt("%d \xC3\x97 %d", m.display.w, m.display.h);
        if (m.hz > 0) s += Str::fmt(" at %d Hz", m.hz);
    }
    if (m.parts & MAX_QUALITY) {
        if (!s.empty()) s += ", ";
        if (m.msaa) s += Str::fmt("%dx AA, ", m.msaa);
        s += Str::fmt("%dx AF, %s textures", m.aniso, Q4_TEXTURE_LEVELS[m.textures].label);
    }
    return s;
}

void app_max_out(int parts) {
    MaxPlan plan;
    q4_max_plan(app.profile, app.borderless, app.sys, parts, plan);
    if (!plan.fixes.n) {
        app_toast("Already maxed out for this PC", th::good);
        return;
    }
    for (int i = 0; i < plan.fixes.n; i++) {
        log_write("Max out: %s %s -> %s", plan.fixes[i].cvar.c(), app.profile.value(plan.fixes[i].cvar.c()).c(), plan.fixes[i].value.c());
        app.profile.set(plan.fixes[i].cvar.c(), plan.fixes[i].value.c());
    }
    app.borderless = plan.display.mode == DM_BORDERLESS;   // windowed became fullscreen; borderless stays
    app_mark_dirty();
    app_save_options();
    app_refresh_issues();
    app_toast(Str::fmt("Maxed out: %s", app_max_summary(plan).c()).c(), th::good);
}

// ============================================================ hardware changes
// launcher.ini [hardware] remembers the display and graphics card of the last
// run. When either changed and that lets settings go higher, the
// launcher offers to update them (MODAL_HARDWARE), once: the new hardware is
// remembered whatever the answer.
// The display is its desktop size and the highest refresh rate it offers there,
// not the rate it runs at now: many laptops drop to 60 Hz on battery, and that
// must not look like a new display every time they are plugged in again.
static Str hw_display_key() {
    const DisplayMode& d = app.sys.desktop;
    Vec<int> rates;
    q4_refresh_rates(app.sys, d.w, d.h, rates);
    int hz = d.hz;
    if (rates.n && rates[rates.n - 1] > hz) hz = rates[rates.n - 1];
    return Str::fmt("%dx%d@%d", d.w, d.h, hz);
}

static Str hw_gpu_key() {
    const GpuInfo& g = app.sys.gpu;
    return g.adapter.empty() ? g.renderer : g.adapter;
}

static Str hw_display_label(const Str& key) {   // "1920x1080@165" -> "1920 x 1080, up to 165 Hz"
    int x = key.find_char('x'), at = key.find_char('@');
    if (x <= 0 || at <= x) return key;
    Str s = Str::fmt("%d \xC3\x97 %d", key.sub(0, x).to_int(), key.sub(x + 1, at - x - 1).to_int());
    int hz = key.sub(at + 1).to_int();
    if (hz > 1) s += Str::fmt(", up to %d Hz", hz);
    return s;
}

// Remember this PC's display and graphics card in launcher.ini. A card without
// a name never replaces the one remembered.
static void hw_remember() {
    Str gpu = hw_gpu_key();
    app.ini.set("hardware", "display", hw_display_key().c());
    if (!gpu.empty()) app.ini.set("hardware", "gpu", gpu.c());
    app_save_options();
}

static void hw_check() {
    // Remote Desktop shows its own screen size and graphics adapter, not the PC's
    if (GetSystemMetrics(SM_REMOTESESSION) || app.sys.desktop.w <= 0) return;
    Str disp = hw_display_key(), gpu = hw_gpu_key();
    Str oldDisp = app.ini.get("hardware", "display", ""), oldGpu = app.ini.get("hardware", "gpu", "");
    if (disp == oldDisp && (gpu == oldGpu || gpu.empty())) return;
    // nothing to compare with: the first run (the welcome offers max out) or an update from 1.0
    if (oldDisp.empty() && oldGpu.empty()) { hw_remember(); return; }
    bool dispChanged = !oldDisp.empty() && !(disp == oldDisp) && app.sys.desktop.w > 0;
    bool gpuChanged = !oldGpu.empty() && !gpu.empty() && !(gpu == oldGpu);
    log_write("Hardware changed:%s%s", dispChanged ? Str::fmt(" display %s -> %s", oldDisp.c(), disp.c()).c() : "",
              gpuChanged ? Str::fmt(" graphics %s -> %s", oldGpu.c(), gpu.c()).c() : "");
    // the new hardware is remembered when the offer is shown (app_update), so an
    // offer that waits for a game session still comes after a restart
    if (!dispChanged && !gpuChanged) { hw_remember(); return; }
    DisplaySel cur;
    q4_display_get(app.profile, app.borderless, cur);
    if (!gpuChanged && cur.mode == DM_WINDOWED) { hw_remember(); return; }   // a window is the size the player chose on any display
    MaxPlan plan;
    q4_max_plan(app.profile, app.borderless, app.sys, gpuChanged ? MAX_ALL : MAX_DISPLAY, plan);
    if (!plan.fixes.n) { log_write("Settings already match the new hardware"); hw_remember(); return; }
    app.hwDisplay = dispChanged;
    app.hwGpu = gpuChanged;
    app.hwOldDisplay = oldDisp;
    app.hwOldGpu = oldGpu;
    app.hwPending = true;
}

void app_demo_hardware(bool display, bool gpu) {
    app.hwDisplay = display;
    app.hwGpu = gpu;
    app.hwOldDisplay = display ? Str("1680x1050@60") : hw_display_key();
    app.hwOldGpu = gpu ? Str("NVIDIA GeForce GTX 750 Ti") : hw_gpu_key();
    if (display && !gpu) {   // the profile still holds the old screen
        DisplaySel d;
        d.w = 1680; d.h = 1050; d.hz = 0; d.mode = DM_FULLSCREEN;
        q4_display_set(app.profile, d);
        app_refresh_issues();
    }
    app.modal = MODAL_HARDWARE;
    app.modalT = 1;
}

// ============================================================ session changes
static Str fmt_duration(double sec) {
    int s = (int)sec;
    if (s < 60) return Str::fmt("%d seconds", s);
    int m = s / 60;
    if (m < 60) return Str::fmt("%d minute%s", m, m == 1 ? "" : "s");
    return Str::fmt("%d h %02d min", m / 60, m % 60);
}

// The report's choices go into the config the changes came from. For a mod
// that is only the mod's: q4base's may hold changes of its own, made in a game
// started from GOG, which the next check still has to offer. (Kept values
// reach q4base's config at its next apply, and the guard has them already.)
static void apply_choices(bool quiet) {
    apply_profile(quiet, app.changesGame.empty() ? 0 : app.changesGame.c());
}

static void handle_changes(bool afterSession) {
    app.keep.clear();
    for (int i = 0; i < app.changes.n; i++) app.keep.push(!app.changes[i].restore);
    if (app.policy == POLICY_ASK) {
        app.modal = MODAL_REPORT;
        app.modalT = 0;
        return;
    }
    if (app.policy == POLICY_KEEP) {
        for (int i = 0; i < app.keep.n; i++) app.keep[i] = true;
        q4_adopt(app.profile, app.changes, app.keep);
        save_profile();
        apply_choices(true);
        app_toast(Str::fmt("Kept %d setting%s changed in game", app.changes.n, app.changes.n == 1 ? "" : "s").c(), th::good);
    } else {
        apply_choices(true);
        app_toast(Str::fmt("Restored %d setting%s the game changed", app.changes.n, app.changes.n == 1 ? "" : "s").c(), th::good);
    }
    app.issuesDirty = true;
    (void)afterSession;
}

// What the game changed in one config since the launcher wrote it.
static bool diff_game(const char* mod, const char* snapPath) {
    Q4Cfg snap, game;
    if (!snap.load(snapPath)) return false;
    if (!game.load(q4_user_file(app.inst, "Quake4Config.cfg", mod).c())) return false;
    q4_diff(snap, game, app.profile, app.changes);
    app.changesGame = mod ? mod : "";
    return app.changes.n > 0;
}

static bool detect_changes() {
    app.changes.clear();
    app.changesGame.clear();
    if (!app.inst.ok) return false;
    // A mod keeps its own config. Check the one the profile was last written
    // to, then Quake 4's own, which a mod session leaves alone, for changes made
    // in a game started from GOG since then.
    Str mod = q4_snapshot_game();
    if (!mod.empty() && diff_game(mod.c(), q4r_paths().modSnapshot.c())) return true;
    app.changes.clear();
    return diff_game(0, q4r_paths().snapshot.c());
}

void app_report_apply(int mode) {   // 0 = choices, 1 = restore all, 2 = keep all
    for (int i = 0; i < app.keep.n; i++) {
        if (mode == 1) app.keep[i] = false;
        if (mode == 2) app.keep[i] = true;
    }
    int kept = 0;
    for (int i = 0; i < app.keep.n; i++) if (app.keep[i]) kept++;
    q4_adopt(app.profile, app.changes, app.keep);
    save_profile();
    apply_choices(false);
    app.modal = MODAL_NONE;
    app.issuesDirty = true;
    int restored = app.changes.n - kept;
    if (kept && restored) app_toast(Str::fmt("Kept %d, restored %d", kept, restored).c(), th::good);
    else if (kept) app_toast(Str::fmt("Kept %d change%s from the game", kept, kept == 1 ? "" : "s").c(), th::good);
    else app_toast(Str::fmt("Restored %d setting%s", restored, restored == 1 ? "" : "s").c(), th::good);
}

static void on_session_end(DWORD code, double dur) {
    log_write("Quake 4 exited with code %u after %d s", (unsigned)code, (int)dur);
    if (app.minimized || IsIconic(app.hwnd)) ShowWindow(app.hwnd, SW_RESTORE);
    SetForegroundWindow(app.hwnd);
    app.reportCrash = code != 0;
    const char* what = app.sessionTitle.empty() ? "Quake 4" : app.sessionTitle.c();
    if (code != 0 && dur < 5)
        app.reportNote = Str::fmt("%s failed to start (exit code 0x%08X).", what, (unsigned)code);
    else if (code != 0)
        app.reportNote = Str::fmt("Played for %s. %s closed unexpectedly (exit code 0x%08X).", fmt_duration(dur).c(), what, (unsigned)code);
    else if (!app.sessionTitle.empty())
        app.reportNote = Str::fmt("Played %s for %s.", what, fmt_duration(dur).c());
    else
        app.reportNote = Str::fmt("Played for %s.", fmt_duration(dur).c());
    bool changed = detect_changes();
    if (changed && !app.sessionGame.empty() && app.changesGame.empty())   // nothing in the mod's: q4base's own
        app.reportNote += " The mod changed nothing; these changes are in Quake 4's own config, made outside the launcher.";
    if (changed) handle_changes(true);
    else app_toast((app.reportNote + " No settings were changed.").c(), app.reportCrash ? th::warn : th::good);
}

// ============================================================ install
void app_import_from_game() {
    Q4Cfg game, ae;
    bool hasGame = game.load(q4_user_file(app.inst, "Quake4Config.cfg").c());
    bool hasAe = ae.load(q4_user_file(app.inst, "autoexec.cfg").c());
    q4_import(app.profile, game, hasAe ? &ae : 0);
    if (!app.profile.has_binds() && app.defaultBinds.n) app.profile.set_binds(app.defaultBinds);
    save_profile();
    int cv = 0;
    for (int i = 0; i < app.profile.cfg.e.n; i++) if (app.profile.cfg.e[i].kind == CfgEntry::CVAR) cv++;
    Vec<KeyBind> b;
    app.profile.binds(b);
    app.welcomeCvars = cv;
    app.welcomeBinds = b.n;
    log_write("Imported %d settings and %d binds from %s", cv, b.n, hasGame ? "the game config" : "defaults");
    app.issuesDirty = true;
}

static void load_default_binds() {
    app.defaultBinds.clear();
    app.gameLang = "english";
    if (!app.inst.ok) return;
    Q4Cfg game;
    if (game.load(q4_user_file(app.inst, "Quake4Config.cfg").c()) && game.cvar("sys_lang") && *game.cvar("sys_lang"))
        app.gameLang = game.cvar("sys_lang");
    // the default.cfg the game itself uses: the newest pak that has one
    // (pak021's adds binds for the Napalm Launcher and the buy menu)
    Vec<Str> paks;
    q4_paks(app.inst, app.gameLang.c(), paks);
    for (int i = 0; i < paks.n; i++) {
        Pk4 pk;
        if (!pk.open(paks[i].c())) continue;
        int idx = pk.find("default.cfg");
        Vec<u8> data;
        if (idx < 0 || !pk.read(idx, data)) continue;
        data.push(0);
        Q4Cfg d;
        d.parse((const char*)data.d);
        d.binds(app.defaultBinds);
        log_write("Default key bindings: %d from %s", app.defaultBinds.n, path_file(paks[i].c()).c());
        return;
    }
}

static DWORD WINAPI art_thread(LPVOID);
static void art_start();

void app_set_install(const Q4Install& in, bool import) {
    app.inst = in;
    log_write("Using Quake 4 at %s (%s %s)", in.dir.c(), in.source.c(), in.version.c());
    load_default_binds();
    if (import) {
        app_import_from_game();
        app.modal = MODAL_WELCOME;
        app.modalT = 0;
    } else if (app.modal == MODAL_NOTFOUND) {
        app.modal = MODAL_NONE;
    }
    app_save_options();
    app.issuesDirty = true;
    art_start();
}

void app_select_folder() {
    Str dir;
    if (!sys_browse_folder(app.hwnd, "Select your Quake 4 folder (the one that contains Quake4.exe)", dir)) return;
    Q4Install in;
    if (!q4_validate(dir.c(), in, "Manual")) {
        app_toast(Str::fmt("Not a Quake 4 folder: %s", in.problem.c()).c(), th::bad);
        return;
    }
    bool first = app.profile.empty();
    app_set_install(in, first);
    app_toast("Quake 4 folder set", th::good);
}

void app_open_confirm(const char* title, const char* text, const char* ok, int action) {
    app.confirmTitle = title;
    app.confirmText = text;
    app.confirmOk = ok;
    app.confirmAction = action;
    app.modal = MODAL_CONFIRM;
    app.modalT = 0;
}

// ============================================================ asset packs
static void pack_notice(const char* text, u32 col) {
    app.packNotice = text;
    app.packNoticeCol = col;
}

static bool game_running_cached(bool fresh) {
    double now = sys_time();
    if (fresh || now - app.gameRunningAt > 3.0) {
        app.gameRunningAt = now;
        app.gameRunning = q4_session_active(app.session) || q4_game_running();
    }
    return app.gameRunning;
}

const char* app_packs_blocked() {
    if (app.docs) return 0;
    if (!app_writes_allowed()) return "Packs can't be changed in a test run.";
    if (game_running_cached(false)) return "Quake 4 is running. Close it to change packs; they apply the next time you play.";
    return 0;
}

void app_packs_refresh() {
    if (app.docs) return;
    if (app.packs.root.empty()) pack_library_init(app.packs, q4r_paths().dir.c());
    // tidy the folders only when nothing can be using the files
    bool fix = app_writes_allowed() && !app.copy.thread && !game_running_cached(true);
    pack_scan(app.packs, fix);
    if (app.packs.switchedOff.n) {
        Str names;
        for (int i = 0; i < app.packs.switchedOff.n; i++) {
            if (i) names += ", ";
            names += "\"" + app.packs.switchedOff[i] + "\"";
        }
        pack_notice(Str::fmt("Switched off %s: Quake 4 can't use %s. Point at %s below to see why.", names.c(),
                             app.packs.switchedOff.n == 1 ? "it" : "them", app.packs.switchedOff.n == 1 ? "it" : "them").c(), th::warn);
        app_toast("A pack was switched off: see the Mods page", th::warn);
    }
}

static DWORD WINAPI pack_copy_thread(LPVOID) {
    PackCopy& j = app.copy;
    bool ok = fs_copy_progress(j.src.c(), j.temp.c(), &j.permille, &j.cancel);
    j.error = ok ? 0 : GetLastError();
    InterlockedExchange(&j.ok, ok ? 1 : 0);
    InterlockedExchange(&j.done, 1);
    return 0;
}

static void pack_copy_start() {
    PackCopy& j = app.copy;
    Str err;
    if (!pack_check_space(app.packs, j.info.size, err)) { pack_notice(Str::fmt("\"%s\" wasn't added. %s", j.info.name.c(), err.c()).c(), th::bad); return; }
    j.temp = pack_incoming_path(app.packs, j.info.id.c());
    fs_delete(j.temp.c());
    j.permille = j.cancel = j.done = j.ok = 0;
    j.error = 0;
    DWORD tid;
    j.thread = CreateThread(0, 0, pack_copy_thread, 0, 0, &tid);
    if (!j.thread) { pack_notice("The copy couldn't be started.", th::bad); return; }
    log_write("packs: copying %s", j.src.c());
    ui.request_frames();
}

// Takes the next queued file: checks it, asks before replacing, starts the copy.
static void pack_next() {
    while (!app.copy.thread && !app.packAsk && app.packQueue.n) {
        Str src = app.packQueue[0];
        app.packQueue.remove(0);
        if (const char* why = app_packs_blocked()) { pack_notice(why, th::warn); app.packQueue.clear(); return; }
        if (!app.packs.scanned) app_packs_refresh();
        PackInfo info;
        int replace = -1;
        Str err;
        Str shown = path_file(src.c());
        if (!pack_check_new(app.packs, src.c(), info, &replace, err)) {
            pack_notice(Str::fmt("%s wasn't added. %s", shown.c(), err.c()).c(), th::bad);
            log_write("packs: refused %s: %s", src.c(), err.c());
            continue;
        }
        app.copy.src = src;
        app.copy.info = info;
        app.copy.replace = replace;
        if (replace >= 0) {
            const PackInfo& old = app.packs.packs[replace];
            app.packAsk = true;
            app_open_confirm("Replace pack",
                Str::fmt("The library already has \"%s\" (%s). Replace it with %s (%s)? It keeps its place in the list; the old file %s.",
                         old.name.c(), pack_size_text(old.size).c(), shown.c(), pack_size_text(info.size).c(),
                         fs_fixed_drive(old.path.c()) ? "goes to the Recycle Bin" : "is deleted").c(),
                "Replace", CONFIRM_REPLACE_PACK);
            return;
        }
        pack_copy_start();
    }
}

void app_packs_add(const Vec<Str>& files) {
    if (app.docs || !files.n) return;
    if (const char* why = app_packs_blocked()) { pack_notice(why, th::warn); return; }
    app.packNotice.clear();
    for (int i = 0; i < files.n; i++) app.packQueue.push(files[i]);
    pack_next();
}

static void packs_update() {
    PackCopy& j = app.copy;
    if (j.thread && j.done) {
        WaitForSingleObject(j.thread, INFINITE);
        CloseHandle(j.thread);
        j.thread = 0;
        if (j.ok) {
            Str err;
            if (pack_finish_add(app.packs, j.temp.c(), j.info, j.replace >= 0, app.hwnd, err))
                app_toast(Str::fmt("Added \"%s\"", j.info.name.c()).c(), th::good);
            else pack_notice(Str::fmt("\"%s\" wasn't added. %s", j.info.name.c(), err.c()).c(), th::bad);
        } else if (j.cancel) {
            app_toast("Adding the pack was cancelled", th::warn);
            app.packQueue.clear();
        } else {
            log_write("packs: copy of %s failed (error %u)", j.src.c(), (unsigned)j.error);
            pack_notice(Str::fmt("\"%s\" couldn't be copied: %s.", j.info.name.c(), sys_error_text(j.error).c()).c(), th::bad);
        }
        pack_next();
    }
    if (app.packAsk && app.modal != MODAL_CONFIRM) {   // "replace?" was closed without replacing
        app.packAsk = false;
        pack_next();
    }
    if (j.thread) ui.request_frames();
}

void app_pack_toggle(int idx) {
    if (idx < 0 || idx >= app.packs.packs.n) return;
    PackInfo& p = app.packs.packs[idx];
    if (app.docs) { p.enabled = !p.enabled; return; }
    if (const char* why = app_packs_blocked()) { pack_notice(why, th::warn); return; }
    Str err;
    if (!pack_set_enabled(app.packs, idx, !p.enabled, err)) pack_notice(err.c(), th::bad);
}

void app_pack_move(int idx, int delta) {
    int j = idx + delta;
    if (idx < 0 || idx >= app.packs.packs.n || j < 0 || j >= app.packs.packs.n) return;
    if (app.docs) {
        PackInfo t = app.packs.packs[idx];
        app.packs.packs[idx] = app.packs.packs[j];
        app.packs.packs[j] = t;
        return;
    }
    if (const char* why = app_packs_blocked()) { pack_notice(why, th::warn); return; }
    Str err;
    if (!pack_move(app.packs, idx, delta, err) && !err.empty()) pack_notice(err.c(), th::bad);
}

void app_pack_remove(int idx) {
    if (idx < 0 || idx >= app.packs.packs.n) return;
    if (const char* why = app_packs_blocked()) { pack_notice(why, th::warn); return; }
    const PackInfo& p = app.packs.packs[idx];
    app.confirmArg = p.path;
    bool bin = app.docs || fs_fixed_drive(p.path.c());
    app_open_confirm("Remove pack",
        Str::fmt("Remove \"%s\" (%s) from the library? %s", p.name.c(), pack_size_text(p.size).c(),
                 bin ? "It goes to the Recycle Bin." : "This drive has no Recycle Bin, so the file is deleted for good.").c(),
        "Remove", CONFIRM_REMOVE_PACK);
}

static void run_confirm_action(int a) {
    switch (a) {
    case CONFIRM_REIMPORT:
        app_import_from_game();
        app_save_now();
        app_toast("Settings re-imported from Quake 4", th::good);
        break;
    case CONFIRM_RESET_BINDS:
        if (app.defaultBinds.n) {
            app.profile.set_binds(app.defaultBinds);
            app_mark_dirty();
            app_toast("Key bindings reset to the Quake 4 defaults", th::good);
        }
        break;
    case CONFIRM_REMOVE_HOOK:
        app.guardHook = false;
        if (app_writes_allowed()) q4_remove_hook(app.inst);
        app_save_options();
        app_toast("Autoexec guard removed from Quake 4", th::good);
        break;
    case CONFIRM_RESTORE_BACKUP:
        if (app_writes_allowed() && q4_restore_backup(app.inst, app.confirmArg.c())) {
            // the restored file becomes the profile, so it is not overwritten again
            app_import_from_game();
            app_save_now();
            app_toast("Backup restored and imported", th::good);
        } else app_toast("Could not restore the backup", th::bad);
        app.backupsLoaded = false;
        break;
    case CONFIRM_REPLACE_PACK:
        app.packAsk = false;
        // Quake 4 may have been started (from GOG, say) while the question was open
        if (const char* why = app_packs_blocked()) { pack_notice(why, th::warn); app.packQueue.clear(); break; }
        pack_copy_start();
        pack_next();   // when the copy couldn't start (no space), carry on with the other files
        break;
    case CONFIRM_DISCARD_REMASTER:
        app_remaster_discard_now();
        break;
    case CONFIRM_RESTART_REMASTER:
        app_remaster_start_over();
        break;
    case CONFIRM_REMOVE_PACK: {
        int idx = -1;
        for (int i = 0; i < app.packs.packs.n; i++) if (app.packs.packs[i].path == app.confirmArg) idx = i;
        if (idx < 0) break;
        Str name = app.packs.packs[idx].name;
        if (app.docs) { app.packs.packs.remove(idx); break; }
        if (const char* why = app_packs_blocked()) { pack_notice(why, th::warn); break; }
        Str err;
        if (pack_remove(app.packs, idx, app.hwnd, err)) app_toast(Str::fmt("Removed \"%s\"", name.c()).c(), th::good);
        else pack_notice(err.c(), th::bad);
        app.intelPack = -1;
        break;
    }
    case CONFIRM_RESET_ALL: {
        Vec<KeyBind> keepBinds;
        app.profile.binds(keepBinds);
        app.profile = Profile();
        for (int i = 0; i < Q4_SETTING_COUNT; i++) {
            const Setting& st = Q4_SETTINGS[i];
            if (st.kind == SK_BUNDLE) continue;
            const char* v = (st.rec && *st.rec) ? st.rec : st.def;
            if (v && *v) app.profile.set(st.id, v);
        }
        DisplaySel d;
        d.w = app.sys.desktop.w; d.h = app.sys.desktop.h; d.hz = 0; d.mode = DM_FULLSCREEN;
        q4_display_set(app.profile, d);
        app.borderless = false;
        if (keepBinds.n) app.profile.set_binds(keepBinds);
        app_mark_dirty();
        app_save_options();
        app_toast("All settings reset to the recommended values", th::good);
        break;
    }
    }
}

// ============================================================ launch
// The in-game badge (q4badge.h): made before each launch from the menus the
// game would show, with what this launch enhances, or removed when it is off.
// True when the game should load it.
static bool badge_update() {
    Str path = path_join(app.packs.onDir.c(), PACK_BADGE_FILE);
    if (!app.badge || !app.inst.ok) {
        if (fs_exists(path.c()) && !fs_delete(path.c())) log_write("badge: can't remove %s", path.c());
        return false;
    }
    double t0 = sys_time();
    BadgeInfo b;
    badge_info_for(app.profile, app.borderless, app.packs, Q4R_VERSION_STR, b);
    Vec<Str> paks;
    badge_sources(app.packs, app.inst, app.gameLang.c(), paks);
    Image emblem;
    emblem_image(emblem, 128);
    Str err;
    int patched = 0;
    if (!fs_mkdirs(app.packs.onDir.c())) err = "the packs folder can't be made";
    else if (badge_write(path.c(), paks, b, emblem, err, &patched)) {
        log_write("badge: %d menus in %.0f ms", patched, (sys_time() - t0) * 1000);
        return true;
    }
    log_write("badge: not shown: %s", err.c());
    fs_delete(path.c());   // an old one would still load with the packs
    return false;
}

// What a Play passes besides the settings: a mod's arguments and the packs',
// then the user's own, which q4_launch_args puts last.
static LaunchOptions launch_options(const char* game, const Str& packArgs) {
    LaunchOptions o;
    Str extra = game && *game ? mod_launch_args(game) : Str();
    extra += packArgs;
    o.extraArgs = extra.trim();
    o.userArgs = app.extraArgs;
    o.borderless = app.borderless && app.profile.ivalue("r_fullscreen") == 0;
    o.dpiFix = app.dpiFix;
    return o;
}

const ArgsFit& app_extra_args_fit(bool argsChanged) {
    static ArgsFit fit;
    static double last = -1;
    double now = sys_time();
    if (!argsChanged && last >= 0 && now - last < 0.5) return fit;
    last = now;
    fit = ArgsFit();
    if (app.extraArgs.trim().empty()) return fit;
    Str packArgs;
    if (!app.docs) {   // docs runs have made-up packs and no real folder
        // the packs as a Play finds them: it scans the folder first
        if (!app.packs.scanned) app_packs_refresh();
        Vec<Fix> forced;
        Str err;
        if (!pack_launch_args(app.packs, packArgs, forced, err, 0, app.badge && app.inst.ok && app.badgeBuilt)) packArgs.clear();
    }
    for (int mod = 0; mod < 2; mod++) {   // a plain Play, then one with a mod's 3 words
        int lost = 0;
        bool open = false;
        q4_launch_args(app.profile, launch_options(mod ? "mod" : 0, packArgs), &lost, &open);
        if (mod) fit.lostMod = lost;
        else { fit.lost = lost; fit.open = open; }
    }
    return fit;
}

void app_launch(const char* game) {
    // Headless runs (screenshots, recordings, the --docs pictures) never start
    // the game: their clicks are scripted, and the install may be the real one.
    if (!app_writes_allowed()) { app_toast("Quake 4 isn't started in a test run.", th::warn); return; }
    if (!app.inst.ok) { app.modal = MODAL_NOTFOUND; return; }
    if (q4_session_active(app.session) || q4_game_running()) { app_toast("Quake 4 is already running", th::warn); return; }
    if (app.copy.thread) { app_toast("A pack is still being added. Play when it is done.", th::warn); return; }
    ModFolder mod;
    if (game && *game) {   // the folder may have changed since the Mods page was drawn
        if (!mod_folder_read(app.inst, game, mod)) { app_toast(Str::fmt("The mod folder \"%s\" is gone.", game).c(), th::warn); return; }
        if (!mod.problem.empty()) { app_toast(mod.problem.c(), th::bad); return; }
    }
    save_profile();
    app.profileDirty = false;
    if (!apply_profile(false, mod.folder.c())) return;
    // asset packs: the folder as it is now (broken packs are switched off
    // first), and the badge, which loads the same way
    Str packArgs;
    Vec<Fix> forced;
    app_packs_refresh();
    bool badge = badge_update();
    app.badgeBuilt = badge || !app.badge || !app.inst.ok;
    {
        Str err;
        if (!pack_launch_args(app.packs, packArgs, forced, err, mod.folder.c(), badge)) {
            if (pack_enabled_count(app.packs)) {
                pack_notice(err.c(), th::bad);
                app_toast("Packs weren't loaded: see the Mods page", th::warn);
            } else {
                log_write("badge: not shown: %s", err.c());
            }
            packArgs.clear();
            forced.clear();
            badge = false;
        }
    }
    LaunchOptions o = launch_options(mod.folder.c(), packArgs);
    Str err;
    if (!q4_launch(app.inst, app.profile, o, app.session, err)) { app_toast(err.c(), th::bad); return; }
    q4_snapshot_force(forced);
    if (!packArgs.empty())
        log_write("packs: %d on%s%s", pack_enabled_count(app.packs), forced.n ? ", precompressed textures forced" : "", badge ? ", badge shown" : "");
    app.sessionStart = sys_time();
    app.sessionGame = mod.folder;
    app.sessionTitle = mod.title;
    if (mod.folder.empty()) app_toast("Quake 4 launched. Good hunting, Marine.", th::good);
    else app_toast(Str::fmt("%s launched. Good hunting, Marine.", mod.title.c()).c(), th::good);
    int lost = app.session.lostWords;
    bool warned = app.session.openQuote || lost > 0;
    if (app.session.openQuote)
        app_toast("A quote in your extra arguments isn't closed, and Quake 4 stops reading there, so that command and "
                  "the rest were left out.", th::warn);
    else if (lost > 0)
        app_toast(Str::fmt("Quake 4 reads only 64 words of its command line, so the last %d %s of your extra arguments "
                           "were left out.", lost, lost == 1 ? "word" : "words").c(), th::warn);
    // with a warning to show, Close only minimizes, so it is there when the player comes back
    if (app.afterLaunch == AFTER_MINIMIZE || (app.afterLaunch == AFTER_CLOSE && warned)) ShowWindow(app.hwnd, SW_MINIMIZE);
    else if (app.afterLaunch == AFTER_CLOSE) PostMessageW(app.hwnd, WM_CLOSE, 0, 0);
}

// ============================================================ background art
static const char* const ART_NAMES[] = {
    "mcc_landing", "convoy2b", "network1", "process2", "storage1_first", "hub1",
    "convoy2", "storage1_second", "defstation", "dispersal", "putra", "core2",
};

static Q4Install g_artInst;   // the install the art thread reads (copied before it starts)

static DWORD WINAPI art_thread(LPVOID) {
    Vec<Image> imgs;
    Pk4 pk;
    if (g_artInst.ok && !app.docs && pk.open(q4_real_file(g_artInst, "pak001.pk4").c())) {
        for (int i = 0; i < COUNTOF(ART_NAMES); i++) {
            Str name = Str::fmt("gfx/guis/loadscreens/%s.tga", ART_NAMES[i]);
            Vec<u8> data;
            if (!pk.read(pk.find(name.c()), data)) continue;
            Image img;
            if (tga_decode(data.d, data.n, img)) imgs.push(mv(img));
        }
    }
    bool backdrop = imgs.n == 0;
    if (backdrop) {   // no game art (or --docs): the original backdrop drawn in code
        Image img;
        make_backdrop(img);
        imgs.push(mv(img));
    }
    app.art = mv(imgs);
    app.artIsBackdrop = backdrop;
    InterlockedExchange(&app.artReady, 1);
    log_write(backdrop ? "Background art: backdrop" : "Background art: %d loading screens", app.art.n);
    return 0;
}

// Starts loading the background art for the current install. If the backdrop
// is showing because the game was not found, it is replaced by the game's own
// loading screens once an install is set.
static void art_start() {
    if (app.headless) return;
    if (app.artThread) {
        WaitForSingleObject(app.artThread, INFINITE);   // decoding takes a fraction of a second
        if (!app.artIsBackdrop || !app.inst.ok) return;
        while (app.bgJobBusy) Sleep(1);                 // the worker may be grading the backdrop
        InterlockedExchange(&app.artReady, 0);
        app.bgCur.index = app.bgNext.index = app.bgJobOut.index = -1;
        app.fading = false;
        app.artTime = 0;
        CloseHandle(app.artThread);
        app.artThread = 0;
    }
    g_artInst = app.inst;
    DWORD tid;
    app.artThread = CreateThread(0, 0, art_thread, 0, 0, &tid);
}

static void process_bg(const Image& src, int W, int H, float scale, Image& out) {
    int PW = W + W / 12, PH = H + H / 12;
    img_scale_cover(src, out, PW, PH, 4.0f / 3.0f);
    img_box_blur(out, rt_max(1, f_iround(1.5f * scale)), 2);
    u32 seed = 1234567;
    for (int y = 0; y < PH; y++) {
        u32* row = out.row(y);
        float fy = (float)y / PH - 0.5f;
        for (int x = 0; x < PW; x++) {
            u32 v = row[x];
            int r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
            int l = (r * 77 + g * 151 + b * 28) >> 8;
            // half the colour, then the olive cast of the game's menus
            r = (l + (r - l) * 50 / 100) * 94 / 100;
            g = l + (g - l) * 50 / 100;
            b = (l + (b - l) * 50 / 100) * 74 / 100;
            float fx = (float)x / PW - 0.5f;
            float vig = 1.0f - 1.25f * (fx * fx * 0.9f + fy * fy * 1.4f);
            if (vig < 0.15f) vig = 0.15f;
            float k = 0.62f * vig;
            seed = seed * 1664525u + 1013904223u;
            int n = (int)((seed >> 24) & 7) - 3;
            r = (int)(r * k) + n + 2;
            g = (int)(g * k) + n + 3;
            b = (int)(b * k) + n;
            row[x] = 0xFF000000u | ((u32)rt_clamp(r, 0, 255) << 16) | ((u32)rt_clamp(g, 0, 255) << 8) | (u32)rt_clamp(b, 0, 255);
        }
    }
}

static DWORD WINAPI bg_job_thread(LPVOID) {
    for (;;) {
        WaitForSingleObject(app.bgJobEvent, INFINITE);
        if (!app.running) return 0;
        int idx = app.bgJobIndex;
        if (idx >= 0 && idx < app.art.n) {
            process_bg(app.art[idx], app.bgJobW, app.bgJobH, app.s, app.bgJobOut.img);
            app.bgJobOut.w = app.bgJobW;
            app.bgJobOut.h = app.bgJobH;
            app.bgJobOut.index = idx;
        }
        InterlockedExchange(&app.bgJobBusy, 0);
    }
}

static void request_bg(int idx, int W, int H) {
    if (app.bgJobBusy) return;
    if (app.headless) {   // screenshots: no worker thread, deterministic
        process_bg(app.art[idx], W, H, app.s, app.bgJobOut.img);
        app.bgJobOut.w = W;
        app.bgJobOut.h = H;
        app.bgJobOut.index = idx;
        return;
    }
    if (!app.bgJobThread) {
        app.bgJobEvent = CreateEventW(0, FALSE, FALSE, 0);
        DWORD tid;
        app.bgJobThread = CreateThread(0, 0, bg_job_thread, 0, 0, &tid);
        SetThreadPriority(app.bgJobThread, THREAD_PRIORITY_BELOW_NORMAL);
    }
    app.bgJobOut.index = -1;
    app.bgJobIndex = idx;
    app.bgJobW = W;
    app.bgJobH = H;
    InterlockedExchange(&app.bgJobBusy, 1);
    SetEvent(app.bgJobEvent);
}

static void update_background(float dt) {
    if (app.artReady != 1) return;
    int n = app.art.n, W = app.bw, H = app.bh;
    if (app.artIndex >= n) app.artIndex %= n;   // a modded pak may hold fewer loading screens
    if (!app.bgJobBusy && app.bgJobOut.index >= 0) {
        if (app.bgJobOut.w == W && app.bgJobOut.h == H) {
            if (app.bgJobOut.index == app.artIndex) app.bgCur = mv(app.bgJobOut);
            else app.bgNext = mv(app.bgJobOut);
        }
        app.bgJobOut.index = -1;
    }
    bool curOk = app.bgCur.index == app.artIndex && app.bgCur.w == W && app.bgCur.h == H;
    int nextIdx = (app.artIndex + 1) % n;
    bool nextOk = app.bgNext.index == nextIdx && app.bgNext.w == W && app.bgNext.h == H;
    if (!curOk) request_bg(app.artIndex, W, H);
    else if (!nextOk && n > 1) request_bg(nextIdx, W, H);
    if (!curOk) return;
    if (!app.bgStill) app.artTime += dt;
    if (!app.fading && app.artTime > 26 && nextOk && app.animations) { app.fading = true; app.artFade = 0; }
    if (app.fading) {
        app.artFade += dt / 2.5f;
        ui.request_frames();
        if (app.artFade >= 1) {
            app.bgCur = mv(app.bgNext);
            app.bgNext.index = -1;
            app.artIndex = nextIdx;
            app.artTime = 0;
            app.fading = false;
        }
    }
}

static void pan_offset(const BgSlot& b, float t, int dir, int& ox, int& oy) {
    int mx = b.img.w - app.bw, my = b.img.h - app.bh;
    float k = f_clamp01(t / 28.0f);
    k = f_smooth(k);
    ox = f_iround(mx * (dir ? k : 1 - k));
    oy = f_iround(my * (0.5f + 0.35f * (dir ? 1 - k : k) - 0.175f));
    ox = rt_clamp(ox, 0, mx);
    oy = rt_clamp(oy, 0, my);
}

static void draw_background() {
    Canvas& c = app.canvas;
    bool curOk = app.bgCur.index >= 0 && app.bgCur.w == app.bw && app.bgCur.h == app.bh;
    if (!curOk) {
        if (app.bgCur.index >= 0) c.blit_scaled(app.bgCur.img, RectF(0, 0, (float)app.bw, (float)app.bh));
        else c.fill_grad_v(RectF(0, 0, (float)app.bw, (float)app.bh), rgba(16, 19, 10), rgba(5, 6, 3));
        return;
    }
    int ox, oy;
    pan_offset(app.bgCur, app.artTime, app.artIndex & 1, ox, oy);
    c.blit_rect(app.bgCur.img, ox, oy, app.bw, app.bh, 0, 0);
    if (app.fading && app.bgNext.index >= 0) {
        int nx, ny;
        pan_offset(app.bgNext, 0, (app.artIndex + 1) & 1, nx, ny);
        int a = rt_clamp(f_iround(f_smooth(app.artFade) * 256), 0, 256), ia = 256 - a;
        for (int y = 0; y < app.bh; y++) {
            u32* d = app.bits + y * app.bw;
            const u32* sn = app.bgNext.img.row(y + ny) + nx;
            for (int x = 0; x < app.bw; x++) {
                u32 p = d[x], q = sn[x];
                u32 rb = (((p & 0xFF00FF) * ia + (q & 0xFF00FF) * a) >> 8) & 0xFF00FF;
                u32 g = (((p & 0xFF00) * ia + (q & 0xFF00) * a) >> 8) & 0xFF00;
                d[x] = 0xFF000000u | rb | g;
            }
        }
    }
}

static void step_particles(float dt, float tm) {
    float W = (float)app.bw, H = (float)app.bh;
    static u32 rnd = 777;
    auto frand = [&]() { rnd = rnd * 1664525u + 1013904223u; return (float)((rnd >> 8) & 0xFFFF) / 65535.0f; };
    for (int i = 0; i < COUNTOF(app.particles); i++) {
        Particle& p = app.particles[i];
        p.life += dt;
        if (p.life >= p.max) {
            p.max = 5 + frand() * 7;
            p.life = 0;
            p.x = S(NAV_W) + frand() * (W - S(NAV_W));
            p.y = H - S(20) + frand() * S(40);
            p.vx = (frand() - 0.5f) * S(18);
            p.vy = -(S(14) + frand() * S(46));
            p.size = S(0.7f + frand() * 1.6f);
            p.flick = frand() * 6.28f;
        }
        p.x += p.vx * dt + f_sin(tm * 0.9f + p.flick) * S(6) * dt;
        p.y += p.vy * dt;
    }
}

static void draw_particles(float dt) {
    Canvas& c = app.canvas;
    if (!app.particlesInit) {
        u32 seed = 99;
        for (int i = 0; i < COUNTOF(app.particles); i++) {
            Particle& p = app.particles[i];
            seed = seed * 1664525u + 1013904223u;
            p.life = (float)(seed >> 8 & 1023) / 1023.0f * 8;
            p.max = 0;
        }
        app.particlesInit = true;
        // Recordings hold the embers still (drifting ones bloat GIFs), spread out as if 10 s in.
        if (app.bgStill) for (int k = 0; k < 600; k++) step_particles(1.0f / 60, k / 60.0f);
    }
    float tm = app.bgStill ? 0 : ui.time;
    if (!app.bgStill) step_particles(dt, tm);
    for (int i = 0; i < COUNTOF(app.particles); i++) {
        Particle& p = app.particles[i];
        float t = p.life / p.max;
        float a = (t < 0.15f ? t / 0.15f : (t > 0.7f ? (1 - t) / 0.3f : 1));
        a *= 0.65f + 0.35f * f_sin(tm * 7 + p.flick);
        if (a <= 0.01f) continue;
        c.fill_circle(p.x, p.y, p.size * 4.5f, col_alpha(rgba(255, 110, 20), 0.10f * a), true);
        c.fill_circle(p.x, p.y, p.size, col_alpha(rgba(255, 196, 110), 0.9f * a), true);
    }
}

// ============================================================ chrome
bool app_title_hit(int x, int y) {
    return y >= 0 && y < S(TITLE_H) && x < app.bw - S(46) * 2;
}

static void draw_titlebar() {
    Canvas& c = app.canvas;
    RectF r(0, 0, (float)app.bw, S(TITLE_H));
    c.fill_grad_v(r, rgba(3, 4, 2, 240), rgba(6, 7, 4, 214));
    // the edge steps down under the name, like the game's top bar
    float step = S(5), sx = S(NAV_W) - S(1);
    V2 lip[4] = { { 0, r.b() }, { sx, r.b() }, { sx + step, r.b() + step }, { 0, r.b() + step } };
    c.fill_poly(lip, 4, rgba(4, 5, 3, 236));
    c.fill_rect(RectF(0, r.b() + step - 1, sx, 1), col_alpha(th::olive, 0.55f));
    V2 cut[4] = { { sx, r.b() - 1 }, { sx + S(1), r.b() - 1 }, { sx + S(1) + step, r.b() + step }, { sx + step, r.b() + step } };
    c.fill_poly(cut, 4, col_alpha(th::olive, 0.55f));
    c.fill_rect(RectF(sx + S(1), r.b() - 1, r.w - sx, 1), col_alpha(th::olive, 0.22f));
    draw_emblem(c, S(14), S(9), S(28), 0.6f);
    Font* f = F(FACE_DISPLAY, 13, FW_BOLD);
    float x = S(52);
    x += draw_text(c, f, x, r.cy() - f->ascent + f->capHeight * 0.5f, "QUAKE 4", th::text, S(3));
    x += S(8);
    x += draw_text(c, f, x, r.cy() - f->ascent + f->capHeight * 0.5f, "REBORN", th::accent, S(3));
    Font* m = F(FACE_MONO, 12);
    draw_text(c, m, x + S(12), r.cy() - m->ascent + m->capHeight * 0.5f, "v" Q4R_VERSION_STR, th::textFaint);
    if (!app.titleStatus.empty()) {
        Font* sf = F(FACE_BOLD, 13);
        draw_text_in(c, sf, RectF(0, 0, (float)app.bw - S(110), r.h), app.titleStatus.c(), th::textDim, ALIGN_RIGHT, S(1));
    }
    RectF bmin(app.bw - S(92), 0, S(46), r.h), bclose(app.bw - S(46), 0, S(46), r.h);
    if (ui_icon_button(ui_id("win_min"), bmin, IC_MINIMIZE)) ShowWindow(app.hwnd, SW_MINIMIZE);
    if (ui_icon_button(ui_id("win_close"), bclose, IC_CLOSE)) PostMessageW(app.hwnd, WM_CLOSE, 0, 0);
}

static int issue_badge(u32* col) {
    int n = 0, worst = 0;
    for (int i = 0; i < app.issues.n; i++) if (app.issues[i].severity >= 1) { n++; worst = rt_max(worst, app.issues[i].severity); }
    *col = worst >= 2 ? th::bad : th::warn;
    return n;
}

static void draw_nav() {
    Canvas& c = app.canvas;
    RectF r(0, S(TITLE_H), S(NAV_W), app.bh - S(TITLE_H));
    c.fill_grad_h(r, rgba(4, 5, 2, 238), rgba(8, 10, 5, 212));
    c.fill_rect(RectF(r.r() - 1, r.y, 1, r.h), col_alpha(th::olive, 0.2f));
    struct Item { int page; const char* label; int icon; };
    static const Item items[] = {
        { P_HOME, "Play", IC_PLAY }, { P_OPTIMIZE, "Optimize", IC_OPTIMIZE }, { -1, 0, 0 },
        { P_DISPLAY, "Display", IC_DISPLAY }, { P_GRAPHICS, "Graphics", IC_GRAPHICS }, { P_AUDIO, "Audio", IC_AUDIO },
        { P_CONTROLS, "Controls", IC_CONTROLS }, { P_GAMEPLAY, "Gameplay", IC_GAMEPLAY }, { -1, 0, 0 },
        { P_MODS, "Mods", IC_MODS },
    };
    float y = r.y + S(18);
    float ih = S(46);
    Font* f = F(FACE_BOLD, 16);
    auto item = [&](const Item& it, float yy) {
        RectF ir(0, yy, r.w - 1, ih);
        u32 id = ui_id("nav", it.page);
        bool hov = ui.hover(ir);
        if (hov) { ui.hotNext = id; ui.cursor = 1; }
        if (hov && ui.in.pressed[0] && app.page != it.page) { app.page = it.page; app.pageT = 0; app.intel = 0; }
        bool sel = app.page == it.page;
        float ht = ui.approach(id, 0, hov ? 1.0f : 0.0f, 14);
        float st = ui.approach(id, 1, sel ? 1.0f : 0.0f, 12);
        // a bar that fades out to the right, cut at 45 degrees on the left, as in the game's menu
        RectF bar(S(8), ir.y + S(5), ir.w - S(8), ih - S(10));
        V2 cutq[4] = { { bar.x + bar.h * 0.5f, bar.y }, { bar.x + S(60), bar.y }, { bar.x + S(60), bar.b() }, { bar.x, bar.b() } };
        c.fill_poly(cutq, 4, rgba(0, 0, 0, 70));
        c.fill_grad_h(RectF(bar.x + S(60), bar.y, bar.w - S(60), bar.h), rgba(0, 0, 0, 70), rgba(0, 0, 0, 0));
        if (st > 0) {   // the game's focus bar
            c.fill_grad_h(bar, col_alpha(th::accent, 0.30f * st), col_alpha(th::accent, 0));
            c.fill_grad_h(RectF(bar.x, bar.y, bar.w, 1), col_alpha(th::accentHi, 0.6f * st), col_alpha(th::accentHi, 0));
            c.fill_grad_h(RectF(bar.x, bar.b() - 1, bar.w, 1), col_alpha(th::accent, 0.5f * st), col_alpha(th::accent, 0));
        }
        if (ht > 0 && !sel) c.fill_grad_h(bar, col_alpha(th::olive, 0.2f * ht), col_alpha(th::olive, 0));
        ui_marker(S(11), ir.cy() - S(3.5f), S(7), col_lerp(col_alpha(th::olive, 0.75f), th::accent, st));
        u32 col = sel ? th::text : col_lerp(th::textDim, th::text, ht);
        float isz = S(19);
        ui_icon(it.icon, RectF(S(26), ir.cy() - isz * 0.5f, isz, isz), sel ? th::accent : col);
        draw_text_in(c, f, RectF(S(60), ir.y, ir.w - S(60), ih), Str(it.label).upper().c(), col, ALIGN_LEFT, S(1.6f));
        if (it.page == P_OPTIMIZE) {
            u32 bc;
            int n = issue_badge(&bc);
            if (n) {
                Str t = str_from_int(n);
                float bwid = S(22);
                RectF br(ir.r() - S(20) - bwid, ir.cy() - S(10), bwid, S(20));
                c.fill_chamfer(br, S(4), bc, 0x5);
                draw_text_in(c, F(FACE_BOLD, 13), br, t.c(), rgba(20, 10, 4), ALIGN_CENTER);
            }
        }
    };
    for (int i = 0; i < COUNTOF(items); i++) {
        if (items[i].page < 0) {
            c.fill_grad_h(RectF(S(14), y + S(10), r.w - S(28), 1), col_alpha(th::olive, 0.3f), col_alpha(th::olive, 0));
            y += S(21);
            continue;
        }
        item(items[i], y);
        y += ih;
    }
    Item set = { P_SETTINGS, "Launcher", IC_SETTINGS };
    item(set, r.b() - ih - S(14));
}

static void draw_footer() {
    Canvas& c = app.canvas;
    RectF r(S(NAV_W), app.bh - S(FOOTER_H), app.bw - S(NAV_W), S(FOOTER_H));
    c.fill_grad_v(r, rgba(6, 7, 4, 170), rgba(3, 4, 2, 238));
    float step = S(6), sx = r.x + S(420);
    V2 lip[4] = { { r.x, r.y - step }, { sx, r.y - step }, { sx + step, r.y }, { r.x, r.y } };
    c.fill_poly(lip, 4, rgba(6, 7, 4, 170));
    c.fill_rect(RectF(r.x, r.y - step, sx - r.x, 1), col_alpha(th::olive, 0.5f));
    V2 cut[4] = { { sx, r.y - step }, { sx + S(1), r.y - step }, { sx + S(1) + step, r.y }, { sx + step, r.y } };
    c.fill_poly(cut, 4, col_alpha(th::olive, 0.5f));
    c.fill_rect(RectF(sx + step, r.y, r.r() - sx - step, 1), col_alpha(th::olive, 0.2f));
    float isz = S(18);
    bool running = q4_session_active(app.session);
    u32 sc = !app.inst.ok ? th::bad : (running ? th::info : th::good);
    ui_icon(IC_SHIELD, RectF(r.x + S(28), r.cy() - isz * 0.5f, isz, isz), sc);
    Font* f = F(FACE_BOLD, 15);
    Font* fd = F(FACE_BODY, 15);
    Str line1, line2;
    if (!app.inst.ok) { line1 = "QUAKE 4 NOT FOUND"; line2 = "Choose your game folder to continue"; }
    else if (running) {
        int sec = (int)(sys_time() - app.session.startTime);
        line1 = "QUAKE 4 IS RUNNING";
        line2 = Str::fmt("%d:%02d  -  your settings are applied and watched", sec / 60, sec % 60);
    } else {
        int cv = 0;
        for (int i = 0; i < app.profile.cfg.e.n; i++) if (app.profile.cfg.e[i].kind == CfgEntry::CVAR) cv++;
        Vec<KeyBind> b;
        app.profile.binds(b);
        line1 = "SETTINGS GUARD ACTIVE";
        line2 = Str::fmt("%d settings and %d key bindings protected%s", cv, b.n, app.guardHook ? " - also when started from GOG" : "");
    }
    draw_text(c, f, r.x + S(56), r.cy() - S(19), line1.c(), sc, S(1.4f));
    draw_text(c, fd, r.x + S(56), r.cy() + S(1), line2.c(), th::textDim);
    if (app.page != P_HOME) {
        RectF pb(r.r() - S(236), r.cy() - S(23), S(208), S(46));
        if (running) {
            ui_button(ui_id("footer_play"), pb, "Running", BTN_SECONDARY, false);
            ui_spinner(pb.x + S(26), pb.cy(), S(8), th::info);
        } else if (ui_button(ui_id("footer_play"), pb, "Play", BTN_PRIMARY, app.inst.ok)) {
            app_launch();
        }
    }
}

static void draw_toasts(float dt) {
    Canvas& c = app.canvas;
    float y = app.bh - S(FOOTER_H) - S(16);
    for (int i = app.toasts.n - 1; i >= 0; i--) {
        Toast& t = app.toasts[i];
        t.t += dt;
        float life = 4.5f;
        if (t.t > life) { app.toasts.remove(i); continue; }
        float a = t.t < 0.2f ? t.t / 0.2f : (t.t > life - 0.5f ? (life - t.t) / 0.5f : 1);
        ui.request_frames();
        Font* f = F(FACE_BODY, 15);
        float w = rt_min(text_width(f, t.text.c()) + S(56), app.bw - S(NAV_W) - S(60));
        float h = S(42);
        float slide = (1 - f_smooth(rt_min(1.0f, t.t / 0.25f))) * S(30);
        RectF r(app.bw - w - S(28) + slide, y - h, w, h);
        c.shadow_rect(r, 0, S(16), col_alpha(rgba(0, 0, 0), 0.5f * a));
        c.fill_chamfer(r, S(6), col_alpha(rgba(17, 20, 10, 246), a), 0x5);
        c.fill_rect(RectF(r.x, r.y + S(6), S(3), r.h - S(12)), col_alpha(t.col, a));
        c.stroke_chamfer(r, S(6), 1, col_alpha(t.col, 0.35f * a), 0x5);
        draw_text_in(c, f, RectF(r.x + S(18), r.y, r.w - S(28), r.h), text_ellipsize(f, t.text.c(), r.w - S(30)).c(), col_alpha(th::text, a));
        y -= h + S(10);
    }
}

// ============================================================ modals
static RectF modal_frame(float w, float h, const char* title, u32 accent) {
    Canvas& c = app.canvas;
    app.modalT = f_approach(app.modalT, 1, 14, ui.dt);
    if (app.modalT < 0.99f) ui.request_frames();
    c.darken(RectF(0, 0, (float)app.bw, (float)app.bh), 0.62f * app.modalT);
    float k = f_smooth(app.modalT);
    RectF r((app.bw - S(w)) * 0.5f, (app.bh - S(h)) * 0.5f + (1 - k) * S(24), S(w), S(h));
    c.shadow_rect(r, 0, S(40), rgba(0, 0, 0, 200));
    c.fill_chamfer_grad_v(r, S(14), rgba(25, 30, 15, 252), rgba(11, 13, 6, 252), 0x5);
    c.stroke_chamfer(r, S(14), 1, rgba(255, 255, 255, 30), 0x5);
    c.fill_rect(RectF(r.x + S(14), r.y, r.w * 0.42f, S(2)), accent);
    c.glow_rect(RectF(r.x + S(14), r.y, r.w * 0.42f, S(2)), S(12), col_alpha(accent, 0.5f));
    Font* tf = F(FACE_DISPLAY, 20, FW_BOLD);
    draw_text(c, tf, r.x + S(34), r.y + S(30), Str(title).upper().c(), th::text, S(2.5f));
    return r;
}

static float draw_paragraph(float x, float y, float w, const char* text, Font* f, u32 col, float lineH) {
    Vec<Str> lines;
    text_wrap(f, text, w, lines);
    for (int i = 0; i < lines.n; i++) { draw_text(app.canvas, f, x, y, lines[i].c(), col); y += lineH; }
    return y;
}

// What max out sets, as labelled rows in a card (welcome and hardware dialogs).
// Returns the card height in logical px for the given parts; draws it when
// draw is set.
static float max_card(float x, float y, float w, const MaxPlan& m, int parts, const char* title, bool draw) {
    int rows = ((parts & MAX_DISPLAY) ? 1 : 0) + ((parts & MAX_QUALITY) ? 2 : 0);
    bool note = (parts & MAX_QUALITY) != 0;
    float h = 52 + rows * 27.0f + (note ? 30 : 0) + 10;
    if (!draw) return h;
    Canvas& c = app.canvas;
    bool probing = app.gpuProbing && (parts & MAX_QUALITY);
    RectF card(x, y, w, S(h));
    c.fill_chamfer(card, S(8), col_alpha(th::accent, 0.06f), 0x5);
    c.stroke_chamfer(card, S(8), 1, col_alpha(th::accent, 0.42f), 0x5);
    c.fill_rect(RectF(card.x, card.y + S(10), S(3), card.h - S(20)), th::accent);
    ui_icon(IC_MAX, RectF(card.x + S(20), card.y + S(17), S(18), S(18)), th::accent);
    Font* hf = F(FACE_DISPLAY, 12, FW_BOLD);
    draw_text(c, hf, card.x + S(48), card.y + S(20), title, th::accent, S(2.5f));
    Font* sf = F(FACE_BOLD, 14);
    Str state;
    u32 sc = th::textDim;
    if (probing) state = "Checking your graphics card...";
    else if (!m.fixes.n) { state = "Already maxed out"; sc = th::good; }
    else state = Str::fmt("%d change%s", m.fixes.n, m.fixes.n == 1 ? "" : "s");
    float sw = text_width(sf, state.c());
    draw_text(c, sf, card.r() - S(20) - sw, card.y + S(18), state.c(), sc);
    if (!probing && !m.fixes.n) ui_icon(IC_CHECK, RectF(card.r() - S(20) - sw - S(24), card.y + S(18), S(16), S(16)), th::good);
    if (probing) ui_spinner(card.r() - S(20) - sw - S(16), card.y + S(26), S(6), th::textDim);
    static const char* const MODE[] = { "Fullscreen", "Borderless", "Windowed" };
    const char* dot = "  \xC2\xB7  ";
    Font* lab = F(FACE_BOLD, 13);
    Font* val = F(FACE_BODY, 17);
    float ry = card.y + S(54), vx = card.x + S(124), vw = card.r() - S(20) - vx;
    auto row = [&](const char* k, const Str& v, u32 col) {
        draw_text(c, lab, card.x + S(20), ry + S(3), k, th::textFaint, S(1.6f));
        draw_text(c, val, vx, ry, text_ellipsize(val, v.c(), vw).c(), col);
        ry += S(27);
    };
    if (parts & MAX_DISPLAY) {
        const DisplaySel& d = m.display;
        Str v = Str::fmt("%s%s%d \xC3\x97 %d", MODE[rt_clamp(d.mode, 0, 2)], dot, d.w, d.h);
        if (m.hz > 0) v += Str::fmt("%s%d Hz", dot, m.hz);
        row("DISPLAY", v, th::text);
    }
    if (parts & MAX_QUALITY) {
        if (probing) {
            row("IMAGE", Str("..."), th::textFaint);
            row("DETAIL", Str("..."), th::textFaint);
        } else {
            Str img = m.msaa ? Str::fmt("%dx anti-aliasing", m.msaa)
                             : Str(app.sys.gpuKnown ? "No anti-aliasing (none offered)" : "Anti-aliasing as it is");
            img += Str::fmt("%s%dx filtering%sV-sync", dot, m.aniso, dot);
            row("IMAGE", img, th::text);
            row("DETAIL", Str::fmt("%s textures%severy light and effect", Q4_TEXTURE_LEVELS[m.textures].label, dot), th::text);
        }
        draw_text(c, F(FACE_BODY, 14), card.x + S(20), ry + S(6),
                  "Field of view, brightness, sound, mouse and keys stay as they are.", th::textFaint);
    }
    return h;
}

static void modal_welcome() {
    const float MW = 700;
    Font* f = F(FACE_BODY, 17);
    float w = S(MW - 68);
    Str intro = Str::fmt("Quake 4 Reborn found your game and imported %d settings and %d key bindings. From now on they are "
                         "locked in: re-applied before every launch, and anything the game changes is shown to you after you play.",
                         app.welcomeCvars, app.welcomeBinds);
    Vec<Str> lines;
    text_wrap(f, intro.c(), w, lines);
    float introH = lines.n * 24.0f;
    float cardH = max_card(0, 0, 0, app.maxPlan, MAX_ALL, "", false);
    RectF r = modal_frame(MW, 78 + introH + 18 + cardH + 30 + 46 + 34, "Welcome, Marine", th::accent);
    float x = r.x + S(34);
    float y = draw_paragraph(x, r.y + S(78), w, intro.c(), f, th::textDim, S(24));
    max_card(x, y + S(18), w, app.maxPlan, MAX_ALL, "MAX OUT FOR THIS PC", true);
    bool probing = app.gpuProbing;
    bool maxed = !probing && !app.maxPlan.fixes.n;
    RectF b1(r.r() - S(34) - S(230), r.b() - S(34) - S(46), S(230), S(46));
    RectF b2(b1.x - S(16) - S(210), b1.y, S(210), S(46));
    // problems and recommendations max out leaves alone are on the Optimize page
    int n = 0;
    for (int i = 0; i < app.issues.n; i++) if (app.issues[i].severity >= 1) n++;
    auto review = [&]() { if (n) { app.page = P_OPTIMIZE; app.pageT = 0; } };
    if (maxed) {
        Str l1 = n ? Str::fmt("Review %d fix%s", n, n == 1 ? "" : "es") : Str("Let's go");
        if (ui_button(ui_id("welcome_ok"), b1, l1.c(), BTN_PRIMARY)) { app.modal = MODAL_NONE; review(); }
        if (n && ui_button(ui_id("welcome_later"), b2, "Later", BTN_SECONDARY)) app.modal = MODAL_NONE;
        return;
    }
    if (ui_button(ui_id("welcome_max"), b1, probing ? "Checking..." : "Max out", BTN_PRIMARY, !probing, probing ? 0 : IC_MAX)) {
        app.modal = MODAL_NONE;
        app_max_out(MAX_ALL);
    }
    if (ui_button(ui_id("welcome_keep"), b2, "Keep my settings", BTN_SECONDARY)) { app.modal = MODAL_NONE; review(); }
}

static void modal_hardware() {
    const float MW = 700;
    int parts = app.hwGpu ? MAX_ALL : MAX_DISPLAY;
    MaxPlan plan;
    q4_max_plan(app.profile, app.borderless, app.sys, parts, plan);
    const char* title = app.hwGpu && app.hwDisplay ? "New hardware detected" : (app.hwGpu ? "New graphics card detected" : "New display detected");
    Str now = hw_display_label(hw_display_key()), was = hw_display_label(app.hwOldDisplay);
    Str text;
    if (app.hwGpu && app.hwDisplay)
        text = Str::fmt("This PC has a new graphics card, %s (it was %s), and the display is now %s (it was %s). "
                        "Your Quake 4 settings can go higher:", hw_gpu_key().c(), app.hwOldGpu.c(), now.c(), was.c());
    else if (app.hwGpu)
        text = Str::fmt("This PC has a new graphics card: %s (it was %s). Your Quake 4 settings can go higher on it:",
                        hw_gpu_key().c(), app.hwOldGpu.c());
    else {
        DisplaySel cur;
        q4_display_get(app.profile, app.borderless, cur);
        if (cur.w != app.sys.desktop.w || cur.h != app.sys.desktop.h)
            text = Str::fmt("Your display is now %s (it was %s), but Quake 4 is still set to %d \xC3\x97 %d. "
                            "Update it for this display:", now.c(), was.c(), cur.w, cur.h);
        else   // same size, other refresh rates
            text = Str::fmt("Your display is now %s (it was %s). Update Quake 4's display settings for it:", now.c(), was.c());
    }
    Font* f = F(FACE_BODY, 17);
    float w = S(MW - 68);
    Vec<Str> lines;
    text_wrap(f, text.c(), w, lines);
    float textH = lines.n * 24.0f;
    float cardH = max_card(0, 0, 0, plan, parts, "", false);
    RectF r = modal_frame(MW, 78 + textH + 18 + cardH + 30 + 46 + 34, title, th::info);
    float x = r.x + S(34);
    float y = draw_paragraph(x, r.y + S(78), w, text.c(), f, th::textDim, S(24));
    max_card(x, y + S(18), w, plan, parts, app.hwGpu ? "MAX OUT FOR THIS PC" : "UPDATE FOR THIS DISPLAY", true);
    RectF b1(r.r() - S(34) - S(250), r.b() - S(34) - S(46), S(250), S(46));
    RectF b2(b1.x - S(16) - S(160), b1.y, S(160), S(46));
    bool probing = app.gpuProbing && app.hwGpu;
    const char* ok = probing ? "Checking..." : (app.hwGpu ? "Max out" : "Update display");
    if (ui_button(ui_id("hw_ok"), b1, ok, BTN_PRIMARY, !probing && plan.fixes.n > 0, probing ? 0 : IC_MAX)) {
        app.modal = MODAL_NONE;
        app_max_out(parts);
    }
    if (ui_button(ui_id("hw_later"), b2, "Not now", BTN_SECONDARY)) app.modal = MODAL_NONE;
}

static void modal_notfound() {
    RectF r = modal_frame(600, 330, "Quake 4 not found", th::bad);
    Font* f = F(FACE_BODY, 17);
    float x = r.x + S(34), w = r.w - S(68);
    float y = draw_paragraph(x, r.y + S(80), w,
        "The launcher could not find a Quake 4 installation. Select the folder that contains Quake4.exe "
        "(for the GOG version this is usually C:\\GOG Games\\Quake 4).", f, th::textDim, S(24));
    (void)y;
    RectF b1(r.r() - S(34) - S(220), r.b() - S(34) - S(46), S(220), S(46));
    RectF b2(b1.x - S(16) - S(170), b1.y, S(170), S(46));
    if (ui_button(ui_id("nf_browse"), b1, "Browse...", BTN_PRIMARY)) app_select_folder();
    if (ui_button(ui_id("nf_retry"), b2, "Detect again", BTN_SECONDARY)) {
        q4_detect_all(app.found);
        if (app.found.n) { app_set_install(app.found[0], app.profile.empty()); app_toast("Quake 4 found", th::good); }
        else app_toast("Still not found", th::warn);
    }
}

// Why the launcher thinks a change should be undone, wrapped to at most two lines.
static int report_why(const Change& ch, Font* f, float w, Vec<Str>& lines) {
    lines.clear();
    if (ch.why.empty() || ch.isBind) return 0;
    text_wrap(f, ch.why.c(), w, lines);
    if (lines.n > 2) {
        Str last = lines[1] + " " + lines[2];
        lines.resize(2);
        lines[1] = text_ellipsize(f, last.c(), w);
    }
    return lines.n;
}

static float report_row_h(int whyLines) { return whyLines ? 58.0f + 17.0f * whyLines : 52.0f; }   // logical px

static void modal_report() {
    const float MW = 820, ROW_GAP = 6, LIST_MAX = 340;
    int n = app.changes.n;
    Font* why = F(FACE_BODY, 13);
    float whyW = S(MW - 68 - 10 - 14 - 232 - 24);
    Vec<Str> lines;
    float contentL = 0;   // logical
    for (int i = 0; i < n; i++) contentL += report_row_h(report_why(app.changes[i], why, whyW, lines)) + ROW_GAP;
    float listH = rt_clamp(contentL - ROW_GAP, 52.0f, LIST_MAX);
    RectF r = modal_frame(MW, 186 + listH + 64, "Session report", app.reportCrash ? th::warn : th::accent);
    Canvas& c = app.canvas;
    Font* f = F(FACE_BODY, 16);
    float x = r.x + S(34), w = r.w - S(68);
    Str intro = app.reportNote.empty() ? Str("") : app.reportNote + " ";
    intro += Str::fmt("Quake 4 changed %d of your setting%s. Keep the game's value or restore yours:", n, n == 1 ? "" : "s");
    float y = draw_paragraph(x, r.y + S(74), w, intro.c(), f, th::textDim, S(22));
    y += S(10);
    RectF list(x, y, w, S(listH));
    static float scroll = 0;
    float y0 = ui_scroll_begin(ui_id("report_scroll"), list, &scroll, S(contentL - ROW_GAP));
    Font* lab = F(FACE_BOLD, 16);
    Font* val = F(FACE_MONO, 14);
    float ry = y0;
    for (int i = 0; i < n; i++) {
        const Change& ch = app.changes[i];
        int nl = report_why(ch, why, whyW, lines);
        RectF row(list.x, ry, list.w - S(10), S(report_row_h(nl)));
        ry += row.h + S(ROW_GAP);
        if (row.b() < list.y || row.y > list.b()) continue;
        c.fill_chamfer(row, S(6), rgba(255, 255, 255, 7), 0x5);
        float tx = row.x + S(14), tw = row.w - S(14) - S(232) - S(24);
        draw_text(c, lab, tx, row.y + S(7), text_ellipsize(lab, ch.label.c(), tw).c(), th::text);
        const Setting* st = ch.isBind ? 0 : q4_setting(ch.id.c());
        Str mine = st ? setting_value_label(*st, ch.mine.c()) : ch.mine;
        Str game = st ? setting_value_label(*st, ch.game.c()) : ch.game;
        float vx = tx, vy = row.y + S(29), vw = (tw - S(26)) * 0.5f;
        vx += draw_text(c, val, vx, vy, text_ellipsize(val, mine.c(), vw).c(), th::good);
        ui_icon(IC_ARROW_RIGHT, RectF(vx + S(6), vy + S(1), S(14), S(14)), th::textFaint);
        vx += S(26);
        draw_text(c, val, vx, vy, text_ellipsize(val, game.c(), vw).c(), th::warn);
        for (int k = 0; k < nl; k++) draw_text(c, why, tx, row.y + S(52) + k * S(17), lines[k].c(), th::textFaint);
        static const char* const opts[] = { "Keep game", "Restore mine" };
        int sel = app.keep[i] ? 0 : 1;
        RectF seg(row.r() - S(232), row.y + f_floor((row.h - S(32)) * 0.5f), S(220), S(32));
        if (ui_segmented(ui_id("report_choice", i), seg, opts, 2, &sel)) app.keep[i] = sel == 0;
    }
    ui_scroll_end();
    RectF b1(r.r() - S(34) - S(200), r.b() - S(34) - S(46), S(200), S(46));
    RectF b2(b1.x - S(14) - S(160), b1.y, S(160), S(46));
    RectF b3(b2.x - S(14) - S(140), b1.y, S(140), S(46));
    if (ui_button(ui_id("rep_apply"), b1, "Apply choices", BTN_PRIMARY)) app_report_apply(0);
    if (ui_button(ui_id("rep_restore"), b2, "Restore all", BTN_SECONDARY)) app_report_apply(1);
    if (ui_button(ui_id("rep_keep"), b3, "Keep all", BTN_GHOST)) app_report_apply(2);
}

static void modal_confirm() {
    RectF r = modal_frame(560, 270, app.confirmTitle.c(), th::warn);
    Font* f = F(FACE_BODY, 17);
    draw_paragraph(r.x + S(34), r.y + S(80), r.w - S(68), app.confirmText.c(), f, th::textDim, S(24));
    RectF b1(r.r() - S(34) - S(200), r.b() - S(34) - S(46), S(200), S(46));
    RectF b2(b1.x - S(16) - S(140), b1.y, S(140), S(46));
    if (ui_button(ui_id("cf_ok"), b1, app.confirmOk.c(), BTN_PRIMARY)) { app.modal = MODAL_NONE; run_confirm_action(app.confirmAction); }
    if (ui_button(ui_id("cf_cancel"), b2, "Cancel", BTN_SECONDARY)) app.modal = MODAL_NONE;
}

// ============================================================ frame
// Non-drawing work: game session, GPU probe, autosave. Runs even while the
// window is minimized (the frame itself is not drawn then).
void app_update(float dt) {
    if (app.session.process && !app.session.running) {
        DWORD code = (DWORD)app.session.exitCode;
        double dur = sys_time() - app.session.startTime;
        q4_session_close(app.session);
        on_session_end(code, dur);
    }
    if (app.gpuProbing) {
        GpuInfo gi;
        if (gpu_probe_poll(q4r_paths().gpu.c(), gi)) {
            app.gpuProbing = false;
            app.sys.gpu = gi;
            app.sys.gpuKnown = gi.ok;
            app.issuesDirty = true;
            log_write("GPU: %s / %s, GL %s, aniso %d, msaa %d (window %d), vram %d MB", gi.vendor.c(), gi.renderer.c(), gi.version.c(),
                      gi.maxAniso, gi.maxSamples, gi.windowMsaa, gi.vramMB);
        } else if (sys_time() - app.gpuProbeStart > 20) {
            app.gpuProbing = false;
            log_write("GPU probe timed out");
        }
    }
    if (app.profileDirty) {
        app.saveTimer -= dt;
        if (app.saveTimer <= 0) app_save_now();
    }
    if (app.issuesDirty) app_refresh_issues();
    packs_update();
    app_remaster_update();
    // new display or graphics card: decided once the GPU is known, shown when no other dialog is
    if (app.hwCheckDue && !app.gpuProbing && app.inst.ok && !app.profile.empty()) {
        app.hwCheckDue = false;
        hw_check();
    }
    if (app.hwPending && app.modal == MODAL_NONE && !q4_session_active(app.session)) {
        app.hwPending = false;
        hw_remember();   // offered once, whatever the answer
        app.modal = MODAL_HARDWARE;
        app.modalT = 0;
        ui.request_frames();
    }
}

void app_frame(float dt) {
    ui.s = app.s;
    ui.begin_frame(&app.canvas, dt);
    ui.modal = app.modal != MODAL_NONE;

    // ---- draw
    { PROF("background"); update_background(dt); draw_background(); }
    if (app.animations && !q4_session_active(app.session)) { PROF("particles"); draw_particles(dt); }
    RectF stage(S(NAV_W), S(TITLE_H), app.bw - S(NAV_W), app.bh - S(TITLE_H) - S(FOOTER_H));
    { PROF("grid"); ui_grid(stage, S(32), col_alpha(th::olive, 0.09f)); }
    { PROF("nav"); draw_nav(); }   // first, so the title bar's stepped edge shows over its top
    app.titleStatus.clear();
    { PROF("titlebar"); draw_titlebar(); }

    app.pageT = f_approach(app.pageT, 1, 12, dt);
    if (app.pageT < 0.99f) ui.request_frames();
    float slide = (1 - f_smooth(app.pageT)) * S(18);
    RectF content(S(NAV_W) + S(40) + slide, S(TITLE_H) + S(30), app.bw - S(NAV_W) - S(80), app.bh - S(TITLE_H) - S(FOOTER_H) - S(46));
    {
    PROF("page");
    switch (app.page) {
    case P_HOME: page_home(content); break;
    case P_OPTIMIZE: page_optimize(content); break;
    case P_DISPLAY: page_display(content); break;
    case P_GRAPHICS: case P_AUDIO: case P_GAMEPLAY: page_settings_generic(content, app.page); break;
    case P_CONTROLS: page_controls(content); break;
    case P_MODS: page_mods(content); break;
    case P_SETTINGS: page_launcher(content); break;
    }
    }
    ui_brackets(RectF(stage.x + S(14), stage.y + S(14), stage.w - S(28), stage.h - S(24)), S(16), col_alpha(th::olive, 0.4f));
    { PROF("footer"); draw_footer(); }

    // ---- dialogs
    ui.layer = 1;
    if (app.modal) {
        PROF("modal");
        switch (app.modal) {
        case MODAL_WELCOME: modal_welcome(); break;
        case MODAL_NOTFOUND: modal_notfound(); break;
        case MODAL_REPORT: modal_report(); break;
        case MODAL_CONFIRM: modal_confirm(); break;
        case MODAL_HARDWARE: modal_hardware(); break;
        }
    }
    ui.layer = 0;
    { PROF("toasts"); draw_toasts(dt); }
    { PROF("end_frame"); ui.end_frame(); }
}

// ============================================================ init / shutdown
void app_init_state() {
    const DataPaths& P = q4r_paths();
    app.ini.load(P.ini.c());
    load_options();
    app_remaster_init();
    if (app.docs) {   // README pictures: nothing is read from this PC or the game
        docs_setup();
        app_refresh_issues();
        app.artIndex = 0;
        return;
    }
    sys_desktop_mode(app.sys.desktop);
    sys_display_modes(app.sys.modes);

    Str dir = app.ini.get("game", "dir", "");
    Q4Install in;
    bool ok = !dir.empty() && q4_validate(dir.c(), in, app.ini.get("game", "source", "Manual"));
    q4_detect_all(app.found);
    if (!ok && app.found.n) { in = app.found[0]; ok = true; }
    bool hadProfile = app.profile.load(P.profile.c()) && !app.profile.empty();
    if (ok) app_set_install(in, !hadProfile);
    else {
        app.modal = MODAL_NOTFOUND;
        log_write("No Quake 4 installation found");
        art_start();   // the backdrop, until the game is found
    }

    // GPU: cached probe result if the adapter is unchanged (and the probe is
    // current), else probe in a child process
    Ini g;
    Str adapter = gpu_adapter_name();
    if (g.load(P.gpu.c()) && g.get_int("gpu", "ok", 0) && g.get_int("gpu", "probe", 1) >= GPU_PROBE_VERSION &&
        Str(g.get("gpu", "adapter", "")) == adapter) {
        GpuInfo& gi = app.sys.gpu;
        gi.ok = true;
        gi.adapter = adapter;
        gi.vendor = g.get("gpu", "vendor", "");
        gi.renderer = g.get("gpu", "renderer", "");
        gi.version = g.get("gpu", "version", "");
        gi.maxAniso = g.get_int("gpu", "aniso", 0);
        gi.maxSamples = g.get_int("gpu", "samples", 0);
        gi.windowMsaa = g.get_int("gpu", "msaa", -1);
        gi.vramMB = g.get_int("gpu", "vram", 0);
        app.sys.gpuKnown = true;
    } else if (!app.headless) {
        gpu_probe_start(P.gpu.c());
        app.gpuProbing = true;
        app.gpuProbeStart = sys_time();
    }
    if (!app.sys.gpuKnown && app.sys.gpu.adapter.empty()) app.sys.gpu.adapter = adapter;   // known before the probe ends
    app.hwCheckDue = !app.headless;
    if (ok && hadProfile && detect_changes()) {
        app.reportNote = "Quake 4 was played without the launcher watching.";
        app.reportCrash = false;
        handle_changes(false);
    }
    app_refresh_issues();
    app.artIndex = (int)(GetTickCount() / 1000) % COUNTOF(ART_NAMES);
}

void app_start_art_sync() {   // headless: load art on this thread
    if (app.artReady) return;
    g_artInst = app.inst;
    art_thread(0);
}

void app_shutdown() {
    app_remaster_shutdown();
    if (app.profileDirty) app_save_now();
    app_save_options();
    app.running = false;
    if (app.bgJobEvent) SetEvent(app.bgJobEvent);
    if (q4_session_active(app.session)) log_write("Launcher closed while Quake 4 is running; changes will be checked at next start.");
    log_write("Quake 4 Reborn closed");
}

void app_resize(int w, int h) {
    (void)w; (void)h;
}

void app_set_dpi(UINT dpi) {
    if (dpi < 72) dpi = 96;
    if (dpi == app.dpi && app.s > 0) return;
    app.dpi = dpi;
    app.s = dpi / 96.0f;
    ui.s = app.s;
    fonts_reset();
}

void app_demo_report() {
    if (app.docs) {   // the profile holds "mine" below, as it would after a real session
        app.profile.set("r_multiSamples", "8");
        app.profile.set("image_downSize", "0");
        app_refresh_issues();
    }
    app.changes.clear();
    Change a; a.id = "r_multiSamples"; a.label = "Anti-Aliasing (MSAA)"; a.mine = "8"; a.game = "0"; a.restore = true;
    a.why = "The in-game Video Quality option resets resolution and anti-aliasing.";
    app.changes.push(a);
    Change b; b.id = "image_downSize"; b.label = "Downsize Textures"; b.mine = "0"; b.game = "1"; b.restore = true;
    b.why = "Quake 4 misreads the memory of modern graphics cards and shrinks textures.";
    app.changes.push(b);
    Change c2; c2.id = "sensitivity"; c2.label = "Mouse Sensitivity"; c2.mine = "5"; c2.game = "6.5"; c2.restore = false;
    app.changes.push(c2);
    Change d; d.id = "MOUSE2"; d.isBind = true; d.label = "Key Mouse 2"; d.mine = "Zoom / Weapon Special"; d.game = "Jump"; d.gameRaw = "_moveup";
    app.changes.push(d);
    app.reportNote = "Played for 47 minutes.";
    app.keep.clear();
    for (int i = 0; i < app.changes.n; i++) app.keep.push(!app.changes[i].restore);
    app.modal = MODAL_REPORT;
    app.modalT = 1;
}
