// presets.cpp - local snapshots with a preview of what Load will do.
#include "app/tools.h"
#include "core/fs.h"
#include "core/sha256.h"

static float S(float v) { return app.s * v; }
static Font* F(int face, float sz) { return font_get(face, f_iround(S(sz))); }
static const int LIMIT = 32, NAME_LIMIT = 48, FILE_LIMIT = 1024 * 1024;

static Str header(const Str& payload) {
    Sha256 sha;
    sha.update(payload.c(), payload.len());
    u8 digest[32];
    sha.finish(digest);
    return Str("Q4R-PRESET-1 ") + sha256_hex(digest) + "\r\n";
}

static Profile preset_profile(const Q4Cfg& cfg) {
    // A loaded profile can have a comment header and unmanaged console lines.
    // Keep only the values the launcher can restore, in a stable order.
    Profile p;
    q4_import(p, cfg, 0);
    return p;
}

Str encode_preset(const SavedPreset& p) {
    Str data = p.name + (p.setup.borderless ? "\r\n1\r\n" : "\r\n0\r\n") + preset_profile(p.setup.profile.cfg).cfg.text();
    return header(data) + data;
}

bool decode_preset(const Str& data, SavedPreset& p) {
    int start = data.find("\r\n") + 2;
    if (start < 2) return false;
    Str body = data.sub(start);
    if (!(data.sub(0, start) == header(body))) return false;
    int end = body.find("\r\n");
    if (end < 1 || end > NAME_LIMIT || end + 5 > body.len()) return false;
    Str flag = body.sub(end + 2, 3);
    if (!(flag == "1\r\n" || flag == "0\r\n")) return false;
    Str name = body.sub(0, end).trim();
    if (name.empty()) return false;
    Q4Cfg cfg;
    cfg.parse(body.c() + end + 5);
    // Only import keys and managed settings, never commands from raw lines.
    p.setup.profile = preset_profile(cfg);
    p.name = name;
    p.setup.borderless = flag[0] == '1';
    return true;
}

namespace {
struct PreviewRow { Str label, before, after; };
enum PresetAction { BROWSE, REPLACE, REMOVE };
struct PresetLibrary {
    Vec<SavedPreset> entries;
    int selected = 0, action = BROWSE;
    float scroll = 0, changesScroll = 0;
    Str name, note;
    bool error = false, includeKeys = true;
    Vec<PreviewRow> changes;
    int keyChanges = 0;
    Setup target;
};
PresetLibrary lib;
}

static Str size_label(const DisplaySel& d) { return Str::fmt("%d x %d", d.w, d.h); }

static void change(const Str& label, const Str& before, const Str& after) {
    if (!(before == after)) lib.changes.push({ label, before, after });
}

static Str binding_label(const char* cmd) {
    if (!cmd || !*cmd) return Str("Unbound");
    const Q4Action* a = q4_action_for(cmd);
    return Str(a ? a->label : cmd);
}

static void preview() {
    lib.changes.clear();
    lib.keyChanges = 0;
    lib.changesScroll = ui.anim(ui_id("preset_changes"), 1) = 0;
    if (!lib.entries.n) return;
    const Setup& saved = lib.entries[lib.selected].setup;
    lib.target = resolve_setup(current_setup(), saved, lib.includeKeys);
    const Profile& a = app.profile;
    const Profile& b = lib.target.profile;
    DisplaySel da, db;
    q4_display_get(a, app.borderless, da);
    q4_display_get(b, lib.target.borderless, db);
    change("Window Mode", mode_name(da.mode), mode_name(db.mode));
    change("Resolution", size_label(da), size_label(db));
    change("Refresh Rate", rate_label(da.hz), rate_label(db.hz));
    if (a.ivalue("r_aspectRatio") != b.ivalue("r_aspectRatio"))
        change("Aspect Ratio", q4_aspect_label(a.ivalue("r_aspectRatio")), q4_aspect_label(b.ivalue("r_aspectRatio")));
    Vec<const char*> names;
    q4_managed_cvars(names);
    for (int i = 0; i < names.n; i++) {
        const char* id = names[i];
        bool display = false;
        for (int j = 0; j < Q4_DISPLAY_CVAR_COUNT; j++) if (str_ieq(id, Q4_DISPLAY_CVARS[j])) display = true;
        if (display) continue;
        Str v = a.value(id), w = b.value(id);
        if (v == w) continue;
        const Setting* st = q4_setting(id);
        if (st && st->kind != SK_TEXT && q4_value_eq(v.c(), w.c())) continue;
        Str left = st ? setting_value_label(*st, v.c()) : v;
        Str right = st ? setting_value_label(*st, w.c()) : w;
        if (left == right) { left = v; right = w; }
        change(st && *st->label ? st->label : id, left, right);
    }
    if (!saved.profile.has_binds()) return;
    Vec<KeyBind> oldKeys, newKeys;
    a.binds(oldKeys);
    saved.profile.binds(newKeys);
    auto keyChange = [](const Str& key, const char* from, const char* to) {
        if (from && to && str_eq(from, to)) return;
        lib.keyChanges++;
        if (lib.includeKeys)
            lib.changes.push({ "Key  /  " + q4_key_display(key.c()), binding_label(from), binding_label(to) });
    };
    for (int i = 0; i < oldKeys.n; i++) {
        const KeyBind& k = oldKeys[i];
        keyChange(k.key, k.cmd.c(), saved.profile.cfg.bind(k.key.c()));
    }
    for (int i = 0; i < newKeys.n; i++) {
        const KeyBind& k = newKeys[i];
        if (!a.cfg.bind(k.key.c())) keyChange(k.key, 0, k.cmd.c());
    }
}

static void select_preset(int i) {
    lib.selected = i;
    lib.action = BROWSE;
    lib.note.clear();
    float rowH = S(58);
    lib.scroll = ui.anim(ui_id("preset_list"), 1) = rt_clamp(lib.scroll, rowH * (i - 4), rowH * i);
    preview();
    ui.request_frames();
}

static void message(const char* note, bool error = true) {
    lib.note = note;
    lib.error = error;
    ui.request_frames();
}

// Numeric slots keep even unusual display names out of filesystem paths.
static Str folder() { return path_join(q4r_paths().dir.c(), "presets"); }
static Str location(int slot) { return path_join(folder().c(), Str::fmt("preset-%02d.q4r", slot).c()); }

static bool read_slot(int slot, SavedPreset& p) {
    Str path = location(slot);
    u64 n;
    Str data;
    if (!fs_file_size(path.c(), &n) || n > FILE_LIMIT || !fs_read_text(path.c(), data)) return false;
    p.slot = slot;
    return decode_preset(data, p);
}

static bool write_slot(const SavedPreset& p) {
    Str data = encode_preset(p);
    return data.len() <= FILE_LIMIT && fs_write_text(location(p.slot).c(), data);
}

static void read_library() {
    static bool demoLoaded = false;
    lib.includeKeys = true;
    if (!app.headless || !demoLoaded) {
        lib = PresetLibrary();
        int failed = 0;
        if (app.docs) {
            Setup campaign = current_setup(), window = current_setup();
            campaign.borderless = window.borderless = false;
            q4_display_set(campaign.profile, { 2560, 1440, 120, DM_FULLSCREEN });
            campaign.profile.set_int("r_multiSamples", 8);
            campaign.profile.set_int("g_fov", 105);
            campaign.profile.set_int("r_swapInterval", 1);
            campaign.profile.set_int("image_downSize", 0);
            q4_display_set(window.profile, { 1600, 900, 0, DM_WINDOWED });
            window.profile.set_int("r_multiSamples", 4);
            window.profile.cfg.set_bind("SPACE", "_movedown");
            window.profile.cfg.set_bind("c", "_moveup");
            lib.entries.push({ 1, "Campaign", campaign });
            lib.entries.push({ 2, "Windowed", window });
        } else if (!app.headless) {
            for (int i = 1; i <= LIMIT; i++) if (fs_exists(location(i).c())) {
                SavedPreset p;
                if (read_slot(i, p)) lib.entries.push(mv(p));
                else failed++;
            }
        }
        demoLoaded = app.headless;
        select_preset(0);
        if (failed) message("Some preset files could not be read.");
    } else select_preset(lib.selected);
}

void presets_begin() {
    read_library();
    lib.name.clear();
    ui.focus = ui_id("preset_name");
    ui.caret = 0;
    ui.caretTime = ui.time;
}

static int free_slot() {
    for (int i = 1; i <= LIMIT; i++) {
        bool used = false;
        for (int j = 0; j < lib.entries.n; j++) if (lib.entries[j].slot == i) used = true;
        if (!used && (!app_writes_allowed() || !fs_exists(location(i).c()))) return i;
    }
    return 0;
}

static void save_new() {
    Str name = lib.name.trim();
    if (name.empty()) { message("Enter a name for this preset."); return; }
    for (int i = 0; i < lib.entries.n; i++) if (lib.entries[i].name.ieq(name.c())) {
        message("Name taken. Try another or choose Update.");
        return;
    }
    int slot = free_slot();
    if (!slot) { message("32 slots full. Update or delete a preset."); return; }
    SavedPreset p = { slot, name, current_setup() };
    if (app_writes_allowed() && (!fs_mkdirs(folder().c()) || !write_slot(p))) {
        message("Cannot save here. Check the data folder.");
        return;
    }
    lib.entries.push(mv(p));
    lib.name.clear();
    ui.caret = 0;
    select_preset(lib.entries.n - 1);
    message("Saved current settings and key bindings.", false);
}

static void confirm_change() {
    SavedPreset& p = lib.entries[lib.selected];
    bool remove = lib.action == REMOVE;
    lib.action = BROWSE;
    if (app_writes_allowed()) {
        SavedPreset disk;
        Str path = location(p.slot);
        if (!read_slot(p.slot, disk) || !(encode_preset(disk) == encode_preset(p))) {
            message("File changed. Reopen Presets to refresh.");
            return;
        }
        if (fs_is_readonly(path.c()) || !(remove ? fs_delete(path.c()) :
              write_slot({ p.slot, p.name, current_setup() }))) {
            message("Cannot change this file. Check permissions.");
            return;
        }
    }
    if (remove) {
        lib.entries.remove(lib.selected);
        select_preset(rt_max(0, rt_min(lib.selected, lib.entries.n - 1)));
        message("Preset deleted. Settings unchanged.", false);
    } else {
        p.setup = current_setup();
        select_preset(lib.selected);
        message("Updated settings and key bindings.", false);
    }
}

static void heading(const RectF& r, const char* text) {
    draw_text_in(app.canvas, F(FACE_BOLD, 13), r, text, th::textFaint, ALIGN_LEFT, S(1.6f));
}

static void draw_library(const RectF& view) {
    Canvas& c = app.canvas;
    const float h = S(58);
    int pick = -1;
    float y = ui_scroll_begin(ui_id("preset_list"), view, &lib.scroll, h * lib.entries.n);
    for (int i = 0; i < lib.entries.n; i++, y += h) {
        if (y + h < view.y || y > view.b()) continue;
        const SavedPreset& p = lib.entries[i];
        RectF row(view.x, y + S(1), view.w - S(11), h - S(4));
        bool sel = i == lib.selected;
        bool hov;
        if (ui_hit(ui_id("preset_row", i), row, &hov, lib.action == BROWSE, 7)) pick = i;
        c.fill_chamfer(row, S(7), sel ? rgba(42, 56, 30) : hov ? th::panelHi : th::panel);
        c.stroke_chamfer(row, S(7), 1, sel ? col_alpha(th::accent, 0.55f) : th::line);
        if (sel) c.fill_rect(RectF(row.x, row.y + S(8), S(3), row.h - S(16)), th::accent);
        DisplaySel d;
        q4_display_get(p.setup.profile, p.setup.borderless, d);
        ui_icon(IC_PRESETS, RectF(row.x + S(13), row.cy() - S(9), S(18), S(18)), sel ? th::accent : th::textFaint);
        RectF label(row.x + S(43), row.y + S(4), row.w - S(53), S(25));
        Font* f = F(FACE_BOLD, 17);
        draw_text_in(c, f, label, text_ellipsize(f, p.name.c(), label.w).c(), sel ? th::accentHi : th::text);
        Str detail = size_label(d) + "  /  " + mode_name(d.mode);
        draw_text_in(c, F(FACE_BODY, 14), label.offset(0, S(20)), detail.c(), th::textDim);
    }
    ui_scroll_end();
    if (pick >= 0) select_preset(pick);
}

static void draw_preview(RectF view) {
    Canvas& c = app.canvas;
    int n = lib.changes.n;
    if (!n) {
        c.fill_chamfer(view, S(7), col_alpha(th::panel, 0.7f));
        ui_icon(IC_CHECK, RectF(view.cx() - S(14), view.cy() - S(48), S(28), S(28)), th::accent);
        draw_text_in(c, F(FACE_BOLD, 19), view.offset(0, S(6)), "Matches your current settings", th::text, ALIGN_CENTER);
        draw_text_in(c, F(FACE_BODY, 15), view.offset(0, S(33)),
                     lib.keyChanges ? "Include bindings to see the remaining changes." : "Change a setting to compare it with this preset.",
                     th::textDim, ALIGN_CENTER);
        return;
    }
    RectF head = view.cut_top(S(30));
    c.fill_rect(head, rgba(34, 43, 37));
    float right = view.r() - S(16);
    const float valW = S(120);
    Font* title = F(FACE_BOLD, 12);
    draw_text_in(c, title, head.inset(S(12), 0), "SETTING", th::textDim, ALIGN_LEFT, S(1.3f));
    draw_text_in(c, title, RectF(right - 2 * valW - S(32), head.y, valW, head.h), "CURRENT", th::textDim, ALIGN_RIGHT, S(1.3f));
    draw_text_in(c, title, RectF(right - valW, head.y, valW, head.h), "PRESET", th::accent, ALIGN_RIGHT, S(1.3f));
    float h = view.h / 6;
    float y = ui_scroll_begin(ui_id("preset_changes"), view, &lib.changesScroll, n * h);
    for (int i = 0; i < n; i++, y += h) {
        if (y + h < view.y || y > view.b()) continue;
        const PreviewRow& a = lib.changes[i];
        RectF row(view.x, y, view.w, h);
        c.fill_rect(RectF(row.x, row.b() - 1, row.w - S(10), 1), th::line);
        Font* lab = F(FACE_BOLD, 16);
        Font* val = F(FACE_BODY, 16);
        draw_text_in(c, lab, row.inset(S(12), 0), text_ellipsize(lab, a.label.c(), view.w - S(311)).c(), th::text);
        RectF after(right - valW, y, valW, h);
        draw_text_in(c, val, after.offset(-valW - S(32), 0), text_ellipsize(val, a.before.c(), valW).c(), th::textDim, ALIGN_RIGHT);
        ui_icon(IC_ARROW_RIGHT, RectF(after.x - S(20), row.cy() - S(6), S(12), S(12)), th::textFaint);
        draw_text_in(c, val, after, text_ellipsize(val, a.after.c(), valW).c(), th::accentHi, ALIGN_RIGHT);
    }
    ui_scroll_end();
}

static void load_preset() {
    if (!lib.entries.n || !lib.changes.n) return;
    close_tool();
    use_setup(lib.target, ("Load preset  /  " + lib.entries[lib.selected].name).c());
    app_toast(("Loaded " + lib.entries[lib.selected].name).c(), th::good, true);
}

void presets_names(Vec<Str>& out) {
    read_library();
    for (const auto& p : lib.entries) out.push(p.name);
}

void preset_apply(int i) {
    if (i < 0 || i >= lib.entries.n) return;
    select_preset(i);
    if (lib.changes.n) load_preset();
    else app_toast(("Already using " + lib.entries[i].name).c());
}

void draw_presets(const RectF& r) {
    Canvas& c = app.canvas;
    float x = r.x + S(30), w = r.w - S(60);
    bool confirm = lib.action != BROWSE;
    bool enter = false;
    bool naming = ui.focus == ui_id("preset_name");
    for (int i = 0; i < ui.in.keys.n; i++) {
        const KeyEvent& k = ui.in.keys[i];
        if (!k.down || (k.lp & (1 << 30))) continue;
        if (k.vk == VK_ESCAPE) {
            if (confirm) lib.action = BROWSE;
            else close_tool();
            return;
        }
        if (confirm) continue;
        if (k.ctrl && k.vk == VK_RETURN) { load_preset(); return; }
        if (k.vk == VK_RETURN && naming) enter = true;
        if ((k.vk == VK_UP || k.vk == VK_DOWN) && lib.entries.n && (naming || !ui.keyNav || !ui.key)) {
            select_preset(rt_clamp(lib.selected + (k.vk == VK_DOWN ? 1 : -1), 0, lib.entries.n - 1));
            ui.in.keys[i].down = false;
        }
    }
    RectF bar(x, r.y + S(83), w, S(41));
    RectF save = bar.cut_right(S(177));
    bar.w -= S(12);
    if (confirm) {
        const SavedPreset& p = lib.entries[lib.selected];
        Font* f = F(FACE_BOLD, 17);
        Str msg = lib.action == REMOVE ? Str("Delete \"") + p.name + "\" permanently?" :
                  Str("Replace \"") + p.name + "\" with current settings and key bindings?";
        draw_text_in(c, f, RectF(x, bar.y, w, bar.h), text_ellipsize(f, msg.c(), w).c(), th::warn);
    } else {
        if (ui_textbox(ui_id("preset_name"), bar, &lib.name, NAME_LIMIT, false, "Name your current setup...")) lib.note.clear();
        if (ui_button(ui_id("save_preset"), save, "Save new", BTN_SECONDARY, !lib.name.trim().empty(), IC_PLUS) || enter)
            save_new();
    }
    RectF area(x, r.y + S(176), w, S(290));
    RectF foot(x, r.y + S(484), w, S(42));
    if (!lib.entries.n) {
        ui_icon(IC_PRESETS, RectF(area.cx() - S(22), area.cy() - S(78), S(44), S(44)), th::accent);
        draw_text_in(c, F(FACE_BOLD, 23), area.offset(0, -S(5)), "Save a setup to switch back to later", th::text, ALIGN_CENTER);
        draw_text_in(c, F(FACE_BODY, 16), area.offset(0, S(29)), "Give it a name above and select Save new. Each preset stores your game settings and keys.", th::textDim, ALIGN_CENTER);
        draw_text_in(c, F(FACE_BODY, 16), area.offset(0, S(55)), "Your mods and launcher preferences stay separate.", th::textDim, ALIGN_CENTER);
    } else {
        RectF list = area.cut_left(S(260));
        area.cut_left(S(16));
        heading(RectF(list.x, bar.b(), list.w, S(52)), Str::fmt("SAVED  /  %d", lib.entries.n).c());
        draw_library(list);
        RectF title(area.x, bar.b(), area.w, S(52));
        if (lib.keyChanges && !confirm) {
            Str label = Str::fmt("Include bindings (%d)", lib.keyChanges);
            if (ui_checkbox(ui_id("include_keys"), title.cut_right(S(176)), &lib.includeKeys, label.c())) preview();
        }
        int n = lib.changes.n;
        heading(title, Str::fmt("%d CHANGE%s", n, n == 1 ? "" : "S").c());
        draw_preview(area);
        if (confirm) {
            bool del = lib.action == REMOVE;
            if (ui_button(ui_id("preset_confirm"), foot.cut_right(S(190)), del ? "Delete preset" : "Replace preset",
                          del ? BTN_DANGER : BTN_PRIMARY)) { confirm_change(); return; }
            foot.cut_right(S(10));
            if (ui_button(ui_id("preset_cancel"), foot.cut_right(S(120)), "Cancel")) lib.action = BROWSE;
        } else {
            if (ui_button(ui_id("preset_delete"), foot.cut_left(S(110)), "Delete", BTN_GHOST, true, IC_TRASH))
                lib.action = REMOVE;
            foot.cut_left(S(10));
            if (ui_button(ui_id("preset_replace"), foot.cut_left(S(129)), "Update", BTN_SECONDARY, n || lib.keyChanges, IC_REFRESH))
                lib.action = REPLACE;
            if (ui_button(ui_id("preset_load"), foot.cut_right(S(174)), "Load preset", BTN_PRIMARY, n > 0, IC_ARROW_RIGHT)) {
                load_preset();
                return;
            }
        }
    }
    if (lib.action != BROWSE) {
        draw_text_in(c, F(FACE_BODY, 15), foot, "Esc   Cancel", th::textDim);
    } else {
        Font* f = F(FACE_BODY, 15);
        const char* hint = lib.entries.n ? "Ctrl Enter   Load       Ctrl Z   Undo after loading" : "Esc   Close";
        draw_text_in(c, f, foot.inset(S(8), 0), lib.note.empty() ? hint : text_ellipsize(f, lib.note.c(), foot.w - S(16)).c(),
                     lib.note.empty() ? th::textDim : lib.error ? th::warn : th::good, ALIGN_CENTER);
    }
}
