// app.cpp - launcher state, persistence, launch/session flow, background art,
// window chrome, dialogs and toasts.
#include "app/app.h"
#include "app/tools.h"
#include "app/hub.h"
#include "core/prof.h"
#include "core/fs.h"
#include "core/log.h"
#include "core/pk4.h"
#include "game/q4badge.h"
#include "resource.h"

static float S(float v) { return v * app.s; }
static Font* F(int face, float sz, int weight = 0) { return font_get(face, f_iround(sz * app.s), weight); }

static const float TITLE_H = 44, FOOTER_H = 68;
static float nav_width() { return f_floor(S(app.bw < S(1134) ? 172.0f : 210.0f) + 0.5f); }

// ============================================================ options
// Screenshot and test runs (headless) never write anything: not the game
// folder, not the profile, not launcher.ini.
bool app_writes_allowed() { return !app.headless; }

static bool save_profile() {
    app.profileSaveFailed = app_writes_allowed() && !app.profile.save(q4r_paths().profile.c());
    app.profileDirty = app.profileSaveFailed;
    if (app.profileSaveFailed) app_toast("Could not save profile.cfg. Check disk space and folder permissions.", th::bad);
    return !app.profileSaveFailed;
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
    oq_read(i,app.oq);
}

static bool store_options(Ini& i, const OqSettings& engine) {
    i.set_int("launcher", "policy", app.policy);
    i.set_int("launcher", "afterLaunch", app.afterLaunch);
    i.set_bool("launcher", "guardHook", app.guardHook);
    i.set_bool("launcher", "dpiFix", app.dpiFix);
    i.set_bool("launcher", "badge", app.badge);
    i.set_bool("launcher", "animations", app.animations);
    i.set_bool("launcher", "showAdvanced", app.showAdvanced);
    i.set_bool("display", "borderless", app.borderless);
    i.set("launcher", "extraArgs", app.extraArgs.c());
    oq_write(i,engine);
    i.set("remaster", "preset", rm_preset(app.rmPreset).key);
    i.set_int("remaster", "scale", app.rmScale);
    i.set_int("remaster", "style", app.rmStyle);
    i.set_bool("remaster", "ai", app.rmAI);
    rm_write_exclusions(i, app.rmExcluded);
    if (app.inst.ok) {
        i.set("game", "dir", app.inst.dir.c());
        i.set("game", "source", app.inst.source.c());
    }
    return !app_writes_allowed() || i.save(q4r_paths().ini.c());
}

// A failed Apply must keep the draft out of both Play and later autosaves.
bool app_apply_engine(const OqSettings& draft) {
    Ini pending = app.ini;
    if (!store_options(pending,draft)) return false;
    app.ini = mv(pending);
    app.oq = draft;
    app.optionsSaveFailed = app.oqNeedsSetup = false;
    return true;
}

bool app_save_options() {
    bool failed = !store_options(app.ini,app.oq);
    if (failed && !app.optionsSaveFailed && app.modal != MODAL_FIND)
        app_toast("Could not save launcher.ini. Check the launcher data folder.", th::bad);
    app.optionsSaveFailed = failed;
    return !failed;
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
    app.applyFailed = !r.ok;
    if (!r.backupPath.empty()) app.backupsLoaded = false;
    if (!r.ok) {
        log_write("Apply failed: %s", r.error.c());
        if (!quiet) app_toast(r.error.c(), th::bad);
    } else {
        app.applyAfterPlay = false;
        app.savedUntil = ui.time + 1.6f;
    }
    return r.ok;
}

void app_mark_dirty(const char* description, u32 edit) {
    history_record(description, edit);
    app.profileDirty = true;
    app.profileSaveFailed = false;
    app.saveTimer = 0.6f;
    app.issuesDirty = true;
}

bool app_save_now() {
    if (!save_profile()) return false;
    if (app.optionsSaveFailed && !app_save_options()) return false;
    if (!app.inst.ok) return true;
    // Never replace the snapshot while the game or its session report owns it.
    if (!app.session.process && app_writes_allowed() && q4_game_running()) app.externalPlay = true;
    if (app.modal == MODAL_REPORT || app.session.process || app.externalPlay) {
        app.applyAfterPlay = true;
        return true;
    }
    return apply_profile(false);
}

bool app_set_guard(bool enabled) {
    if (app_writes_allowed() && (q4_session_active(app.session) || q4_game_running())) {
        app_toast("Close Quake 4 before changing Settings Guard.", th::warn);
        return false;
    }
    if (!enabled && app_writes_allowed() && app.inst.ok && !q4_remove_hook(app.inst)) {
        app_toast("Cannot remove the guard. Check autoexec.cfg and q4reborn.cfg.", th::bad);
        return false;
    }
    app.guardHook = enabled;
    if (!app_save_options() || (enabled && !app_save_now())) return false;
    app_toast(enabled ? "Guard installed in Quake 4" : "Guard removed from Quake 4", th::good);
    return true;
}

static void save_shortcut() {
    if (!app_save_now()) return;
    app_toast(app.applyAfterPlay ? "Profile saved. Game settings will apply after play." : "Settings saved", th::good);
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
    app_mark_dirty("Max out");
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
static bool apply_choices() {
    return apply_profile(false, app.changesGame.empty() ? 0 : app.changesGame.c());
}

// Retrying a failed Keep as Restore must use the original profile, including
// absent cvars and key bindings that cannot be inferred from display labels.
static bool save_choices() {
    Profile original = app.profile;
    q4_adopt(app.profile, app.changes, app.keep);
    if (!save_profile()) {
        app.profile = mv(original);
        return false;
    }
    if (!apply_choices()) {
        app.profile = mv(original);
        save_profile();
        return false;
    }
    history_reset();
    app.issuesDirty = true;
    return true;
}

static void handle_changes(bool afterSession) {
    // The in-game profile can change under an open preview.
    if (tool_modal()) close_tool();
    ui.capturing = ui.active = ui.focus = ui.popupId = 0;
    app.keep.clear();
    for (int i = 0; i < app.changes.n; i++) app.keep.push(!app.changes[i].restore);
    if (app.policy == POLICY_ASK) {
        app.modal = MODAL_REPORT;
        app.modalT = 0;
        return;
    }
    if (app.policy == POLICY_KEEP) {
        for (int i = 0; i < app.keep.n; i++) app.keep[i] = true;
        if (!save_choices()) {
            app.modal = MODAL_REPORT;
            app.modalT = 0;
            return;
        }
        app_toast(Str::fmt("Kept %d setting%s changed in game", app.changes.n, app.changes.n == 1 ? "" : "s").c(), th::good);
    } else {
        if (!apply_choices()) {
            app.modal = MODAL_REPORT;
            app.modalT = 0;
            return;
        }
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
    if (!save_choices()) return;
    app.modal = MODAL_NONE;
    int restored = app.changes.n - kept;
    if (kept && restored) app_toast(Str::fmt("Kept %d, restored %d", kept, restored).c(), th::good);
    else if (kept) app_toast(Str::fmt("Kept %d change%s from the game", kept, kept == 1 ? "" : "s").c(), th::good);
    else app_toast(Str::fmt("Restored %d setting%s", restored, restored == 1 ? "" : "s").c(), th::good);
}

static void on_session_end(DWORD code, double dur) {
    log_write("%s exited with code %u after %d s", app.session.openQ4 ? "openQ4" : "Quake 4", (unsigned)code, (int)dur);
    if (app.minimized || IsIconic(app.hwnd)) ShowWindow(app.hwnd, SW_RESTORE);
    SetForegroundWindow(app.hwnd);
    if (app.session.openQ4) {
        // openQ4 owns a separate configuration. Never reconcile a retail
        // snapshot, import settings or generate a retail session report.
        if (app.session.oqPacks && !q4_game_running(0,OQ_CLIENT) && !oq_unmount(q4r_paths().dir.c()))
            log_write("Some openQ4 visual pack links could not be released.");
        app.session.oqPacks = false;
        app.session.openQ4 = false;
        // Only a retail edit made during play can queue this save.
        if (app.applyAfterPlay) app_save_now();
        if (code) app_toast(Str::fmt("openQ4 exited with code 0x%08X. Check Engine setup.",(unsigned)code).c(),th::warn);
        else app_toast(Str::fmt("Played openQ4 for %s.",fmt_duration(dur).c()).c(),th::good);
        return;
    }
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
    else {
        if (app.applyAfterPlay && !apply_profile(false, app.sessionGame.c())) return;
        app_toast((app.reportNote + " No settings were changed.").c(), app.reportCrash ? th::warn : th::good);
    }
}

// ============================================================ install
bool app_import_from_game() {
    Q4Cfg game, ae;
    Str config, autoexec;
    if (!q4_read_config(app.inst, "Quake4Config.cfg", 0, config) ||
        !q4_read_config(app.inst, "autoexec.cfg", 0, autoexec)) {
        app_toast("Cannot read the game config. Close Quake 4 and check file permissions.", th::bad);
        return false;
    }
    history_reset();
    game.parse(config.c());
    ae.parse(autoexec.c());
    q4_import(app.profile, game, &ae);
    if (!app.profile.has_binds() && app.defaultBinds.n && !game.has_unbindall()) app.profile.set_binds(app.defaultBinds);
    bool saved = save_profile();
    int cv = 0;
    for (int i = 0; i < app.profile.cfg.e.n; i++) if (app.profile.cfg.e[i].kind == CfgEntry::CVAR) cv++;
    Vec<KeyBind> b;
    app.profile.binds(b);
    app.welcomeCvars = cv;
    app.welcomeBinds = b.n;
    log_write("Imported %d settings and %d binds from %s", cv, b.n, !config.empty() ? "the game config" : "defaults");
    app.issuesDirty = true;
    return saved;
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

bool app_set_install(const Q4Install& in, bool import) {
    bool switching = app.inst.ok && !path_ieq(app.inst.dir.c(), in.dir.c());
    if (switching && (hub_busy() || hub::h.building)) {
        app_toast("Finish the Play Hub task before switching installations.",th::warn);
        return false;
    }
    if (switching) hub::h.offer=library::Bundle();
    if (switching && (app.session.process || app.externalPlay)) {
        app_toast("Close Quake 4 before changing the game folder.", th::warn);
        return false;
    }
    if (switching && app.profileDirty && !app_save_now()) return false;
    history_reset();
    app.inst = in;
    app.oqNeedsSetup = app.oq.active && !app.headless &&
        (oq_unsupported() || !oq_inspect(app.oq.dir.c()).ok() || !oq_game_data(in).empty());
    log_write("Using Quake 4 at %s (%s %s)", in.dir.c(), in.source.c(), in.version.c());
    load_default_binds();
    if (import) {
        if (!app_import_from_game() && !app.profileSaveFailed) {
            app.inst = Q4Install();
            app.modal = MODAL_NOTFOUND;
            return false;
        }
        app.modal = MODAL_WELCOME;
        app.modalT = 0;
    } else if (app.modal == MODAL_NOTFOUND) {
        app.modal = MODAL_NONE;
    }
    app_save_options();
    app.issuesDirty = true;
    app.backupsLoaded = false;
    art_start();
    return true;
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
    if (app_set_install(in, first)) app_toast("Quake 4 folder set", th::good);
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
    // A session can start between two frames. Never reuse a cached "idle"
    // result while we own a game handle, even during exit processing.
    if (app.session.process || app.externalPlay) return true;
    double now = sys_time();
    if (fresh || now - app.gameRunningAt > 3.0) {
        app.gameRunningAt = now;
        app.gameRunning = q4_game_running() || q4_game_running(0,OQ_CLIENT);
    }
    return app.gameRunning;
}

const char* app_packs_blocked(bool fresh) {
    if (app.docs) return 0;
    if (!app_writes_allowed()) return "Packs can't be changed in a test run.";
    if (game_running_cached(fresh)) return "Close Quake 4 or openQ4 before changing packs.";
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
    while (!app.modal && !app.copy.thread && !app.packAsk && app.packQueue.n) {
        Str src = app.packQueue[0];
        app.packQueue.remove(0);
        if (const char* why = app_packs_blocked(true)) { pack_notice(why, th::warn); app.packQueue.clear(); return; }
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
    if (files.n == 1 && hub_offer(files[0])) return;
    if (const char* why = app_packs_blocked(true)) { pack_notice(why, th::warn); return; }
    app.packNotice.clear();
    for (int i = 0; i < files.n; i++) app.packQueue.push(files[i]);
    pack_next();
}

static void packs_update() {
    PackCopy& j = app.copy;
    if (j.thread && j.done) {
        // An external game may have started during the copy. Keep the
        // completed file staged until the shared library is free.
        if (j.ok && (app_packs_blocked() || app_packs_blocked(true))) return;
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
    else if (app.packQueue.n && !app.modal) pack_next();
}

void app_pack_toggle(int idx) {
    if (idx < 0 || idx >= app.packs.packs.n) return;
    PackInfo& p = app.packs.packs[idx];
    if (app.docs) { p.enabled = !p.enabled; return; }
    if (const char* why = app_packs_blocked(true)) { pack_notice(why, th::warn); return; }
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
    if (const char* why = app_packs_blocked(true)) { pack_notice(why, th::warn); return; }
    Str err;
    if (!pack_move(app.packs, idx, delta, err) && !err.empty()) pack_notice(err.c(), th::bad);
}

void app_pack_remove(int idx) {
    if (idx < 0 || idx >= app.packs.packs.n) return;
    if (const char* why = app_packs_blocked(true)) { pack_notice(why, th::warn); return; }
    const PackInfo& p = app.packs.packs[idx];
    app.confirmArg = p.path;
    bool bin = app.docs || fs_fixed_drive(p.path.c());
    app_open_confirm("Remove pack",
        Str::fmt("Remove \"%s\" (%s) from the library? %s", p.name.c(), pack_size_text(p.size).c(),
                 bin ? "It goes to the Recycle Bin." : "This drive has no Recycle Bin, so the file is deleted for good.").c(),
        "Remove", CONFIRM_REMOVE_PACK);
}

static void run_confirm_action(int a) {
    if ((a == CONFIRM_REIMPORT || a == CONFIRM_RESTORE_BACKUP) && app_writes_allowed() && game_running_cached(true)) {
        app_toast("Close Quake 4 before replacing your configuration.", th::warn);
        return;
    }
    switch (a) {
    case CONFIRM_REIMPORT:
        if (app_import_from_game() && app_save_now()) app_toast("Settings re-imported from Quake 4", th::good);
        break;
    case CONFIRM_RESET_BINDS:
        if (app.defaultBinds.n) {
            app.profile.set_binds(app.defaultBinds);
            app_mark_dirty("Reset bindings");
            app_toast("Key bindings reset to the Quake 4 defaults", th::good);
        }
        break;
    case CONFIRM_REMOVE_HOOK:
        app_set_guard(false);
        break;
    case CONFIRM_RESTORE_BACKUP:
        if (app_writes_allowed() && q4_restore_backup(app.inst, app.confirmArg.c())) {
            // the restored file becomes the profile, so it is not overwritten again
            if (app_import_from_game() && app_save_now()) app_toast("Backup restored and imported", th::good);
        } else app_toast("Could not restore the backup", th::bad);
        app.backupsLoaded = false;
        break;
    case CONFIRM_REPLACE_PACK:
        app.packAsk = false;
        // Quake 4 may have been started (from GOG, say) while the question was open
        if (const char* why = app_packs_blocked(true)) { pack_notice(why, th::warn); app.packQueue.clear(); break; }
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
        if (const char* why = app_packs_blocked(true)) { pack_notice(why, th::warn); break; }
        Str err;
        if (pack_remove(app.packs, idx, app.hwnd, err)) app_toast(Str::fmt("Removed \"%s\"", name.c()).c(), th::good);
        else pack_notice(err.c(), th::bad);
        app.intelPack = -1;
        break;
    }
    case CONFIRM_RESET_ALL: {
        bool managedBinds = app.profile.has_binds();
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
        if (managedBinds) app.profile.set_binds(keepBinds);
        app_mark_dirty("Reset everything");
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

void app_launch(const char* game, const char* save) {
    if (hub_busy() && !(hub::work.thread && hub::work.job == hub::CHECK)) { app_toast("Finish the active Play Hub task first.", th::warn); return; }
    // Headless runs (screenshots, recordings, the --docs pictures) never start
    // the game: their clicks are scripted, and the install may be the real one.
    if (!app_writes_allowed()) { app_toast("Quake 4 isn't started in a test run.", th::warn); return; }
    if (!app.inst.ok) { app.modal = MODAL_NOTFOUND; return; }
    if (app.session.process || q4_game_running() || q4_game_running(0,OQ_CLIENT)) { app_toast("A game session is already running", th::warn); return; }
    if (app.externalPlay) { app_toast("Finishing the previous session. Try again in a moment.", th::info); return; }
    if (app.copy.thread) { app_toast("Wait for the current pack to finish copying.",th::warn); return; }
    if (app.oq.active) {
        if (game && *game) {
            app_toast("Choose retail Quake 4 in Engine setup to start a mod folder.",th::warn);
            return;
        }
        if (app.optionsSaveFailed && !app_save_options()) return;
        Str err;
        if (!oq_launch(app.oq,app.inst,q4r_paths().dir.c(),app.session,err,hub_args(save))) {
            app.oqNeedsSetup = true;
            open_tool(MODAL_ENGINE);
            app_toast(err.c(),th::bad);
            return;
        }
        app.sessionStart = app.session.startTime;
        app.sessionGame.clear();
        app.oqNeedsSetup = false;
        app.sessionTitle = "openQ4";
        hub_started(true, "");
        app_toast("openQ4 launched with its own profile.",th::good);
        if (app.afterLaunch == AFTER_MINIMIZE) ShowWindow(app.hwnd, SW_MINIMIZE);
        else if (app.afterLaunch == AFTER_CLOSE) PostMessageW(app.hwnd, WM_CLOSE, 0, 0);
        return;
    }
    ModFolder mod;
    if (game && *game) {   // the folder may have changed since the Mods page was drawn
        if (!mod_folder_read(app.inst, game, mod)) { app_toast(Str::fmt("The mod folder \"%s\" is gone.", game).c(), th::warn); return; }
        if (!mod.problem.empty()) { app_toast(mod.problem.c(), th::bad); return; }
    }
    if (!save_profile() || (app.optionsSaveFailed && !app_save_options()) || !apply_profile(false, mod.folder.c())) return;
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
    o.extraArgs += hub_args(save);
    Str err;
    if (!q4_launch(app.inst, app.profile, o, app.session, err)) { app_toast(err.c(), th::bad); return; }
    q4_snapshot_force(forced);
    if (!packArgs.empty())
        log_write("packs: %d on%s%s", pack_enabled_count(app.packs), forced.n ? ", precompressed textures forced" : "", badge ? ", badge shown" : "");
    app.sessionStart = sys_time();
    app.sessionGame = mod.folder;
    app.sessionTitle = mod.title;
    hub_started(false,mod.folder);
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
    if (!app.artThread) art_thread(0);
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
            process_bg(app.art[idx], app.bgJobW, app.bgJobH, app.bgJobScale, app.bgJobOut.img);
            app.bgJobOut.w = app.bgJobW;
            app.bgJobOut.h = app.bgJobH;
            app.bgJobOut.index = idx;
        }
        InterlockedExchange(&app.bgJobBusy, 0);
    }
}

static void request_bg(int idx, int W, int H) {
    if (app.bgJobBusy) return;
    if (!app.headless && !app.bgJobThread) {
        app.bgJobEvent = CreateEventW(0, FALSE, FALSE, 0);
        DWORD tid;
        if (app.bgJobEvent) app.bgJobThread = CreateThread(0, 0, bg_job_thread, 0, 0, &tid);
        if (app.bgJobThread) SetThreadPriority(app.bgJobThread, THREAD_PRIORITY_BELOW_NORMAL);
        else if (app.bgJobEvent) { CloseHandle(app.bgJobEvent); app.bgJobEvent = 0; }
    }
    if (!app.bgJobThread) {   // screenshots, or no worker available
        process_bg(app.art[idx], W, H, app.s, app.bgJobOut.img);
        app.bgJobOut.w = W;
        app.bgJobOut.h = H;
        app.bgJobOut.index = idx;
        return;
    }
    app.bgJobScale = app.s;
    app.bgJobOut.index = -1;
    app.bgJobIndex = idx;
    app.bgJobW = W;
    app.bgJobH = H;
    InterlockedExchange(&app.bgJobBusy, 1);
    if (!SetEvent(app.bgJobEvent)) InterlockedExchange(&app.bgJobBusy, 0);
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
    if (app.animations && !app.bgStill) app.artTime += dt;
    if (!nextOk) app.fading = false;
    if (!app.fading && app.artTime > 26 && nextOk && app.animations) { app.fading = true; app.artFade = 0; }
    if (app.fading && app.animations) {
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

// The helmet stays above the status strip, even on a narrow window. Bake
// the gradients into the resized copy so an idle frame is just a blit.
static void draw_cover(const RectF& stage) {
    int w = f_iround(stage.w), h = f_iround(stage.h);
    if (w <= 0 || h <= 0) return;
    Image& cover = app.cover;
    const Image& art = app.marine;
    if (cover.w != w || cover.h != h) {
        img_scale_cover(art, cover, w, h, (float)art.w / art.h, 0.69f, 0.33f);
        Canvas c;
        c.bind(cover);
        c.fill_grad_h(RectF(0, 0, w * 0.62f, (float)h), rgba(3, 6, 4, 186), rgba(3, 6, 4, 0));
        c.fill_grad_v(RectF(0, h * 0.50f, (float)w, h * 0.50f), rgba(5, 8, 7, 0), rgba(5, 8, 7, 249));
    }
    app.canvas.blit_rect(cover, 0, 0, w, h, f_iround(stage.x), f_iround(stage.y));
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
        for (int y = c.cy0; y < c.cy1; y++) {
            u32* d = app.bits + y * app.bw;
            const u32* sn = app.bgNext.img.row(y + ny) + nx;
            for (int x = c.cx0; x < c.cx1; x++) {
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
            p.x = nav_width() + frand() * (W - nav_width());
            p.y = H - S(20) + frand() * S(40);
            p.vx = (frand() - 0.5f) * S(18);
            p.vy = -(S(14) + frand() * S(46));
            p.size = S(0.45f + frand() * 0.94f);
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
        // Pre-roll so that embers are scattered on the first frame.
        for (int k = 0; k < 600; k++) step_particles(1.0f / 60, k / 60.0f);
    }
    float tm = app.bgStill ? 0 : ui.time;
    if (!app.bgStill) step_particles(dt, tm);
    for (int i = 0; i < COUNTOF(app.particles); i++) {
        Particle& p = app.particles[i];
        float t = p.life / p.max;
        float a = (t < 0.15f ? t / 0.15f : (t > 0.7f ? (1 - t) / 0.3f : 1));
        a *= 0.65f + 0.35f * f_sin(tm * 7 + p.flick);
        if (a <= 0.01f) continue;
        a *= f_clamp01((app.bh - p.y - S(90)) / S(100));
        if (a <= 0.01f) continue;
        if (app.page == P_HOME && i % 6 == 0) {
            float glow = (0.045f + 0.018f * f_sin(tm * 2.4f + p.flick)) * a;
            c.fill_circle(p.x,p.y,p.size * 8,col_alpha(rgba(255,118,30),glow),true);
        }
        float dx = f_sin(p.flick) * p.size;
        for (int k = 4; k > 1; k--)
            c.fill_circle(p.x, p.y, p.size * k, col_alpha(rgba(255, 92, 8), 0.24f * a / k), true);
        c.line(p.x, p.y, p.x + dx, p.y - p.size * 2, p.size, col_alpha(rgba(255, 175, 62), a));
    }
}

// ============================================================ chrome
void app_go_to(int page) {
    if (page < 0 || page >= P_COUNT || app.page == page) return;
    app.findRow = 0;
    app.findAdvanced = app.findPending = false;
    app.page = page;
    app.pageT = 0;
    app.intel = 0;
    app.intelTitle.clear();
    app.intelText.clear();
    app.intelPack = -1;
    ui.popupId = ui.focus = ui.active = ui.capturing = 0;
    ui.request_frames();
}

static void navigation_keys() {
    if (ui.modal || ui.popupId || ui.focus || ui.capturing || ui.active) return;
    for (int i = 0; i < ui.in.keys.n; i++) {
        const KeyEvent& key = ui.in.keys[i];
        if (!key.down || (key.lp & (1 << 30))) continue;
        if (key.vk == VK_F3) { ui.in.keys[i].down = false; hub_open(); return; }
        if (key.vk == VK_F1) { ui.in.keys[i].down = false; open_tool(MODAL_SHORTCUTS); return; }
        if (key.ctrl && key.vk == 'S') { save_shortcut(); return; }
        if (key.ctrl && (key.vk == 'F' || key.vk == 'K')) { open_tool(MODAL_FIND); return; }
        if (key.ctrl && key.vk == 'E') { open_oq_settings(); return; }
        if (key.ctrl && key.vk == 'P') { open_tool(MODAL_PRESETS); return; }
        if (key.ctrl && (key.vk == 'Z' || key.vk == 'Y')) history_step(key.shift || key.vk == 'Y' ? 1 : -1);
        if (key.ctrl && key.vk == VK_TAB) app_go_to((app.page + (key.shift ? P_COUNT - 1 : 1)) % P_COUNT);
        if (key.ctrl && key.vk >= '1' && key.vk < '1' + P_COUNT) app_go_to(key.vk - '1');
        if (key.vk == VK_ESCAPE) app_go_to(P_HOME);
    }
}

static const int CAPTION_BUTTON = 44;

static bool save_problem() {
    return app.optionsSaveFailed || app.profileSaveFailed || app.applyFailed;
}

static RectF retry_rect() {
    return RectF(app.bw - S(CAPTION_BUTTON * 3 + 183), S(6), S(168), S(32));
}

static RectF help_rect() { return RectF(S(330), S(6), S(80), S(32)); }

bool app_title_hit(int x, int y) {
    if (!app.modal && help_rect().contains((float)x, (float)y)) return false;
    if (!app.modal && save_problem() && retry_rect().contains((float)x, (float)y)) return false;
    if (history_visible() && history_rect().contains((float)x, (float)y)) return false;
    return y >= 0 && y < S(TITLE_H) && x < app.bw - S(CAPTION_BUTTON * 3);
}

static void draw_titlebar() {
    Canvas& c = app.canvas;
    RectF r(0, 0, (float)app.bw, S(TITLE_H));
    c.fill_grad_v(r, rgba(28, 34, 31), rgba(13, 17, 16));
    c.fill_rect(RectF(0, 0, r.w, 1), th::line);
    c.fill_rect(RectF(0, r.b() - 1, r.w, 1), th::lineStrong);
    draw_emblem(c, S(14), S(6), S(32));
    Font* f = F(FACE_DISPLAY, 13, FW_BOLD);
    float x = S(55);
    float y = r.cy() - f->ascent + f->capHeight * 0.5f;
    x += draw_text(c, f, x, y, "QUAKE 4", th::text, S(2.5f)) + S(8);
    x += draw_text(c, f, x, y, "REBORN", th::accent, S(2.5f));
    draw_text_in(c, F(FACE_MONO, 13), RectF(x + S(15), 0, S(100), r.h), "v" Q4R_VERSION_STR, th::textFaint);
    if (!ui.modal && !app.modal) {
        RectF b = help_rect();
        bool hov = ui.hover(b) && !ui.popupId && !ui.capturing;
        u32 ink = hov ? th::accentHi : th::textFaint;
        RectF cap(b.x + S(6), b.cy() - S(9), S(26), S(18));
        c.stroke_chamfer(cap, S(3), 1, hov ? th::accent : th::lineStrong);
        draw_text_in(c, F(FACE_MONO, 12), cap, "F1", ink, ALIGN_CENTER);
        draw_text_in(c, F(FACE_BOLD, 13), b.inset(S(8), 0), "HELP", ink, ALIGN_RIGHT, S(0.7f));
        if (hov) {
            ui.cursor = 1;
            if (ui.in.pressed[0]) open_tool(MODAL_SHORTCUTS);
        }
    }
    draw_history();
    float w = S(CAPTION_BUTTON);
    RectF buttons = r.cut_right(3 * w);
    c.fill_rect(RectF(buttons.x, S(10), 1, r.h - S(20)), th::line);
    bool running = app.externalPlay || q4_session_active(app.session);
    bool missing = app.modal == MODAL_NOTFOUND || !app.inst.ok;
    bool retry = save_problem();
    bool recent = ui.time < app.savedUntil;
    if (recent) ui.request_frames();
    const char* state = retry ? "SAVE FAILED" : missing ? "GAME NOT FOUND" : running ? "IN GAME" :
                        app.oqNeedsSetup ? "CHECK OPENQ4" : app.profileDirty ? "SAVING" : app.applyAfterPlay ? "APPLY ON PLAY" :
                        recent ? "SETTINGS SAVED" : "READY TO PLAY";
    u32 col = retry ? th::bad : missing || app.oqNeedsSetup ? th::warn : running ? th::info : th::accent;
    Font* sf = F(FACE_BOLD, 13);
    float end = buttons.x - S(22);
    if (retry && !ui.modal && !app.modal) {
        if (ui_button(ui_id("retry_save"), retry_rect(), "Retry save", BTN_DANGER, !ui.capturing, IC_REFRESH))
            save_shortcut();
    } else {
        draw_text_in(c, sf, RectF(0, 0, end, r.h), state, retry ? th::bad : th::textDim, ALIGN_RIGHT, S(1.6f));
        RectF led(end - text_width(sf, state, S(1.6f)) - S(16), r.cy() - S(3), S(6), S(6));
        c.glow_rect(led, S(7), col_alpha(col, 0.36f));
        c.fill_circle(led.cx(), led.cy(), S(3.3f), col);
    }
    // Post window changes so WM_SIZE doesn't re-enter this frame mid-draw.
    bool zoomed = app.hwnd && IsZoomed(app.hwnd);
    if (ui_icon_button(ui_id("win_min"), buttons.cut_left(w), IC_MINIMIZE))
        PostMessageW(app.hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    if (ui_icon_button(ui_id("win_zoom"), buttons.cut_left(w), zoomed ? IC_RESTORE : IC_MAXIMIZE))
        PostMessageW(app.hwnd, WM_SYSCOMMAND, zoomed ? SC_RESTORE : SC_MAXIMIZE, 0);
    if (ui_icon_button(ui_id("win_close"), buttons, IC_CLOSE)) PostMessageW(app.hwnd, WM_CLOSE, 0, 0);
}

static int issue_badge(u32* col) {
    int n = 0, worst = 0;
    for (int i = 0; i < app.issues.n; i++) if (app.issues[i].severity >= 1) { n++; worst = rt_max(worst, app.issues[i].severity); }
    *col = worst >= 2 ? th::bad : th::warn;
    return n;
}

// A worn metal rail. The grain stays registered to the surface on resize.
static void nav_housing(const RectF& r) {
    static Image metal;
    int w = f_iround(r.w), h = f_iround(r.h);
    if (w <= 0 || h <= 0) return;
    if (metal.w != w || metal.h != h) {
        metal.alloc(w, h);
        u32 seed = 7327;
        for (int y = 0; y < h; y++) {
            seed = seed * 1664525 + 1013904223;
            int base = 12 + 11 * (h - y) / h + (seed >> 31);
            for (int x = 0; x < w; x++) {
                seed = seed * 1664525 + 1013904223;
                int v = base + (int)(seed >> 29) - 4 - x * 6 / w;
                metal.row(y)[x] = rgba(v, v + 4, v + 2);
            }
        }
    }
    Canvas& c = app.canvas;
    c.blit_rect(metal, 0, 0, w, h, 0, f_iround(r.y));
    c.fill_rect(RectF(r.r() - S(5), r.y, S(5), r.h), th::bg);
    c.fill_rect(RectF(r.r() - S(5), r.y, 1, r.h), th::line);
    c.fill_rect(RectF(r.r() - 1, r.y, 1, r.h), th::lineStrong);
    for (int i = 0; i < 2; i++) {
        float y = i ? r.b() - S(32) : r.y + S(14);
        c.fill_rect(RectF(r.r() - S(4), y, S(3), S(18)), th::olive);
    }
}

int page_icon(int p) {
    static const int icons[P_COUNT] = { IC_HOME, IC_OPTIMIZE, IC_DISPLAY, IC_GRAPHICS, IC_AUDIO, IC_CONTROLS, IC_GAMEPLAY, IC_MODS, IC_SETTINGS };
    return icons[p];
}

static void draw_nav() {
    Canvas& c = app.canvas;
    RectF r(0, S(TITLE_H), nav_width(), app.bh - S(TITLE_H));
    nav_housing(r);
    bool compact = r.w < S(200);
    float y = r.y + S(22);
    // The openQ4 shortcut shares the tool area with Find and Presets.
    // Leave the nine page numbers and Ctrl+Tab order unchanged.
    float available = r.h - S(143);
    float toolH = rt_min(S(44), available / (P_COUNT + 3));
    float ih = rt_min(S(51), (available - 3*toolH) / (float)P_COUNT);
    Font* f = F(FACE_BOLD, compact ? 16.0f : 17.0f);
    for (int i = 0; i < P_COUNT; i++) {
        if (i == P_DISPLAY || i == P_MODS) {
            RectF line(S(23), y + S(18), r.w - S(48), 1);
            c.fill_rect(line, th::line);
            if (i == P_DISPLAY) {
                c.fill_rect(RectF(line.x, line.y, S(88), 1), th::bg);
                draw_text_in(c, F(FACE_BOLD, 12), line, "SETTINGS", th::textFaint, ALIGN_LEFT, S(2.5f));
            }
            y += S(36);
        }
        if (i == P_SETTINGS) {
            y = r.b() - ih - S(16);
            draw_tool_links(y - S(25) - 3 * toolH, r.w, toolH);
            ui_stripes(RectF(S(24), y - S(16), r.w - S(52), S(7)), th::line);
        }
        RectF ir(S(10), y + S(3), r.w - S(24), ih - S(6));
        y += ih;
        u32 id = ui_id("nav", i);
        bool hov = ui.hover(ir);
        if (hov) {
            ui.hotNext = id;
            ui.cursor = 1;
            if (ui.in.pressed[0]) app_go_to(i);
        }
        bool sel = app.page == i;
        float ht = ui.approach(id, 0, hov ? 1.0f : 0.0f, 16);
        if (sel) {
            c.fill_chamfer_grad_v(ir, S(8), rgba(57, 76, 32), rgba(33, 49, 22));
            c.stroke_chamfer(ir, S(8), 1, col_alpha(th::accent, 0.54f));
            RectF light(ir.x, ir.y + S(8), S(3), ir.h - S(8));
            c.glow_rect(light, S(9), col_alpha(th::accent, 0.35f));
            c.fill_rect(light, th::accent);
        }
        if (ht > 0) c.fill_chamfer(ir, S(8), col_alpha(th::olive, 0.12f * ht));
        u32 col = sel ? th::accentHi : col_lerp(th::textDim, th::text, ht);
        ui_icon(page_icon(i), RectF(compact ? S(19) : S(25), ir.cy() - S(10), S(20), S(20)), sel ? th::accent : col);
        draw_text_in(c, f, RectF(compact ? S(47) : S(60), ir.y, S(110), ir.h), Str(page_title(i)).upper().c(), col, ALIGN_LEFT, compact ? S(0.9f) : S(1.4f));
        u32 bc;
        int n = i == P_OPTIMIZE ? issue_badge(&bc) : 0;
        if (n) {
            RectF br(ir.r() - (compact ? S(27) : S(34)), ir.cy() - S(10), S(23), S(20));
            c.fill_chamfer(br, S(4), col_alpha(bc, 0.15f));
            c.stroke_chamfer(br, S(4), 1, col_alpha(bc, 0.65f));
            draw_text_in(c, F(FACE_BOLD, 15), br, str_from_int(n).c(), bc, ALIGN_CENTER);
        } else if (sel && !compact) {
            ui_stripes(RectF(ir.r() - S(30), ir.cy() - S(5), S(17), S(10)), col_alpha(th::accent, 0.75f));
        }
    }
}

static void draw_footer() {
    Canvas& c = app.canvas;
    RectF r(nav_width(), app.bh - S(FOOTER_H), app.bw - nav_width(), S(FOOTER_H));
    c.fill_grad_v(r, rgba(23, 29, 27), th::bg);
    c.fill_rect(RectF(r.x, r.y, r.w, 1), th::lineStrong);
    c.fill_rect(RectF(r.x + S(28), r.y, S(110), S(2)), th::accentLo);
    float isz = S(18);
    bool running = q4_session_active(app.session);
    u32 sc = !app.inst.ok || save_problem() ? th::bad : (running ? th::info : th::good);
    if (app.oqNeedsSetup && app.inst.ok && !save_problem()) sc = th::warn;
    ui_icon(app.oq.active ? IC_CHIP : IC_SHIELD, RectF(r.x + S(28), r.cy() - isz * 0.5f, isz, isz), sc);
    Font* f = F(FACE_BOLD, 15);
    Font* fd = F(FACE_BODY, 15);
    Str line1, line2;
    if (!app.inst.ok) { line1 = "QUAKE 4 NOT FOUND"; line2 = "Choose your game folder to continue"; }
    else if (save_problem()) {
        line1 = app.applyFailed ? "GAME SETTINGS NOT APPLIED" : "CHANGES NOT SAVED";
        line2 = "Check folder permissions, then press Ctrl+S to retry";
    } else if (running) {
        int sec = (int)(sys_time() - app.session.startTime);
        line1 = app.session.openQ4 ? "OPENQ4 IS RUNNING" : "QUAKE 4 IS RUNNING";
        line2 = Str::fmt(app.session.openQ4 ? "%d:%02d  -  separate settings and saves" : "%d:%02d  -  your settings are applied and watched", sec / 60, sec % 60);
    } else if (app.oqNeedsSetup) {
        line1 = "CHECK OPENQ4";
        line2 = "Open Engine setup to check your files or switch back to Quake 4.";
    } else if (app.oq.active) {
        line1 = "OPENQ4 SELECTED";
        line2 = app.oq.packs.active() ? Str::fmt("%d visual pack%s selected. Tune openQ4 on Home.",
            app.oq.packs.ids.n,app.oq.packs.ids.n == 1 ? "" : "s") : Str("Retail settings stay separate. Tune openQ4 on Home.");
    } else {
        int cv = 0;
        for (int i = 0; i < app.profile.cfg.e.n; i++) if (app.profile.cfg.e[i].kind == CfgEntry::CVAR) cv++;
        Vec<KeyBind> b;
        app.profile.binds(b);
        line1 = "SETTINGS GUARD ACTIVE";
        line2 = Str::fmt("%d settings and %d key bindings protected%s", cv, b.n, app.guardHook ? "  /  All launch methods" : "");
    }
    draw_text(c, f, r.x + S(56), r.cy() - S(19), line1.c(), sc, S(1.4f));
    draw_text(c, fd, r.x + S(56), r.cy() + S(1), line2.c(), th::textDim);
    if (app.page != P_HOME) {
        RectF pb(r.r() - S(236), r.cy() - S(23), S(208), S(46));
        if (running) {
            ui_button(ui_id("footer_play"), pb, "Running", BTN_SECONDARY, false);
            ui_spinner(pb.x + S(26), pb.cy(), S(8), th::info);
        } else if (ui_button(ui_id("footer_play"), pb, app.oq.active ? "Play openQ4" : hub_mod().empty() ? "Play Quake 4" : "Play mod", BTN_PRIMARY, app.inst.ok, IC_PLAY)) {
            app_launch(hub_mod().c());
        }
    }
}

static void draw_toasts(float dt) {
    Canvas& c = app.canvas;
    float y = app.bh - S(app.page == P_HOME ? 159.0f : FOOTER_H + 16);
    for (int i = app.toasts.n - 1; i >= 0; i--) {
        Toast& t = app.toasts[i];
        t.t += dt;
        float life = 4.5f;
        if (t.t > life) { app.toasts.remove(i); continue; }
        float a = t.t < 0.2f ? t.t / 0.2f : (t.t > life - 0.5f ? (life - t.t) / 0.5f : 1);
        ui.request_frames();
        Font* f = F(FACE_BODY, 15);
        float w = rt_min(text_width(f, t.text.c()) + S(56), app.bw - nav_width() - S(60));
        float h = S(42);
        float slide = ui.motion ? (1 - f_smooth(rt_min(1.0f, t.t / 0.25f))) * S(30) : 0;
        RectF r(app.bw - w - S(28) + slide, y - h, w, h);
        c.shadow_rect(r, 0, S(16), col_alpha(rgba(0, 0, 0), 0.5f * a));
        c.fill_chamfer(r, S(6), col_alpha(rgba(18, 25, 22, 252), a), 0x5);
        c.fill_rect(RectF(r.x, r.y + S(6), S(3), r.h - S(12)), col_alpha(t.col, a));
        c.stroke_chamfer(r, S(6), 1, col_alpha(t.col, 0.35f * a), 0x5);
        draw_text_in(c, f, RectF(r.x + S(18), r.y, r.w - S(28), r.h), text_ellipsize(f, t.text.c(), r.w - S(30)).c(), col_alpha(th::text, a));
        y -= h + S(10);
    }
}

// ============================================================ modals
static RectF modal_frame(float w, float h, const char* title, u32 accent) {
    Canvas& c = app.canvas;
    app.modalT = ui.motion ? f_approach(app.modalT, 1, 14, ui.dt) : 1;
    if (app.modalT < 0.99f) ui.request_frames();
    bool setup = app.modal == MODAL_WELCOME || app.modal == MODAL_NOTFOUND;
    float k = f_smooth(app.modalT);
    RectF r((app.bw - S(w)) * 0.5f, (app.bh + S(TITLE_H) - S(h)) * 0.5f + (1 - k) * S(24), S(w), S(h));
    if (setup) {
        float room = app.bh - S(TITLE_H) - r.h;
        float scale = rt_clamp(room / S(219), 0.60f, 1.08f);
        r.x = rt_max(S(24), (app.bw * 0.61f - r.w) * 0.5f);
        float markY = S(TITLE_H) + (room - S(176) * scale) * 0.34f;
        RectF mark = draw_wordmark(c, r.cx(), markY, scale);
        r.y = mark.b() + S(25) * scale + (1 - k) * S(14);
    } else {
        c.darken(RectF(0, 0, (float)app.bw, (float)app.bh), 0.73f * app.modalT);
    }
    c.shadow_rect(r, 0, S(40), rgba(0, 0, 0, 200));
    c.fill_chamfer_grad_v(r, S(14), rgba(31, 39, 34), rgba(12, 16, 15));
    c.stroke_chamfer(r, S(14), 1, th::lineStrong);
    c.fill_rect(RectF(r.x + S(14), r.y, r.w * 0.36f, S(3)), accent);
    c.fill_grad_h(RectF(r.x, r.y + S(63), r.w, 1), th::lineStrong, th::line);
    bool tool = tool_modal();
    ui_stripes(RectF(r.r() - S(tool ? 136.0f : 92.0f), r.y + S(30), S(58), S(12)), col_alpha(accent, 0.45f));
    Font* tf = F(FACE_DISPLAY, 19, FW_BOLD);
    draw_text_in(c, tf, RectF(r.x + S(34), r.y + S(5), r.w - S(68), S(58)), Str(title).upper().c(), th::text, ALIGN_LEFT, S(2));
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
    const float MW = 640;
    Font* f = F(FACE_BODY, 17);
    float w = S(MW - 68);
    Str intro = Str::fmt("Imported %d settings and %d key bindings from Quake 4. Reborn applies them before each launch "
                         "and shows you what changed after you play.",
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
    auto review = [&]() { if (n) app_go_to(P_OPTIMIZE); };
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
    RectF r = modal_frame(570, 284, "Locate Quake 4", th::warn);
    float x = r.x + S(34), w = r.w - S(68);
    draw_paragraph(x, r.y + S(84), w,
        "We couldn't find Quake 4. Choose the installation folder that contains Quake4.exe or scan for the game again.",
        F(FACE_BODY, 18), th::text, S(24));
    draw_text(app.canvas, F(FACE_MONO, 15), x, r.y + S(154), "GOG default   C:\\GOG Games\\Quake 4", th::textDim);
    RectF b1(r.r() - S(34) - S(232), r.b() - S(34) - S(46), S(232), S(46));
    RectF b2(b1.x - S(16) - S(176), b1.y, S(176), S(46));
    if (ui_button(ui_id("nf_browse"), b1, "Choose folder", BTN_PRIMARY, true, IC_FOLDER)) app_select_folder();
    if (ui_button(ui_id("nf_retry"), b2, "Detect again", BTN_SECONDARY)) {
        q4_detect_all(app.found);
        if (app.found.n) { if (app_set_install(app.found[0], app.profile.empty())) app_toast("Quake 4 found", th::good); }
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
    float listH = rt_clamp(contentL - ROW_GAP, 52.0f, rt_min(LIST_MAX, app.bh / app.s - TITLE_H - 274));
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
    hub_tick();
    engine_tick();
    if (app.externalPlay && sys_time() >= app.nextGameCheck) {
        app.nextGameCheck = sys_time() + 1;
        if (!q4_game_running()) {
            app.externalPlay = false;
            if (detect_changes()) {
                app.reportNote = "Quake 4 was started outside the launcher.";
                app.reportCrash = false;
                handle_changes(false);
            } else if (app.applyAfterPlay) apply_profile(false);
        }
    }
    // Fall back to polling if the system could not create the monitor thread.
    if (app.session.process && !app.session.thread && WaitForSingleObject(app.session.process, 0) == WAIT_OBJECT_0) {
        DWORD code = 0;
        GetExitCodeProcess(app.session.process, &code);
        app.session.exitCode = (LONG)code;
        app.session.running = 0;
    }
    if (app.session.process && !app.session.running) {
        DWORD code = (DWORD)app.session.exitCode;
        double dur = sys_time() - app.session.startTime;
        hub_finished(dur);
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
    if (app.profileDirty && !app.profileSaveFailed) {
        app.saveTimer -= dt;
        if (app.saveTimer <= 0) app_save_now();
    }
    if (app.issuesDirty) app_refresh_issues();
    packs_update();
    studio_reap(false);
    app_remaster_update();
    // new display or graphics card: decided once the GPU is known, shown when no other dialog is
    if (app.hwCheckDue && !app.gpuProbing && app.inst.ok && !app.profile.empty()) {
        app.hwCheckDue = false;
        hw_check();
    }
    if (app.hwPending && app.modal == MODAL_NONE && !ui.capturing && !ui.focus && !ui.popupId && !ui.active &&
        !q4_session_active(app.session)) {
        app.hwPending = false;
        hw_remember();   // offered once, whatever the answer
        app.modal = MODAL_HARDWARE;
        app.modalT = 0;
        ui.request_frames();
    }
}

void app_frame(float dt) {
    ui.s = app.s;
    ui.motion = app.animations;
    ui.begin_frame(&app.canvas, dt);
    ui.modal = app.modal != MODAL_NONE;
    history_frame();
    navigation_keys();
    bool setup = app.modal == MODAL_WELCOME || app.modal == MODAL_NOTFOUND;
    float left = setup ? 0 : nav_width();
    float top = f_floor(S(TITLE_H) + 0.5f);
    if (!setup) { PROF("nav"); draw_nav(); }
    bool home = app.page == P_HOME;
    RectF stage(left, top, app.bw - left, app.bh - top);
    {
        PROF("background");
        app.canvas.push_clip(stage);
        if ((home || setup) && app.marine.ok()) draw_cover(stage);
        else {
            update_background(dt);
            draw_background();
            ui_grid(stage, S(32), col_alpha(th::olive, 0.11f));
        }
        if (app.animations && !q4_session_active(app.session)) { PROF("particles"); draw_particles(dt); }
        app.canvas.pop_clip();
    }
    if (!setup) {
        PROF("page");
        float slide = ui.motion ? (1 - f_smooth(app.pageT)) * S(12) : 0;
        RectF content = stage;
        if (!home) {
            content.cut_bottom(S(FOOTER_H + 18));
            content.cut_top(S(24));
            content = content.inset(stage.w < S(924) ? S(16) : S(32), 0).offset(slide, 0);
        }
        int drawnPage = app.page;
        switch (app.page) {
        case P_HOME: if (!app.modal) page_home(content); break;
        case P_OPTIMIZE: page_optimize(content); break;
        case P_DISPLAY: page_display(content); break;
        case P_GRAPHICS: case P_AUDIO: case P_GAMEPLAY: page_settings_generic(content, app.page); break;
        case P_CONTROLS: page_controls(content); break;
        case P_MODS: page_mods(content); break;
        case P_SETTINGS: page_launcher(content); break;
        }
        if (!home) { PROF("footer"); draw_footer(); }
        // Pages use the first frame to refresh lists even without motion.
        if (drawnPage == app.page) app.pageT = ui.motion ? f_approach(app.pageT, 1, 16, dt) : 1;
        if (app.pageT < 0.99f) ui.request_frames();
    }

    // ---- dialogs
    ui.layer = 1;
    if (app.modal) {
        PROF("modal");
        // The light-map picker belongs to the modal layer itself.
        if (app.modal != MODAL_ATMOSPHERE) ui.popupId = 0;
        switch (app.modal) {
        case MODAL_WELCOME: modal_welcome(); break;
        case MODAL_NOTFOUND: modal_notfound(); break;
        case MODAL_REPORT: modal_report(); break;
        case MODAL_CONFIRM:
            for (int i = 0; i < ui.in.keys.n; i++)
                if (ui.in.keys[i].down && ui.in.keys[i].vk == VK_ESCAPE) app.modal = MODAL_NONE;
            if (app.modal) modal_confirm();
            break;
        case MODAL_HARDWARE: modal_hardware(); break;
        case MODAL_HUB: case MODAL_ENGINE: case MODAL_ATMOSPHERE: case MODAL_STUDIO: case MODAL_SHORTCUTS: case MODAL_FIND: case MODAL_PRESETS: {
            bool find = app.modal == MODAL_FIND;
            RectF r = app.modal == MODAL_HUB ? modal_frame(994,568,"Play hub",th::accent) :
                      app.modal == MODAL_SHORTCUTS ? modal_frame(790, 490, "Keyboard shortcuts", th::accent) :
                      app.modal == MODAL_ENGINE ? modal_frame(964, 554, "Engine setup", th::accent) :
                      app.modal == MODAL_ATMOSPHERE ? modal_frame(964, 554, "Atmosphere", th::accent) :
                      app.modal == MODAL_STUDIO ? modal_frame(964, 554, "Material studio", th::accent) :
                      find ? modal_frame(736, 536, "Find settings", th::accent)
                           : modal_frame(844, 548, "Presets", th::accent);
            if (ui_icon_button(ui_id("tool_close"), RectF(r.r() - S(62), r.y + S(14), S(38), S(38)), IC_CLOSE))
                close_tool();
            else if (app.modal == MODAL_HUB) draw_hub(r);
            else if (app.modal == MODAL_ENGINE) draw_engine(r);
            else if (app.modal == MODAL_ATMOSPHERE) draw_atmosphere(r);
            else if (app.modal == MODAL_STUDIO) draw_studio(r);
            else if (find) draw_find(r);
            else if (app.modal == MODAL_SHORTCUTS) draw_shortcuts(r);
            else draw_presets(r);
        } break;
        }
    }
    { PROF("titlebar"); draw_titlebar(); }
    ui.layer = 0;
    { PROF("toasts"); draw_toasts(dt); }
    { PROF("end_frame"); ui.end_frame(); }
}

// ============================================================ init / shutdown
void app_init_state() {
    const DataPaths& P = q4r_paths();
    if (!app.docs && !app.ini.load(P.ini.c()) && fs_exists(P.ini.c()) && !app.headless)
        rt_fatal("Cannot read launcher.ini. Close any program locking the file and restart Quake 4 Reborn.");
    load_options();
    // If the launcher closed on Play, the links were left for the game.
    if (!app.headless) {
        Str checks = path_join(P.dir.c(),"checks");
        const char* profiles[] = {P.dir.c(),checks.c()};
        for (const char* dir : profiles) {
            if (fs_dir_exists(oq_cache(dir).c()) && !q4_game_running(0,OQ_CLIENT)) oq_unmount(dir);
        }
    }
    app_remaster_init();
    HMODULE mod = GetModuleHandleW(0);
    HRSRC res = FindResourceW(mod, MAKEINTRESOURCEW(IDR_MARINE), RT_RCDATA);
    HGLOBAL data = res ? LoadResource(mod, res) : 0;
    const u8* bytes = data ? (const u8*)LockResource(data) : 0;
    if (!bytes || !png_decode(bytes, SizeofResource(mod, res), app.marine))
        log_write("Play illustration unavailable, using background art");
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
    bool loaded = app.profile.load(P.profile.c());
    if (!loaded && fs_exists(P.profile.c()) && !app.headless)
        rt_fatal("Cannot read profile.cfg. Close any program locking the file and restart Quake 4 Reborn.");
    bool hadProfile = loaded && !app.profile.empty();
    if (ok) ok = app_set_install(in, !hadProfile);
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
    app.externalPlay = ok && !app.headless && q4_game_running();
    if (ok && hadProfile && !app.externalPlay && detect_changes()) {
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
    hub_shutdown();
    engine_end();
    atmosphere_end();
    studio_reap(true);
    app_remaster_shutdown();
    if (app.profileDirty && !app.profileSaveFailed) app_save_now();
    app_save_options();
    app.running = false;
    if (app.copy.thread) {
        InterlockedExchange(&app.copy.cancel, 1);
        if (WaitForSingleObject(app.copy.thread, 3000) == WAIT_OBJECT_0) fs_delete(app.copy.temp.c());
        CloseHandle(app.copy.thread);
    }
    if (app.bgJobEvent) SetEvent(app.bgJobEvent);
    if (q4_session_active(app.session)) log_write(app.session.openQ4 ? "Launcher closed while openQ4 is running." : "Launcher closed while Quake 4 is running; changes will be checked at next start.");
    q4_session_close(app.session);
    log_write("Quake 4 Reborn closed");
}

// Keep a full layout on small laptop displays even at high system DPI.
// app.dpi tracks the monitor. app.s is the scale that fits this client area.
void app_resize(int w, int h) {
    float scale = app.dpi / 96.0f;
    if (w > 0 && h > 0)
        scale = rt_min(scale, rt_min(w / (float)MIN_W, h / (float)MIN_H));
    scale = rt_max(0.5f, scale);
    if (scale == app.s) return;
    float ratio = scale / app.s;
    app.s = ui.s = scale;
    for (int i = 0; i < P_COUNT; i++) {
        app.scroll[i] *= ratio;
        ui.anim(ui_id("page_scroll", i), 1) = app.scroll[i];
    }
    ui.popupId = 0;
    fonts_reset();
    ui.request_frames();
}

void app_set_dpi(UINT dpi) {
    app.dpi = dpi < 48 ? 96 : dpi;
    app_resize(app.bw, app.bh);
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
