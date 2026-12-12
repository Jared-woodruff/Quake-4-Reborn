// find.cpp - search actual controls, including bindings and advanced rows.
#include "app/tools.h"

static float S(float v) { return app.s * v; }
static Font* F(int face, float sz) { return font_get(face, f_iround(S(sz))); }

namespace {
struct FindResult {
    Str key, label;
    int page;
    u32 row;
    Str path, value, terms;
    bool advanced, pinned;
};

struct Finder {
    Vec<FindResult> catalog;
    Vec<int> matches;
    Str query;
    float scroll = 0;
    int selected = 0;
    bool onlyPins = false, pinError = false;
};
Finder finder;
}

static void add(int page, const char* key, const char* label, const char* detail, const Str& value,
                const char* aliases = "", bool advanced = false, bool binding = false) {
    FindResult r;
    r.key = key;
    r.label = label;
    r.page = page;
    r.row = ui_id(key, binding ? 50 : 0);
    r.path = Str::fmt("%s  /  %s", page_title(page), detail);
    r.value = value;
    r.advanced = advanced;
    r.pinned = app.ini.get_bool("pins", key, false);
    r.terms = Str::fmt("%s %s %s %s %s", label, r.path.c(), key, aliases, binding ? value.c() : "");
    finder.catalog.push(mv(r));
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
    add(P_SETTINGS, "set_engine", "Game Engine", "Quake 4", app.oq.active ? "openQ4" : "Retail", "switch engine retail");
    add(P_SETTINGS, "set_dir", "Game Folder", "Installation", "", "browse detect path");
    add(P_SETTINGS, "set_policy", "After You Play", "Session report",
        app.policy == POLICY_ASK ? "Ask" : app.policy == POLICY_KEEP ? "Keep" : "Restore", "guard changes");
    add(P_SETTINGS, "set_guard", "Guard Outside the Launcher", "Protection", app.guardHook ? on : off, "autoexec hook");
    add(P_SETTINGS, "set_after", "When the Game Starts", "Launch",
        app.afterLaunch == AFTER_MINIMIZE ? "Minimize" : app.afterLaunch == AFTER_KEEP ? "Keep open" : "Close");
    add(P_SETTINGS, "set_dpi", "Sharp on High-DPI Screens", "Launch", app.dpiFix ? on : off, "scaling");
    add(P_SETTINGS, "set_badge", "Reborn Badge in the Game", "Launch", app.badge ? on : off);
    add(P_SETTINGS, "set_args", "Extra Arguments", "Launch", "", "command line parameters");
    add(P_SETTINGS, "set_anim", "Animations", "Interface", app.animations ? on : off, "motion");
    add(P_SETTINGS, "set_adv", "Show Advanced Settings", "Interface", app.showAdvanced ? on : off);
    add(P_SETTINGS, "set_data", "Launcher Data", "Files", "", "log folder profile");
    add(P_SETTINGS, "set_backups", "Config Backups", "Recovery", "", "restore original config");
    add(P_SETTINGS, "set_reimport", "Re-import from Quake 4", "Recovery", "", "import config");
    add(P_SETTINGS, "set_reset", "Reset Everything", "Recovery", "", "defaults");
    add(P_GRAPHICS, "light_pack", "Atmosphere", "Lighting", "", "light map mood warmth spill spread fixtures foundry cold steel blacksite beacon");
    add(P_MODS, "pack_add", "Add Packs", "Asset packs", "", "install texture pk4 zip");
    // Keep the 1.2 Real-ESRGAN pin on the row that is visible with either upscaler.
    add(P_MODS, "rm_esrgan", "Upscaler", "Texture remaster", app.rmAI ? "Real-ESRGAN" : "Local", "Real-ESRGAN Lanczos GPU CPU");
    add(P_MODS, "rm_what", "What to Remaster", "Texture remaster", rm_preset(app.rmPreset).label, "effects decals reflections environment");
    add(P_MODS, "rm_detail", "Detail", "Texture remaster", app.rmScale == 4 ? "4x" : "2x", "texture scale");
    add(P_MODS, "rm_style", "Material Studio", "Texture remaster", rm_style(app.rmStyle), "compare preview finish normal specular");
}

static void filter(u32 keep = 0) {
    Finder& f = finder;
    f.matches.clear();
    Vec<Str> words;
    for (int i = 0; i < f.query.len();) {
        if (f.query[i] == ' ') { i++; continue; }
        int start = i;
        while (i < f.query.len() && f.query[i] != ' ') i++;
        words.push(f.query.sub(start, i - start));
    }
    // Stable ordering within each tier. Exact matches beat pinned partial hits.
    Vec<int> exact, pins, rest;
    Str q = f.query.trim();
    for (int i = 0; i < f.catalog.n; i++) {
        const FindResult& r = f.catalog[i];
        if (f.onlyPins && !r.pinned) continue;
        int j = 0;
        while (j < words.n && str_ifind(r.terms.c(), words[j].c())) j++;
        if (j != words.n) continue;
        if (words.n && (q.ieq(r.label.c()) || q.ieq(r.key.c()) || (r.page == P_CONTROLS && q.ieq(r.value.c())))) exact.push(i);
        else if (r.pinned) pins.push(i);
        else rest.push(i);
    }
    f.matches = mv(exact);
    for (int i = 0; i < pins.n; i++) f.matches.push(pins[i]);
    for (int i = 0; i < rest.n; i++) f.matches.push(rest[i]);
    f.selected = 0;
    for (int i = 0; i < f.matches.n; i++) if (f.catalog[f.matches[i]].row == keep) f.selected = i;
    f.scroll = ui.anim(ui_id("results"), 1) = S(52) * rt_max(0, f.selected - 5);
    ui.request_frames();
}

void find_begin() {
    finder = Finder();
    catalog();
    filter();
    ui.focus = ui_id("query");
    ui.caret = 0;
    ui.caretTime = ui.time;
}

static void jump(const FindResult& r) {
    close_tool();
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

void draw_find(const RectF& r) {
    Finder& f = finder;
    Canvas& c = app.canvas;
    float x = r.x + S(30), w = r.w - S(60);
    RectF bar(x, r.y + S(82), w, S(42));
    RectF toggle = bar.cut_right(S(125));
    bar.w -= S(12);
    if (ui_button(ui_id("pinned"), toggle, "Pinned", f.onlyPins ? BTN_PRIMARY : BTN_SECONDARY, true, IC_STAR)) {
        f.onlyPins = !f.onlyPins;
        filter();
    }
    if (!f.query.empty()) {
        RectF clear = bar.cut_right(S(38));
        if (ui_icon_button(ui_id("clear_find"), clear, IC_CLOSE)) { f.query.clear(); ui.caret = 0; filter(); }
    }
    ui.focus = ui_id("query");
    if (ui_textbox(ui.focus, bar, &f.query, 76, false, "Search by setting, console name, action or key...")) filter();
    ui.focus = ui_id("query");

    const float rh = S(52);
    RectF view(x, r.y + S(164), w, rh * 6);
    for (int k = 0; k < ui.in.keys.n; k++) {
        const KeyEvent& key = ui.in.keys[k];
        if (!key.down) continue;
        if (key.vk == VK_ESCAPE) { close_tool(); return; }
        if (!f.matches.n) continue;
        FindResult& selected = f.catalog[f.matches[f.selected]];
        if (key.vk == VK_RETURN) { jump(selected); return; }
        if (key.ctrl && key.vk == 'D' && !(key.lp & (1 << 30))) { pin(selected); continue; }
        int move = key.vk == VK_UP ? -1 : key.vk == VK_DOWN ? 1 : key.vk == VK_PRIOR ? -6 : key.vk == VK_NEXT ? 6 : 0;
        if (!move) continue;
        f.selected = rt_clamp(f.selected + move, 0, f.matches.n - 1);
        f.scroll = ui.anim(ui_id("results"), 1) = rt_clamp(f.scroll, rh * (f.selected - 5), rh * f.selected);
    }
    Str count = Str::fmt("%d %s", f.matches.n, f.matches.n == 1 ? "RESULT" : "RESULTS");
    draw_text_in(c, F(FACE_BOLD, 13), RectF(x, bar.b(), w, S(40)), count.c(), th::textFaint, ALIGN_LEFT, S(1.6f));
    draw_text_in(c, F(FACE_BOLD, 13), RectF(x, bar.b(), w - S(72), S(40)), "CURRENT", th::textFaint, ALIGN_RIGHT, S(1.6f));
    int toggleAt = -1, openAt = -1;
    float y = ui_scroll_begin(ui_id("results"), view, &f.scroll, rh * f.matches.n);
    for (int i = 0; i < f.matches.n; i++, y += rh) {
        if (y + rh < view.y || y > view.b()) continue;
        const FindResult& a = f.catalog[f.matches[i]];
        RectF row(x, y, w - S(12), rh);
        RectF star(row.r() - S(49), y, S(49), rh);
        bool hot = ui.hover(row), fav = ui.hover(star);
        if (hot) {
            ui.cursor = 1;
            if (ui.in.pressed[0]) {
                if (fav) toggleAt = f.matches[i];
                else openAt = f.matches[i];
            }
        }
        bool sel = f.selected == i;
        if (sel || hot) c.fill_chamfer(row.inset(0, S(1)), S(6), col_alpha(th::accent, sel ? 0.12f : 0.06f));
        if (sel) c.fill_rect(RectF(x, y + S(8), S(3), rh - S(16)), th::accent);
        c.fill_rect(RectF(x + S(8), row.b() - 1, row.w - S(16), 1), th::line);
        ui_icon(page_icon(a.page), RectF(x + S(15), row.cy() - S(10), S(20), S(20)), sel ? th::accent : th::textDim);
        draw_text_in(c, F(FACE_BOLD, 17), RectF(x + S(50), y + S(3), S(375), S(26)), a.label.c(), sel ? th::accentHi : th::text);
        draw_text_in(c, F(FACE_BODY, 14), RectF(x + S(50), y + S(25), S(380), S(21)),
                     a.advanced ? (a.path + "  /  Advanced").c() : a.path.c(), th::textDim);
        Font* vf = F(FACE_MONO, 15);
        draw_text_in(c, vf, RectF(star.x - S(182), y, S(171), rh), text_ellipsize(vf, a.value.c(), S(171)).c(), th::textDim, ALIGN_RIGHT);
        ui_icon(IC_STAR, RectF(star.cx() - S(9), row.cy() - S(9), S(18), S(18)),
                fav ? th::accentHi : a.pinned ? th::accent : th::lineStrong);
    }
    ui_scroll_end();
    if (openAt >= 0) { jump(f.catalog[openAt]); return; }
    if (toggleAt >= 0) pin(f.catalog[toggleAt]);
    if (!f.matches.n) {
        bool empty = f.onlyPins && f.query.empty();
        draw_text_in(c, F(FACE_BOLD, 21), view.offset(0, -S(16)), empty ? "No pins yet" : "No matches", th::text, ALIGN_CENTER);
        draw_text_in(c, F(FACE_BODY, 16), view.offset(0, S(16)), empty ? "Turn off Pinned and click a star to save a shortcut."
                     : f.onlyPins ? "Turn off Pinned to search all settings." : "Try a shorter name, like FOV, mouse or jump.", th::textDim, ALIGN_CENTER);
    }
    RectF foot(x, view.b(), w, r.b() - view.b());
    draw_text_in(c, F(FACE_BODY, 15), foot, f.pinError ? "Pin changed for this session only. Could not save launcher.ini."
                 : "Up / Down   Select        Enter   Open        Ctrl D   Pin or unpin", f.pinError ? th::warn : th::textDim);
    draw_text_in(c, F(FACE_BODY, 15), foot, "Esc   Close", th::textDim, ALIGN_RIGHT);
}
