#include "ui/ui.h"

UI ui;

namespace th {
// Quake 4's menus: olive drab over black, orange for what has focus
u32 bg = rgba(6, 7, 4);
u32 panel = rgba(15, 18, 9, 224);
u32 panel2 = rgba(22, 27, 13, 236);
u32 panelHi = rgba(32, 39, 19, 240);
u32 line = rgba(170, 184, 92, 30);
u32 lineStrong = rgba(170, 184, 92, 74);
u32 text = rgba(236, 238, 226);
u32 textDim = rgba(160, 167, 140);
u32 textFaint = rgba(106, 113, 90);
u32 accent = rgba(255, 138, 30);
u32 accentHi = rgba(255, 178, 77);
u32 accentLo = rgba(196, 90, 8);
u32 good = rgba(140, 212, 84);
u32 warn = rgba(255, 176, 32);
u32 bad = rgba(255, 77, 77);
u32 info = rgba(69, 200, 230);
u32 olive = rgba(144, 154, 73);
}

// key-name callbacks provided by the application (Quake 4 key names)
const char* (*ui_key_name_fn)(UINT vk, LPARAM lp) = 0;
const char* (*ui_mouse_name_fn)(int button) = 0;

u32 ui_id(const char* s, int n) { return ui_id2(hash_str(s), n); }

// ============================================================ frame
void UI::begin_frame(Canvas* canvas, float frameDt) {
    c = canvas;
    dt = frameDt;
    time += frameDt;
    hot = hotNext;
    hotNext = 0;
    cursor = 0;
    animating = false;
    layer = 0;
    scrollStack.clear();
    captureDone = false;
    captured.clear();
    if (capturing) {
        for (int i = 0; i < in.keys.n && !captureDone; i++) {
            const KeyEvent& k = in.keys[i];
            if (!k.down) continue;
            if (k.vk == VK_ESCAPE) { captureDone = true; break; }
            const char* n = ui_key_name_fn ? ui_key_name_fn(k.vk, k.lp) : 0;
            if (n) { captured = n; captureDone = true; }
        }
        for (int b = 0; b < 5 && !captureDone; b++)
            if (in.pressed[b]) {
                const char* n = ui_mouse_name_fn ? ui_mouse_name_fn(b) : 0;
                if (n) { captured = n; captureDone = true; }
            }
        if (!captureDone && in.wheel != 0) { captured = in.wheel > 0 ? "MWHEELUP" : "MWHEELDOWN"; captureDone = true; }
        for (int b = 0; b < 5; b++) in.pressed[b] = in.released[b] = false;
        in.wheel = 0;
        in.keys.clear();
        in.chars.clear();
        animating = true;
    }
}

bool UI::mouse_in(const RectF& r) const { return r.contains(in.mx, in.my); }

bool UI::hover(const RectF& r) {
    if (modal && layer == 0) return false;
    if (popupId && layer < 2 && popupRect.contains(in.mx, in.my)) return false;
    if (scrollStack.n && !scrollStack.back().view.contains(in.mx, in.my)) return false;
    return mouse_in(r);
}

bool UI::clicked(const RectF& r, int btn) { return hover(r) && in.pressed[btn]; }

float& UI::anim(u32 id, int slot, float init) {
    u32 key = id * 8u + (u32)slot;
    for (int i = animKeys.n - 1; i >= 0; i--) if (animKeys[i] == key) return animVals[i];
    animKeys.push(key);
    animVals.push(init);
    return animVals.back();
}

float UI::approach(u32 id, int slot, float target, float speed) {
    float& v = anim(id, slot, target);
    v = f_approach(v, target, speed, dt);
    if (f_abs(v - target) > 0.002f) animating = true;
    else v = target;
    return v;
}

// ============================================================ helpers
static Font* fb(float sz) { return font_get(FACE_BOLD, f_iround(sz * ui.s)); }
static Font* fm(float sz) { return font_get(FACE_BODY, f_iround(sz * ui.s)); }
static Font* fmono(float sz) { return font_get(FACE_MONO, f_iround(sz * ui.s)); }

static Str upper(const char* s) { return Str(s).upper(); }

void ui_panel(const RectF& r, float cut, u32 fill, u32 stroke) {
    float k = cut * ui.s;
    u32 f = fill ? fill : th::panel;
    // a little olive light at the top, like the game's panels
    u32 top = col_lerp(f, col_with_alpha(th::olive, col_a(f)), 0.10f);
    ui.c->fill_chamfer_grad_v(r, k, top, f, 0x5);
    ui.c->stroke_chamfer(r, k, 1, stroke ? stroke : th::line, 0x5);
}

// A slanted edge one pixel wide, from (x, y0) down to (x + (y1 - y0), y1).
static void slant(Canvas& c, float x, float y0, float y1, u32 col) {
    float w = rt_max(1.0f, ui.s);
    V2 q[4] = { { x, y0 }, { x + w, y0 }, { x + w + (y1 - y0), y1 }, { x + (y1 - y0), y1 } };
    c.fill_poly(q, 4, col);
}

void ui_section(float x, float y, float w, const char* title) {
    Canvas& c = *ui.c;
    Font* f = font_get(FACE_DISPLAY, f_iround(11 * ui.s), FW_BOLD);
    Str t = upper(title);
    float tw = text_width(f, t.c(), 2.0f * ui.s);
    // Quake 4's tab: a rule with a raised piece behind the title, cut at 45 degrees
    float base = f_floor(y + f->ascent + 6 * ui.s), top = f_floor(y - 5 * ui.s);
    float x0 = x - 10 * ui.s, x1 = f_floor(x + tw + 8 * ui.s), h = base - top;
    V2 tab[4] = { { x0, base }, { x0, top }, { x1, top }, { x1 + h, base } };
    c.fill_poly(tab, 4, col_alpha(th::olive, 0.15f));
    c.fill_rect(RectF(x0, top, x1 - x0, 1), col_alpha(th::olive, 0.6f));
    slant(c, x1, top, base, col_alpha(th::olive, 0.6f));
    c.fill_grad_h(RectF(x0, base, x + w - x0, 1), col_alpha(th::olive, 0.6f), col_alpha(th::olive, 0.06f));
    draw_text(c, f, x, y, t.c(), th::accent, 2.0f * ui.s);
}

void ui_marker(float x, float y, float size, u32 col) {
    V2 p[3] = { { x, y }, { x + size, y }, { x + size, y + size } };
    ui.c->fill_poly(p, 3, col);
}

void ui_brackets(const RectF& r, float len, u32 col) {
    Canvas& c = *ui.c;
    float t = rt_max(1.0f, f_floor(1.5f * ui.s));
    RectF q = RectF(f_floor(r.x), f_floor(r.y), f_floor(r.w), f_floor(r.h));
    c.fill_rect(RectF(q.x, q.y, len, t), col);
    c.fill_rect(RectF(q.x, q.y + t, t, len - t), col);
    c.fill_rect(RectF(q.r() - len, q.y, len, t), col);
    c.fill_rect(RectF(q.r() - t, q.y + t, t, len - t), col);
    c.fill_rect(RectF(q.x, q.b() - t, len, t), col);
    c.fill_rect(RectF(q.x, q.b() - len, t, len - t), col);
    c.fill_rect(RectF(q.r() - len, q.b() - t, len, t), col);
    c.fill_rect(RectF(q.r() - t, q.b() - len, t, len - t), col);
}

void ui_grid(const RectF& r, float step, u32 col) {
    Canvas& c = *ui.c;
    float arm = rt_max(2.0f, f_floor(2.5f * ui.s));
    for (float y = r.y + step * 0.5f; y < r.b(); y += step) {
        for (float x = r.x + step * 0.5f; x < r.r(); x += step) {
            float fx = f_floor(x), fy = f_floor(y);
            c.fill_rect(RectF(fx - arm, fy, arm * 2 + 1, 1), col);
            c.fill_rect(RectF(fx, fy - arm, 1, arm), col);
            c.fill_rect(RectF(fx, fy + 1, 1, arm), col);
        }
    }
}

float ui_badge_width(const char* text) {
    Font* f = fb(11);
    return text_width(f, upper(text).c(), 1.0f * ui.s) + 14 * ui.s;
}

void ui_badge(float x, float y, const char* text, u32 col, bool filled) {
    Font* f = fb(11);
    Str t = upper(text);
    float w = ui_badge_width(text), h = 18 * ui.s;
    RectF r(x, y, w, h);
    if (filled) ui.c->fill_chamfer(r, 4 * ui.s, col, 0x5);
    else {
        ui.c->fill_chamfer(r, 4 * ui.s, col_alpha(col, 0.14f), 0x5);
        ui.c->stroke_chamfer(r, 4 * ui.s, 1, col_alpha(col, 0.55f), 0x5);
    }
    draw_text_in(*ui.c, f, r, t.c(), filled ? rgba(16, 10, 4) : col, ALIGN_CENTER, 1.0f * ui.s);
}

void ui_spinner(float x, float y, float r, u32 col) {
    float a = ui.time * 5.0f;
    ui.c->arc(x, y, r, 2.5f * ui.s, f_fmod(a, 2 * PI_F) - PI_F, f_fmod(a, 2 * PI_F) - PI_F + 4.2f, col);
    ui.animating = true;
}

// ============================================================ icons
static void poly(const RectF& r, const float* pts, int n, u32 col) {   // pts in 0..1 box
    V2 p[32];
    for (int i = 0; i < n && i < 32; i++) p[i] = { r.x + pts[i * 2] * r.w, r.y + pts[i * 2 + 1] * r.h };
    ui.c->fill_poly(p, n, col);
}
static void ln(const RectF& r, float x0, float y0, float x1, float y1, float th, u32 col) {
    ui.c->line(r.x + x0 * r.w, r.y + y0 * r.h, r.x + x1 * r.w, r.y + y1 * r.h, th, col);
}

void ui_icon(int icon, const RectF& r, u32 col) {
    Canvas& c = *ui.c;
    float t = rt_max(1.5f, r.w * 0.09f);
    switch (icon) {
    case IC_PLAY: { static const float p[] = { 0.22f, 0.1f, 0.9f, 0.5f, 0.22f, 0.9f }; poly(r, p, 3, col); } break;
    case IC_OPTIMIZE: { static const float p[] = { 0.58f, 0.04f, 0.18f, 0.56f, 0.46f, 0.56f, 0.38f, 0.96f, 0.82f, 0.42f, 0.53f, 0.42f };
        poly(r, p, 6, col); } break;
    case IC_DISPLAY: case IC_MONITOR:
        c.stroke_rect(RectF(r.x + r.w * 0.06f, r.y + r.h * 0.14f, r.w * 0.88f, r.h * 0.58f), t, col);
        c.fill_rect(RectF(r.x + r.w * 0.44f, r.y + r.h * 0.72f, r.w * 0.12f, r.h * 0.12f), col);
        c.fill_rect(RectF(r.x + r.w * 0.26f, r.y + r.h * 0.84f, r.w * 0.48f, t), col);
        break;
    case IC_GRAPHICS: {
        static const float a[] = { 0.5f, 0.06f, 0.94f, 0.34f, 0.5f, 0.62f, 0.06f, 0.34f };
        poly(r, a, 4, col);
        V2 b[3] = { { r.x + r.w * 0.06f, r.y + r.h * 0.56f }, { r.x + r.w * 0.5f, r.y + r.h * 0.84f }, { r.x + r.w * 0.94f, r.y + r.h * 0.56f } };
        c.stroke_poly(b, 3, t, col, false);
    } break;
    case IC_AUDIO: {
        static const float p[] = { 0.08f, 0.36f, 0.28f, 0.36f, 0.52f, 0.12f, 0.52f, 0.88f, 0.28f, 0.64f, 0.08f, 0.64f };
        poly(r, p, 6, col);
        c.arc(r.x + r.w * 0.52f, r.cy(), r.w * 0.22f, t, -0.9f, 0.9f, col);
        c.arc(r.x + r.w * 0.52f, r.cy(), r.w * 0.38f, t, -0.9f, 0.9f, col);
    } break;
    case IC_CONTROLS: {
        c.stroke_rrect(RectF(r.x + r.w * 0.24f, r.y + r.h * 0.06f, r.w * 0.52f, r.h * 0.88f), r.w * 0.26f, t, col);
        c.fill_rect(RectF(r.x + r.w * 0.5f - t * 0.5f, r.y + r.h * 0.18f, t, r.h * 0.2f), col);
    } break;
    case IC_GAMEPLAY:
        c.stroke_circle(r.cx(), r.cy(), r.w * 0.3f, t, col);
        ln(r, 0.5f, 0.02f, 0.5f, 0.3f, t, col); ln(r, 0.5f, 0.7f, 0.5f, 0.98f, t, col);
        ln(r, 0.02f, 0.5f, 0.3f, 0.5f, t, col); ln(r, 0.7f, 0.5f, 0.98f, 0.5f, t, col);
        c.fill_circle(r.cx(), r.cy(), t * 0.8f, col);
        break;
    case IC_MODS: {
        V2 o[6] = { { r.x + r.w * 0.5f, r.y + r.h * 0.06f }, { r.x + r.w * 0.9f, r.y + r.h * 0.28f }, { r.x + r.w * 0.9f, r.y + r.h * 0.72f },
                    { r.x + r.w * 0.5f, r.y + r.h * 0.94f }, { r.x + r.w * 0.1f, r.y + r.h * 0.72f }, { r.x + r.w * 0.1f, r.y + r.h * 0.28f } };
        c.stroke_poly(o, 6, t, col, true);
        ln(r, 0.1f, 0.28f, 0.5f, 0.5f, t, col); ln(r, 0.9f, 0.28f, 0.5f, 0.5f, t, col); ln(r, 0.5f, 0.5f, 0.5f, 0.94f, t, col);
    } break;
    case IC_SETTINGS: {
        V2 p[32];
        int n = 0;
        for (int i = 0; i < 8; i++) {
            float a0 = i * PI_F / 4;
            float rs[4] = { 0.36f, 0.48f, 0.48f, 0.36f };
            float as[4] = { -0.30f, -0.18f, 0.18f, 0.30f };
            for (int k = 0; k < 4; k++)
                p[n++] = { r.cx() + f_cos(a0 + as[k]) * r.w * rs[k], r.cy() + f_sin(a0 + as[k]) * r.h * rs[k] };
        }
        c.fill_poly(p, n, col);
        c.fill_circle(r.cx(), r.cy(), r.w * 0.15f, th::bg);
    } break;
    case IC_CLOSE: ln(r, 0.2f, 0.2f, 0.8f, 0.8f, t, col); ln(r, 0.8f, 0.2f, 0.2f, 0.8f, t, col); break;
    case IC_MINIMIZE: ln(r, 0.2f, 0.62f, 0.8f, 0.62f, t, col); break;
    case IC_CHECK: {
        V2 p[3] = { { r.x + r.w * 0.16f, r.y + r.h * 0.52f }, { r.x + r.w * 0.42f, r.y + r.h * 0.76f }, { r.x + r.w * 0.86f, r.y + r.h * 0.26f } };
        c.stroke_poly(p, 3, t * 1.3f, col, false);
    } break;
    case IC_WARN: {
        static const float p[] = { 0.5f, 0.06f, 0.96f, 0.9f, 0.04f, 0.9f };
        poly(r, p, 3, col);
        c.fill_rect(RectF(r.cx() - t * 0.6f, r.y + r.h * 0.34f, t * 1.2f, r.h * 0.3f), th::bg);
        c.fill_rect(RectF(r.cx() - t * 0.6f, r.y + r.h * 0.7f, t * 1.2f, t * 1.2f), th::bg);
    } break;
    case IC_ERROR:
        c.fill_circle(r.cx(), r.cy(), r.w * 0.46f, col);
        ln(r, 0.33f, 0.33f, 0.67f, 0.67f, t * 1.2f, th::bg); ln(r, 0.67f, 0.33f, 0.33f, 0.67f, t * 1.2f, th::bg);
        break;
    case IC_INFO:
        c.fill_circle(r.cx(), r.cy(), r.w * 0.46f, col);
        c.fill_rect(RectF(r.cx() - t * 0.6f, r.y + r.h * 0.44f, t * 1.2f, r.h * 0.32f), th::bg);
        c.fill_rect(RectF(r.cx() - t * 0.6f, r.y + r.h * 0.24f, t * 1.2f, t * 1.2f), th::bg);
        break;
    case IC_FOLDER: {
        static const float p[] = { 0.06f, 0.18f, 0.4f, 0.18f, 0.48f, 0.3f, 0.94f, 0.3f, 0.94f, 0.84f, 0.06f, 0.84f };
        poly(r, p, 6, col);
    } break;
    case IC_CHEVRON_DOWN: {
        V2 p[3] = { { r.x + r.w * 0.2f, r.y + r.h * 0.36f }, { r.x + r.w * 0.5f, r.y + r.h * 0.66f }, { r.x + r.w * 0.8f, r.y + r.h * 0.36f } };
        c.stroke_poly(p, 3, t, col, false);
    } break;
    case IC_CHEVRON_UP: {
        V2 p[3] = { { r.x + r.w * 0.2f, r.y + r.h * 0.64f }, { r.x + r.w * 0.5f, r.y + r.h * 0.34f }, { r.x + r.w * 0.8f, r.y + r.h * 0.64f } };
        c.stroke_poly(p, 3, t, col, false);
    } break;
    case IC_PLUS: ln(r, 0.5f, 0.16f, 0.5f, 0.84f, t * 1.2f, col); ln(r, 0.16f, 0.5f, 0.84f, 0.5f, t * 1.2f, col); break;
    case IC_TRASH: {   // bin with a lid and a handle
        ln(r, 0.12f, 0.24f, 0.88f, 0.24f, t, col);
        V2 h[4] = { { r.x + r.w * 0.38f, r.y + r.h * 0.24f }, { r.x + r.w * 0.38f, r.y + r.h * 0.1f },
                    { r.x + r.w * 0.62f, r.y + r.h * 0.1f }, { r.x + r.w * 0.62f, r.y + r.h * 0.24f } };
        c.stroke_poly(h, 4, t, col, false);
        V2 b[4] = { { r.x + r.w * 0.22f, r.y + r.h * 0.32f }, { r.x + r.w * 0.28f, r.y + r.h * 0.92f },
                    { r.x + r.w * 0.72f, r.y + r.h * 0.92f }, { r.x + r.w * 0.78f, r.y + r.h * 0.32f } };
        c.stroke_poly(b, 4, t, col, false);
        ln(r, 0.43f, 0.42f, 0.43f, 0.8f, t * 0.8f, col);
        ln(r, 0.57f, 0.42f, 0.57f, 0.8f, t * 0.8f, col);
    } break;
    case IC_SHIELD: {
        static const float p[] = { 0.5f, 0.04f, 0.9f, 0.18f, 0.86f, 0.56f, 0.5f, 0.96f, 0.14f, 0.56f, 0.1f, 0.18f };
        poly(r, p, 6, col);
    } break;
    case IC_CHIP:
        c.stroke_rect(RectF(r.x + r.w * 0.22f, r.y + r.h * 0.22f, r.w * 0.56f, r.h * 0.56f), t, col);
        c.fill_rect(RectF(r.x + r.w * 0.38f, r.y + r.h * 0.38f, r.w * 0.24f, r.h * 0.24f), col);
        for (int i = 0; i < 3; i++) {
            float o = 0.32f + i * 0.18f;
            ln(r, o, 0.04f, o, 0.22f, t, col); ln(r, o, 0.78f, o, 0.96f, t, col);
            ln(r, 0.04f, o, 0.22f, o, t, col); ln(r, 0.78f, o, 0.96f, o, t, col);
        }
        break;
    case IC_REFRESH: case IC_UNDO: {
        c.arc(r.cx(), r.cy(), r.w * 0.34f, t, icon == IC_REFRESH ? -2.6f : -0.5f, icon == IC_REFRESH ? 2.0f : 4.1f, col);
        float ax = icon == IC_REFRESH ? 0.82f : 0.18f;
        static const float pr[] = { 0.66f, 0.12f, 0.98f, 0.2f, 0.78f, 0.46f };
        static const float pu[] = { 0.34f, 0.12f, 0.02f, 0.2f, 0.22f, 0.46f };
        (void)ax;
        poly(r, icon == IC_REFRESH ? pr : pu, 3, col);
    } break;
    case IC_ARROW_RIGHT: {
        ln(r, 0.12f, 0.5f, 0.8f, 0.5f, t, col);
        V2 p[3] = { { r.x + r.w * 0.56f, r.y + r.h * 0.24f }, { r.x + r.w * 0.86f, r.y + r.h * 0.5f }, { r.x + r.w * 0.56f, r.y + r.h * 0.76f } };
        c.stroke_poly(p, 3, t, col, false);
    } break;
    case IC_DOT: c.fill_circle(r.cx(), r.cy(), r.w * 0.3f, col); break;
    case IC_MAX: {   // two chevrons pointing up: everything to the top
        float tt = t * 1.35f;
        V2 a[3] = { { r.x + r.w * 0.12f, r.y + r.h * 0.50f }, { r.x + r.w * 0.5f, r.y + r.h * 0.14f }, { r.x + r.w * 0.88f, r.y + r.h * 0.50f } };
        V2 b[3] = { { r.x + r.w * 0.12f, r.y + r.h * 0.88f }, { r.x + r.w * 0.5f, r.y + r.h * 0.52f }, { r.x + r.w * 0.88f, r.y + r.h * 0.88f } };
        c.stroke_poly(a, 3, tt, col, false);
        c.stroke_poly(b, 3, tt, col, false);
    } break;
    default: break;
    }
}

// ============================================================ widgets
static bool button_logic(u32 id, const RectF& r, bool enabled, bool& hov) {
    hov = enabled && ui.hover(r);
    if (hov) { ui.hotNext = id; ui.cursor = 1; }
    if (hov && ui.in.pressed[0]) ui.active = id;
    bool click = false;
    if (ui.active == id && ui.in.released[0]) {
        click = hov;
        ui.active = 0;
    }
    return click;
}

// The label, with an optional icon before it, centred in the button.
static void button_label(Canvas& c, Font* f, const RectF& r, const Str& t, u32 col, float tracking, int icon, u32 iconCol) {
    if (!icon) { draw_text_in(c, f, r, t.c(), col, ALIGN_CENTER, tracking); return; }
    float isz = f_floor(f->capHeight * 1.3f), gap = f_floor(isz * 0.55f);
    float tw = text_width(f, t.c(), tracking);
    float x = f_floor(r.cx() - (isz + gap + tw) * 0.5f);
    ui_icon(icon, RectF(x, f_floor(r.cy() - isz * 0.5f), isz, isz), iconCol);
    draw_text_in(c, f, RectF(x + isz + gap, r.y, tw + 4, r.h), t.c(), col, ALIGN_LEFT, tracking);
}

bool ui_button(u32 id, const RectF& r, const char* label, int style, bool enabled, int icon) {
    bool hov;
    bool click = button_logic(id, r, enabled, hov);
    float ht = ui.approach(id, 0, hov ? 1.0f : 0.0f, 14);
    bool pressed = ui.active == id && hov;
    Canvas& c = *ui.c;
    float cut = rt_min(8 * ui.s, r.h * 0.3f);
    Str t = upper(label);
    Font* f = fb(r.h > 44 * ui.s ? 20.0f : 15.0f);
    RectF rr = pressed ? r.offset(0, 1) : r;
    if (style == BTN_PRIMARY) {
        if (enabled) {
            c.glow_rect(rr.inset(3 * ui.s), (14 + 10 * ht) * ui.s, col_alpha(th::accent, 0.22f + 0.3f * ht));
            u32 top = col_lerp(rgba(255, 154, 46), rgba(255, 186, 90), ht);
            u32 bot = col_lerp(rgba(222, 98, 10), rgba(242, 122, 26), ht);
            c.fill_chamfer_grad_v(rr, cut, top, bot, 0x5);
            c.fill_rect(RectF(rr.x + cut, rr.y, rr.w - cut * 2, 1), rgba(255, 236, 200, 150));
            button_label(c, f, rr, t, rgba(26, 12, 0), 1.4f * ui.s, icon, rgba(26, 12, 0));
        } else {
            c.fill_chamfer(rr, cut, rgba(50, 54, 38), 0x5);
            button_label(c, f, rr, t, th::textFaint, 1.4f * ui.s, icon, th::textFaint);
        }
    } else if (style == BTN_GHOST) {
        if (ht > 0) c.fill_chamfer(rr, cut, rgba(144, 154, 73, (int)(26 * ht)), 0x5);
        u32 tc = enabled ? col_lerp(th::textDim, th::text, ht) : th::textFaint;
        button_label(c, f, rr, t, tc, 1.2f * ui.s, icon, tc);
    } else {
        u32 base = style == BTN_DANGER ? th::bad : th::accent;
        c.fill_chamfer(rr, cut, rgba(144, 154, 73, 16 + (int)(20 * ht)), 0x5);
        c.stroke_chamfer(rr, cut, 1, enabled ? col_lerp(th::lineStrong, base, ht) : th::line, 0x5);
        u32 tc = !enabled ? th::textFaint : (style == BTN_DANGER ? col_lerp(th::text, th::bad, ht) : col_lerp(th::text, th::accentHi, ht));
        button_label(c, f, rr, t, tc, 1.2f * ui.s, icon, enabled ? col_lerp(th::accent, th::accentHi, ht) : th::textFaint);
    }
    return click && enabled;
}

bool ui_icon_button(u32 id, const RectF& r, int icon, const char*) {
    bool hov;
    bool click = button_logic(id, r, true, hov);
    float ht = ui.approach(id, 0, hov ? 1.0f : 0.0f, 16);
    if (ht > 0) ui.c->fill_rect(r, icon == IC_CLOSE ? rgba(232, 17, 35, (int)(230 * ht)) : rgba(255, 255, 255, (int)(22 * ht)));
    float sz = rt_min(r.w, r.h) * 0.42f;
    ui_icon(icon, RectF(r.cx() - sz * 0.5f, r.cy() - sz * 0.5f, sz, sz), col_lerp(th::textDim, th::text, ht));
    return click;
}

bool ui_link(u32 id, float x, float y, const char* text, Font* f, u32 col) {
    float w = text_width(f, text);
    RectF r(x, y, w, (float)f->height);
    bool hov;
    bool click = button_logic(id, r, true, hov);
    draw_text(*ui.c, f, x, y, text, hov ? th::accentHi : col);
    if (hov) ui.c->fill_rect(RectF(x, y + f->ascent + 2, w, 1), th::accentHi);
    return click;
}

bool ui_toggle(u32 id, const RectF& r, bool* v) {
    bool hov;
    bool click = button_logic(id, r.inset(-4 * ui.s), true, hov);
    if (click) *v = !*v;
    float t = ui.approach(id, 0, *v ? 1.0f : 0.0f, 16);
    float ht = ui.approach(id, 1, hov ? 1.0f : 0.0f, 14);
    Canvas& c = *ui.c;
    float rad = r.h * 0.5f;
    if (t > 0.01f) c.glow_rect(r.inset(rad * 0.6f), 10 * ui.s * t, col_alpha(th::accent, 0.25f * t));
    u32 track = col_lerp(col_lerp(rgba(40, 46, 26), rgba(54, 62, 34), ht), th::accent, t);
    c.fill_rrect(r, rad, track);
    if (t < 0.99f) c.stroke_rrect(r, rad, 1, col_alpha(th::lineStrong, 1 - t));
    float kr = rad - 3 * ui.s;
    float kx = f_lerp(r.x + rad, r.r() - rad, t);
    c.fill_circle(kx, r.cy() + 1, kr, rgba(0, 0, 0, 90));
    c.fill_circle(kx, r.cy(), kr, col_lerp(rgba(196, 200, 180), rgba(255, 255, 255), t));
    return click;
}

bool ui_checkbox(u32 id, const RectF& r, bool* v, const char* label) {
    bool hov;
    bool click = button_logic(id, r, true, hov);
    if (click) *v = !*v;
    float box = 16 * ui.s;
    RectF b(r.x, r.cy() - box * 0.5f, box, box);
    Canvas& c = *ui.c;
    c.fill_chamfer(b, 3 * ui.s, *v ? th::accent : rgba(32, 38, 20), 0x5);
    c.stroke_chamfer(b, 3 * ui.s, 1, hov ? th::accent : th::lineStrong, 0x5);
    if (*v) ui_icon(IC_CHECK, b.inset(2 * ui.s), rgba(20, 10, 0));
    draw_text_in(c, fm(15), RectF(b.r() + 8 * ui.s, r.y, r.w - box - 8 * ui.s, r.h), label, hov ? th::text : th::textDim);
    return click;
}

bool ui_slider(u32 id, const RectF& r, float* v, float minv, float maxv, float step, const char* valueText) {
    float valW = 64 * ui.s;
    RectF track(r.x + 8 * ui.s, r.cy() - 2 * ui.s, r.w - valW - 22 * ui.s, 4 * ui.s);
    RectF hit(r.x, r.y, track.r() + 8 * ui.s - r.x, r.h);
    bool hov = ui.hover(hit);
    if (hov) { ui.hotNext = id; ui.cursor = 1; }
    if (hov && ui.in.pressed[0]) ui.active = id;
    bool changed = false;
    float old = *v;
    if (ui.active == id) {
        if (ui.in.down[0]) {
            float t = f_clamp01((ui.in.mx - track.x) / track.w);
            float nv = minv + t * (maxv - minv);
            if (step > 0) nv = minv + f_iround((nv - minv) / step) * step;
            *v = rt_clamp(nv, minv, maxv);
        } else ui.active = 0;
    }
    if (hov && ui.in.wheel != 0 && ui.active != id) {
        float st = step > 0 ? step : (maxv - minv) / 100;
        *v = rt_clamp(*v + (ui.in.wheel > 0 ? st : -st), minv, maxv);
        ui.in.wheel = 0;
    }
    if (f_abs(*v - old) > 1e-6f) changed = true;
    float t = f_clamp01((*v - minv) / (maxv - minv));
    float ht = ui.approach(id, 0, (hov || ui.active == id) ? 1.0f : 0.0f, 14);
    Canvas& c = *ui.c;
    c.fill_rrect(track, track.h * 0.5f, col_alpha(th::olive, 0.3f));
    RectF fill(track.x, track.y, track.w * t, track.h);
    if (fill.w > 0.5f) c.fill_rrect(fill, track.h * 0.5f, col_lerp(th::accentLo, th::accent, 0.6f + 0.4f * ht));
    float kx = track.x + track.w * t, ky = track.cy();
    float kr = (7 + 1.5f * ht) * ui.s;
    if (ui.active == id) c.fill_circle(kx, ky, kr + 6 * ui.s, col_alpha(th::accent, 0.25f), true);
    c.fill_circle(kx, ky + 1, kr, rgba(0, 0, 0, 100));
    c.fill_circle(kx, ky, kr, rgba(255, 255, 255));
    c.fill_circle(kx, ky, kr * 0.45f, th::accent);
    RectF vr(r.r() - valW, r.y, valW, r.h);
    c.fill_chamfer(vr.inset(0, 6 * ui.s), 4 * ui.s, rgba(0, 0, 0, 70), 0x5);
    draw_text_in(c, fmono(15), vr, valueText, ui.active == id ? th::accentHi : th::text, ALIGN_CENTER);
    return changed;
}

bool ui_segmented(u32 id, const RectF& r, const char* const* labels, int n, int* sel) {
    Canvas& c = *ui.c;
    float cut = 6 * ui.s;
    c.fill_chamfer(r, cut, rgba(0, 0, 0, 70), 0x5);
    c.stroke_chamfer(r, cut, 1, th::line, 0x5);
    float sw = r.w / n;
    bool changed = false;
    float target = *sel >= 0 ? sw * *sel : -1;
    float& pos = ui.anim(id, 0, target);
    if (*sel >= 0) {
        if (pos < 0) pos = target;
        pos = f_approach(pos, target, 18, ui.dt);
        if (f_abs(pos - target) > 0.3f) ui.animating = true; else pos = target;
        RectF hl(r.x + pos + 2 * ui.s, r.y + 2 * ui.s, sw - 4 * ui.s, r.h - 4 * ui.s);
        c.glow_rect(hl.inset(2 * ui.s), 8 * ui.s, col_alpha(th::accent, 0.25f));
        c.fill_chamfer_grad_v(hl, cut - 1, th::accentHi, th::accent, 0x5);
    }
    Font* f = fb(14);
    for (int i = 0; i < n; i++) {
        RectF sr(r.x + sw * i, r.y, sw, r.h);
        u32 sid = ui_id2(id, i);
        bool hov;
        bool click = button_logic(sid, sr, true, hov);
        if (click && *sel != i) { *sel = i; changed = true; }
        float ht = ui.approach(sid, 0, hov ? 1.0f : 0.0f, 14);
        u32 tc = (*sel == i) ? rgba(26, 12, 0) : col_lerp(th::textDim, th::text, ht);
        if (*sel != i && ht > 0) c.fill_chamfer(sr.inset(2 * ui.s), cut - 1, rgba(144, 154, 73, (int)(24 * ht)), 0x5);
        draw_text_in(c, f, sr, upper(labels[i]).c(), tc, ALIGN_CENTER, 1.0f * ui.s);
    }
    return changed;
}

bool ui_dropdown(u32 id, const RectF& r, const Vec<Str>& items, int* sel, const char* placeholder) {
    bool changed = false;
    if (ui.popupResultId == id) {
        if (ui.popupResult >= 0 && ui.popupResult != *sel) { *sel = ui.popupResult; changed = true; }
        ui.popupResultId = 0;
        ui.popupResult = -1;
    }
    bool hov;
    bool click = button_logic(id, r, true, hov);
    bool open = ui.popupId == id;
    if (click) {
        if (open) ui.popupId = 0;
        else {
            ui.popupId = id;
            ui.popupAnchor = r;
            ui.popupItems = items;
            ui.popupSel = *sel;
            ui.popupScroll = -1;
            ui.popupT = 0;
        }
    }
    float ht = ui.approach(id, 0, (hov || open) ? 1.0f : 0.0f, 14);
    Canvas& c = *ui.c;
    float cut = 5 * ui.s;
    c.fill_chamfer(r, cut, rgba(0, 0, 0, 90 + (int)(20 * ht)), 0x5);
    c.stroke_chamfer(r, cut, 1, col_lerp(th::lineStrong, th::accent, ht), 0x5);
    const char* txt = (*sel >= 0 && *sel < items.n) ? items[*sel].c() : (placeholder ? placeholder : "");
    Font* f = fm(16);
    RectF tr(r.x + 12 * ui.s, r.y, r.w - 40 * ui.s, r.h);
    Str shown = text_ellipsize(f, txt, tr.w);
    draw_text_in(c, f, tr, shown.c(), *sel >= 0 ? th::text : th::textDim);
    float isz = 14 * ui.s;
    ui_icon(IC_CHEVRON_DOWN, RectF(r.r() - 26 * ui.s, r.cy() - isz * 0.5f, isz, isz), open ? th::accent : th::textDim);
    return changed;
}

static int utf8_prev(const Str& s, int i) {
    if (i <= 0) return 0;
    i--;
    while (i > 0 && (s[i] & 0xC0) == 0x80) i--;
    return i;
}
static int utf8_next(const Str& s, int i) {
    if (i >= s.len()) return s.len();
    i++;
    while (i < s.len() && (s[i] & 0xC0) == 0x80) i++;
    return i;
}

bool ui_textbox(u32 id, const RectF& r, Str* s, int maxLen, bool q4colors, const char* placeholder) {
    bool hov = ui.hover(r);
    if (hov) { ui.hotNext = id; ui.cursor = 2; }
    bool changed = false;
    if (hov && ui.in.pressed[0] && ui.focus != id) { ui.focus = id; ui.caret = s->len(); ui.caretTime = ui.time; }
    else if (ui.in.pressed[0] && !hov && ui.focus == id) ui.focus = 0;
    bool focused = ui.focus == id;
    if (focused) {
        ui.animating = true;
        if (ui.caret > s->len()) ui.caret = s->len();
        for (int i = 0; i < ui.in.chars.n; i++) {
            u32 ch = ui.in.chars[i];
            if (ch == 0x16) {   // Ctrl+V
                if (OpenClipboard(0)) {
                    HANDLE hdl = GetClipboardData(CF_UNICODETEXT);
                    const wchar_t* w = hdl ? (const wchar_t*)GlobalLock(hdl) : 0;
                    if (w) {
                        Str paste = str_from_wide(w);
                        GlobalUnlock(hdl);
                        Str clean;
                        for (int k = 0; k < paste.len(); k++) if ((u8)paste[k] >= 32 && paste[k] != '"') clean.append_char(paste[k]);
                        Str ns = s->sub(0, ui.caret) + clean + s->sub(ui.caret);
                        if (ns.len() > maxLen) ns.truncate(maxLen);
                        ui.caret = rt_min(ui.caret + clean.len(), ns.len());
                        *s = ns;
                        changed = true;
                    }
                    CloseClipboard();
                }
                continue;
            }
            if (ch < 32 || ch == '"' || ch == 127) continue;
            char buf[5];
            int n = 0;
            if (ch < 0x80) buf[n++] = (char)ch;
            else if (ch < 0x800) { buf[n++] = (char)(0xC0 | (ch >> 6)); buf[n++] = (char)(0x80 | (ch & 63)); }
            else { buf[n++] = (char)(0xE0 | (ch >> 12)); buf[n++] = (char)(0x80 | ((ch >> 6) & 63)); buf[n++] = (char)(0x80 | (ch & 63)); }
            buf[n] = 0;
            if (s->len() + n > maxLen) continue;
            *s = s->sub(0, ui.caret) + buf + s->sub(ui.caret);
            ui.caret += n;
            changed = true;
        }
        for (int i = 0; i < ui.in.keys.n; i++) {
            const KeyEvent& k = ui.in.keys[i];
            if (!k.down) continue;
            switch (k.vk) {
            case VK_BACK: if (ui.caret > 0) { int p = utf8_prev(*s, ui.caret); *s = s->sub(0, p) + s->sub(ui.caret); ui.caret = p; changed = true; } break;
            case VK_DELETE: if (ui.caret < s->len()) { int nx = utf8_next(*s, ui.caret); *s = s->sub(0, ui.caret) + s->sub(nx); changed = true; } break;
            case VK_LEFT: ui.caret = utf8_prev(*s, ui.caret); break;
            case VK_RIGHT: ui.caret = utf8_next(*s, ui.caret); break;
            case VK_HOME: ui.caret = 0; break;
            case VK_END: ui.caret = s->len(); break;
            case VK_RETURN: case VK_ESCAPE: case VK_TAB: ui.focus = 0; break;
            }
            ui.caretTime = ui.time;
        }
    }
    Canvas& c = *ui.c;
    float cut = 5 * ui.s;
    float ht = ui.approach(id, 0, (hov || focused) ? 1.0f : 0.0f, 14);
    c.fill_chamfer(r, cut, rgba(0, 0, 0, 110), 0x5);
    c.stroke_chamfer(r, cut, 1, focused ? th::accent : col_lerp(th::lineStrong, th::accentLo, ht), 0x5);
    Font* f = fm(16);
    RectF tr(r.x + 12 * ui.s, r.y, r.w - 24 * ui.s, r.h);
    c.push_clip(tr.inset(0, 2));
    float baseY = f_floor(tr.cy() + f->capHeight * 0.5f + 0.5f) - f->ascent;
    if (s->empty() && !focused && placeholder) draw_text(c, f, tr.x, baseY, placeholder, th::textFaint);
    else if (q4colors && !focused) draw_text_q4(c, f, tr.x, baseY, s->c(), th::text);
    else draw_text(c, f, tr.x, baseY, s->c(), th::text);
    if (focused && f_fmod(ui.time - ui.caretTime, 1.0f) < 0.55f) {
        Str pre = s->sub(0, ui.caret);
        float cx = tr.x + text_width(f, pre.c());
        c.fill_rect(RectF(cx, tr.cy() - f->capHeight * 0.8f, 1.5f * ui.s, f->capHeight * 1.6f), th::accentHi);
    }
    c.pop_clip();
    return changed;
}

bool ui_keyslot(u32 id, const RectF& r, const char* key, Str& out) {
    Canvas& c = *ui.c;
    float cut = 5 * ui.s;
    bool capturing = ui.capturing == id;
    if (capturing && ui.captureDone) {
        ui.capturing = 0;
        if (!ui.captured.empty()) { out = ui.captured; return true; }
        capturing = false;
    }
    bool hov;
    bool click = !capturing && button_logic(id, r, true, hov);
    if (capturing) hov = true;
    if (click) { ui.capturing = id; ui.focus = 0; }
    bool cleared = !capturing && hov && ui.in.pressed[1];
    float ht = ui.approach(id, 0, hov ? 1.0f : 0.0f, 14);
    if (capturing) {
        float pulse = 0.5f + 0.5f * f_sin(ui.time * 7);
        c.glow_rect(r.inset(2), 10 * ui.s, col_alpha(th::accent, 0.2f + 0.25f * pulse));
        c.fill_chamfer(r, cut, rgba(60, 30, 5, 220), 0x5);
        c.stroke_chamfer(r, cut, 1.5f, col_lerp(th::accentLo, th::accentHi, pulse), 0x5);
        draw_text_in(c, fb(13), r, "PRESS A KEY", th::accentHi, ALIGN_CENTER, 1.0f * ui.s);
        ui.animating = true;
        return false;
    }
    bool empty = !key || !*key;
    c.fill_chamfer(r, cut, empty ? rgba(0, 0, 0, 60) : rgba(255, 255, 255, 10 + (int)(14 * ht)), 0x5);
    c.stroke_chamfer(r, cut, 1, col_lerp(empty ? th::line : th::lineStrong, th::accent, ht), 0x5);
    Font* f = fb(15);
    draw_text_in(c, f, r, empty ? "\xE2\x80\x94" : text_ellipsize(f, key, r.w - 12 * ui.s).c(), empty ? th::textFaint : th::text, ALIGN_CENTER);
    if (cleared) { out = ""; return true; }
    return false;
}

// ============================================================ scrolling
float ui_scroll_begin(u32 id, const RectF& view, float* pos, float contentH) {
    float maxs = rt_max(0.0f, contentH - view.h);
    float& target = ui.anim(id, 1, *pos);
    if (ui.mouse_in(view) && !(ui.modal && ui.layer == 0) && !(ui.popupId && ui.popupRect.contains(ui.in.mx, ui.in.my)) && ui.in.wheel != 0) {
        target -= ui.in.wheel * 70 * ui.s;
        ui.in.wheel = 0;
    }
    // scrollbar dragging
    if (ui.active == ui_id2(id, 77) && ui.in.down[0] && maxs > 0) {
        float thumbH = rt_max(30 * ui.s, view.h * view.h / contentH);
        float& grab = ui.anim(id, 2, 0);
        float t = (ui.in.my - grab - view.y) / rt_max(1.0f, view.h - thumbH);
        target = f_clamp01(t) * maxs;
        *pos = target;
    }
    if (contentH > 0) {   // 0 = not measured yet (first frame): keep the requested position
        target = rt_clamp(target, 0.0f, maxs);
        *pos = f_approach(*pos, target, 16, ui.dt);
        if (f_abs(*pos - target) > 0.3f) ui.animating = true; else *pos = target;
        *pos = rt_clamp(*pos, 0.0f, maxs);
    }
    ui.c->push_clip(view);
    UI::Scroll sc = { id, view, pos, contentH };
    ui.scrollStack.push(sc);
    return view.y - *pos;
}

void ui_scroll_end() {
    if (ui.scrollStack.empty()) return;
    UI::Scroll sc = ui.scrollStack.back();
    ui.scrollStack.pop();
    ui.c->pop_clip();
    const RectF& v = sc.view;
    if (sc.content <= v.h + 0.5f) return;
    float maxs = sc.content - v.h;
    float thumbH = rt_max(30 * ui.s, v.h * v.h / sc.content);
    float ty = v.y + (v.h - thumbH) * (*sc.pos / maxs);
    RectF bar(v.r() - 6 * ui.s, v.y, 4 * ui.s, v.h);
    RectF thumb(bar.x, ty, bar.w, thumbH);
    u32 bid = ui_id2(sc.id, 77);
    RectF hit = thumb.inset(-4 * ui.s, 0);
    bool hov = ui.hover(hit);
    if (hov && ui.in.pressed[0]) { ui.active = bid; ui.anim(sc.id, 2, 0) = ui.in.my - ty; }
    if (ui.active == bid && !ui.in.down[0]) ui.active = 0;
    ui.c->fill_rrect(bar, bar.w * 0.5f, col_alpha(th::olive, 0.12f));
    ui.c->fill_rrect(thumb, bar.w * 0.5f, (hov || ui.active == bid) ? rgba(255, 170, 80, 170) : col_alpha(th::olive, 0.5f));
}

// ============================================================ popups
void UI::end_frame() {
    if (!popupId) { popupRect = RectF(); return; }
    // the anchor's widget must still exist; it re-registers every frame via popupAnchor
    Canvas& cv = *c;
    float itemH = 30 * s;
    int vis = rt_min(popupItems.n, 10);
    float h = vis * itemH + 8 * s;
    RectF r(popupAnchor.x, popupAnchor.b() + 4 * s, rt_max(popupAnchor.w, 160 * s), h);
    if (r.b() > cv.h - 8 * s) r.y = popupAnchor.y - h - 4 * s;
    popupRect = r;
    popupT = f_approach(popupT, 1, 20, dt);
    if (popupT < 0.99f) animating = true;
    float content = popupItems.n * itemH;
    float maxs = rt_max(0.0f, content - vis * itemH);
    if (popupScroll < 0) popupScroll = rt_clamp((popupSel - vis / 2) * itemH, 0.0f, maxs);
    int oldLayer = layer;
    layer = 2;
    if (r.contains(in.mx, in.my) && in.wheel != 0) { popupScroll = rt_clamp(popupScroll - in.wheel * itemH * 2, 0.0f, maxs); in.wheel = 0; }
    cv.shadow_rect(r, 0, 18 * s, rgba(0, 0, 0, 160));
    cv.fill_chamfer(r, 6 * s, rgba(18, 21, 11, 250), 0x5);
    cv.stroke_chamfer(r, 6 * s, 1, th::accentLo, 0x5);
    RectF inner = r.inset(4 * s);
    cv.push_clip(inner);
    Font* f = font_get(FACE_BODY, f_iround(16 * s));
    for (int i = 0; i < popupItems.n; i++) {
        RectF ir(inner.x, inner.y + i * itemH - popupScroll, inner.w, itemH);
        if (ir.b() < inner.y || ir.y > inner.b()) continue;
        bool hov = ir.contains(in.mx, in.my) && inner.contains(in.mx, in.my);
        if (hov) { cursor = 1; cv.fill_rect(ir, rgba(255, 138, 30, 40)); }
        if (i == popupSel) {
            cv.fill_rect(RectF(ir.x, ir.y + 6 * s, 3 * s, ir.h - 12 * s), th::accent);
        }
        draw_text_in(cv, f, RectF(ir.x + 12 * s, ir.y, ir.w - 16 * s, ir.h), popupItems[i].c(), i == popupSel ? th::accentHi : (hov ? th::text : th::textDim));
        if (hov && in.released[0]) {
            popupResult = i;
            popupResultId = popupId;
            popupId = 0;
        }
    }
    cv.pop_clip();
    if (content > inner.h) {
        float th2 = rt_max(20 * s, inner.h * inner.h / content);
        float ty = inner.y + (inner.h - th2) * (popupScroll / rt_max(1.0f, maxs));
        cv.fill_rrect(RectF(inner.r() - 3 * s, ty, 3 * s, th2), 1.5f * s, rgba(255, 255, 255, 60));
    }
    layer = oldLayer;
    // close on outside click / escape
    bool outside = (in.pressed[0] || in.pressed[1]) && !r.contains(in.mx, in.my) && !popupAnchor.contains(in.mx, in.my);
    bool esc = false;
    for (int i = 0; i < in.keys.n; i++) if (in.keys[i].down && in.keys[i].vk == VK_ESCAPE) esc = true;
    if (outside || esc) popupId = 0;
}
