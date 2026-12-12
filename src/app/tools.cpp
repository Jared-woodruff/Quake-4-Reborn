// tools.cpp - shared profile tools and their window chrome.
#include "app/tools.h"

static float S(float v) { return app.s * v; }
static Font* F(int face, float sz) { return font_get(face, f_iround(S(sz))); }

const char* mode_name(int mode) {
    return mode == DM_FULLSCREEN ? "Fullscreen" : mode == DM_BORDERLESS ? "Borderless" : "Windowed";
}

Str rate_label(int hz) { return hz > 0 ? Str::fmt("%d Hz", hz) : Str("Desktop"); }

Setup current_setup() { return { app.profile, app.borderless }; }

// A missing cvar reads as the game's default. Make that value explicit
// when rolling back an edit that may already have reached Quake4Config.cfg.
Setup resolve_setup(const Setup& from, const Setup& saved, bool includeKeys) {
    Setup out = from;
    out.borderless = saved.borderless;
    Vec<const char*> names;
    q4_managed_cvars(names);
    for (int i = 0; i < names.n; i++) {
        const char* key = names[i];
        const char* v = saved.profile.get(key);
        if (v) out.profile.set(key, v);
        else if (from.profile.get(key)) {
            const Setting* st = q4_setting(key);
            if (st && st->def) out.profile.set(key, st->def);
        }
    }
    if (includeKeys && saved.profile.has_binds()) {
        Vec<KeyBind> keys;
        saved.profile.binds(keys);
        out.profile.set_binds(keys);
    }
    return out;
}

namespace {
struct EditStep { Setup setup; Str label; };
struct EditHistory {
    Vec<EditStep> steps;
    int at = 0;
    u32 editing = 0;
    bool restoring = false;
};
EditHistory history;
}

void history_reset() {
    history.steps.clear();
    history.at = 0;
    history.editing = 0;
}

void history_frame() {
    if (!history.steps.n) history.steps.push({ current_setup(), "" });
    if (history.editing && ui.active != history.editing && ui.focus != history.editing)
        history.editing = 0;
    if (app.findRow && (ui.in.pressed[0] || ui.in.wheel || ui.time >= app.findUntil)) {
        app.findRow = 0;
        app.findPending = false;
    }
    if (app.findRow) ui.request_frames();
}

void history_record(const char* description, u32 edit) {
    if (history.restoring || !history.steps.n) return;
    Vec<EditStep>& steps = history.steps;
    const Setup& last = steps[history.at].setup;
    if (last.borderless == app.borderless && last.profile.cfg.text() == app.profile.cfg.text()) return;
    steps.resize(history.at + 1);
    // All samples during one drag or one visit to a text field form a step.
    if (edit && edit == history.editing) {
        steps[history.at].setup = current_setup();
        const Setup& prev = steps[history.at - 1].setup;
        if (prev.borderless == app.borderless && prev.profile.cfg.text() == app.profile.cfg.text()) {
            steps.pop();
            history.at--;
            edit = 0;
        }
    } else {
        if (steps.n == 33) steps.remove(0);
        steps.push({ current_setup(), description });
        history.at = steps.n - 1;
    }
    history.editing = edit;
}

void use_setup(const Setup& next, const char* description) {
    app.profile = next.profile;
    if (app.borderless != next.borderless) {
        app.borderless = next.borderless;
        app_save_options();
    }
    app_mark_dirty(description);
    app_refresh_issues();
    ui.request_frames();
}

void history_step(int delta) {
    int next = history.at + delta;
    if (next < 0 || next >= history.steps.n) return;
    const Str& label = history.steps[rt_max(next, history.at)].label;
    history.at = next;
    history.editing = 0;
    history.restoring = true;
    Setup target = resolve_setup(current_setup(), history.steps[next].setup, true);
    if (!history.steps[next].setup.profile.has_binds() && app.profile.has_binds())
        target.profile.set_binds(app.defaultBinds);
    use_setup(target, label.c());
    history.restoring = false;
    app.toasts.clear();
    app_toast(((delta < 0 ? "Undid " : "Redid ") + label).c(), th::good);
}

bool history_visible() { return history.steps.n > 1 && !app.modal && !ui.modal; }

RectF history_rect() {
    // Leave the title, development version and F1 shortcut room on narrow windows.
    return RectF(rt_max(S(418), app.bw * 0.5f - S(120)), S(6), S(240), S(32));
}

void draw_history() {
    if (!history_visible()) return;
    RectF box = history_rect();
    bool enabled = !ui.capturing && !ui.popupId && !ui.focus;
    for (int i = 0; i < 2; i++) {
        RectF b = box.cut_left(S(120)).inset(S(2), 0);
        bool can = enabled && (i ? history.at + 1 < history.steps.n : history.at > 0);
        bool hover = can && ui.hover(b);
        if (hover) {
            ui.cursor = 1;
            app.canvas.fill_chamfer(b, S(5), col_alpha(th::accent, 0.1f));
        }
        u32 col = !can ? th::lineStrong : hover ? th::accentHi : th::textDim;
        ui_icon(i ? IC_REDO : IC_UNDO, RectF(b.x + S(6), b.cy() - S(8), S(16), S(16)), col);
        draw_text_in(app.canvas, F(FACE_BOLD, 14), b.inset(S(27), 0), i ? "Redo" : "Undo", col);
        draw_text_in(app.canvas, F(FACE_MONO, 12), b.inset(S(8), 0), i ? "Ctrl Y" : "Ctrl Z",
                     can ? th::textFaint : col, ALIGN_RIGHT);
        if (hover && ui.in.pressed[0]) history_step(i ? 1 : -1);
    }
}

bool tool_modal() {
    return app.modal == MODAL_HUB || app.modal == MODAL_ENGINE || app.modal == MODAL_FIND || app.modal == MODAL_PRESETS || app.modal == MODAL_STUDIO ||
           app.modal == MODAL_ATMOSPHERE || app.modal == MODAL_SHORTCUTS;
}

void open_tool(int modal) {
    app.modal = modal;
    app.modalT = 0;
    app.toasts.clear();
    ui.modal = true;
    ui.focus = ui.active = ui.popupId = ui.capturing = 0;
    ui.in.pressed[0] = false;   // opening click belongs to the navigation rail
    ui.editing = 0;
    if (modal == MODAL_ENGINE) engine_begin();
    else if (modal == MODAL_STUDIO) studio_begin();
    else if (modal == MODAL_ATMOSPHERE) atmosphere_begin();
    else if (modal == MODAL_FIND) find_begin();
    else if (modal == MODAL_PRESETS) presets_begin();
    ui.visibleFocus = ui.focus;
    ui.request_frames();
}

void close_tool() {
    if (app.modal == MODAL_ENGINE) engine_end();
    if (app.modal == MODAL_STUDIO) studio_end();
    if (app.modal == MODAL_ATMOSPHERE) atmosphere_end();
    app.modal = MODAL_NONE;
    ui.focus = ui.active = 0;
    ui.request_frames();
}

void draw_tool_links(float top, float width, float height) {
    Canvas& c = app.canvas;
    bool compact = width < S(200);
    float x = compact ? S(19) : S(25);
    static const int icons[] = {IC_CHIP,IC_SEARCH,IC_PRESETS};
    static const char* const labels[] = {"openQ4","Find","Presets"};
    static const char* const keys[] = {"Ctrl E","Ctrl F","Ctrl P"};
    for (int i = 0; i < COUNTOF(icons); i++) {
        RectF b(S(10), top + i * height, width - S(24), height - S(3));
        bool hov = ui.hover(b) && !ui.capturing && !ui.popupId;
        float a = ui.approach(ui_id("tools", i), 0, hov ? 1.0f : 0.0f, 16);
        bool engine = i == 0;
        u32 accent = app.oqNeedsSetup ? th::warn : th::accent;
        if (engine) {
            c.fill_chamfer_grad_v(b,S(6),col_alpha(accent,0.10f),col_alpha(accent,0.035f));
            c.stroke_chamfer(b,S(6),1,col_alpha(accent,0.38f + 0.45f*a));
        }
        if (a > 0) c.fill_chamfer(b, S(6), col_alpha(th::accent, 0.10f * a));
        u32 col = col_lerp(engine ? th::text : th::textDim, th::accentHi, a);
        ui_icon(icons[i], RectF(x, b.cy() - S(9), S(18), S(18)), engine ? accent : col);
        draw_text_in(c, F(FACE_BOLD, compact ? 15.0f : 16.0f), RectF(compact ? S(47) : S(60), b.y, S(74), b.h),
                     labels[i], col, ALIGN_LEFT, S(0.4f));
        draw_text_in(c, F(FACE_MONO, compact ? 12.0f : 13.0f), b.inset(S(8), 0),
                     keys[i], hov ? col : engine ? th::textDim : th::textFaint, ALIGN_RIGHT);
        if (hov) {
            ui.cursor = 1;
            if (ui.in.pressed[0]) {
                if (engine) open_oq_settings();
                else open_tool(i == 1 ? MODAL_FIND : MODAL_PRESETS);
            }
        }
    }
}

void draw_shortcuts(const RectF& r) {
    for (int i = 0; i < ui.in.keys.n; i++) {
        const KeyEvent& k = ui.in.keys[i];
        if (!k.down || (k.lp & (1 << 30))) continue;
        if (k.vk == VK_ESCAPE || k.vk == VK_F1) { close_tool(); return; }
        if (k.ctrl && (k.vk == 'F' || k.vk == 'K')) { open_tool(MODAL_FIND); return; }
        if (k.ctrl && k.vk == 'E') { open_oq_settings(); return; }
        if (k.ctrl && k.vk == 'P') { open_tool(MODAL_PRESETS); return; }
    }
    Canvas& c = app.canvas;
    static const struct Shortcut { const char* key; const char* label; } entries[] = {
        { "Ctrl  1 - 9", "Go to a sidebar page" }, { "Ctrl  Tab", "Next page" },
        { "F3", "Open Play Hub" }, { "Esc", "Close a menu or go Home" },
        { "Ctrl  Z", "Undo the last change" }, { "Ctrl  Y", "Redo the last change" },
        { "Ctrl  S", "Save settings now" }, { "Ctrl  A", "Select all text in a field" },
        { "Ctrl  F", "Find a setting or binding" }, { "Ctrl  D", "Pin or unpin a result" },
        { "Up  /  Down", "Move through results" }, { "Enter", "Open the selected result" },
        { "Ctrl  P", "Compare saved presets" }, { "Up  /  Down", "Choose a preset" },
        { "Enter", "Save the named setup" }, { "Ctrl  Enter", "Load the selected preset" }
    };
    const char* groups[] = { "Navigation", "Editing", "Find", "Presets" };
    for (int group = 0; group < 4; group++) {
        float x = r.x + S(32 + (group / 2) * 375.0f);
        float y = r.y + S(83 + (group % 2) * 171.0f);
        ui_section(x, y, S(348), groups[group]);
        for (int j = 0; j < 4; j++) {
            const Shortcut& entry = entries[4 * group + j];
            RectF row(x, y + S(26 + j * 32.0f), S(347), S(30));
            draw_text_in(c, F(FACE_BODY, 16), row, entry.label, th::text);
            Font* font = F(FACE_MONO, 14);
            float w = rt_max(S(48), text_width(font, entry.key) + S(22));
            RectF cap(row.r() - w, row.y + S(3), w, S(24));
            c.fill_chamfer(cap, S(4), rgba(30, 39, 29));
            c.stroke_chamfer(cap, S(4), 1, col_alpha(th::olive, 0.62f));
            draw_text_in(c, font, cap, entry.key, th::accentHi, ALIGN_CENTER);
        }
    }
    RectF footer = r.inset(S(32), 0);
    footer = footer.cut_bottom(S(74));
    c.fill_rect(RectF(footer.x, footer.y, footer.w, 1), th::lineStrong);
    draw_text_in(c, F(FACE_BODY, 15), footer, "Esc   Close help", th::textDim);
    if (ui_button(ui_id("help_oq"), RectF(footer.r() - S(492), footer.cy() - S(19), S(176), S(38)),
                  "openQ4   Ctrl E", BTN_SECONDARY, true, IC_CHIP)) { open_oq_settings(); return; }
    if (ui_button(ui_id("help_preset"), RectF(footer.r() - S(304), footer.cy() - S(19), S(140), S(38)),
                  "Presets", BTN_SECONDARY, true, IC_PRESETS)) open_tool(MODAL_PRESETS);
    if (ui_button(ui_id("help_find"), RectF(footer.r() - S(152), footer.cy() - S(19), S(152), S(38)),
                  "Find", BTN_PRIMARY, true, IC_SEARCH)) open_tool(MODAL_FIND);
}
