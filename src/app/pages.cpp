// pages.cpp - the launcher's pages: play, optimizer, the settings pages,
// key bindings, mods and the launcher's own options. Immediate mode: every
// page lays itself out and draws every frame.
#include "app/tools.h"
#include "app/hub.h"
#include "app/preview.h"
#include "core/fs.h"
#include "core/log.h"
#include "core/pk4.h"
#include "game/q4atmosphere.h"
#include "resource.h"

static float S(float v) { return v * app.s; }
static Font* F(int face, float sz, int weight = 0) { return font_get(face, f_iround(sz * app.s), weight); }

static const float ROW_H = 46;
static const float ROW_H2 = 54;       // with a second line under the label

// ============================================================ titles
const char* page_title(int p) {
    switch (p) {
    case P_HOME: return "Home";
    case P_HUB: return "Play Hub";
    case P_OPTIMIZE: return "Optimize";
    case P_DISPLAY: return "Display";
    case P_GRAPHICS: return "Graphics";
    case P_AUDIO: return "Audio";
    case P_CONTROLS: return "Controls";
    case P_GAMEPLAY: return "Gameplay";
    case P_MODS: return "Mods";
    case P_SETTINGS: return "Launcher";
    }
    return "";
}

const char* page_subtitle(int p) {
    switch (p) {
    case P_HUB: return "Missions, saves, mods and everything around the game.";
    case P_OPTIMIZE: return "Review fixes and recommendations for your hardware.";
    case P_DISPLAY: return "Resolution, window mode, anti-aliasing and field of view.";
    case P_GRAPHICS: return "Texture quality, lighting, shadows and visual effects.";
    case P_AUDIO: return "Volume, OpenAL and EAX surround sound.";
    case P_CONTROLS: return "Mouse, movement and key bindings.";
    case P_GAMEPLAY: return "HUD, crosshair, weapon handling and your multiplayer name.";
    case P_MODS: return "Remaster textures, manage asset packs and launch installed mods.";
    case P_SETTINGS: return "How the launcher protects your settings and starts the game.";
    }
    return "";
}

// The sections of the list on screen, as last frame laid them out: the tabs
// under the page's title jump to them, and the lit one follows the scrolling.
struct Mark { Str title; float y; };
static Vec<Mark> g_marks, g_nextMarks;
static int g_marksPage = -1;
static float g_viewH = 0, g_contentH[P_COUNT];

static void section_tabs(const RectF& r) {
    float scroll = app.scroll[app.page], end = rt_max(0.0f, g_contentH[app.page] - g_viewH);
    int on = 0;
    const char* labels[16];
    int n = rt_min(g_marks.n, (int)COUNTOF(labels));
    for (int i = 0; i < n; i++) {
        if (g_marks[i].y <= scroll + S(60)) on = i;
        labels[i] = g_marks[i].title.c();
    }
    // the last sections of a list can't reach the top: the bottom belongs to the one that was asked for
    static int asked = -1, askedPage = -1;
    if (askedPage != app.page) { asked = -1; askedPage = app.page; }
    if (end > 0 && scroll >= end - 1) on = asked >= on && asked < n ? asked : n - 1;
    int go = ui_tabs(ui_id("sections", app.page), r, labels, n, on);
    if (go < 0) return;
    ui.anim(ui_id("page_scroll", app.page), 1) = rt_clamp(g_marks[go].y - S(6), 0.0f, end);
    asked = go;
    ui.request_frames();
}

float page_heading(const RectF& r, int p, float keep) {
    Font* tf = F(FACE_DISPLAY, 26, FW_BOLD);
    Font* sf = F(FACE_BODY, 16);
    float w = draw_text(app.canvas, tf, r.x, r.y - S(2), Str(page_title(p)).upper().c(), th::text, S(4));
    float x = r.x + w + S(16), room = r.r() - keep - x;
    if (room > S(120))
        draw_text(app.canvas, sf, x, r.y - S(2) + tf->ascent - sf->ascent, text_ellipsize(sf, page_subtitle(p), room).c(), th::textFaint);
    return S(37);
}

static float page_header(const RectF& r, int p) {
    bool own = p == P_DISPLAY || p == P_GRAPHICS || p == P_MODS, packs = p == P_MODS;   // openQ4 has these too
    page_heading(r, p, own ? S(200) : 0);
    if (g_marksPage != p) { g_marks.clear(); g_marksPage = p; }
    section_tabs(RectF(r.x, r.y + S(35), r.w, S(32)));
    if (own && ui_button(ui_id("oq_page", p), RectF(r.r() - S(186), r.y - S(4), S(186), S(36)), packs ? "openQ4 packs" : "openQ4 settings",
                         BTN_GHOST, true, packs ? IC_MODS : IC_CHIP)) open_oq_settings(packs ? OQ_PACK_PAGE : OQ_MAIN_PAGE);
    return S(76);
}

// ============================================================ value labels
static int slider_decimals(const Setting& s) {
    if ((s.flags & SF_INT) || s.step >= 1) return 0;
    if (s.step >= 0.099f) return 1;
    return 2;
}

static Str slider_text(const Setting& s, float v) {
    if (s.flags & SF_PERCENT) return Str::fmt("%d%%", f_iround(v * 100));
    if (str_eq(s.id, "g_fov")) return Str::fmt("%d\xC2\xB0", f_iround(v));
    if (s.flags & SF_INT) return str_from_int(f_iround(v));
    int d = slider_decimals(s);
    Str out = str_from_float(v, d);
    if (d > 0 && out.find_char('.') < 0) { out += "."; for (int i = 0; i < d; i++) out += "0"; }
    return out;
}

struct NamedColor { const char* name; const char* value; u32 col; };
static const NamedColor XCOLORS[] = {
    { "White", "1 1 1", 0xFFFFFFFFu }, { "Red", "1 0 0", 0xFFFF2828u }, { "Orange", "1 0.5 0", 0xFFFF8000u },
    { "Yellow", "1 1 0", 0xFFFFF000u }, { "Green", "0 1 0", 0xFF28FF28u }, { "Cyan", "0 1 1", 0xFF00F0FFu },
    { "Blue", "0 0 1", 0xFF3250FFu }, { "Pink", "1 0 0.5", 0xFFFF288Cu },
};

static int color_index(const char* v) {
    Vec<Str> t;
    q4_tokenize(v, t);
    if (t.n < 3) return -1;
    Str rgb = Str::fmt("%s %s %s", t[0].c(), t[1].c(), t[2].c());
    for (int i = 0; i < COUNTOF(XCOLORS); i++) if (q4_value_eq(rgb.c(), XCOLORS[i].value)) return i;
    return -1;
}

Str setting_value_label(const Setting& s, const char* v) {
    if (!v) v = "";
    switch (s.kind) {
    case SK_TOGGLE: {
        bool on = Str(v).to_float() != 0;
        if (s.flags & SF_INVERT) on = !on;
        return Str(on ? "On" : "Off");
    }
    case SK_CHOICE:
        for (const Choice* ch = s.choices; ch && ch->value; ch++)
            if (q4_value_eq(ch->value, v)) return Str(ch->label);
        return Str(*v ? v : "-");
    case SK_SLIDER: return *v ? slider_text(s, Str(v).to_float()) : Str("-");
    case SK_COLOR: {
        int i = color_index(v);
        return i >= 0 ? Str(XCOLORS[i].name) : Str(*v ? v : "-");
    }
    default: return *v ? str_from_acp(v) : Str("(empty)");   // a name is in the system code page, as the game reads it
    }
}

static bool setting_differs(const Setting& st) {
    if (!st.rec || !*st.rec) return false;
    if (st.kind == SK_BUNDLE) {
        int m = q4_bundle_match(app.profile, st.bundle);
        return m < 0 || !str_ieq(st.bundle[m].label, st.rec);
    }
    if (st.flags & SF_ATLEAST) return app.profile.fvalue(st.id) < Str(st.rec).to_float();
    return !q4_value_eq(app.profile.value(st.id).c(), st.rec);
}

static void set_recommended(const Setting& st) {
    if (!st.rec || !*st.rec) return;
    if (st.kind != SK_BUNDLE) { app.profile.set(st.id, st.rec); return; }
    for (int i = 0; st.bundle[i].label; i++)
        if (str_ieq(st.bundle[i].label, st.rec)) q4_bundle_apply(app.profile, st.bundle[i]);
}

static void apply_recommended(const Setting& st) {
    set_recommended(st);
    app_mark_dirty(st.label);
}

// ============================================================ flow layout
struct Flow {
    RectF view;          // visible area (scroll viewport)
    float x = 0, w = 0;  // content column
    float y = 0, y0 = 0; // cursor / content origin
    bool first = true;
};

static bool flow_visible(const Flow& f, float y, float h) { return y + h >= f.view.y - 2 && y <= f.view.b() + 2; }
static float ctrl_width(const Flow& f) { return rt_clamp(f.w * 0.46f, S(236), S(400)); }

static void flow_section(Flow& f, const char* title, bool tab = true) {
    f.y += f.first ? S(12) : S(26);
    f.first = false;
    if (tab) { Mark m; m.title = Str(title).upper(); m.y = f.y - f.y0; g_nextMarks.push(m); }
    if (flow_visible(f, f.y, S(20))) ui_section(f.x + S(18), f.y, f.w - S(36), title);
    f.y += S(26);
}

static void set_intel_setting(const Setting* st) { app.intel = st; app.intelTitle.clear(); app.intelText.clear(); app.intelView.clear(); app.intelPack = -1; }
static void set_intel_text(const char* title, const char* text, const char* view = "") {
    app.intel = 0;
    app.intelTitle = title;
    app.intelText = text;
    app.intelView = view;
    app.intelPack = -1;
}
// While the pointer heads for the panel it crosses other rows: they wait.
static bool intel_locked() {
    static float px = 0, py = 0, until = 0, at = -1;
    if (at != ui.time) {
        at = ui.time;
        float dx = ui.in.mx - px, dy = f_abs(ui.in.my - py);
        if (dx > S(1.0f) && dx > dy * 0.7f) until = ui.time + 0.20f;
        else if (dy > S(1.0f)) until = 0;
        px = ui.in.mx;
        py = ui.in.my;
    }
    bool locked = !app.headless && ui.time < until && (app.intel || !app.intelTitle.empty() || app.intelPack >= 0);
    if (locked) ui.request_frames();
    return locked;
}
static void set_intel_pack(int i) { app.intel = 0; app.intelTitle.clear(); app.intelText.clear(); app.intelView.clear(); app.intelPack = i; }

// Locate the row before off-screen culling, even on an unmeasured page.
// The next frame clamps the position against the freshly measured list.
static void reveal_row(const Flow& f, float h, u32 id) {
    if (!app.findPending || app.findRow != id) return;
    float pos = rt_max(0.0f, f.y - f.y0 - (f.view.h - h) * 0.4f);
    app.scroll[app.page] = ui.anim(ui_id("page_scroll", app.page), 1) = pos;
    app.findPending = false;
    ui.request_frames();
}

// Draws a row (hover highlight, label, badge, hint) and returns the control
// rectangle at its right. Advances the flow.
static RectF row_frame(Flow& f, float h, u32 id, const char* label, const char* hint, bool dot,
                       const char* badge, u32 badgeCol, float ctrlW, float ctrlH, bool* hovered) {
    RectF row(f.x + S(4), f.y, f.w - S(8), h);
    f.y += h;
    Canvas& c = app.canvas;
    bool found = app.findRow == id;
    bool hov = app.findRow ? found : ui.hover(row) || ui.has_key(row);
    if (found) {
        c.fill_chamfer(row.inset(S(2)), S(5), col_alpha(th::accent, 0.08f));
        c.stroke_chamfer(row.inset(S(2)), S(5), 1, col_alpha(th::accent, 0.48f));
    }
    float band = rt_min(h, S(hint ? ROW_H2 : ROW_H));
    if (hovered) *hovered = hov && !intel_locked();
    float ht = ui.approach(id, 7, hov ? 1.0f : 0.0f, 12);
    if (ht > 0.01f) {
        c.fill_grad_h(row, col_alpha(th::accent, 0.105f * ht), col_alpha(th::accent, 0.02f * ht));
        float bar = (band - S(18)) * ht;
        c.fill_rect(RectF(row.x, row.y + (band - bar) * 0.5f, S(2.5f), bar), col_alpha(th::accent, 0.95f * ht));
    }
    Font* lf = F(FACE_BOLD, 17);
    float lx = row.x + S(20) + S(3) * ht;
    float ly = hint ? row.y + band * 0.5f - S(19) : row.y + band * 0.5f - (lf->ascent - lf->capHeight * 0.5f);
    float maxw = row.w - ctrlW - S(46);
    Str lab = text_ellipsize(lf, label, badge ? maxw - ui_badge_width(badge) - S(8) : maxw);
    float tw = draw_text(c, lf, lx, ly, lab.c(), col_lerp(rgba(224, 230, 216), th::text, ht));
    if (dot) c.fill_circle(row.x + S(10), ly + lf->ascent - lf->capHeight * 0.5f, S(2.6f), th::warn);
    if (badge) ui_badge(lx + tw + S(10), ly + lf->ascent - lf->capHeight * 0.5f - S(9), badge, badgeCol);
    if (hint) {
        Font* hf = F(FACE_BODY, 14);
        draw_text(c, hf, lx, ly + S(22), text_ellipsize(hf, hint, maxw).c(), th::textFaint);
    }
    c.fill_rect(RectF(row.x + S(20), f_floor(row.b()) - 1, row.w - S(34), 1), rgba(255, 255, 255, 9));
    if (ctrlH <= 0) ctrlH = S(32);
    float cy = h > band + 1 ? row.y + S(9) : row.y + (h - ctrlH) * 0.5f;
    return RectF(row.r() - S(14) - ctrlW, cy, ctrlW, ctrlH);
}

static RectF option_row(Flow& f, const char* key, const char* label, const char* hint, const char* intel, float cw, float h = 0) {
    if (h <= 0) h = S(hint ? ROW_H2 : ROW_H);
    reveal_row(f, h, ui_id(key));
    if (!flow_visible(f, f.y, h)) { f.y += h; return RectF(); }
    bool hov;
    RectF ctrl = row_frame(f, h, ui_id(key), label, hint, false, 0, 0, cw, 0, &hov);
    if (hov) set_intel_text(label, intel, key);
    return ctrl;
}

// Switches sit at the row's right edge, their state to the left of them.
static RectF toggle_rect(const RectF& ctrl) { return RectF(ctrl.r() - S(46), ctrl.cy() - S(12), S(46), S(24)); }
static void toggle_label(const RectF& t, bool on) {
    draw_text_in(app.canvas, F(FACE_BOLD, 13), RectF(t.x - S(72), t.y - S(6), S(60), t.h + S(12)), on ? "ON" : "OFF",
                 on ? th::accentHi : th::textFaint, ALIGN_RIGHT, S(1.2f));
}

static bool option_toggle(Flow& f, const char* key, const char* label, const char* hint, const char* intel, bool* v) {
    RectF ctrl = option_row(f, key, label, hint, intel, S(130));
    if (ctrl.w <= 0) return false;
    RectF t = toggle_rect(ctrl);
    bool ch = ui_toggle(ui_id(key, 1), t, v);
    toggle_label(t, *v);
    return ch;
}

// ============================================================ setting controls
static bool seg_fits(const char* const* labels, int n, float w) {
    if (n > 5) return false;
    Font* f = F(FACE_BOLD, 14);
    float sw = w / n;
    for (int i = 0; i < n; i++)
        if (text_width(f, Str(labels[i]).upper().c(), S(1)) + S(16) > sw) return false;
    return true;
}

static void setting_control(const Setting& st, const RectF& ctrl) {
    Canvas& c = app.canvas;
    Profile& p = app.profile;
    u32 id = ui_id(st.id, 3);
    switch (st.kind) {
    case SK_TOGGLE: {
        bool on = q4_toggle_on(st, p);
        RectF t = toggle_rect(ctrl);
        if (ui_toggle(id, t, &on)) { q4_toggle_set(st, p, on); app_mark_dirty(st.label); }
        toggle_label(t, on);
        break;
    }
    case SK_CHOICE: {
        if (!st.choices || !st.choices[0].value) break;
        const char* labels[24];
        int n = 0, sel = -1;
        Str cur = p.value(st.id);
        for (const Choice* ch = st.choices; ch && ch->value && n < COUNTOF(labels); ch++, n++) {
            labels[n] = ch->label;
            if (sel < 0 && q4_value_eq(ch->value, cur.c())) sel = n;
        }
        if (seg_fits(labels, n, ctrl.w)) {
            if (ui_segmented(id, ctrl, labels, n, &sel) && sel >= 0 && sel < n) { p.set(st.id, st.choices[sel].value); app_mark_dirty(st.label); }
        } else {
            Vec<Str> items;
            for (int i = 0; i < n; i++) items.push(Str(labels[i]));
            Str ph = Str::fmt("Custom (%s)", cur.c());
            if (ui_dropdown(id, ctrl, items, &sel, ph.c()) && sel >= 0 && sel < n) { p.set(st.id, st.choices[sel].value); app_mark_dirty(st.label); }
        }
        break;
    }
    case SK_SLIDER: {
        float v = p.fvalue(st.id);
        Str t = slider_text(st, v);
        if (ui_slider(id, ctrl, &v, st.minv, st.maxv, st.step, t.c())) {
            if (st.flags & SF_INT) p.set_int(st.id, f_iround(v));
            else p.set(st.id, str_from_float(v, slider_decimals(st) + 1).c());
            app_mark_dirty(st.label, id);
        }
        break;
    }
    case SK_TEXT: {
        Str v = str_from_acp(p.value(st.id).c());   // the game reads its config in the system code page
        bool colors = str_eq(st.id, "ui_name");
        if (ui_textbox(id, ctrl, &v, 40, colors, "")) { p.set(st.id, str_to_acp(v.c()).c()); app_mark_dirty(st.label, id); }
        break;
    }
    case SK_BUNDLE: {
        const char* labels[8];
        int n = 0;
        for (; st.bundle[n].label && n < 8; n++) labels[n] = st.bundle[n].label;
        int sel = q4_bundle_match(p, st.bundle);
        if (ui_segmented(id, ctrl, labels, n, &sel) && sel >= 0) { q4_bundle_apply(p, st.bundle[sel]); app_mark_dirty(st.label); }
        break;
    }
    case SK_COLOR: {
        int sel = color_index(p.value(st.id).c());
        float sz = S(24), gap = S(10);
        float x = ctrl.r() - S(4) - (sz + gap) * COUNTOF(XCOLORS) + gap;
        for (int i = 0; i < COUNTOF(XCOLORS); i++) {
            RectF sw(x, ctrl.cy() - sz * 0.5f, sz, sz);
            u32 sid = ui_id2(id, i);
            bool hv;
            if (ui_hit(sid, sw.inset(-S(4)), &hv, true, 5) && sel != i) {
                p.set(st.id, Str::fmt("%s 1", XCOLORS[i].value).c());
                app_mark_dirty(st.label);
                sel = i;
            }
            float ht = ui.approach(sid, 0, hv ? 1.0f : 0.0f, 14);
            if (sel == i) {
                c.glow_rect(sw.inset(S(2)), S(11), col_alpha(XCOLORS[i].col, 0.5f));
                c.stroke_chamfer(sw.inset(-S(4)), S(6), S(1.5f), th::text, 0x5);
            } else if (ht > 0) {
                c.stroke_chamfer(sw.inset(-S(4)), S(6), 1, col_alpha(th::lineStrong, ht), 0x5);
            }
            c.fill_chamfer(sw, S(5), XCOLORS[i].col, 0x5);
            c.fill_rect(RectF(sw.x + S(5), sw.y, sw.w - S(10), 1), rgba(255, 255, 255, 90));
            x += sz + gap;
        }
        break;
    }
    }
}

// The recommended value, one click away while the pointer is on the row.
static void best_chip(const Setting& st, const RectF& ctrl, float minX, bool over) {
    float t = ui.approach(ui_id(st.id, 9), 0, over ? 1.0f : 0.0f, 14);
    if (t < 0.02f) return;
    Canvas& c = app.canvas;
    Font* f = F(FACE_BOLD, 12);
    Str text = Str("USE ") + (st.kind == SK_BUNDLE ? Str(st.rec) : setting_value_label(st, st.rec)).upper();
    float w = text_width(f, text.c(), S(1)) + S(18), h = S(22);
    RectF r(ctrl.x - w - S(12) + S(6) * (1 - t), ctrl.cy() - h * 0.5f, w, h);
    if (r.x < minX) return;
    u32 id = ui_id(st.id, 10);
    bool hov, use = ui_hit(id, r, &hov, over, 5);
    float ht = ui.approach(id, 0, hov ? 1.0f : 0.0f, 16);
    c.fill_chamfer(r, S(5), col_alpha(th::warn, (0.13f + 0.75f * ht) * t), 0x5);
    c.stroke_chamfer(r, S(5), 1, col_alpha(th::warn, 0.75f * t), 0x5);
    draw_text_in(c, f, r, text.c(), col_alpha(col_lerp(th::warn, rgba(24, 16, 6), ht), t), ALIGN_CENTER, S(1));
    if (use) apply_recommended(st);
}

static void setting_row(Flow& f, const Setting& st) {
    float h = S(ROW_H);
    reveal_row(f, h, ui_id(st.id));
    if (!flow_visible(f, f.y, h)) { f.y += h; return; }
    bool custom = st.kind == SK_BUNDLE && q4_bundle_match(app.profile, st.bundle) < 0;
    const char* badge = custom ? "Custom" : ((st.flags & SF_MP) ? "MP" : 0);
    u32 bc = custom ? th::warn : th::info;
    RectF row(f.x + S(4), f.y, f.w - S(8), h);
    bool hov, differs = setting_differs(st), over = ui.hover(row) || ui.has_key(row);
    RectF ctrl = row_frame(f, h, ui_id(st.id), st.label, 0, differs, badge, bc, st.kind == SK_TOGGLE ? S(130) : ctrl_width(f), 0, &hov);
    if (hov) set_intel_setting(&st);
    if (differs) best_chip(st, ctrl, f.x + S(24) + text_width(F(FACE_BOLD, 17), st.label) + (badge ? ui_badge_width(badge) + S(18) : S(12)), over);
    setting_control(st, ctrl);
}

typedef void (*GroupHook)(Flow& f, const char* group);

static void setting_groups(Flow& f, int pg, GroupHook after) {
    const char* group = 0;
    for (int i = 0; i < Q4_SETTING_COUNT; i++) {
        const Setting& st = Q4_SETTINGS[i];
        if (st.page != pg || (st.flags & SF_HIDDEN)) continue;
        if ((st.flags & SF_ADVANCED) && !app.showAdvanced && !app.findAdvanced) continue;
        if (!group || !str_eq(group, st.group)) {
            if (group && after) after(f, group);
            group = st.group;
            flow_section(f, group);
        }
        setting_row(f, st);
    }
    if (group && after) after(f, group);
}

// With openQ4 selected, this page still sets up the retail game.
static bool note_box(float x, float& y, float w, int icon, u32 col, const char* text, u32 closeId = 0);
static void retail_note(Flow& f, const char* where) {
    if (!app.oq.active) return;
    f.y += S(12);
    note_box(f.x + S(18), f.y, f.w - S(36), IC_INFO, th::info, (Str("These settings are for retail Quake 4. openQ4 is selected: ") + where).c());
}

static void advanced_link(Flow& f, int pg) {
    int n = 0;
    for (int i = 0; i < Q4_SETTING_COUNT; i++)
        if (Q4_SETTINGS[i].page == pg && (Q4_SETTINGS[i].flags & SF_ADVANCED) && !(Q4_SETTINGS[i].flags & SF_HIDDEN)) n++;
    if (!n) return;
    f.y += S(14);
    Font* lf = F(FACE_BOLD, 15);
    Str t = app.showAdvanced || app.findAdvanced ? Str("Hide advanced settings") : Str::fmt("Show %d advanced setting%s", n, n == 1 ? "" : "s");
    if (flow_visible(f, f.y, S(24)) && ui_link(ui_id("adv_link", pg), f.x + S(24), f.y, t.c(), lf, th::accent)) {
        app.showAdvanced = !(app.showAdvanced || app.findAdvanced);
        app.findAdvanced = false;
        app_save_options();
    }
    f.y += S(24);
}

// ============================================================ page frame
struct PageLayout { RectF list, side; bool hasSide = false; };

static PageLayout page_layout(const RectF& r, int page) {
    PageLayout L;
    RectF b = r;
    b.cut_top(page_header(r, page));
    L.hasSide = b.w >= S(760);
    if (L.hasSide) {
        // the picture grows with the window; the list keeps the width its rows need
        L.side = b.cut_right(rt_clamp(b.w * 0.37f, S(270), S(660)));
        b.cut_right(S(14));
    }
    L.list = b;
    return L;
}

static Flow list_begin(const PageLayout& L) {
    ui_panel(L.list, 12);
    RectF view = L.list.inset(S(2), S(8));
    float y0 = ui_scroll_begin(ui_id("page_scroll", app.page), view, &app.scroll[app.page], g_contentH[app.page]);
    Flow f;
    f.view = view;
    f.x = view.x + S(6);
    f.w = view.w - S(20);
    f.y = f.y0 = y0;
    g_viewH = view.h;
    g_nextMarks.clear();
    return f;
}

static void list_end(Flow& f) {
    f.y += S(16);
    g_contentH[app.page] = f.y - f.y0;
    ui_scroll_end();
    if (g_marks.n != g_nextMarks.n) ui.request_frames();
    g_marks = mv(g_nextMarks);
}

// ============================================================ intel panel
static float wrap_draw(float x, float y, float w, const char* text, Font* f, u32 col, float lh, int maxLines = 99) {
    Vec<Str> lines;
    text_wrap(f, text, w, lines);
    for (int i = 0; i < lines.n && i < maxLines; i++) {
        draw_text(app.canvas, f, x, y, lines[i].c(), col);
        y += lh;
    }
    return y;
}

// With closeId, the box has a close button; returns true when it is clicked.
static bool note_box(float x, float& y, float w, int icon, u32 col, const char* text, u32 closeId) {
    Canvas& c = app.canvas;
    Font* f = F(FACE_BODY, 15);
    Vec<Str> lines;
    text_wrap(f, text, w - S(closeId ? 76.0f : 44.0f), lines);
    float h = lines.n * S(20) + S(20);
    RectF r(x, y, w, h);
    c.fill_chamfer(r, S(6), col_alpha(col, 0.09f), 0x5);
    c.stroke_chamfer(r, S(6), 1, col_alpha(col, 0.35f), 0x5);
    ui_icon(icon, RectF(x + S(12), y + S(11), S(16), S(16)), col);
    for (int i = 0; i < lines.n; i++) draw_text(c, f, x + S(36), y + S(9) + i * S(20), lines[i].c(), th::text);
    bool closed = closeId && ui_icon_button(closeId, RectF(r.r() - S(34), y + S(5), S(28), S(28)), IC_CLOSE);
    y += h + S(10);
    return closed;
}

static float draw_pack_intel(float x, float y, float w, int idx) {
    Canvas& c = app.canvas;
    const PackInfo& p = app.packs.packs[idx];
    Font* body = F(FACE_BODY, 16);
    y = wrap_draw(x, y, w, p.name.c(), F(FACE_BOLD, 22), th::text, S(26), 2);
    y += S(6);
    c.fill_rect(RectF(x, y, S(36), S(2)), th::accent);
    y += S(14);
    if (p.description.empty()) y = wrap_draw(x, y, w, "This pack has no description.", body, th::textFaint, S(22), 1);
    else y = wrap_draw(x, y, w, p.description.c(), body, th::textDim, S(22), 7);
    y += S(14);
    Font* lab = F(FACE_BOLD, 12);
    Font* val = F(FACE_BODY, 15);
    auto kv = [&](const char* k, const char* v, u32 col) {
        draw_text(c, lab, x, y + S(2), k, th::textFaint, S(1.5f));
        draw_text_in(c, val, RectF(x + S(96), y - S(4), w - S(96), S(24)), text_ellipsize(val, v, w - S(100)).c(), col, ALIGN_RIGHT);
        y += S(26);
    };
    int pos = 0, on = 0;
    for (int i = 0; i < app.packs.packs.n; i++)
        if (app.packs.packs[i].enabled) { on++; if (i <= idx) pos++; }
    Str status = !p.problem.empty() ? Str("Can't be used") : (p.enabled ? Str::fmt("On, %d of %d", pos, on) : Str("Off"));
    kv("STATUS", status.c(), !p.problem.empty() ? th::bad : (p.enabled ? th::good : th::textDim));
    if (!p.version.empty()) kv("VERSION", p.version.c(), th::text);
    if (!p.author.empty()) kv("AUTHOR", p.author.c(), th::text);
    kv("SIZE", pack_size_text(p.size).c(), th::text);
    if (p.readable) {
        y += S(4);
        draw_text(c, lab, x, y + S(2), "CONTENTS", th::textFaint, S(1.5f));
        y += S(24);
        y = wrap_draw(x, y, w, pack_contents_text(p).c(), F(FACE_BODY, 15), th::textDim, S(20), 4);
    }
    y += S(12);
    if (!p.problem.empty()) note_box(x, y, w, IC_ERROR, th::bad, p.problem.c());
    if (p.addon) note_box(x, y, w, IC_INFO, th::info, "An add-on pack: Quake 4 loads it only for the maps it adds.");
    if (p.dds && p.problem.empty())
        note_box(x, y, w, IC_INFO, th::info, p.normals
                 ? "Has .dds normal maps: while it is on, Quake 4 loads textures and normal maps compressed, as Medium texture quality does."
                 : "Has .dds textures: while it is on, Quake 4 loads precompressed textures, as High texture quality does.");
    Font* mono = F(FACE_MONO, 13);
    draw_text(c, mono, x, y + S(10), text_ellipsize(mono, p.file.c(), w).c(), th::textFaint);
    return y + S(36);
}

static void side_panel(const RectF& r, const char* title, int icon) {
    Canvas& c = app.canvas;
    ui_panel(r, 12, th::panel2, th::line);
    RectF head(r.x, r.y, r.w, S(42));
    c.fill_chamfer(head, S(12), col_alpha(th::olive, 0.085f), 0x1);
    c.fill_rect(RectF(head.x, head.b() - 1, head.w, 1), th::line);
    ui_icon(icon, RectF(head.x + S(22), head.cy() - S(9), S(18), S(18)), th::accent);
    draw_text_in(c, F(FACE_BOLD, 15), RectF(head.x + S(52), r.y, head.w - S(54), head.h), title, th::text, ALIGN_LEFT, S(2.3f));
    ui_stripes(RectF(head.r() - S(55), head.cy() - S(4), S(33), S(8)), th::lineStrong);
}

// What the panel shows while no row is pointed at.
static const char* resting_view(int page) {
    switch (page) {
    case P_DISPLAY: return "all_screen";
    case P_GRAPHICS: return "all";
    case P_AUDIO: return "all_audio";
    case P_CONTROLS: return "all_keys";
    case P_GAMEPLAY: return "all_game";
    case P_MODS: return "all_packs";
    case P_SETTINGS: return "all_guard";
    }
    return "";
}

// Default, best and yours next to each other.
static float value_cells(const Setting& st, float x, float y, float w) {
    Canvas& c = app.canvas;
    bool hasRec = st.rec && *st.rec;
    Str def, rec = hasRec ? Str() : Str("Up to you"), yours;
    if (st.kind == SK_BUNDLE) {
        int m = q4_bundle_match(app.profile, st.bundle);
        if (hasRec) rec = st.rec;
        yours = m >= 0 ? Str(st.bundle[m].label) : Str("Custom");
    } else {
        def = setting_value_label(st, st.def);
        if (hasRec) rec = setting_value_label(st, st.rec);
        yours = setting_value_label(st, app.profile.value(st.id).c());
    }
    bool differs = setting_differs(st);
    struct { const char* name; const Str* value; u32 col; } cell[3] = {
        { "DEFAULT", &def, th::textDim }, { "BEST", &rec, hasRec ? th::good : th::textFaint }, { "YOURS", &yours, differs ? th::warn : th::text } };
    int first = st.kind == SK_BUNDLE;          // several values: the game has no name for its own
    float gap = S(6), cw = (w - gap * (2 - first)) / (3 - first), h = S(50);
    Font* lab = F(FACE_BOLD, 12);
    for (int i = first; i < 3; i++) {
        RectF b(x + (i - first) * (cw + gap), y, cw, h);
        c.fill_chamfer(b, S(6), i == 2 ? col_alpha(cell[i].col, 0.10f) : rgba(255, 255, 255, 9), 0x5);
        c.stroke_chamfer(b, S(6), 1, i == 2 ? col_alpha(cell[i].col, 0.5f) : th::line, 0x5);
        draw_text(c, lab, b.x + S(10), b.y + S(7), cell[i].name, th::textFaint, S(1.2f));
        Font* vf = F(FACE_BOLD, 16);
        if (text_width(vf, cell[i].value->c()) > cw - S(18)) vf = F(FACE_BOLD, 13);
        draw_text(c, vf, b.x + S(10), b.b() - S(9) - vf->ascent, text_ellipsize(vf, cell[i].value->c(), cw - S(16)).c(), cell[i].col);
    }
    return y + h + S(12);
}

static float cost_meter(int perf, float x, float y, float w) {
    static const char* const PERF[] = { "None", "Low", "Medium", "High" };
    Canvas& c = app.canvas;
    perf = rt_clamp(perf, 0, 3);
    u32 col = perf <= 1 ? th::good : (perf == 2 ? th::warn : th::bad);
    draw_text(c, F(FACE_BOLD, 12), x, y + S(2), "PERFORMANCE COST", th::textFaint, S(1.2f));
    float bx = x + w - S(3 * 18 + 2 * 3);
    for (int i = 0; i < 3; i++) c.fill_chamfer(RectF(bx + i * S(21), y + S(5), S(18), S(7)), S(2), i < perf ? col : rgba(255, 255, 255, 22), 0x5);
    draw_text_in(c, F(FACE_BODY, 14), RectF(bx - S(90), y - S(3), S(80), S(24)), PERF[perf], th::textDim, ALIGN_RIGHT);
    return y + S(28);
}

// A settings page at rest: what could be better on it, and one button for all of it.
// Two lines on how things stand, for the pages that aren't settings.
static float facts(float x, float y, float w) {
    Canvas& c = app.canvas;
    Font* f = F(FACE_BODY, 15);
    auto line = [&](int icon, const Str& text, u32 col) {
        ui_icon(icon, RectF(x, y + S(1), S(17), S(17)), col);
        y = wrap_draw(x + S(28), y - S(1), w - S(28), text.c(), f, th::text, S(20), 2) + S(9);
    };
    c.fill_rect(RectF(x, y, w, 1), th::line);
    y += S(14);
    if (app.page == P_MODS) {
        int on = 0;
        u64 size = 0;
        for (int i = 0; i < app.packs.packs.n; i++) if (app.packs.packs[i].enabled) { on++; size += app.packs.packs[i].size; }
        if (app.packs.packs.n) line(IC_MODS, Str::fmt("%d of %d pack%s on, %s", on, app.packs.packs.n, app.packs.packs.n == 1 ? "" : "s", pack_size_text(size).c()), on ? th::good : th::textDim);
        else line(IC_MODS, "No packs yet", th::textDim);
        line(IC_SHIELD, "Your game folder isn't changed", th::good);
        return y + S(4);
    }
    int cv = 0;
    for (int i = 0; i < app.profile.cfg.e.n; i++) if (app.profile.cfg.e[i].kind == CfgEntry::CVAR) cv++;
    Vec<KeyBind> b;
    app.profile.binds(b);
    line(IC_SHIELD, Str::fmt("%d settings and %d key bindings kept", cv, b.n), app.inst.ok ? th::good : th::textDim);
    if (app.backupsLoaded && app.backups.n) line(IC_REFRESH, Str::fmt("%d config backup%s to go back to", app.backups.n, app.backups.n == 1 ? "" : "s"), th::good);
    return y + S(4);
}

static float resting_body(float x, float y, float w) {
    Canvas& c = app.canvas;
    Font* body = F(FACE_BODY, 16);
    static const char* const TITLE[P_COUNT] = { "", "", "", "Your picture", "Your picture", "Your sound", "Your keys", "Your view", "Your load order", "The settings guard" };
    static const char* const TEXT[P_COUNT] = { "", "", "",
        "This freight bay is drawn with the settings you have now. Point at a row to see the difference it makes.",
        "This freight bay is drawn with the settings you have now. Point at a row to see the difference it makes.",
        "Point at a row to see what it changes.",
        "The keys and buttons that do something in Quake 4. Point at an action to find its key.",
        "Point at a row to see what it changes on screen.",
        "Where two change the same file, the one further up is used. Move packs with their arrows.",
        "Quake 4 can lose or reset your settings. Reborn sends them along at every start and checks them when you quit." };
    y = wrap_draw(x, y, w, TITLE[app.page], F(FACE_BOLD, 21), th::text, S(26), 2) + S(4);
    y = wrap_draw(x, y, w, TEXT[app.page], body, th::textDim, S(21)) + S(16);
    if (app.page == P_MODS || app.page == P_SETTINGS) return facts(x, y, w);
    int pg = app.page - P_DISPLAY, n = 0;
    Vec<const Setting*> list;
    for (int i = 0; i < Q4_SETTING_COUNT; i++) {
        const Setting& st = Q4_SETTINGS[i];
        if (st.page == pg && !(st.flags & SF_HIDDEN) && setting_differs(st)) { n++; if (list.n < 4) list.push(&st); }
    }
    c.fill_rect(RectF(x, y, w, 1), th::line);
    y += S(14);
    if (!n) {
        ui_icon(IC_CHECK, RectF(x, y, S(18), S(18)), th::good);
        return wrap_draw(x + S(28), y - S(2), w - S(28), "Everything on this page is as recommended.", body, th::text, S(21)) + S(10);
    }
    draw_text(c, F(FACE_BOLD, 13), x, y, n == 1 ? "1 COULD BE BETTER" : Str::fmt("%d COULD BE BETTER", n).c(), th::warn, S(1.3f));
    y += S(24);
    for (int i = 0; i < list.n; i++) {
        c.fill_circle(x + S(4), y + S(10), S(2.6f), th::warn);
        Font* vf = F(FACE_BODY, 15);
        Str rec = list[i]->kind == SK_BUNDLE ? Str(list[i]->rec) : setting_value_label(*list[i], list[i]->rec);
        float rw = text_width(vf, rec.c());
        draw_text(c, vf, x + S(14), y, text_ellipsize(vf, list[i]->label, w - rw - S(26)).c(), th::text);
        draw_text_in(c, vf, RectF(x, y - S(2), w, S(24)), rec.c(), th::good, ALIGN_RIGHT);
        y += S(23);
    }
    if (n > list.n) { draw_text(c, F(FACE_BODY, 14), x + S(14), y, Str::fmt("and %d more", n - list.n).c(), th::textFaint); y += S(22); }
    y += S(8);
    if (ui_button(ui_id("intel_rec_page"), RectF(x, y, w, S(40)), "Use all recommended", BTN_SECONDARY, true, IC_CHECK)) {
        for (int i = 0; i < Q4_SETTING_COUNT; i++) {
            const Setting& st = Q4_SETTINGS[i];
            if (st.page == pg && !(st.flags & SF_HIDDEN) && setting_differs(st)) set_recommended(st);
        }
        app_mark_dirty(Str::fmt("%s: recommended settings", page_title(app.page)).c());
    }
    return y + S(52);
}

static float intel_body(float x, float y, float w) {
    Canvas& c = app.canvas;
    if (app.page == P_MODS && !app.intel && app.intelTitle.empty() && app.intelPack >= 0 && app.intelPack < app.packs.packs.n)
        return draw_pack_intel(x, y, w, app.intelPack);
    const Setting* st = app.intel;
    Font* body = F(FACE_BODY, 16);
    if (!st && app.intelTitle.empty()) {
        return resting_body(x, y, w);
    }
    y = wrap_draw(x, y, w, st ? st->label : app.intelTitle.c(), F(FACE_BOLD, 21), th::text, S(25), 2) + S(4);
    y = wrap_draw(x, y, w, st ? st->desc : app.intelText.c(), body, th::textDim, S(21));
    if (!st) return y + S(8);
    y = value_cells(*st, x, y + S(14), w);
    if (st->perf) y = cost_meter(st->perf, x, y, w);
    y += S(4);
    if (setting_differs(*st)) {
        if (ui_button(ui_id("intel_rec"), RectF(x, y, w, S(38)), "Use recommended", BTN_SECONDARY, true, IC_CHECK)) apply_recommended(*st);
        y += S(50);
    }
    if (st->flags & SF_NOARCHIVE)
        note_box(x, y, w, IC_INFO, th::info, "Quake 4 forgets this setting at every restart. The launcher passes it on the command line, so it sticks.");
    if (st->flags & SF_MP) note_box(x, y, w, IC_INFO, th::info, "Multiplayer only.");
    if (str_eq(st->id, "textures") || str_eq(st->id, "image_usePrecompressedTextures") || str_eq(st->id, "image_useNormalCompression")) {
        if (!app.packs.scanned) app_packs_refresh();
        if (pack_any_normals(app.packs))
            note_box(x, y, w, IC_INFO, th::info, "With this DDS pack, Quake 4 loads compressed textures and normal maps as on Medium.");
        else if (pack_any_dds(app.packs))
            note_box(x, y, w, IC_INFO, th::info, "This DDS pack uses precompressed textures, as on High.");
    }
    Font* mono = F(FACE_MONO, 13);
    Str cv;
    if (st->kind == SK_BUNDLE) {
        int n = 0;
        if (st->bundle[0].label) for (const CvarPair* p = st->bundle[0].pairs; p->cvar; p++) n++;
        cv = Str::fmt("sets %d cvars", n);
    } else {
        cv = Str::fmt("seta %s \"%s\"", st->id, app.profile.value(st->id).c());
    }
    c.fill_rect(RectF(x, y, w, 1), th::line);
    draw_text(c, mono, x, y + S(9), text_ellipsize(mono, cv.c(), w).c(), th::textFaint);
    return y + S(32);
}

// Explanations and hardware lists can be taller than the launcher. Keep
// their heading fixed and reset the offset when a different row is inspected.
struct SideScroll {
    u32 last = 0;
    float pos = 0, height = 0;
    float begin(const RectF& r, u32 id, u32 item, float head) {
        if (last != item) {
            last = item;
            pos = height = ui.anim(id, 1) = 0;
        }
        RectF view = r.inset(S(2), 0);
        view.cut_top(head);
        view.cut_bottom(S(6));
        return ui_scroll_begin(id, view, &pos, height);
    }
    void end(float content) {
        height = content + S(12);
        ui_scroll_end();
    }
};

void draw_intel_panel(const RectF& r) {
    Canvas& c = app.canvas;
    bool rest = !app.intel && app.intelTitle.empty() && (app.page != P_MODS || app.intelPack < 0);
    const char* view = app.intel ? app.intel->id : rest ? resting_view(app.page) : app.intelView.c();
    static SideScroll scroll;
    float head = S(44);
    if (preview_has(view)) {
        // the picture runs to the panel's edges; the text scrolls below it
        head = f_floor(rt_min((r.w - 2) * 9 / 16, r.h * 0.45f));
        c.fill_chamfer(r, S(12), th::panel2, 0x4);
        preview_draw(view, RectF(f_floor(r.x) + 1, f_floor(r.y) + 1, f_floor(r.w) - 2, head));
        c.fill_rect(RectF(r.x + 1, r.y + 1 + head, r.w - 2, 1), th::lineStrong);
        c.stroke_chamfer(r, S(12), 1, th::line, 0x4);
        head += S(3);
    } else side_panel(r, "INTEL", IC_INFO);
    u32 item = ui_id(app.intel ? app.intel->id : app.intelTitle.c(), app.intelPack + 1);
    float start = scroll.begin(r, ui_id("intel_scroll"), item, head);
    float pad = r.w < S(300) ? S(15) : S(20);
    float end = intel_body(r.x + pad, start + S(12), r.w - pad * 2);
    scroll.end(end - start);
}

// ============================================================ display
struct ResItem { int w, h; };

static void res_list(Vec<ResItem>& out, int curW, int curH) {
    out.clear();
    for (int i = 0; i < app.sys.modes.n; i++) {
        const DisplayMode& m = app.sys.modes[i];
        if (m.w < 640 || m.h < 480) continue;
        bool dup = false;
        for (int j = 0; j < out.n; j++) if (out[j].w == m.w && out[j].h == m.h) { dup = true; break; }
        if (!dup) out.push({ m.w, m.h });
    }
    auto add = [&](int w, int h) {
        if (w <= 0 || h <= 0) return;
        for (int j = 0; j < out.n; j++) if (out[j].w == w && out[j].h == h) return;
        out.push({ w, h });
    };
    add(app.sys.desktop.w, app.sys.desktop.h);
    add(curW, curH);
    vec_sort(out, [](const ResItem& a, const ResItem& b) { return a.w * a.h != b.w * b.h ? a.w * a.h > b.w * b.h : a.w > b.w; });
}

static Str res_label(int w, int h) {
    Str s = Str::fmt("%d \xC3\x97 %d   %s", w, h, q4_aspect_label(q4_aspect_for_size(w, h)));
    if (w == app.sys.desktop.w && h == app.sys.desktop.h) s += "   (native)";
    return s;
}

static void display_rows(Flow& f) {
    flow_section(f, "Screen");
    DisplaySel d;
    q4_display_get(app.profile, app.borderless, d);
    float cw = ctrl_width(f);
    // window mode
    RectF ctrl = option_row(f, "disp_mode", "Window Mode", 0,
        "Fullscreen switches the monitor to the game's resolution and refresh rate. Borderless runs in a window that "
        "covers the screen, so Alt+Tab is instant. Windowed runs in a normal window.", cw);
    if (ctrl.w > 0) {
        static const char* const MODES[] = { "Fullscreen", "Borderless", "Windowed" };
        int sel = d.mode;
        if (ui_segmented(ui_id("disp_mode_seg"), ctrl, MODES, 3, &sel)) {
            d.mode = sel;
            if (sel == DM_BORDERLESS) { d.w = app.sys.desktop.w; d.h = app.sys.desktop.h; }
            if (sel == DM_WINDOWED && d.w >= app.sys.desktop.w && d.h >= app.sys.desktop.h) {
                // a window as large as the screen would hide its own frame
                d.w = app.sys.desktop.w * 3 / 4;
                d.h = app.sys.desktop.h * 3 / 4;
            }
            if (sel != DM_FULLSCREEN) d.hz = 0;
            app.borderless = sel == DM_BORDERLESS;
            q4_display_set(app.profile, d);
            app_mark_dirty("Window Mode");
            app_save_options();
        }
    }
    // resolution
    ctrl = option_row(f, "disp_res", "Resolution", 0,
        "The game renders at this size. Your monitor's native resolution is the sharpest. Quake 4 supports any "
        "aspect ratio: widescreen gets a wider view, not a stretched one.", cw);
    if (ctrl.w > 0) {
        if (d.mode == DM_BORDERLESS) {
            app.canvas.fill_chamfer(ctrl, S(5), rgba(0, 0, 0, 60), 0x5);
            app.canvas.stroke_chamfer(ctrl, S(5), 1, th::line, 0x5);
            draw_text_in(app.canvas, F(FACE_BODY, 16), ctrl.inset(S(12), 0),
                         Str::fmt("%d \xC3\x97 %d  (desktop)", app.sys.desktop.w, app.sys.desktop.h).c(), th::textDim);
        } else {
            Vec<ResItem> list;
            res_list(list, d.w, d.h);
            Vec<Str> items;
            int sel = -1;
            for (int i = 0; i < list.n; i++) {
                items.push(res_label(list[i].w, list[i].h));
                if (list[i].w == d.w && list[i].h == d.h) sel = i;
            }
            if (ui_dropdown(ui_id("disp_res_dd"), ctrl, items, &sel) && sel >= 0) {
                d.w = list[sel].w;
                d.h = list[sel].h;
                Vec<int> rates;
                q4_refresh_rates(app.sys, d.w, d.h, rates);
                bool ok = false;
                for (int i = 0; i < rates.n; i++) if (rates[i] == d.hz) ok = true;
                if (!ok) d.hz = 0;
                q4_display_set(app.profile, d);
                app_mark_dirty("Resolution");
            }
        }
    }
    // refresh rate
    ctrl = option_row(f, "disp_hz", "Refresh Rate", 0,
        "Fullscreen only. Quake 4's game logic runs at 60 Hz, so 60, 120 or 180 Hz give the smoothest motion. "
        "\"Desktop\" keeps whatever Windows uses.", cw);
    if (ctrl.w > 0) {
        if (d.mode != DM_FULLSCREEN) {
            app.canvas.fill_chamfer(ctrl, S(5), rgba(0, 0, 0, 60), 0x5);
            app.canvas.stroke_chamfer(ctrl, S(5), 1, th::line, 0x5);
            draw_text_in(app.canvas, F(FACE_BODY, 16), ctrl.inset(S(12), 0), "Same as the desktop", th::textDim);
        } else {
            Vec<int> rates;
            q4_refresh_rates(app.sys, d.w, d.h, rates);
            Vec<Str> items;
            items.push(Str("Desktop default"));
            int sel = d.hz == 0 ? 0 : -1;
            for (int i = 0; i < rates.n; i++) {
                Str l = Str::fmt("%d Hz", rates[i]);
                if (rates[i] % 60 == 0) l += "   (smoothest)";
                items.push(l);
                if (rates[i] == d.hz) sel = i + 1;
            }
            Str ph = Str::fmt("%d Hz", d.hz);
            if (ui_dropdown(ui_id("disp_hz_dd"), ctrl, items, &sel, ph.c()) && sel >= 0) {
                d.hz = sel == 0 ? 0 : rates[sel - 1];
                q4_display_set(app.profile, d);
                app_mark_dirty("Refresh Rate");
            }
        }
    }
}

void page_display(const RectF& r) {
    PageLayout L = page_layout(r, P_DISPLAY);
    Flow f = list_begin(L);
    retail_note(f, "set its resolution and window mode in the game.");
    display_rows(f);
    setting_groups(f, PG_DISPLAY, 0);
    advanced_link(f, PG_DISPLAY);
    list_end(f);
    if (L.hasSide) draw_intel_panel(L.side);
}

// ============================================================ graphics / audio / gameplay
struct XhairTile { Str name; Image img; Vec<u8> mask; int msz = 0; };
static Vec<XhairTile> g_xh;
static Str g_xhFrom;                 // the install they were read from
static bool g_xhLoaded = false;

static const char* const XH_NAMES[] = {
    "crosshair_q3_1", "crosshair_q3_2", "crosshair_q3_3", "crosshair_q3_4", "crosshair_q3_5",
    "crosshair_q3_6", "crosshair_q3_7", "crosshair_q3_8", "crosshair_q3_9", "crosshair_q3_10",
    "crosshair_blaster", "crosshair_machinegun", "crosshair_shotgun", "crosshair_nailgun",
    "crosshair_railgun", "crosshair_rocketlauncher", "crosshair_grenadelauncher", "crosshair_lightninggun",
};

static void load_crosshairs() {
    Str from = app.inst.dir + "|" + app.gameLang;
    if (g_xhLoaded && g_xhFrom == from) return;
    g_xhLoaded = true;
    g_xhFrom = from;
    g_xh.clear();
    if (!app.inst.ok || app.docs) return;   // --docs pictures show no game files
    Vec<Str> paks;
    q4_paks(app.inst, app.gameLang.c(), paks);   // newest first: later paks override
    Vec<Pk4*> open;
    for (int i = 0; i < paks.n; i++) {
        Pk4* pk = new Pk4();
        if (pk->open(paks[i].c())) open.push(pk);
        else delete pk;
    }
    for (int n = 0; n < COUNTOF(XH_NAMES); n++) {
        Str path = Str::fmt("gfx/guis/crosshairs/%s.tga", XH_NAMES[n]);
        for (int i = 0; i < open.n; i++) {
            int idx = open[i]->find(path.c());
            if (idx < 0) continue;
            Vec<u8> data;
            XhairTile t;
            if (open[i]->read(idx, data) && tga_decode(data.d, data.n, t.img)) {
                t.name = XH_NAMES[n];
                g_xh.push(mv(t));
            }
            break;
        }
    }
    for (int i = 0; i < open.n; i++) delete open[i];
    log_write("Crosshairs: %d loaded", g_xh.n);
}

static void xhair_mask(XhairTile& t, int sz) {
    if (t.msz == sz) return;
    Image sc;
    img_scale(t.img, sc, sz, sz);
    t.mask.resize(sz * sz);
    for (int i = 0; i < sz * sz; i++) {
        u32 p = sc.px[i];
        int a = (int)(p >> 24), l = rt_max(rt_max((int)((p >> 16) & 255), (int)((p >> 8) & 255)), (int)(p & 255));
        t.mask[i] = (u8)(a * l / 255);
    }
    t.msz = sz;
}

bool draw_player_crosshair(const Profile& p, float cx, float cy, float size) {
    load_crosshairs();
    Str cur = p.ivalue("g_crosshairCustom") ? path_file(p.value("g_crosshairCustomFile").c()) : Str("crosshair_machinegun.tga");
    int dot = cur.rfind_char('.'), sz = f_iround(size), at = -1;
    if (dot > 0) cur.truncate(dot);
    for (int i = 0; i < g_xh.n; i++) if (g_xh[i].name.ieq(cur.c())) at = i;
    if (at < 0 || sz < 4) return false;
    static XhairTile shown;            // the picker's tiles keep their own size
    static Str from;
    if (!shown.name.eq(g_xh[at].name.c()) || from != g_xhFrom) { shown = g_xh[at]; shown.msz = 0; from = g_xhFrom; }
    xhair_mask(shown, sz);
    int ci = color_index(p.value("g_crosshairColor").c());
    app.canvas.mask(shown.mask.d, sz, sz, sz, f_iround(cx - sz * 0.5f), f_iround(cy - sz * 0.5f), ci >= 0 ? XCOLORS[ci].col : 0xFFFFFFFFu);
    return true;
}

static void crosshair_picker(Flow& f) {
    load_crosshairs();
    if (!g_xh.n) return;
    float tile = S(46), gap = S(8);
    float areaW = f.w - S(8) - S(230) - S(14);
    int per = rt_max(1, (int)((areaW + gap) / (tile + gap)));
    int rows = (g_xh.n + per - 1) / per;
    float gridW = per * (tile + gap) - gap, gridH = rows * (tile + gap) - gap;
    float h = gridH + S(18);
    if (!flow_visible(f, f.y, h)) { f.y += h; return; }
    bool hov;
    RectF grid = row_frame(f, h, ui_id("xhair_pick"), "Crosshair Style", "Used when Custom Crosshair is on", false, 0, 0, gridW, gridH, &hov);
    if (hov) set_intel_text("Crosshair Style", "The single crosshair used for every weapon when Custom Crosshair is on. Picking one here turns it on. The preview uses your crosshair colour.", "xhair_pick");
    Canvas& c = app.canvas;
    Profile& p = app.profile;
    bool customOn = p.ivalue("g_crosshairCustom") != 0;
    Str cur = path_file(p.value("g_crosshairCustomFile").c());
    int dot = cur.rfind_char('.');
    if (dot > 0) cur.truncate(dot);
    int ci = color_index(p.value("g_crosshairColor").c());
    u32 tint = ci >= 0 ? XCOLORS[ci].col : 0xFFFFFFFFu;
    int msz = f_iround(tile * 1.4f);   // previews are cropped: the crosshairs sit small in their canvas
    for (int i = 0; i < g_xh.n; i++) {
        XhairTile& t = g_xh[i];
        RectF tr(grid.x + (i % per) * (tile + gap), grid.y + (i / per) * (tile + gap), tile, tile);
        u32 id = ui_id("xhair", i);
        bool hv, sel = customOn && cur.ieq(t.name.c());
        if (ui_hit(id, tr, &hv, true, 5)) {
            p.set("g_crosshairCustomFile", Str::fmt("gfx/guis/crosshairs/%s.tga", t.name.c()).c());
            p.set("g_crosshairCustom", "1");
            app_mark_dirty("Crosshair Style");
        }
        float ht = ui.approach(id, 0, hv ? 1.0f : 0.0f, 14);
        c.fill_chamfer(tr, S(5), rgba(0, 0, 0, 120 + (int)(40 * ht)), 0x5);
        if (sel) {
            c.glow_rect(tr.inset(S(4)), S(10), col_alpha(th::accent, 0.35f));
            c.stroke_chamfer(tr, S(5), S(1.5f), th::accent, 0x5);
        } else {
            c.stroke_chamfer(tr, S(5), 1, col_lerp(th::line, th::lineStrong, ht), 0x5);
        }
        xhair_mask(t, msz);
        u32 col = (customOn || hv) ? tint : col_alpha(tint, 0.6f);
        c.push_clip(tr.inset(S(2)));
        c.mask(t.mask.d, msz, msz, msz, f_iround(tr.cx() - msz * 0.5f), f_iround(tr.cy() - msz * 0.5f), col);
        c.pop_clip();
    }
}

static void gameplay_hook(Flow& f, const char* group) {
    if (str_eq(group, "Crosshair")) crosshair_picker(f);
}

static void atmosphere_row(Flow& f) {
    if (!app.docs && !app.packs.scanned) {
        if (app.packs.root.empty()) pack_library_init(app.packs,q4r_paths().dir.c());
        pack_scan(app.packs,false);
    }
    int idx = pack_find_id(app.packs, ATMOSPHERE_ID);
    Str hint = "Room lights and fixtures";
    bool known = idx >= 0 && app.packs.packs[idx].name.starts_with("Atmosphere - ");
    if (known) hint = app.packs.packs[idx].name.sub(13);
    RectF ctrl = option_row(f, "light_pack", "Atmosphere", hint.c(),
        "Compare warm, cool or higher contrast lighting. Build a small pack from Quake 4's room lights. "
        "Switch it off under Mods to restore the original lights. Your display settings stay the same.", ctrl_width(f));
    if (ctrl.w <= 0) return;
    if (known) {
        bool on = app.packs.packs[idx].enabled;
        RectF t = toggle_rect(ctrl);
        if (ui_toggle(ui_id("light_on"),t,&on)) {
            Str err;
            LightMix saved;
            const char* blocked = app_packs_blocked(true);
            if (blocked) app_toast(blocked,th::warn);
            else if (app.copy.thread || app.packQueue.n) app_toast("Wait for the pack import to finish.",th::warn);
            else if (app.docs) app.packs.packs[idx].enabled = on;
            else if (!light_recipe(app.packs.packs[idx],saved)) app_toast("Review this pack under Mods first.",th::warn);
            else if (!pack_set_enabled(app.packs,idx,on,err)) app_toast(err.c(),th::bad);
            else app_toast(on ? "Atmosphere enabled for retail Quake 4." : "Atmosphere disabled for retail Quake 4.",th::good);
        }
        toggle_label(t,app.packs.packs[idx].enabled);
        ctrl.cut_right(S(94));
    }
    if (ui_button(ui_id("light_editor"), ctrl, "Edit lighting", BTN_SECONDARY, app.inst.ok || app.docs, IC_GRAPHICS))
        open_tool(MODAL_ATMOSPHERE);
}

static void graphics_hook(Flow& f, const char* group) {
    if (str_eq(group, "Lighting")) atmosphere_row(f);
}

void page_settings_generic(const RectF& r, int page) {
    PageLayout L = page_layout(r, page);
    Flow f = list_begin(L);
    int pg = page == P_GRAPHICS ? PG_GRAPHICS : (page == P_AUDIO ? PG_AUDIO : PG_GAMEPLAY);
    if (page == P_GRAPHICS) retail_note(f, "its renderer, shadows and effects are under openQ4 settings.");
    setting_groups(f, pg, page == P_GAMEPLAY ? gameplay_hook : page == P_GRAPHICS ? graphics_hook : 0);
    advanced_link(f, pg);
    list_end(f);
    if (L.hasSide) draw_intel_panel(L.side);
}

// ============================================================ controls
static Str action_label(const char* cmd) {
    const Q4Action* a = q4_action_for(cmd);
    return Str(a ? a->label : cmd);
}

// Bind `captured` (or clear the slot when it is empty) for an action, keeping
// slot order and moving the key away from whatever it did before.
static void rebind(const char* cmd, const char* oldKey, const Str& captured) {
    Vec<KeyBind> b;
    app.profile.binds(b);
    Str oldK = oldKey ? Str(oldKey) : Str();
    if (captured.empty()) {
        if (oldK.empty()) return;
        for (int i = b.n - 1; i >= 0; i--) if (q4_key_eq(b[i].key.c(), oldK.c()) && b[i].cmd.ieq(cmd)) b.remove(i);
    } else {
        const char* canon = q4_key_canonical(captured.c());
        Str key = canon ? Str(canon) : captured;
        if (!oldK.empty() && q4_key_eq(key.c(), oldK.c())) return;
        Str prevCmd;
        for (int i = b.n - 1; i >= 0; i--)
            if (q4_key_eq(b[i].key.c(), key.c())) { if (!b[i].cmd.ieq(cmd)) prevCmd = b[i].cmd; b.remove(i); }
        int at = -1;
        if (!oldK.empty())
            for (int i = 0; i < b.n; i++) if (q4_key_eq(b[i].key.c(), oldK.c()) && b[i].cmd.ieq(cmd)) { at = i; break; }
        if (at >= 0) b[at].key = key;
        else {
            int last = -1;
            for (int i = 0; i < b.n; i++) if (b[i].cmd.ieq(cmd)) last = i;
            KeyBind nb;
            nb.key = key;
            nb.cmd = cmd;
            if (last >= 0) b.insert(last + 1, nb);
            else b.push(nb);
        }
        if (!prevCmd.empty())
            app_toast(Str::fmt("%s moved from %s to %s", q4_key_display(key.c()).c(), action_label(prevCmd.c()).c(), action_label(cmd).c()).c(), th::warn);
    }
    app.profile.set_binds(b);
    app_mark_dirty(("Binding for " + action_label(cmd)).c());
}

static void invert_row(Flow& f) {
    RectF ctrl = option_row(f, "m_invert", "Invert Mouse", 0,
        "Pushing the mouse forward looks down, like a flight stick. Quake 4 stores this as a negative m_pitch.", S(130));
    if (ctrl.w <= 0) return;
    float pitch = app.profile.fvalue("m_pitch");
    bool on = pitch < 0;
    RectF t = toggle_rect(ctrl);
    if (ui_toggle(ui_id("m_invert_t"), t, &on)) {
        float a = f_abs(pitch);
        if (a < 1e-4f) a = 0.022f;
        app.profile.set("m_pitch", str_from_float(on ? -a : a, 4).c());
        app_mark_dirty("Invert Mouse");
    }
    toggle_label(t, on);
}

static void controls_hook(Flow& f, const char* group) {
    if (str_eq(group, "Mouse")) invert_row(f);
}

static void binds_rows(Flow& f) {
    Vec<KeyBind> binds;
    app.profile.binds(binds);
    flow_section(f, "Key Bindings");
    // help + reset
    float h = S(ROW_H);
    if (flow_visible(f, f.y, h)) {
        RectF row(f.x + S(4), f.y, f.w - S(8), h);
        Font* hf = F(FACE_BODY, 15);
        Vec<Str> help;
        text_wrap(hf, "Click a slot, press a key or button. Right-click clears it.", row.w - S(280), help);
        for (int i = 0; i < help.n && i < 2; i++)
            draw_text_in(app.canvas, hf, RectF(row.x + S(20), row.y + S(19) * (i - (rt_min(help.n, 2) - 1) * 0.5f), row.w - S(280), h), help[i].c(), th::textDim);
        RectF br(row.r() - S(14) - S(220), row.y + (h - S(34)) * 0.5f, S(220), S(34));
        if (ui_button(ui_id("binds_reset"), br, "Reset to defaults", BTN_SECONDARY, app.defaultBinds.n > 0))
            app_open_confirm("Reset key bindings", "Replace all your key bindings with the Quake 4 defaults? Your other settings are not touched.", "Reset bindings", CONFIRM_RESET_BINDS);
    }
    f.y += h;
    float slotW = rt_min(S(150), (f.w - S(300)) * 0.5f), gap = S(10);
    for (int g = 0; g < AG_COUNT; g++) {
        flow_section(f, Q4_ACTION_GROUPS[g], false);
        for (int i = 0; i < Q4_ACTION_COUNT; i++) {
            const Q4Action& a = Q4_ACTIONS[i];
            if (a.group != g) continue;
            float rh = S(42);
            reveal_row(f, rh, ui_id(a.cmd, 50));
            if (!flow_visible(f, f.y, rh)) { f.y += rh; continue; }
            Str keys[2];                 // copies: a new key replaces the list
            int nk = 0;
            for (int k = 0; k < binds.n && nk < 2; k++) if (binds[k].cmd.ieq(a.cmd)) keys[nk++] = binds[k].key;
            u32 id = ui_id(a.cmd, 50);
            bool hov;
            RectF ctrl = row_frame(f, rh, id, a.label, 0, false, 0, 0, slotW * 2 + gap, S(30), &hov);
            if (hov) set_intel_text(a.label, Str::fmt("Console command: %s", a.cmd).c(), Str::fmt("bind:%s", a.cmd).c());
            for (int s = 0; s < 2; s++) {
                RectF kr(ctrl.x + s * (slotW + gap), ctrl.y, slotW, ctrl.h);
                Str disp = keys[s].empty() ? Str() : q4_key_display(keys[s].c());
                Str out;
                if (ui_keyslot(ui_id2(id, 100 + s), kr, disp.c(), out)) {
                    rebind(a.cmd, keys[s].c(), out);
                    app.profile.binds(binds);
                }
            }
        }
    }
    // bindings to commands the launcher does not list are kept untouched
    int other = 0;
    for (int k = 0; k < binds.n; k++) if (!q4_action_for(binds[k].cmd.c())) other++;
    if (!other) return;
    flow_section(f, "Other Bindings");
    for (int k = 0; k < binds.n; k++) {
        if (q4_action_for(binds[k].cmd.c())) continue;
        float rh = S(40);
        reveal_row(f, rh, ui_id(binds[k].key.c(), 60));
        if (!flow_visible(f, f.y, rh)) { f.y += rh; continue; }
        bool hov;
        RectF ctrl = row_frame(f, rh, ui_id(binds[k].key.c(), 60), q4_key_display(binds[k].key.c()).c(), 0, false, 0, 0, slotW * 2 + gap, S(28), &hov);
        if (hov) set_intel_text("Other binding", "A binding to a console command the launcher does not list (menus, scripts). It is kept exactly as it is.");
        Font* m = F(FACE_MONO, 14);
        draw_text_in(app.canvas, m, ctrl, text_ellipsize(m, binds[k].cmd.c(), ctrl.w).c(), th::textDim, ALIGN_LEFT);
    }
}

void page_controls(const RectF& r) {
    PageLayout L = page_layout(r, P_CONTROLS);
    Flow f = list_begin(L);
    setting_groups(f, PG_CONTROLS, controls_hook);
    advanced_link(f, PG_CONTROLS);
    binds_rows(f);
    list_end(f);
    if (L.hasSide) draw_intel_panel(L.side);
}

// ============================================================ optimize
// What max out sets: "1920 x 1080 . 120 Hz . 8x AA . Ultra textures".
Str max_summary(const MaxPlan& m) {
    const char* dot = "  \xC2\xB7  ";
    Str s = Str::fmt("%d \xC3\x97 %d", m.display.w, m.display.h);
    if (m.hz > 0) s += Str::fmt("%s%d Hz", dot, m.hz);
    if (m.msaa) s += Str::fmt("%s%dx AA", dot, m.msaa);
    s += Str::fmt("%s%s textures", dot, Q4_TEXTURE_LEVELS[m.textures].label);
    return s;
}

static u32 sev_col(int s) { return s >= 2 ? th::bad : (s == 1 ? th::warn : th::info); }

static void fix_issue(const Issue& is) {
    q4_apply_fix(app.profile, is);
    app_mark_dirty(is.title.c());
    app_toast(Str::fmt("Fixed: %s", is.title.c()).c(), th::good, true);
}

static void system_card(const RectF& r) {
    Canvas& c = app.canvas;
    side_panel(r, "THIS PC", IC_CHIP);
    float x = r.x + S(20), w = r.w - S(40);
    static SideScroll scroll;
    float start = scroll.begin(r, ui_id("system_scroll"), 0, S(44));
    float y = start + S(10);
    Font* lab = F(FACE_BOLD, 12);
    Font* val = F(FACE_BODY, 16);
    auto row = [&](int icon, const char* k, const Str& v, u32 col = th::text, const Str& more = Str()) {
        float y0 = y;
        c.fill_chamfer(RectF(x, y + S(3), S(30), S(30)), S(6), rgba(255, 255, 255, 10), 0x5);
        ui_icon(icon, RectF(x + S(7), y + S(10), S(16), S(16)), col == th::text ? th::accent : col);
        draw_text(c, lab, x + S(42), y, k, th::textFaint, S(1.4f));
        y = wrap_draw(x + S(42), y + S(15), w - S(42), v.c(), val, col, S(19), 2);
        if (!more.empty()) y = wrap_draw(x + S(42), y, w - S(42), more.c(), F(FACE_BODY, 14.5f), th::textDim, S(18), 2);
        y = rt_max(y, y0 + S(36)) + S(11);
    };
    const GpuInfo& g = app.sys.gpu;
    if (app.gpuProbing) row(IC_GRAPHICS, "GRAPHICS", Str("Detecting..."), th::textDim);
    else if (app.sys.gpuKnown) {
        Vec<Str> vt;
        q4_tokenize(g.version.c(), vt);
        Str vram = g.vramMB >= 1024 ? Str::fmt("%d GB", (g.vramMB + 512) / 1024) : (g.vramMB > 0 ? Str::fmt("%d MB", g.vramMB) : Str("Unknown memory"));
        int msaa = q4_max_msaa(app.sys);
        Str name = g.renderer.empty() ? g.adapter : g.renderer;
        int cut = name.find("/PCIe");               // the driver's bus and CPU notes say nothing here
        if (cut > 0) name.truncate(cut);
        row(IC_GRAPHICS, "GRAPHICS", name, th::text,
            Str::fmt("%s  \xC2\xB7  OpenGL %s  \xC2\xB7  up to %dx MSAA, %dx AF", vram.c(), vt.n ? vt[0].c() : "?", msaa > 0 ? msaa : 0, g.maxAniso));
    } else row(IC_GRAPHICS, "GRAPHICS", g.adapter.empty() ? Str("Unknown") : g.adapter);
    const CpuRamInfo& cr = app_cpu_ram();
    row(IC_CHIP, "PROCESSOR", cr.cpu, th::text, Str::fmt("%d threads  \xC2\xB7  %d GB memory", cr.cores, (cr.ramMB + 512) / 1024));
    const DisplayMode& d = app.sys.desktop;
    row(IC_MONITOR, "SCREEN", Str::fmt("%d \xC3\x97 %d at %d Hz", d.w, d.h, d.hz));
    row(IC_DISPLAY, "WINDOWS", app_os().name);
    if (app.inst.ok)
        row(IC_PLAY, "QUAKE 4", (app.inst.source.ieq("Manual") ? Str("Version") : app.inst.source) + " " + (app.inst.version.empty() ? Str("unknown") : app.inst.version),
            app.sys.openal ? th::text : th::warn, app.sys.openal ? Str("OpenAL installed") : Str("OpenAL not found"));
    scroll.end(y - start);
}

// One arc for each thing found since the page was opened, worst first. A fixed
// one turns green; when all are, the ring closes around a check mark.
static void draw_ring(float x, float y, float rad, const int counts[3], int solved) {
    Canvas& c = app.canvas;
    int left = counts[1] + counts[2], total = left + solved;
    float th_ = S(8), a0 = -PI_F / 2;
    c.fill_circle(x, y, rad + S(5), rgba(6, 9, 8, 150));
    static float shown[32];
    int segs = rt_clamp(total, 1, COUNTOF(shown));
    float gap = segs > 1 ? 0.085f : 0, each = 2 * PI_F / segs;
    for (int i = 0; i < segs; i++) {
        // fixed ones first, then recommended, then problems
        bool done = i < solved || !total;
        u32 col = i < solved + counts[1] ? th::warn : th::bad;
        shown[i] = app.animations && !app.headless ? f_approach(shown[i], done ? 1.0f : 0.0f, 5.0f / (1 + i * 0.5f), ui.dt) : done ? 1.0f : 0.0f;
        if (f_abs(shown[i] - (done ? 1.0f : 0.0f)) > 0.01f) ui.request_frames();
        float s0 = a0 + each * i + gap * 0.5f, s1 = a0 + each * (i + 1) - gap * 0.5f;
        c.arc(x, y, rad, th_, s0, s1, col_alpha(col, 0.95f * (1 - shown[i])));
        if (shown[i] > 0.01f) c.arc(x, y, rad, th_, s0, s0 + (s1 - s0) * shown[i], th::accent);
    }
    if (!left) {
        ui_icon(IC_CHECK, RectF(x - S(17), y - S(17), S(34), S(34)), th::accentHi);
        return;
    }
    Font* n = F(FACE_DISPLAY, 27, FW_BOLD);
    draw_text_in(c, n, RectF(x - rad, y - S(24), rad * 2, S(34)), str_from_int(left).c(), th::text, ALIGN_CENTER);
    draw_text_in(c, F(FACE_BOLD, 12), RectF(x - rad, y + S(7), rad * 2, S(16)), "TO FIX", th::textDim, ALIGN_CENTER, S(1.2f));
}

static Str tally(const int counts[3]) {   // "1 problem, 3 recommended, 2 tips"
    static const char* const ONE[] = { "tip", "recommended", "problem" };
    static const char* const MANY[] = { "tips", "recommended", "problems" };
    Str s;
    for (int i = 2; i >= 0; i--) {
        if (!counts[i]) continue;
        if (!s.empty()) s += ", ";
        s += Str::fmt("%d %s", counts[i], counts[i] == 1 ? ONE[i] : MANY[i]);
    }
    return s;
}

void page_optimize(const RectF& r) {
    Canvas& c = app.canvas;
    int counts[3] = { 0, 0, 0 }, fixable = 0;
    for (int i = 0; i < app.issues.n; i++) {
        counts[rt_clamp(app.issues[i].severity, 0, 2)]++;
        if (app.issues[i].severity >= 1 && app.issues[i].fixes.n) fixable++;
    }
    int left = counts[1] + counts[2];
    static int most = 0;                  // since the page was opened
    if (app.pageT < 0.1f) most = left;
    most = rt_max(most, left);

    PageLayout L = page_layout(r, P_OPTIMIZE);
    ui_panel(L.list, 12);
    RectF bar(L.list.x + S(22), L.list.y + S(16), L.list.w - S(44), S(96));
    bool wide = bar.w >= S(560), checking = app.gpuProbing, playing = q4_session_active(app.session);
    float rad = S(38);
    draw_ring(bar.x + rad + S(4), bar.cy(), rad, counts, most - left);
    float tx = bar.x + rad * 2 + S(28), tw = bar.r() - tx;
    bool canMax = app.maxPlan.fixes.n && !checking;
    float bw = wide ? S(164) : S(136);
    if (fixable || canMax) tw -= bw + S(16);
    const char* title = checking ? "Checking this PC" : left ? "Ready to improve" : "All systems go";
    Str text = checking ? Str("Asking the graphics card what it can do.")
             : left ? tally(counts)
             : canMax ? Str("Nothing needs fixing. There is still room at the top.") : Str("Maxed out for this PC, and nothing needs fixing.");
    float ty = wrap_draw(tx, bar.y + S(10), tw, title, F(FACE_BOLD, 22), left ? th::text : th::good, S(27), 1) + S(1);
    ty = wrap_draw(tx, ty, tw, text.c(), F(FACE_BODY, 15.5f), th::textDim, S(20), 2);
    if (canMax && ty < bar.b() - S(16)) {
        Font* mf = F(FACE_BODY, 14.5f);
        ui_icon(IC_MAX, RectF(tx, ty + S(5), S(12), S(12)), th::accent);
        Str sum = max_summary(app.maxPlan);
        if (text_width(mf, sum.c()) > tw - S(18)) sum.truncate(sum.len() - str_len(" textures"));   // "Ultra" says enough
        draw_text(c, mf, tx + S(18), ty + S(1), text_ellipsize(mf, sum.c(), tw - S(18)).c(), th::accent);
    }
    RectF b1(bar.r() - bw, bar.y + S(6), bw, S(40)), b2 = b1.offset(0, S(46));
    if (!fixable) b2.y = b1.y = bar.cy() - S(20);
    else if (!canMax) b1.y = bar.cy() - S(20);
    if (fixable && ui_button(ui_id("fix_all"), b1, Str::fmt("Fix all (%d)", fixable).c(), BTN_PRIMARY)) {
        fix_all_issues();
    }
    if (canMax && ui_button(ui_id("opt_max"), b2, "Max out", fixable ? BTN_SECONDARY : BTN_PRIMARY, !playing, IC_MAX)) app_max_out(MAX_ALL);

    RectF view(L.list.x + S(2), bar.b() + S(14), L.list.w - S(4), L.list.b() - bar.b() - S(22));
    c.fill_rect(RectF(L.list.x + 1, view.y - S(3), L.list.w - 2, 1), th::line);
    float y0 = ui_scroll_begin(ui_id("page_scroll", P_OPTIMIZE), view, &app.scroll[P_OPTIMIZE], g_contentH[P_OPTIMIZE]);
    float y = y0 + S(10), x = view.x + S(16), w = view.w - S(36);
    g_viewH = view.h;
    Font* tf = F(FACE_BOLD, 17);
    Font* df = F(FACE_BODY, 15);
    for (int i = 0; i < app.issues.n; i++) {
        const Issue& is = app.issues[i];
        bool hasFix = is.fixes.n > 0;
        float textW = w - S(54) - (hasFix ? S(126) : S(20));
        Vec<Str> tl, lines;
        text_wrap(tf, is.title.c(), textW, tl);
        if (tl.n > 2) tl.resize(2);
        text_wrap(df, is.detail.c(), textW, lines);
        float h = rt_max(S(74), S(13) + tl.n * S(22) + S(4) + lines.n * S(19) + S(13));
        RectF card(x, y, w, h);
        y += h + S(8);
        if (card.b() < view.y || card.y > view.b()) continue;
        u32 col = sev_col(is.severity);
        bool hov = ui.hover(card) || ui.has_key(card);
        float ht = ui.approach(ui_id("issue", i), 0, hov ? 1.0f : 0.0f, 12);
        c.fill_chamfer(card, S(8), rgba(255, 255, 255, 8 + (int)(6 * ht)), 0x5);
        c.stroke_chamfer(card, S(8), 1, col_alpha(col, 0.20f + 0.30f * ht), 0x5);
        c.fill_rect(RectF(card.x, card.y + S(10), S(3), card.h - S(20)), col);
        int icon = is.severity >= 2 ? IC_ERROR : (is.severity == 1 ? IC_WARN : IC_INFO);
        ui_icon(icon, RectF(card.x + S(18), card.y + S(15), S(20), S(20)), col);
        float cx = card.x + S(54), dy = card.y + S(12) + tl.n * S(22) + S(3);
        for (int l = 0; l < tl.n; l++) draw_text(c, tf, cx, card.y + S(12) + l * S(22), tl[l].c(), th::text);
        for (int l = 0; l < lines.n; l++) draw_text(c, df, cx, dy + l * S(19), lines[l].c(), th::textDim);
        if (hasFix && ui_button(ui_id("fix", i), RectF(card.r() - S(16) - S(96), card.cy() - S(18), S(96), S(36)), "Fix",
                                is.severity >= 2 ? BTN_PRIMARY : BTN_SECONDARY)) fix_issue(is);
    }
    if (!app.issues.n && !checking) {
        ui_icon(IC_SHIELD, RectF(x + w * 0.5f - S(18), y + S(34), S(36), S(36)), col_alpha(th::good, 0.8f));
        draw_text_in(c, F(FACE_BODY, 16), RectF(x, y + S(82), w, S(24)), "No problems, no tips. Go and play.", th::textDim, ALIGN_CENTER);
        y += S(120);
    }
    g_contentH[P_OPTIMIZE] = y - y0 + S(6);
    ui_scroll_end();
    if (L.hasSide) system_card(L.side);
}

// ============================================================ mods
static Vec<ModFolder> g_mods;
static Str g_modsDir;

static void pack_row(Flow& f, int i) {
    const PackInfo& p = app.packs.packs[i];
    float h = S(62);
    if (!flow_visible(f, f.y, h)) { f.y += h; return; }
    Canvas& c = app.canvas;
    u32 id = ui_id(p.id.c(), 0x51a7);   // follows the pack when the list is reordered
    RectF row(f.x + S(4), f.y, f.w - S(8), h);
    f.y += h;
    bool hov = ui.hover(row) || ui.has_key(row);
    if (hov) set_intel_pack(i);
    float ht = ui.approach(id, 7, hov ? 1.0f : 0.0f, 12);
    if (ht > 0.01f) {
        c.fill_chamfer(row, S(6), rgba(255, 255, 255, (int)(9 * ht)), 0x5);
        c.fill_rect(RectF(row.x, row.y + S(12), S(2), h - S(24)), col_alpha(th::accent, 0.9f * ht));
    }
    bool bad = !p.problem.empty();
    draw_text_in(c, F(FACE_MONO, 15), RectF(row.x + S(6), row.y, S(34), h), str_from_int(i + 1).c(),
                 p.enabled ? th::accentHi : th::textFaint, ALIGN_CENTER);

    // controls, right to left: remove, on/off, down, up
    float cy = row.cy();
    RectF del(row.r() - S(12) - S(34), cy - S(17), S(34), S(34));
    RectF tg(del.x - S(22) - S(46), cy - S(12), S(46), S(24));
    RectF dn(tg.x - S(56) - S(30), cy - S(15), S(30), S(30));      // room for OFF in between
    RectF up(dn.x - S(4) - S(30), cy - S(15), S(30), S(30));
    if (ui_icon_button(ui_id("pack_del", (int)id), del, IC_TRASH)) app_pack_remove(i);
    bool on = p.enabled;
    if (ui_toggle(ui_id("pack_on", (int)id), tg, &on)) app_pack_toggle(i);
    toggle_label(tg, i < app.packs.packs.n && app.packs.packs[i].enabled);
    if (i + 1 < app.packs.packs.n) { if (ui_icon_button(ui_id("pack_dn", (int)id), dn, IC_CHEVRON_DOWN)) app_pack_move(i, 1); }
    else ui_icon(IC_CHEVRON_DOWN, RectF(dn.cx() - S(6.3f), dn.cy() - S(6.3f), S(12.6f), S(12.6f)), rgba(255, 255, 255, 30));
    if (i > 0) { if (ui_icon_button(ui_id("pack_up", (int)id), up, IC_CHEVRON_UP)) app_pack_move(i, -1); }
    else ui_icon(IC_CHEVRON_UP, RectF(up.cx() - S(6.3f), up.cy() - S(6.3f), S(12.6f), S(12.6f)), rgba(255, 255, 255, 30));
    if (i >= app.packs.packs.n) return;   // removed by a click above (--docs)
    const PackInfo& q = app.packs.packs[i];

    // name, badge and one line of detail
    float lx = row.x + S(46), maxw = up.x - S(16) - lx;
    Font* lf = F(FACE_BOLD, 17);
    Font* hf = F(FACE_BODY, 14);
    float ly = row.y + h * 0.5f - S(19);
    const char* badge = bad ? "CAN'T LOAD" : (q.addon ? "ADD-ON" : (q.version.empty() ? 0 : q.version.c()));
    u32 badgeCol = bad ? th::bad : (q.addon ? th::info : th::textDim);
    float bw = badge ? ui_badge_width(badge) + S(10) : 0;
    Str lab = text_ellipsize(lf, q.name.c(), rt_max(S(40), maxw - bw));
    float tw = draw_text(c, lf, lx, ly, lab.c(), q.enabled ? th::text : th::textDim);
    if (badge) ui_badge(lx + tw + S(10), ly + lf->ascent - lf->capHeight * 0.5f - S(9), badge, badgeCol);
    Str hint = bad ? q.problem : pack_size_text(q.size) + "  \xC2\xB7  " + pack_contents_text(q);
    draw_text(c, hf, lx, ly + S(23), text_ellipsize(hf, hint.c(), maxw).c(), bad ? col_alpha(th::bad, 0.9f) : th::textFaint);
    c.fill_rect(RectF(row.x + S(12), f_floor(row.b()) - 1, row.w - S(24), 1), rgba(255, 255, 255, 9));
}

static void copy_row(Flow& f, float cw) {
    const PackCopy& j = app.copy;
    int pm = (int)j.permille;
    Str hint = Str::fmt("%d%% of %s", pm / 10, pack_size_text(j.info.size).c());
    if (app.packQueue.n) hint += Str::fmt("  \xC2\xB7  %d more waiting", app.packQueue.n);
    Str label = Str::fmt("Adding \"%s\"", j.info.name.c());
    RectF ctrl = option_row(f, "pack_copy", label.c(), hint.c(),
        "The pack is copied into the launcher's library. Packs never go into the game folder.", cw);
    if (ctrl.w <= 0) return;
    Canvas& c = app.canvas;
    RectF bar(ctrl.x, ctrl.cy() - S(3), ctrl.w - S(110), S(6));
    c.fill_rect(bar, rgba(255, 255, 255, 20));
    c.fill_rect(RectF(bar.x, bar.y, bar.w * rt_clamp(pm, 0, 1000) / 1000.0f, bar.h), th::accent);
    if (ui_button(ui_id("pack_cancel"), RectF(ctrl.r() - S(96), ctrl.y, S(96), ctrl.h), "Cancel", BTN_GHOST))
        InterlockedExchange(&app.copy.cancel, 1);
}

static void scan_mods() {
    g_modsDir = app.inst.dir;
    if (app.docs) docs_mod_folders(g_mods);
    else mod_folders_scan(app.inst, g_mods);
}

static void mod_row(Flow& f, int i) {
    const ModFolder& m = g_mods[i];
    float h = S(ROW_H);
    if (!flow_visible(f, f.y, h)) { f.y += h; return; }
    bool bad = !m.problem.empty();
    Str hint = bad ? m.problem : Str::fmt("%s  \xC2\xB7  %d pak file%s", m.folder.c(), m.paks, m.paks == 1 ? "" : "s");
    u32 id = ui_id(m.folder.c(), 0x30d5);   // follows the mod when the list changes
    bool hov;
    RectF ctrl = row_frame(f, h, id, m.title.c(), hint.c(), false, bad ? "CAN'T START" : 0, th::bad, S(120), 0, &hov);
    if (hov) {
        // the title is the first line of description.txt; the panel gets the rest
        int nl = m.description.find_char('\n');
        Str more = nl >= 0 ? m.description.sub(nl + 1).trim() : Str();
        Str text;
        for (int k = 0; k < more.len(); k++) text += more[k] == '\n' ? ' ' : more[k];
        if (!text.empty()) text += " ";
        if (bad) text += m.problem;
        else if (app.oq.active) text += "This mod uses the retail game. Choose Retail only to open Engine setup and switch to Quake 4.";
        else text += Str::fmt("Play starts Quake 4 with %s. The mod's files load ahead of the game's and your packs, and "
                              "your launcher settings go into the mod's own config first.",
                              mod_launch_args(m.folder.c()).trim().c());
        set_intel_text(m.title.c(), text.c());
    }
    if (ctrl.w <= 0) return;
    bool active = q4_session_active(app.session);
    if (active && app.sessionGame.ieq(m.folder.c()))
        ui_button(ui_id("mod_play", (int)id), ctrl, "Running", BTN_SECONDARY, false);
    else if (app.oq.active) {
        if (ui_button(ui_id("mod_retail",(int)id),ctrl,"Retail only",BTN_GHOST,!active)) open_tool(MODAL_ENGINE);
    } else if (ui_button(ui_id("mod_play", (int)id), ctrl, "Play", BTN_SECONDARY, !bad && app.inst.ok && !active, IC_PLAY))
        app_launch(m.folder.c());
}

// ---------------------------------------------------------------- texture remaster
static Str count_text(int v) {   // 8343 -> "8,343"
    char buf[16];
    int n = fmt_buf(buf, sizeof(buf), "%d", v);
    Str r;
    for (int i = 0; i < n; i++) {
        if (i && buf[0] != '-' && (n - i) % 3 == 0) r += ',';
        r += buf[i];
    }
    return r;
}

static Str time_left_text(float s) {
    int m = f_iround(s / 60.0f);
    if (m <= 1) return Str("a minute left");
    if (m < 60) return Str::fmt("%d min left", m);
    int h = m / 60, mm = (m % 60 + 2) / 5 * 5;
    if (mm == 60) { h++; mm = 0; }
    if (!mm) return Str::fmt("%d h left", h);
    return Str::fmt("%d h %d min left", h, mm);
}

void fix_all_issues() {
    int n = 0;
    for (int i = 0; i < app.issues.n; i++)
        if (app.issues[i].severity >= 1 && app.issues[i].fixes.n) { q4_apply_fix(app.profile, app.issues[i]); n++; }
    if (!n) return;
    app_mark_dirty("Fix all");
    app_toast(Str::fmt("Applied %d fix%s", n, n == 1 ? "" : "es").c(), th::good, true);
}

// The run in progress, in words and as a share of the whole.
void remaster_progress(const RemasterStatus& st, Str& title, Str& detail, float& part) {
    title = Str::fmt("Remastering %s", rm_preset(app.docs ? app.rmPreset : app.rmRunPreset).label);
    part = 0;
    if (st.phase == RM_SCANNING) {
        detail = "Reading the game's textures";
        if (!st.scanTotal) return;
        detail += Str::fmt("  \xC2\xB7  %s of %s", count_text(st.scanned).c(), count_text(st.scanTotal).c());
        part = 0.02f * st.scanned / st.scanTotal;
    } else if (st.phase == RM_WORKING) {
        detail = Str::fmt("%s of %s", count_text(st.texturesDone).c(), count_text(st.textures).c());
        if (st.eta >= 0) detail += "  \xC2\xB7  " + time_left_text(st.eta);
        // aiMp counts this run's images only: the textures kept from before come on top
        float kept = st.textures ? (float)st.texturesKept / st.textures : 0;
        int todo = st.textures - st.texturesKept;
        float jobs = todo > 0 ? (float)(st.texturesDone + st.texturesFailed - st.texturesKept) / todo : 1;
        part = 0.02f + 0.96f * (kept + (1 - kept) * (st.aiMp > 0.01f ? 0.85f * (st.aiMpDone / st.aiMp) + 0.15f * jobs : jobs));
    } else if (st.phase == RM_PACKING) {
        detail = "Writing the pack";
        part = 0.99f;
    } else detail = "Starting";
}

static void progress_bar(const RectF& bar, float frac) {
    Canvas& c = app.canvas;
    c.fill_rect(bar, rgba(255, 255, 255, 20));
    c.fill_rect(RectF(bar.x, bar.y, bar.w * f_clamp01(frac), bar.h), th::accent);
}

// Keep Intel descriptions concise so the comparisons stay in view.
static const char* const RM_INTEL_ESRGAN =
    "The AI upscaler that redraws the game's images at four times the size, on your graphics card. Download gets "
    "Real-ESRGAN 0.2.5.0 (BSD-3-Clause, 45 MB) from its GitHub release. Choose folder uses a copy you have, unzipped "
    "with its models folder.";
static const char* const RM_INTEL_WHAT =
    "Pick a part of the game or rebuild everything. Effects covers particles and decals. Reflections covers "
    "environment maps. Menus includes the loading screens. Use Material Studio to inspect the textures in a group.";
static const char* const RM_INTEL_DETAIL =
    "2x makes each texture twice as wide and tall, up to 2048 pixels; 4x four times, up to 4096, which needs about "
    "four times the graphics card's memory, takes longer and makes packs four times the size. If the game runs out "
    "of memory with 4x packs, use 2x.";
static const char* const RM_INTEL_RUN =
    "Rebuilds every texture the way Quake 4 builds its own, from the enlarged images: normal maps, alpha masks, mip "
    "maps and the game's compressed formats. The pack goes into your library; the game's files are only read.";

static void remaster_section(Flow& f, float cw, float nx, float nw) {
    flow_section(f, "Remaster Textures");
    if (!app.rmNotice.empty()) {
        f.y += S(4);
        if (note_box(nx, f.y, nw, app.rmNoticeCol == th::bad ? IC_ERROR : IC_WARN, app.rmNoticeCol, app.rmNotice.c(), ui_id("rm_notice_x")))
            app.rmNotice.clear();
    }
    RemasterStatus st;
    bool running = app_remaster_status(st);
    const EsrganDownload& dl = app.esrganDl;
    {
        static const char* const names[] = { "Local", "Real-ESRGAN" };
        RectF ctrl = option_row(f, "rm_esrgan", "Upscaler", app.rmAI ? "AI detail on the GPU" : "Lanczos on the CPU",
            "Local uses a high quality filter on the CPU and works offline. Real-ESRGAN needs a separate download "
            "and a Vulkan graphics driver. Both methods use the same material finishes and comparison tools.", cw);
        if (ctrl.w > 0) {
            int sel = app.rmAI ? 1 : 0;
            if (app.esrganWhyNot) draw_text_in(app.canvas, F(FACE_BODY, 15), ctrl, "Local only on this PC", th::textDim, ALIGN_RIGHT);
            else if (ui_segmented(ui_id("rm_source_c"), ctrl, names, 2, &sel)) {
                app.rmAI = sel == 1;
                app_save_options();
            }
        }
    }
    if (app.rmAI || dl.thread) {
        bool ready = !app.esrganExe.empty();
        Str hint;
        if (dl.thread) hint = Str::fmt("Downloading  \xC2\xB7  %d%% of 45 MB", (int)dl.permille / 10);
        else if (ready) hint = app.esrganOwn ? Str("Ready  \xC2\xB7  downloaded by the launcher") : "Ready  \xC2\xB7  " + app.esrganDir;
        else hint = "Not here yet  \xC2\xB7  45 MB from GitHub";
        RectF ctrl = option_row(f, "rm_setup", "Real-ESRGAN", hint.c(), RM_INTEL_ESRGAN, cw);
        if (ctrl.w > 0) {
            float bw = (ctrl.w - S(10)) * 0.5f;
            if (dl.thread) {
                progress_bar(RectF(ctrl.x, ctrl.cy() - S(3), ctrl.w - S(110), S(6)), (int)dl.permille / 1000.0f);
                if (ui_button(ui_id("rm_dl_cancel"), RectF(ctrl.r() - S(96), ctrl.y, S(96), ctrl.h), "Cancel", BTN_GHOST))
                    app_esrgan_cancel();
            } else if (ready) {
                bw = rt_max(bw, S(160));
                if (ui_button(ui_id("rm_choose"), RectF(ctrl.r() - bw, ctrl.y, bw, ctrl.h), "Choose folder", BTN_GHOST, !running, IC_FOLDER))
                    app_esrgan_choose();
            } else {
                if (ui_button(ui_id("rm_dl"), RectF(ctrl.x, ctrl.y, bw, ctrl.h), "Download", BTN_SECONDARY, true, IC_ARROW_RIGHT))
                    app_esrgan_download();
                if (ui_button(ui_id("rm_choose"), RectF(ctrl.x + bw + S(10), ctrl.y, bw, ctrl.h), "Choose folder", BTN_GHOST, true, IC_FOLDER))
                    app_esrgan_choose();
            }
        }
    }

    // what and how big
    const char* labels[RM_PRESET_COUNT];
    for (int i = 0; i < RM_PRESET_COUNT; i++) labels[i] = rm_preset(i).label;
    {
        const RmPreset& pr = rm_preset(app.rmPreset);
        RectF ctrl = option_row(f, "rm_what", "What to Remaster", pr.what, RM_INTEL_WHAT, cw);
        if (ctrl.w > 0) {
            int sel = app.rmPreset;
            bool changed;
            if (seg_fits(labels, RM_PRESET_COUNT, ctrl.w)) changed = ui_segmented(ui_id("rm_what_c"), ctrl, labels, RM_PRESET_COUNT, &sel);
            else {
                Vec<Str> items;
                for (int i = 0; i < RM_PRESET_COUNT; i++) items.push(Str(labels[i]));
                changed = ui_dropdown(ui_id("rm_what_c"), ctrl, items, &sel);
            }
            if (changed && sel >= 0 && sel < RM_PRESET_COUNT && sel != app.rmPreset) { app.rmPreset = sel; app_save_options(); }
        }
    }
    {
        static const char* const SCALES[] = { "2x", "4x" };
        RectF ctrl = option_row(f, "rm_detail", "Detail", app.rmScale == 4 ? "Four times the size, up to 4096 px"
                                                                          : "Twice the size, up to 2048 px", RM_INTEL_DETAIL, cw);
        if (ctrl.w > 0) {
            int sel = app.rmScale == 4 ? 1 : 0;
            if (ui_segmented(ui_id("rm_detail_c"), ctrl, SCALES, 2, &sel)) { app.rmScale = sel ? 4 : 2; app_save_options(); }
        }
    }

    const char* blocked = app_remaster_blocked();
    {
        RectF ctrl = option_row(f, "rm_style", "Material Studio", app.rmStyle ? "Custom surface detail" : "Original surface response",
            "Classic keeps the original remaster. Refined and Strong enhance local contrast, surface relief and highlights. "
            "Preview the encoded result, inspect normal maps under a moving light and exclude individual textures.", cw);
        if (ctrl.w > 0) {
            float bw = S(130);
            Vec<Str> choices;
            for (int i = 0; i <= RM_STRONG; i++) choices.push(Str(rm_style(i)));
            int sel = app.rmStyle;
            if (ui_dropdown(ui_id("rm_style_c"), RectF(ctrl.x, ctrl.y, ctrl.w - bw - S(10), ctrl.h), choices, &sel)) {
                app.rmStyle = sel;
                app_save_options();
            }
            if (ui_button(ui_id("rm_studio"), RectF(ctrl.r() - bw, ctrl.y, bw, ctrl.h), "Preview", BTN_SECONDARY,
                          !blocked && !running, IC_SEARCH)) open_tool(MODAL_STUDIO);
        }
    }
    // the run
    if (running) {
        Str label, hint;
        float frac = 0;
        remaster_progress(st, label, hint, frac);
        RectF ctrl = option_row(f, "rm_run", label.c(), hint.c(), RM_INTEL_RUN, cw);
        if (ctrl.w > 0) {
            progress_bar(RectF(ctrl.x, ctrl.cy() - S(3), ctrl.w - S(110), S(6)), frac);
            if (ui_button(ui_id("rm_stop"), RectF(ctrl.r() - S(96), ctrl.y, S(96), ctrl.h), "Stop", BTN_GHOST)) app_remaster_stop();
        }
    } else if (app.rmPendingPacks.n) {
        const char* why = app_packs_blocked();
        const char* hint = app.rmAddFailed ? "It couldn't be added to your packs: see above"
                         : why ? "The pack will be added after the game closes" : "Adding it to your packs";
        RectF ctrl = option_row(f, "rm_pending", Str::fmt("%s Is Ready", rm_preset(app.rmPendingPreset).packName).c(), hint, RM_INTEL_RUN, cw);
        if (ctrl.w > 0 && app.rmAddFailed && ui_button(ui_id("rm_retry"), ctrl, "Try again", BTN_SECONDARY, true, IC_REFRESH))
            app_remaster_retry_add();
    } else {
        const RmPreset& pr = rm_preset(app.rmPreset);
        Str hint = blocked ? Str(blocked) : Str::fmt("Adds \"%s\" to your packs", pr.packName);
        RectF ctrl = option_row(f, "rm_start", "Make the Pack", hint.c(), RM_INTEL_RUN, cw);
        if (ctrl.w > 0 && ui_button(ui_id("rm_start_b"), ctrl, "Start remaster", BTN_PRIMARY, !blocked, IC_PLAY))
            app_remaster_start(false);
    }
    if (app.rmHasSaved && !running && !app.rmPendingPacks.n && !app.docs) {
        const RemasterSaved& sv = app.rmSaved;
        Str hint = Str::fmt("%s at %dx  \xC2\xB7  %s of %s textures done", rm_preset(sv.preset).label, sv.scale,
                            count_text(sv.texturesDone).c(), count_text(sv.textures).c());
        if (sv.ai && (app.esrganWhyNot || app.esrganExe.empty())) hint = "Needs Real-ESRGAN to continue";
        if (app.inst.ok && !path_ieq(sv.game.c(), app.inst.dir.c())) hint = "Made from another Quake 4 folder";
        RectF ctrl = option_row(f, "rm_saved", "Unfinished Remaster", hint.c(),
            "A remaster that was stopped, or that the launcher closed in the middle of. Carry on picks it up where it "
            "was, with its own choices; Discard deletes what it has made so far.", cw);
        if (ctrl.w > 0) {
            float bw = (ctrl.w - S(10)) * 0.5f;
            if (ui_button(ui_id("rm_carry"), RectF(ctrl.x, ctrl.y, bw, ctrl.h), "Carry on", BTN_SECONDARY, !app_remaster_blocked(true), IC_PLAY))
                app_remaster_start(true);
            if (ui_button(ui_id("rm_discard"), RectF(ctrl.x + bw + S(10), ctrl.y, bw, ctrl.h), "Discard", BTN_GHOST, true, IC_TRASH))
                app_remaster_discard();
        }
    }
    f.y += S(12);
    note_box(nx, f.y, nw, IC_INFO, th::info, app.rmAI ?
        "Real-ESRGAN uses your GPU. Preview one texture before starting a full pack. You can stop and resume later. "
        "The original game archives stay untouched." :
        "Local works offline with no downloads. Try Refined to bring out surface detail, then compare in Preview. "
        "You can stop and resume later. The original game archives stay untouched.");
}

void page_mods(const RectF& r) {
    // fresh view of the folders on entering the page and when the window is activated again
    static bool entered = false, wasFocused = true;
    static bool rootOk = true;
    bool entering = app.pageT < 0.1f;
    bool refresh = !app.packs.scanned || (entering && !entered) || (app.focused && !wasFocused);
    entered = entering;
    wasFocused = app.focused;
    if (refresh && !app.docs) {
        app_packs_refresh();
        pack_root_for_game(app.packs, &rootOk);
        scan_mods();
    }
    if (!(g_modsDir == app.inst.dir)) scan_mods();

    PageLayout L = page_layout(r, P_MODS);
    Flow f = list_begin(L);
    Canvas& c = app.canvas;
    float cw = ctrl_width(f);
    const PackLibrary& lib = app.packs;
    const char* blocked = app_packs_blocked();
    float nx = f.x + S(18), nw = f.w - S(36);

    remaster_section(f, cw, nx, nw);

    flow_section(f, app.oq.active ? "Retail asset packs" : "Asset Packs");
    if (app.oq.active) {
        RectF ctrl = option_row(f,"oq_packs","openQ4 visual packs","Choose your own load order for openQ4",
            "Select image-only packs, including Atmosphere and remastered textures. You can use packs that are "
            "off in retail. openQ4 uses its own selection and priority. Experimental, requires NTFS.",cw);
        if (ctrl.w > 0 && ui_button(ui_id("oq_mods"),ctrl,"Visual packs",BTN_SECONDARY,true,IC_MODS)) {
            open_oq_settings(OQ_PACK_PAGE);
        }
    }
    atmosphere_row(f);
    if (!app.packNotice.empty()) {
        f.y += S(4);
        if (note_box(nx, f.y, nw, app.packNoticeCol == th::bad ? IC_ERROR : IC_WARN, app.packNoticeCol, app.packNotice.c(), ui_id("pack_notice_x")))
            app.packNotice.clear();
    }
    {
        RectF ctrl = option_row(f, "pack_add", "Add Packs", "A .pk4 or .zip, or drop files here",
            "A pack is a .pk4 (a zip file) with textures, models, sounds or other game files in Quake 4's folder layout, "
            "such as textures/... or models/... at its top level. It is copied into the launcher's library, so the "
            "game folder stays untouched, and loads only when you play from the launcher.", cw);
        if (ctrl.w > 0) {
            float bw = (ctrl.w - S(10)) * 0.5f;
            if (ui_button(ui_id("pack_add_b"), RectF(ctrl.x, ctrl.y, bw, ctrl.h), "Add pack...", BTN_SECONDARY, true, IC_PLUS) && !app.docs) {
                Vec<Str> files;
                if (sys_open_files(app.hwnd, "Add packs to Quake 4 Reborn", "Quake 4 packs (*.pk4, *.zip)", "*.pk4;*.zip", files))
                    app_packs_add(files);
            }
            if (ui_button(ui_id("pack_open"), RectF(ctrl.x + bw + S(10), ctrl.y, bw, ctrl.h), "Open folder", BTN_GHOST) && !app.docs) {
                fs_mkdirs(lib.onDir.c());
                fs_mkdirs(lib.offDir.c());
                sys_shell_open(lib.root.c());
            }
        }
    }
    if (app.copy.thread) copy_row(f, cw);
    if (!lib.packs.n && !app.copy.thread) {
        float h = S(96);
        if (flow_visible(f, f.y, h)) {
            RectF box(f.x + S(18), f.y + S(8), f.w - S(36), h - S(16));
            c.stroke_chamfer(box, S(8), 1, rgba(255, 255, 255, 26), 0x5);
            ui_icon(IC_MODS, RectF(box.x + S(22), box.cy() - S(14), S(28), S(28)), th::textFaint);
            draw_text(c, F(FACE_BOLD, 17), box.x + S(66), box.y + S(16), "No packs yet", th::text);
            wrap_draw(box.x + S(66), box.y + S(40), box.w - S(88),
                      "Add a .pk4 to give Quake 4 new textures, models or sounds, or make one with Remaster Textures above.",
                      F(FACE_BODY, 15), th::textDim, S(20), 2);
        }
        f.y += h;
    }
    for (int i = 0; i < lib.packs.n; i++) pack_row(f, i);

    f.y += S(12);
    if (blocked && !app.docs) note_box(nx, f.y, nw, IC_WARN, th::warn, blocked);
    if (!rootOk && !app.docs)
        note_box(nx, f.y, nw, IC_ERROR, th::bad, "Quake 4 can't open the packs folder: its path has characters your system's "
                 "language settings don't cover, so packs won't load. Run the launcher in portable mode from a simpler folder.");
    if (lib.looseItems == 1)
        note_box(nx, f.y, nw, IC_WARN, th::warn, "The packs folder has a file or folder that isn't a pack. Quake 4 loads it "
                 "ahead of every pack while a pack is on.");
    else if (lib.looseItems)
        note_box(nx, f.y, nw, IC_WARN, th::warn, Str::fmt("The packs folder has %d files or folders that aren't packs. Quake 4 loads "
                 "them ahead of every pack while a pack is on.", lib.looseItems).c());
    if (pack_any_normals(lib))
        note_box(nx, f.y, nw, IC_INFO, th::info, "A pack that is on has .dds normal maps, so while it is on Quake 4 loads "
                 "textures and normal maps compressed, as Medium texture quality does, whatever Texture Quality says. "
                 "Otherwise the pack's textures would not show.");
    else if (pack_any_dds(lib))
        note_box(nx, f.y, nw, IC_INFO, th::info, "A pack that is on has .dds textures, so while it is on Quake 4 loads "
                 "precompressed textures, as High texture quality does, whatever Texture Quality says. Otherwise the "
                 "pack's textures would not show.");
    note_box(nx, f.y, nw, IC_INFO, th::info, "Packs load only when you start Quake 4 from the launcher. Where two packs "
             "change the same file, the one higher in the list wins.");

    flow_section(f, "Mod Folders");
    {
        RectF ctrl = option_row(f, "manage_library", "Mod library", "Install, update and restore mods",
            "Drop one ZIP here or in the library. Check conflicts, play a mod or restore an archived version.", S(200));
        if (ctrl.w > 0 && ui_button(ui_id("manage_mods"),ctrl,"Mod library",BTN_SECONDARY,true,IC_MODS)) hub_open(hub::MODS);
    }
    {
        Str hint = !app.inst.ok ? Str("Quake 4 was not found") : (g_mods.n ? Str::fmt("%d next to q4base", g_mods.n) : Str("None installed"));
        RectF ctrl = option_row(f, "mods_dir", "In Your Quake 4 Install", hint.c(),
            "Full mods live in their own folder next to q4base, usually with a description.txt that names them in "
            "Quake 4's Mods menu. Play starts one with your settings, your packs and the after-play check, the same "
            "as Play Quake 4.", S(200));
        if (ctrl.w > 0 && ui_button(ui_id("mods_open"), ctrl, "Open game folder", BTN_GHOST, app.inst.ok) && !app.docs)
            sys_shell_open(app.inst.dir.c());
        for (int i = 0; i < g_mods.n; i++) mod_row(f, i);
        if (g_mods.n) {
            f.y += S(12);
            note_box(nx, f.y, nw, IC_INFO, th::info, "Each mod keeps its own copy of the Quake 4 config. Before a mod "
                     "starts, the launcher puts your settings into its copy. Where a mod and a pack change the same "
                     "file, the mod wins.");
        }
    }
    list_end(f);
    if (L.hasSide) draw_intel_panel(L.side);
}

// ============================================================ launcher settings
static Str backup_label(const Str& name) {
    // Quake4Config-YYYYMMDD-HHMMSS.cfg
    if (name.istarts_with("Quake4Config-original")) return Str("Original config (before Quake 4 Reborn)");
    const char* s = name.c() + 13;
    if (name.len() < 13 + 15) return name;
    Str label = Str::fmt("%.4s-%.2s-%.2s  %.2s:%.2s:%.2s", s, s + 4, s + 6, s + 9, s + 11, s + 13);
    if (name.len() == 36 && s[15] == '_') label += Str::fmt("  /  %d", name.sub(29, 3).to_int() + 1);
    return label;
}

void page_launcher(const RectF& r) {
    PageLayout L = page_layout(r, P_SETTINGS);
    Flow f = list_begin(L);
    Canvas& c = app.canvas;
    float cw = ctrl_width(f);

    flow_section(f, "Quake 4");
    {
        Str hint = app.inst.ok ? app.inst.dir : Str("Not found");
        RectF ctrl = option_row(f, "set_dir", "Game Folder", hint.c(),
            "The Quake 4 installation the launcher manages. It is found automatically for the GOG and Steam versions; "
            "choose it yourself for a copy installed somewhere else.", cw);
        if (ctrl.w > 0) {
            float bw = (ctrl.w - S(10)) * 0.5f;
            if (ui_button(ui_id("set_browse"), RectF(ctrl.x, ctrl.y, bw, ctrl.h), "Browse...", BTN_SECONDARY)) app_select_folder();
            if (ui_button(ui_id("set_detect"), RectF(ctrl.x + bw + S(10), ctrl.y, bw, ctrl.h), "Detect", BTN_GHOST)) {
                q4_detect_all(app.found);
                if (app.found.n) {
                    if (app_set_install(app.found[0], app.profile.empty())) app_toast(Str::fmt("Found Quake 4 (%s)", app.found[0].source.c()).c(), th::good);
                }
                else app_toast("No Quake 4 installation found", th::warn);
            }
        }
        if (app.inst.ok) {
            Str v = Str::fmt("Version %s  \xC2\xB7  %s%s", app.inst.version.empty() ? "unknown" : app.inst.version.c(), app.inst.source.ieq("Manual") ? "your folder" : app.inst.source.c(),
                             app.inst.hasMP ? "  \xC2\xB7  multiplayer installed" : "");
            ctrl = option_row(f, "set_ver", "Installation", v.c(),
                "Quake 4 1.4.2 or later is recommended; the GOG version is 1.4.3. The game folder and its config can be opened from here.", cw);
            if (ctrl.w > 0) {
                float bw = (ctrl.w - S(10)) * 0.5f;
                if (ui_button(ui_id("set_open_game"), RectF(ctrl.x, ctrl.y, bw, ctrl.h), "Open folder", BTN_GHOST)) sys_shell_open(app.inst.dir.c());
                if (ui_button(ui_id("set_open_cfg"), RectF(ctrl.x + bw + S(10), ctrl.y, bw, ctrl.h), "Show config", BTN_GHOST))
                    sys_explore_select(q4_user_file(app.inst, "Quake4Config.cfg").c());
            }
        }
    }

    {
        RectF ctrl = option_row(f, "set_engine", "Game Engine", app.oq.active ? "openQ4   /   Windows x64" : "Retail Quake 4   /   Try openQ4",
            "Choose the original game or a separate openQ4 installation. Set the renderer and effects for openQ4 "
            "here. The other settings pages control retail Quake 4.", cw);
        if (ctrl.w > 0 && ui_button(ui_id("engine_setup"),ctrl,"Engine setup",BTN_SECONDARY,true,IC_CHIP))
            open_tool(MODAL_ENGINE);
    }

    flow_section(f, "Settings Guard");
    {
        RectF ctrl = option_row(f, "set_policy", "After You Play", "When the game changed your settings",
            "Quake 4 rewrites its config when you change options in the game menu, and its Video Quality option resets "
            "resolution and anti-aliasing. Ask shows what changed so you decide; Restore always puts your launcher "
            "settings back; Keep adopts the game's changes.", cw);
        if (ctrl.w > 0) {
            static const char* const P3[] = { "Ask me", "Restore", "Keep" };
            int sel = app.policy;
            if (ui_segmented(ui_id("set_policy_seg"), ctrl, P3, 3, &sel)) { app.policy = sel; app_save_options(); }
        }
        bool g = app.guardHook;
        if (option_toggle(f, "set_guard", "Guard Outside the Launcher", "Also when started from GOG Galaxy or a shortcut",
            "Adds one line to Quake 4's autoexec.cfg that loads q4reborn.cfg, a copy of your settings. They then apply "
            "however the game is started. Turning this off removes both again.", &g)) {
            app_set_guard(g);
        }
    }

    flow_section(f, "Launch");
    {
        RectF ctrl = option_row(f, "set_after", "When the Game Starts", 0,
            "What the launcher does while you play. Minimized, it reports changed settings when the game closes.", cw);
        if (ctrl.w > 0) {
            static const char* const A3[] = { "Minimize", "Stay open", "Close" };
            int sel = app.afterLaunch;
            if (ui_segmented(ui_id("set_after_seg"), ctrl, A3, 3, &sel)) { app.afterLaunch = sel; app_save_options(); }
        }
        if (option_toggle(f, "set_dpi", "Sharp on High-DPI Screens", "Stops Windows from scaling the game",
            "With display scaling above 100%, Windows can blur Quake 4 or place its window wrongly. This starts the game "
            "as DPI-aware, unless you set your own compatibility options on Quake4.exe.", &app.dpiFix))
            app_save_options();
        if (option_toggle(f, "set_badge", "Reborn Badge in the Game", "On the main menu and loading screens",
            "Shows QUAKE 4 REBORN and what it enhances (texture packs, resolution, anti-aliasing) on the game's main "
            "menu and loading screens. It loads like an asset pack, so the game folder isn't changed; a mod with its "
            "own menus keeps them.", &app.badge))
            app_save_options();
        ctrl = option_row(f, "set_args", "Extra Arguments", 0,
            "Added to the game's command line, for example +set com_showFPS 1. Most players leave this empty. Quake 4 "
            "reads only the first 64 words of its command line, and these come after the launcher's own.", cw);
        bool argsChanged = ctrl.w > 0 && ui_textbox(ui_id("set_args_tb"), ctrl, &app.extraArgs, 240, false, "+set ...", true);
        if (argsChanged) app_save_options();
        // the packs as a Play would find them: fresh on entering the page and when the window is activated again
        static bool entered = false, wasFocused = true;
        bool entering = app.pageT < 0.1f;
        bool refresh = (entering && !entered) || (app.focused && !wasFocused);
        entered = entering;
        wasFocused = app.focused;
        bool any = !app.extraArgs.trim().empty();
        if (refresh && any && !app.docs) app_packs_refresh();
        const ArgsFit& fit = app_extra_args_fit(argsChanged || refresh);
        if (fit.lostMod > fit.lost && !(g_modsDir == app.inst.dir)) scan_mods();   // a mod's Play adds 3 words
        Str note;
        if (fit.open)
            note = "A quote here isn't closed, and Quake 4 stops reading its command line at one, so the launcher "
                   "leaves out that command and the rest. Close the quote or remove it.";
        else if (fit.lost > 0)
            note = Str::fmt("Too long for Quake 4: it reads only the first 64 words of its command line, and the "
                            "launcher's own come first, so the last %d %s here are left out%s.",
                            fit.lost, fit.lost == 1 ? "word" : "words",
                            g_mods.n && fit.lostMod > fit.lost ? Str::fmt(" (%d when you play a mod)", fit.lostMod).c() : "");
        else if (fit.lostMod > 0 && g_mods.n)
            note = Str::fmt("Too long for Quake 4 when you play a mod: it reads only the first 64 words of its command "
                            "line, and a mod adds 3 to the launcher's own, so the last %d %s here are left out then.",
                            fit.lostMod, fit.lostMod == 1 ? "word" : "words");
        if (!note.empty()) {
            f.y += S(6);
            note_box(f.x + S(18), f.y, f.w - S(36), IC_WARN, th::warn, note.c());
        }
    }

    flow_section(f, "Launcher");
    {
        if (option_toggle(f, "set_anim", "Animations", "Background slideshow and embers",
            "Turn off for a still background and lower CPU use on old PCs.", &app.animations))
            app_save_options();
        if (option_toggle(f, "set_adv", "Show Advanced Settings", 0,
            "Shows expert settings such as individual texture compression and memory options.", &app.showAdvanced))
            app_save_options();
        Str hint = app.docs ? Str("C:\\Users\\Player\\AppData\\Roaming\\Quake 4 Reborn") : q4r_paths().dir;
        RectF ctrl = option_row(f, "set_data", "Launcher Data", hint.c(),
            "Your profile, config backups and the log are kept here. Create a file named portable.txt next to the "
            "launcher to keep them in a Q4R-Data folder beside it instead.", cw);
        if (ctrl.w > 0) {
            float bw = (ctrl.w - S(10)) * 0.5f;
            if (ui_button(ui_id("set_open_data"), RectF(ctrl.x, ctrl.y, bw, ctrl.h), "Open folder", BTN_GHOST)) sys_shell_open(q4r_paths().dir.c());
            if (ui_button(ui_id("set_open_log"), RectF(ctrl.x + bw + S(10), ctrl.y, bw, ctrl.h), "Open log", BTN_GHOST)) sys_shell_open(q4r_paths().log.c());
        }
    }

    flow_section(f, "Config Backups");
    {
        if (!app.backupsLoaded || app.pageT == 0) { q4_list_backups(app.backups); app.backupsLoaded = true; }
        reveal_row(f, S(44), ui_id("set_backups"));
        if (!app.backups.n) {
            if (flow_visible(f, f.y, S(40))) draw_text(c, F(FACE_BODY, 15), f.x + S(24), f.y + S(10), "No backups yet. One is made each time the launcher changes the game's config.", th::textDim);
            f.y += S(40);
        }
        int dated = app.backups.n;
        if (dated && app.backups.back().ieq("Quake4Config-original.cfg")) dated--;
        if (dated > 8) {
            Str label = app.allBackups ? Str("Show recent backups only") : Str::fmt("Show %d older backup%s", dated - 8, dated == 9 ? "" : "s");
            if (flow_visible(f, f.y, S(32)) && ui_link(ui_id("more_backups"), f.x + S(24), f.y + S(4), label.c(), F(FACE_BOLD, 15), th::accent)) {
                app.allBackups = !app.allBackups;
                ui.request_frames();
            }
            f.y += S(32);
        }
        int shown = app.allBackups ? dated : rt_min(dated, 8);
        for (int i = 0; i < app.backups.n; i++) {
            bool orig = app.backups[i].istarts_with("Quake4Config-original");
            if (i >= shown && !orig) continue;
            Str lab = backup_label(app.backups[i]);
            RectF ctrl = option_row(f, app.backups[i].c(), lab.c(), 0,
                "Puts this copy of Quake4Config.cfg back and makes it your launcher profile. The current config is backed up first.", S(150), S(44));
            if (ctrl.w > 0 && ui_button(ui_id("bk_restore", i), ctrl, "Restore", BTN_GHOST, app.inst.ok)) {
                app.confirmArg = app.backups[i];
                app_open_confirm("Restore backup", Str::fmt("Restore the config from %s? It becomes your launcher profile; the current config is backed up first.", lab.c()).c(),
                                 "Restore", CONFIRM_RESTORE_BACKUP);
            }
        }
    }

    flow_section(f, "Maintenance");
    {
        RectF ctrl = option_row(f, "set_reimport", "Re-import from Quake 4", 0,
            "Replaces your launcher profile with the settings currently in Quake 4's config. Use it if you edited the config by hand.", S(200));
        if (ctrl.w > 0 && ui_button(ui_id("set_reimport_b"), ctrl, "Re-import", BTN_SECONDARY, app.inst.ok))
            app_open_confirm("Re-import settings", "Replace your launcher profile with the settings in Quake 4's config right now?", "Re-import", CONFIRM_REIMPORT);
        ctrl = option_row(f, "set_reset", "Reset Everything", 0,
            "Sets every setting to the launcher's recommendation (or the Quake 4 default where there is none) at your desktop resolution. Key bindings are kept.", S(200));
        if (ctrl.w > 0 && ui_button(ui_id("set_reset_b"), ctrl, "Reset", BTN_DANGER))
            app_open_confirm("Reset everything", "Set every setting to the recommended value at your desktop resolution? Key bindings are kept.", "Reset", CONFIRM_RESET_ALL);
    }

    flow_section(f, "About");
    {
        static const char* const ABOUT[] = {
            "An unofficial launcher. It ships no game files and reads your own copy of Quake 4.",
            "Free software under the GNU General Public License v3: you may share and change it.",
            "Quake 4 is a trademark of id Software LLC, a ZeniMax Media company, who are not involved with this project.",
            "Fonts: Orbitron, Rajdhani and Share Tech Mono, under the SIL Open Font License 1.1.",
        };
        const int nAbout = (int)(sizeof(ABOUT) / sizeof(ABOUT[0]));
        Font* tf = F(FACE_DISPLAY, 15, FW_BOLD);
        Font* df = F(FACE_BODY, 15);
        float x = f.x + S(24), tx = x + S(76);
        float tw = rt_max(S(120), f.x + f.w - S(24) - tx);
        Vec<Str> lines[4];
        int nLines = 0;
        for (int i = 0; i < nAbout; i++) { text_wrap(df, ABOUT[i], tw, lines[i]); nLines += lines[i].n; }
        float lineH = S(20), paraGap = S(6), btnH = S(36);
        float h = S(34) + nLines * lineH + (nAbout - 1) * paraGap + S(12) + btnH + S(18);
        if (flow_visible(f, f.y, h)) {
            draw_emblem(c, x, f.y + S(8), S(56));
            draw_text(c, tf, tx, f.y + S(8), "QUAKE 4 REBORN  " Q4R_VERSION_STR, th::text, S(2));
            float y = f.y + S(34);
            for (int i = 0; i < nAbout; i++) {
                for (int j = 0; j < lines[i].n; j++, y += lineH)
                    draw_text(c, df, tx, y, lines[i][j].c(), i == nAbout - 1 ? th::textFaint : th::textDim);
                if (i < nAbout - 1) y += paraGap;
            }
            y += S(12);
            float bw = rt_min(S(220), (tw - S(10)) * 0.5f);
            if (ui_button(ui_id("about_github"), RectF(tx, y, bw, btnH), "View on GitHub", BTN_SECONDARY))
                sys_shell_open(Q4R_REPO_URL);
            if (ui_button(ui_id("about_license"), RectF(tx + bw + S(10), y, bw, btnH), "License", BTN_GHOST))
                sys_shell_open(Q4R_REPO_URL "/blob/main/LICENSE");
        }
        f.y += h;
    }
    list_end(f);
    if (L.hasSide) draw_intel_panel(L.side);
}
