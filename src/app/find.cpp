// find.cpp - the command palette: settings, key bindings, pages, missions, presets
// and the things the launcher can do, all from one search field.
#include "app/tools.h"
#include "app/hub.h"
#include "resource.h"

static float S(float v) { return app.s * v; }
static Font* F(int face, float sz) { return font_get(face, f_iround(S(sz))); }

namespace {
enum FindTab { FIND_ALL, FIND_ACTIONS, FIND_SETTINGS, FIND_PLAY, FIND_PINNED, FIND_TABS };
struct FindResult {
    Str key, label;
    int page = 0;
    u32 row = 0;
    Str path, value, terms;
    bool advanced = false, pinned = false;
    int tab = FIND_SETTINGS, icon = 0, arg = 0;
    bool keycap = false;                       // value is a shortcut
    void (*run)(int arg) = 0;                  // null: the row on its page
};

struct Finder {
    Vec<FindResult> catalog;
    Vec<int> matches;
    Vec<Str> words;                            // of the query
    Str query;
    float scroll = 0, mx = -1, my = -1;
    int selected = 0, tab = FIND_ALL;
    bool pinError = false;
};
Finder finder;
}
static const float ROW = 50;

static void add(int page, const char* key, const char* label, const char* detail, const Str& value,
                const char* aliases = "", bool advanced = false, bool binding = false) {
    FindResult r;
    r.key = key;
    r.label = label;
    r.page = page;
    r.icon = page_icon(page);
    r.row = ui_id(key, binding ? 50 : 0);
    r.path = Str::fmt("%s  /  %s", page_title(page), detail);
    r.value = value;
    r.advanced = advanced;
    r.pinned = app.ini.get_bool("pins", key, false);
    r.terms = Str::fmt("%s %s %s %s %s", label, r.path.c(), key, aliases, binding ? value.c() : "");
    finder.catalog.push(mv(r));
}

static void go(int tab, int icon, const char* key, const Str& label, const char* path, const Str& value, bool keycap,
               void (*run)(int), int arg = 0, const char* aliases = "") {
    FindResult r;
    r.key = key;
    r.label = label;
    r.tab = tab;
    r.icon = icon;
    r.path = path;
    r.value = value;
    r.keycap = keycap;
    r.run = run;
    r.arg = arg;
    r.row = ui_id(key, 70);
    r.pinned = app.ini.get_bool("pins", key, false);
    r.terms = label + " " + path + " " + aliases;
    finder.catalog.push(mv(r));
}

static void play_save(int i) {
    if (i < hub::h.saves.n && hub::ready()) app_launch(hub_mod().c(), hub::h.saves[i].id.c());
}
static void open_mission(int i) {
    hub_open(hub::LEVELS);
    hub::h.map = i;
    hub::selectMap();
}

// What the launcher can do, and where one can go.
static void actions() {
    bool idle = app.inst.ok && !app.externalPlay && !q4_session_active(app.session);
    if (idle) {
        Str name, look;
        launch_summary(name, look);
        go(FIND_ACTIONS, IC_PLAY, "act_play", "Play " + name, look.c(), Str(), false, [](int) { app_launch(hub_mod().c()); }, 0, "start launch run game");
        if (hub::h.saves.n && hub::h.key == hub::scopeKey())
            go(FIND_ACTIONS, IC_PLAY, "act_continue", "Continue: " + hub::h.saves[0].name, "Your newest save", ago_text(hub::h.saves[0].time), false,
               play_save, 0, "load resume");
    }
    int fixes = 0;
    for (const auto& issue : app.issues) if (issue.severity >= 1 && issue.fixes.n) fixes++;
    if (fixes) go(FIND_ACTIONS, IC_OPTIMIZE, "act_fix", "Fix all issues", "Optimize", Str::fmt("%d to fix", fixes), false, [](int) { fix_all_issues(); }, 0, "repair recommended");
    if (app.maxPlan.fixes.n)
        go(FIND_ACTIONS, IC_MAX, "act_max", "Max out for this PC", "The best picture your hardware allows", Str::fmt("%d changes", app.maxPlan.fixes.n), false,
           [](int) { app_max_out(MAX_ALL); }, 0, "best quality ultra maximum");
    if (const char* what = history_label(-1)) go(FIND_ACTIONS, IC_UNDO, "act_undo", Str("Undo: ") + what, "Your last change", "Ctrl Z", true, [](int) { history_step(-1); });
    if (const char* what = history_label(1)) go(FIND_ACTIONS, IC_REDO, "act_redo", Str("Redo: ") + what, "The change you took back", "Ctrl Y", true, [](int) { history_step(1); });
    go(FIND_ACTIONS, IC_SHIELD, "act_save", "Save settings now", "They save themselves a moment after every change", "Ctrl S", true, [](int) { save_shortcut(); });
    go(FIND_ACTIONS, IC_PRESETS, "act_presets", "Save or compare presets", "Named copies of your settings and keys", "Ctrl P", true, [](int) { open_tool(MODAL_PRESETS); });
    go(FIND_ACTIONS, IC_REFRESH, "act_updates", "Check for updates", "The launcher, on GitHub", Str(), false, [](int) { hub_open(hub::ENGINES); hub::start(hub::CHECK); }, 0, "version release new");
    go(FIND_ACTIONS, IC_FOLDER, "act_folder", "Open the Quake 4 folder", app.inst.dir.c(), Str(), false,
       [](int) { if (app.inst.ok && app_writes_allowed()) sys_shell_open(app.inst.dir.c()); }, 0, "explorer files install");
    go(FIND_ACTIONS, IC_FOLDER, "act_data", "Open the launcher's folder", "Profile, backups, packs and the log", Str(), false,
       [](int) { if (app_writes_allowed()) sys_shell_open(q4r_paths().dir.c()); }, 0, "data explorer log");
    go(FIND_ACTIONS, IC_INFO, "act_keys", "Keyboard shortcuts", "Every key the launcher knows", "F1", true, [](int) { open_tool(MODAL_SHORTCUTS); }, 0, "help");

    Vec<Str> presets;
    presets_names(presets);
    for (int i = 0; i < presets.n; i++)
        go(FIND_ACTIONS, IC_PRESETS, Str::fmt("preset_%08x", ui_id(presets[i].c())).c(), "Load preset: " + presets[i],      // a pin stays with its name
           "Your settings switch to it, and Undo takes it back", Str(), false, preset_apply, i);

    static const char* const KEYS[P_COUNT] = { "Ctrl 1", "F3", "Ctrl 3", "Ctrl 4", "Ctrl 5", "Ctrl 6", "Ctrl 7", "Ctrl 8", "Ctrl 9", "Ctrl 0" };
    for (int i = 0; i < P_COUNT; i++)
        if (i != P_HUB) go(FIND_ACTIONS, page_icon(i), Str::fmt("page_%d", i).c(), page_title(i), i == P_HOME ? "Start page" : page_subtitle(i), KEYS[i], true,
                           [](int p) { app_go_to(p); }, i, "go to page");
}

static void missions() {
    static const struct { int tab, icon; const char* name; const char* what; } TABS[] = {
        { hub::LEVELS, IC_GAMEPLAY, "Missions", "The campaign, one stop at a time" }, { hub::SAVES, IC_SHIELD, "Saves", "Load, back up, copy and restore" },
        { hub::SHOTS, IC_GRAPHICS, "Gallery", "Your screenshots, side by side" }, { hub::MODS, IC_MODS, "Mod library", "Install, play and archive mods" },
        { hub::PACKS, IC_PRESETS, "Collections", "Whole remasters under one switch" }, { hub::PROFILES, IC_SETTINGS, "Profiles", "Engine, picture and packs together, to share" },
        { hub::WIZARD, IC_OPTIMIZE, "Remaster", "Original, Reborn or Reborn Ultra" }, { hub::BENCH, IC_DISPLAY, "Benchmark", "What your settings cost, measured" },
        { hub::ENGINES, IC_CHIP, "Engines", "openQ4 builds and launcher updates" }, { hub::HELP, IC_INFO, "Help", "Fixes for common problems" },
    };
    for (const auto& t : TABS)
        go(FIND_PLAY, t.icon, Str::fmt("hub_%d", t.tab).c(), t.name, t.what, "Play Hub", false, [](int tab) { hub_open(tab); }, t.tab, "play hub tab");
    int here = hub::h.key == hub::scopeKey() ? hub::reached() : -1;
    for (int i = 0; i < hub::levelCount; i++)
        go(FIND_PLAY, IC_GAMEPLAY, Str::fmt("mission_%s", hub::maps[i]).c(), hub::levels[i], Str::fmt("Mission %d  /  %s", i + 1, hub::maps[i]).c(),
           i == here ? "You are here" : i < here ? "Played" : "", false, open_mission, i, "level map campaign");
}

static void catalog() {
    const Profile& p = app.profile;
    DisplaySel d;
    q4_display_get(p, app.borderless, d);
    add(P_DISPLAY, "disp_res", "Resolution", "Screen", Str::fmt("%d x %d", d.w, d.h),
        "r_mode r_customWidth r_customHeight r_aspectRatio aspect ratio native widescreen");
    add(P_DISPLAY, "disp_mode", "Window Mode", "Screen", mode_name(d.mode), "borderless fullscreen windowed r_fullscreen");
    add(P_DISPLAY, "disp_hz", "Refresh Rate", "Screen", rate_label(d.hz), "hz r_displayRefresh");
    for (int i = 0; i < Q4_SETTING_COUNT; i++) {
        const Setting& st = Q4_SETTINGS[i];
        if (st.flags & SF_HIDDEN) continue;
        Str value;
        if (st.kind == SK_BUNDLE) {
            int n = q4_bundle_match(p, st.bundle);
            value = n < 0 ? "Custom" : st.bundle[n].label;
        } else value = setting_value_label(st, p.value(st.id).c());
        const char* aliases = str_eq(st.id, "r_swapInterval") ? "vsync v-sync tearing" :
                              str_eq(st.id, "r_multiSamples") ? "antialiasing anti aliasing" : "";
        add(P_DISPLAY + st.page, st.id, st.label, st.group, value, aliases, (st.flags & SF_ADVANCED) != 0);
    }
    add(P_CONTROLS, "m_invert", "Invert Mouse", "Mouse", p.fvalue("m_pitch") < 0 ? "On" : "Off", "m_pitch");
    Vec<KeyBind> binds;
    p.binds(binds);
    for (int i = 0; i < Q4_ACTION_COUNT; i++) {
        const Q4Action& a = Q4_ACTIONS[i];
        Str keys, aliases("key binding");
        for (int j = 0; j < binds.n; j++) if (binds[j].cmd.ieq(a.cmd)) {
            if (!keys.empty()) keys += "  /  ";
            keys += q4_key_display(binds[j].key.c());
            aliases += " " + binds[j].key;
        }
        if (keys.empty()) keys = "Unbound";
        add(P_CONTROLS, a.cmd, a.label, Q4_ACTION_GROUPS[a.group], keys, aliases.c(), false, true);
    }
    for (int i = 0; i < binds.n; i++) {
        const KeyBind& b = binds[i];
        if (q4_action_for(b.cmd.c())) continue;
        // Custom commands may have arbitrary text. Pin their key slot, using
        // an INI-safe id even for punctuation keys such as '='.
        u32 id = ui_id(b.key.c(), 60);
        add(P_CONTROLS, Str::fmt("custom_%u", id).c(), q4_key_display(b.key.c()).c(),
            "Other Bindings", b.cmd, b.key.c(), false, true);
        finder.catalog.back().row = id;
    }
    const char* on = "On";
    const char* off = "Off";
    add(P_SETTINGS, "oq_settings", "openQ4", "Graphics and engine setup", app.oq.active ? "Selected" : "Set up",
        "open q4 quake 4 settings visual renderer Vulkan OpenGL bloom motion blur GTAO HBAO SSAO SMAA soft shadows test setup Enhanced Classic");
    add(P_GRAPHICS, "oq_advanced", "openQ4 advanced", "Lighting and image quality", oq_visual_name(app.oq),
        "open q4 beams volumetrics volumetric fog haze reflections SSR bounce SSGI light grids tone mapping soft particles temporal AA TAA sharpen render scale dynamic resolution MSAA anisotropy filtering fps cap Balanced Cinematic");
    add(P_MODS, "oq_packs", "openQ4 visual packs", "Pack order",
        app.oq.packs.active() ? str_from_int(app.oq.packs.ids.n) : Str("Off"), "open q4 texture lighting priority");
    add(P_SETTINGS, "set_engine", "Game Engine", "Quake 4", app.oq.active ? "openQ4" : "Retail", "switch engine retail installation");
    add(P_SETTINGS, "set_dir", "Game Folder", "Quake 4", "", "installation browse detect path");
    add(P_SETTINGS, "set_policy", "After You Play", "Settings Guard",
        app.policy == POLICY_ASK ? "Ask" : app.policy == POLICY_KEEP ? "Keep" : "Restore", "session report changes");
    add(P_SETTINGS, "set_guard", "Guard Outside the Launcher", "Settings Guard", app.guardHook ? on : off, "autoexec hook protection");
    add(P_SETTINGS, "set_after", "When the Game Starts", "Launch",
        app.afterLaunch == AFTER_MINIMIZE ? "Minimize" : app.afterLaunch == AFTER_KEEP ? "Stay open" : "Close");
    add(P_SETTINGS, "set_dpi", "Sharp on High-DPI Screens", "Launch", app.dpiFix ? on : off, "scaling");
    add(P_SETTINGS, "set_badge", "Reborn Badge in the Game", "Launch", app.badge ? on : off);
    add(P_SETTINGS, "set_args", "Extra Arguments", "Launch", "", "command line parameters");
    add(P_SETTINGS, "set_anim", "Animations", "Launcher", app.animations ? on : off, "interface motion");
    add(P_SETTINGS, "set_adv", "Show Advanced Settings", "Launcher", app.showAdvanced ? on : off, "interface");
    add(P_SETTINGS, "set_data", "Launcher Data", "Launcher", "", "files log folder profile");
    add(P_SETTINGS, "set_backups", "Config Backups", "Launcher", "", "restore original config recovery");
    add(P_SETTINGS, "set_reimport", "Re-import from Quake 4", "Maintenance", "", "import config recovery");
    add(P_SETTINGS, "set_reset", "Reset Everything", "Maintenance", "", "defaults recovery");
    add(P_GRAPHICS, "light_pack", "Atmosphere", "Lighting", "", "light map mood warmth spill spread fixtures foundry cold steel blacksite beacon");
    add(P_MODS, "pack_add", "Add Packs", "Asset packs", "", "install texture pk4 zip");
    // Keep the 1.2 Real-ESRGAN pin on the row that is visible with either upscaler.
    add(P_MODS, "rm_esrgan", "Upscaler", "Remaster Textures", app.rmAI ? "Real-ESRGAN" : "Local", "Real-ESRGAN Lanczos GPU CPU");
    add(P_MODS, "rm_what", "What to Remaster", "Texture remaster", rm_preset(app.rmPreset).label, "effects decals reflections environment");
    add(P_MODS, "rm_detail", "Detail", "Texture remaster", app.rmScale == 4 ? "4x" : "2x", "texture scale");
    add(P_MODS, "rm_style", "Material Studio", "Texture remaster", rm_style(app.rmStyle), "compare preview finish normal specular");
}

// Only the letters and digits, so "maxout" finds "Max out" and "antialiasing" finds "Anti-Aliasing".
static Str squash(const Str& s) {
    Str out;
    for (int i = 0; i < s.len(); i++) {
        char c = s[i];
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (u8)c >= 0x80) out.append_char(c);
    }
    return out;
}

static bool in_tab(const FindResult& r) {
    return finder.tab == FIND_ALL || (finder.tab == FIND_PINNED ? r.pinned : r.tab == finder.tab);
}

static void filter(u32 keep = 0) {
    Finder& f = finder;
    f.matches.clear();
    f.words.clear();
    for (int i = 0; i < f.query.len();) {
        if (f.query[i] == ' ') { i++; continue; }
        int start = i;
        while (i < f.query.len() && f.query[i] != ' ') i++;
        f.words.push(f.query.sub(start, i - start));
    }
    // What is meant most likely comes first: the name itself, a pin, a name that
    // starts with the words, one that has them, and then everything else about it.
    // Within a tier the catalog's own order stands.
    enum { EXACT, PIN, STARTS, NAME, REST, TIERS };
    Vec<int> tier[TIERS];
    Str q = f.query.trim(), run = squash(q);
    for (int i = 0; i < f.catalog.n; i++) {
        const FindResult& r = f.catalog[i];
        if (!in_tab(r)) continue;
        int found = 0, named = 0;
        for (const Str& w : f.words) {
            if (str_ifind(r.terms.c(), w.c())) found++;
            if (str_ifind(r.label.c(), w.c())) named++;
        }
        bool together = found != f.words.n;            // written as one word, or with other hyphens
        if (together && (run.len() < 3 || !str_ifind(squash(r.label).c(), run.c()))) continue;
        int t = r.pinned ? PIN : REST;
        if (f.words.n) {
            if (q.ieq(r.label.c()) || q.ieq(r.key.c()) || (!r.run && r.page == P_CONTROLS && q.ieq(r.value.c()))) t = EXACT;
            else if (r.pinned) t = PIN;
            else if (r.label.istarts_with(q.c())) t = STARTS;
            else if (named == f.words.n || together) t = NAME;
        }
        tier[t].push(i);
    }
    for (auto& t : tier) for (int i : t) f.matches.push(i);
    f.selected = 0;
    for (int i = 0; i < f.matches.n; i++) if (f.catalog[f.matches[i]].row == keep) f.selected = i;
    f.scroll = ui.anim(ui_id("results"), 1) = S(ROW) * rt_max(0, f.selected - 5);
    ui.request_frames();
}

void find_begin() {
    finder = Finder();
    actions();
    catalog();
    missions();
    filter();
    ui.focus = ui_id("query");
    ui.caret = 0;
    ui.caretTime = ui.time;
}

static void jump(const FindResult& r) {
    close_tool();
    if (r.run) {
        r.run(r.arg);
        return;
    }
    if (r.key == "oq_settings" || r.key == "oq_packs" || r.key == "oq_advanced") {
        open_oq_settings(r.key == "oq_packs" ? OQ_PACK_PAGE : r.key == "oq_advanced" ? OQ_ADVANCED_PAGE : OQ_MAIN_PAGE);
        return;
    }
    app_go_to(r.page);
    app.findRow = r.row;
    app.findPending = true;
    app.findUntil = ui.time + 2.0f;
    if (r.advanced && !app.showAdvanced) app.findAdvanced = true;
}

static void pin(FindResult& r) {
    r.pinned = !r.pinned;
    if (r.pinned) app.ini.set_bool("pins", r.key.c(), true);
    else app.ini.remove("pins", r.key.c());
    finder.pinError = !app_save_options();
    filter(r.row);
}

// A name with the part that was typed picked out.
static void draw_name(const Str& label, float x, float y, float w, u32 col) {
    Canvas& c = app.canvas;
    Font* f = F(FACE_BOLD, 17);
    Str s = text_ellipsize(f, label.c(), w);
    int at = -1, len = 0;
    for (const Str& word : finder.words) {
        const char* hit = str_ifind(s.c(), word.c());
        if (hit && word.len() > len) { at = (int)(hit - s.c()); len = word.len(); }
    }
    if (at < 0) { draw_text(c, f, x, y, s.c(), col); return; }
    x += draw_text(c, f, x, y, s.sub(0, at).c(), col);
    Str typed = s.sub(at, len);
    float tw = text_width(f, typed.c());
    c.fill_rect(RectF(f_floor(x), f_floor(y + f->ascent + S(2)), f_floor(tw + 0.5f), 1), th::accent);
    x += draw_text(c, f, x, y, typed.c(), th::accentHi);
    draw_text(c, f, x, y, s.sub(at + len).c(), col);
}

void draw_find(const RectF& r) {
    Finder& f = finder;
    Canvas& c = app.canvas;
    float x = r.x + S(18), w = r.w - S(36);
    if (ui.press(VK_TAB)) {
        f.tab = (f.tab + 1) % FIND_TABS;
        filter();
    }
    Vec<KeyEvent> keys = ui.in.keys;       // the text box keeps Enter and Esc for itself
    RectF bar(x, r.y + S(18), w, S(46));
    ui.focus = ui_id("query");
    if (ui_textbox(ui.focus, bar, &f.query, 76, false, "Search settings, missions, keys and actions", false, IC_SEARCH)) filter();
    ui.focus = ui_id("query");
    if (!f.query.empty() && ui_icon_button(ui_id("clear_find"), RectF(bar.r() - S(42), bar.y + S(5), S(36), S(36)), IC_CLOSE, "Clear")) {
        f.query.clear();
        ui.caret = ui.anchor = 0;
        filter();
    }
    static const char* const TABS[] = { "All", "Actions", "Settings", "Play", "Pinned" };
    RectF tabs(x + S(4), bar.b() + S(13), w - S(8), S(32));
    int tab = ui_tabs(ui_id("find_tabs"), tabs, TABS, FIND_TABS, f.tab);
    if (tab >= 0) { f.tab = tab; filter(); }
    Str count = Str::fmt("%d", f.matches.n);
    draw_text_in(c, F(FACE_MONO, 14), RectF(tabs.x, tabs.y, tabs.w, S(27)), count.c(), th::textFaint, ALIGN_RIGHT);

    const float rh = S(ROW);
    RectF foot = r;
    foot = foot.cut_bottom(S(42));
    float top = f_floor(tabs.b() + S(6));
    RectF view(x, top, w, f_floor(foot.y - top));
    for (int i = 0; i < keys.n; i++) {
        const KeyEvent& key = keys[i];
        if (!key.down) continue;
        if (key.vk == VK_ESCAPE) { close_tool(); return; }
        if (!f.matches.n) continue;
        FindResult& selected = f.catalog[f.matches[f.selected]];
        if (key.vk == VK_RETURN) {
            if (!(key.lp & (1 << 30))) { jump(selected); return; }
            continue;
        }
        if (key.ctrl && key.vk == 'D' && !(key.lp & (1 << 30))) { pin(selected); continue; }
        int move = key.vk == VK_UP ? -1 : key.vk == VK_DOWN ? 1 : key.vk == VK_PRIOR ? -6 : key.vk == VK_NEXT ? 6 : 0;
        if (!move) continue;
        ui.in.keys[i].down = false;                                     // or the list pages on by itself too
        f.selected = rt_clamp(f.selected + move, 0, f.matches.n - 1);
        f.scroll = rt_clamp(f.scroll, rh * (f.selected + 1) - view.h, rh * f.selected);
        ui.anim(ui_id("results"), 1) = f.scroll;
    }
    bool moved = f.mx >= 0 && (f.mx != ui.in.mx || f.my != ui.in.my);   // a pointer at rest leaves the choice to the keys
    f.mx = ui.in.mx;
    f.my = ui.in.my;
    int toggleAt = -1, openAt = -1;
    float y = f_floor(ui_scroll_begin(ui_id("results"), view, &f.scroll, rh * f.matches.n));
    for (int i = 0; i < f.matches.n; i++, y += rh) {
        if (y + rh < view.y || y > view.b()) continue;
        const FindResult& a = f.catalog[f.matches[i]];
        RectF row(x, y, w - S(12), rh - S(2));
        RectF star(row.r() - S(42), y, S(42), row.h);
        bool hot = ui.hover(row), fav = ui.hover(star);
        if (hot) {
            ui.cursor = 1;
            if (moved) f.selected = i;
            if (ui.in.pressed[0]) {
                if (fav) toggleAt = f.matches[i];
                else openAt = f.matches[i];
            }
        }
        bool sel = f.selected == i;
        if (sel) {
            c.fill_chamfer(row, S(7), rgba(38, 54, 26, 240), 0x5);
            c.stroke_chamfer(row, S(7), 1, col_alpha(th::accent, 0.55f), 0x5);
            c.fill_rect(RectF(row.x, row.y + S(9), f_floor(S(3)), row.h - S(18)), th::accent);
        }
        ui_icon(a.icon, RectF(x + S(17), row.cy() - S(9), S(18), S(18)), sel ? th::accent : th::textDim);
        Font* vf = F(a.keycap ? FACE_MONO : FACE_BODY, a.keycap ? 13.0f : 15.0f);
        Str value = text_ellipsize(vf, a.value.c(), S(190));
        float vw = value.empty() ? 0 : text_width(vf, value.c()) + S(a.keycap ? 16.0f : 0.0f), right = star.x - S(4);
        if (vw && a.keycap) {
            RectF cap(f_floor(right - vw), f_floor(row.cy() - S(11)), f_floor(vw), f_floor(S(22)));
            c.stroke_chamfer(cap, S(4), 1, sel ? th::accentLo : th::lineStrong);
            draw_text_in(c, vf, cap, value.c(), sel ? th::accentHi : th::textDim, ALIGN_CENTER);
        } else if (vw) draw_text_in(c, vf, RectF(right - vw, row.y, vw, row.h), value.c(), sel ? th::text : th::textDim, ALIGN_RIGHT);
        float room = right - vw - S(18) - (x + S(50));
        draw_name(a.label, x + S(50), row.y + S(4), room, sel ? th::text : th::text);
        Font* pf = F(FACE_BODY, 14);
        draw_text(c, pf, x + S(50), row.y + S(26), text_ellipsize(pf, (a.advanced ? a.path + "  /  Advanced" : a.path).c(), room).c(), th::textFaint);
        if (sel || a.pinned || fav)
            ui_icon(IC_STAR, RectF(star.cx() - S(8), row.cy() - S(8), S(16), S(16)), fav ? th::accentHi : a.pinned ? th::accent : th::lineStrong);
        if (fav) ui.tip(ui_id("find_star", i), star, a.pinned ? "Unpin" : "Pin to the top");
    }
    ui_scroll_end();
    if (openAt >= 0) { jump(f.catalog[openAt]); return; }
    if (toggleAt >= 0) pin(f.catalog[toggleAt]);
    if (!f.matches.n) {
        bool empty = f.tab == FIND_PINNED && f.query.empty();
        ui_icon(empty ? IC_STAR : IC_SEARCH, RectF(view.cx() - S(17), view.cy() - S(72), S(34), S(34)), th::olive);
        draw_text_in(c, F(FACE_BOLD, 21), view.offset(0, -S(14)), empty ? "No pins yet" : "No matches", th::text, ALIGN_CENTER);
        draw_text_in(c, F(FACE_BODY, 16), view.offset(0, S(14)), empty ? "Ctrl+D pins the selected result, and pins come first."
                     : f.tab != FIND_ALL ? "Tab moves on to the next group." : "Try a shorter name, like FOV, mouse or jump.", th::textDim, ALIGN_CENTER);
    }
    c.fill_rect(RectF(r.x + 1, foot.y, r.w - 2, 1), th::line);
    foot = foot.inset(S(24), 0);
    if (f.pinError) {
        draw_text_in(c, F(FACE_BODY, 15), foot, "Pinned for this session only: launcher.ini can't be saved.", th::warn);
        return;
    }
    static const char* const HINTS[][2] = { { "Enter", "Open" }, { "Tab", "Next group" }, { "Ctrl D", "Pin" }, { "Esc", "Close" } };
    Font* kf = F(FACE_MONO, 12);
    Font* hf = F(FACE_BODY, 14.5f);
    float hx = foot.x;
    for (const auto& hint : HINTS) {
        float kw = f_floor(text_width(kf, hint[0]) + S(14));
        RectF cap(f_floor(hx), f_floor(foot.cy() - S(10)), kw, f_floor(S(20)));
        c.stroke_chamfer(cap, S(4), 1, th::lineStrong);
        draw_text_in(c, kf, cap, hint[0], th::textDim, ALIGN_CENTER);
        hx = cap.r() + S(8);
        draw_text_in(c, hf, RectF(hx, foot.y, S(200), foot.h), hint[1], th::textFaint);
        hx += text_width(hf, hint[1]) + S(22);
    }
}
