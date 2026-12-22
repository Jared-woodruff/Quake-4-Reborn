// tools.cpp - undo history, and opening and closing the tool dialogs.
#include "app/tools.h"
#include "app/hub.h"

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
struct EditStep {
    Setup setup;
    Str label;
    bool (*also)(int delta, int arg) = 0;
    int arg = 0;
};
struct EditHistory {
    Vec<EditStep> steps;
    int at = 0, mark = 0, frameMark = 0;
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
    history.frameMark = history.mark;
    if (!history.steps.n) history.steps.push({ current_setup(), "" });
    if (history.editing && ui.active != history.editing && ui.focus != history.editing && !(ui.keyNav && ui.key == history.editing))
        history.editing = 0;
    if (app.findRow && (ui.in.pressed[0] || ui.in.wheel || ui.time >= app.findUntil)) {
        app.findRow = 0;
        app.findPending = false;
    }
    if (app.findRow) ui.request_frames();
}

static void push_step(const char* description) {
    Vec<EditStep>& steps = history.steps;
    steps.resize(history.at + 1);
    if (steps.n == 33) steps.remove(0);
    steps.push({ current_setup(), description });
    history.at = steps.n - 1;
    history.mark++;
}

void history_also(int mark, const char* label, bool (*fn)(int delta, int arg), int arg) {
    if (!history.steps.n) return;
    if (history.mark == mark) push_step(label);      // no setting changed: a step of its own
    history.steps[history.at].also = fn;
    history.steps[history.at].arg = arg;
}

// Without the value in the steps, Undo would take it for one that was never set and write the default.
void history_learn(const char* cvar, const char* value) {
    for (EditStep& s : history.steps)
        if (!s.setup.profile.get(cvar)) s.setup.profile.set(cvar, value);
}

void history_record(const char* description, u32 edit) {
    if (history.restoring || !history.steps.n) return;
    Vec<EditStep>& steps = history.steps;
    const Setup& last = steps[history.at].setup;
    if (last.borderless == app.borderless && last.profile.cfg.text() == app.profile.cfg.text()) return;
    // All samples during one drag or one visit to a text field form a step.
    if (edit && edit == history.editing) {
        steps.resize(history.at + 1);
        steps[history.at].setup = current_setup();
        const Setup& prev = steps[history.at - 1].setup;
        if (prev.borderless == app.borderless && prev.profile.cfg.text() == app.profile.cfg.text()) {
            steps.pop();
            history.at--;
            edit = 0;
        }
    } else push_step(description);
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
    EditStep& crossed = history.steps[rt_max(next, history.at)];
    if (crossed.also && !crossed.also(delta, crossed.arg)) return;      // it said why
    Str label = crossed.label;
    history.at = next;
    history.mark++;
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
bool history_can(int delta) {
    int to = history.at + delta;
    return to >= 0 && to < history.steps.n && !ui.capturing && !ui.popupId && !ui.focus;
}
int history_mark() { return history.mark; }
int history_undo_mark() { return history.mark != history.frameMark ? history.mark : 0; }
const char* history_label(int delta) {
    int to = history.at + delta;
    return to >= 0 && to < history.steps.n ? history.steps[rt_max(to, history.at)].label.c() : 0;
}

bool tool_modal() {
    return app.modal == MODAL_ENGINE || app.modal == MODAL_FIND || app.modal == MODAL_PRESETS || app.modal == MODAL_STUDIO ||
           app.modal == MODAL_ATMOSPHERE || app.modal == MODAL_SHORTCUTS;
}

void open_tool(int modal) {
    app.modal = modal;
    app.modalT = 0;
    app.toasts.clear();
    ui.modal = true;
    ui.focus = ui.active = ui.popupId = ui.capturing = ui.key = 0;
    ui.in.pressed[0] = false;   // opening click belongs to the navigation rail
    ui.in.chars.clear();        // and the Space that opened it isn't typed into its first field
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
    ui.focus = ui.active = ui.key = 0;
    ui.request_frames();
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
        { "Ctrl  1 - 9, 0", "Go to a page" }, { "Ctrl  Tab", "Next page" },
        { "F3", "Play Hub" }, { "Esc", "Close, or go Home" },
        { "Tab", "Next control" }, { "Arrows", "Move, or change a value" },
        { "Enter  /  Space", "Press the control" }, { "Page Up  /  Down", "Scroll the page" },
        { "Ctrl  K", "Find anything, and do it" }, { "Ctrl  D", "Pin a result in Find" },
        { "Ctrl  P", "Saved presets" }, { "Ctrl  Enter", "Load the selected preset" },
        { "Ctrl  Z", "Undo the last change" }, { "Ctrl  Y", "Redo it" },
        { "Ctrl  S", "Save settings now" }, { "Ctrl  E", "Engine setup" }
    };
    const char* groups[] = { "Getting around", "Any control", "Find and presets", "Changes" };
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
    if (ui_button(ui_id("help_more"), RectF(footer.r() - S(320), footer.cy() - S(19), S(156), S(38)),
                  "Fix a problem", BTN_SECONDARY, true, IC_INFO)) { hub_open(hub::HELP); return; }
    if (ui_button(ui_id("help_find"), RectF(footer.r() - S(152), footer.cy() - S(19), S(152), S(38)),
                  "Find", BTN_PRIMARY, true, IC_SEARCH)) open_tool(MODAL_FIND);
}
