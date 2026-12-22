#include "ui/ui.h"
#include "core/sys.h"

UI ui;

namespace th {
// Phosphor green marks interactive elements, amber flags a recommendation.
u32 bg = rgba(10, 13, 12);
u32 panel = rgba(12, 16, 16, 241);
u32 panel2 = rgba(21, 27, 26, 245);
u32 panelHi = rgba(40, 48, 42, 250);
u32 line = rgba(178, 199, 173, 43);
u32 lineStrong = rgba(183, 205, 179, 98);
u32 text = rgba(241, 244, 233);
u32 textDim = rgba(187, 198, 185);
u32 textFaint = rgba(144, 158, 146);
u32 accent = rgba(179, 232, 70);
u32 accentHi = rgba(211, 255, 121);
u32 accentLo = rgba(106, 154, 39);
u32 good = rgba(161, 227, 95);
u32 warn = rgba(255, 170, 68);
u32 bad = rgba(255, 107, 77);
u32 info = rgba(120, 201, 222);
u32 olive = rgba(158, 179, 126);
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
    visibleFocus = visibleCapture = 0;
    cursor = 0;
    animating = false;
    layer = 0;
    popupVisible = false;
    scrollStack.clear();
    stops.clear();
    regions.clear();
    firstStop[0] = firstStop[1] = 0;
    keySeen = false;
    tipNext = 0;
    // whichever was used last leads: keys show the focus, the mouse hides it
    if (f_abs(in.mx - lastX) + f_abs(in.my - lastY) > 2 * s || in.pressed[0] || in.pressed[1] || in.wheel != 0) {
        keyNav = false;
        lastX = in.mx;
        lastY = in.my;
    }
    popupKeys.clear();
    popupChars.clear();
    if (popupId) {
        rt_swap(popupKeys, in.keys);
        rt_swap(popupChars, in.chars);
    }
    captureDone = false;
    captured.clear();
    if (capturing) {
        for (int i = 0; i < in.keys.n && !captureDone; i++) {
            const KeyEvent& k = in.keys[i];
            if (!k.down) continue;
            if (k.vk == VK_ESCAPE) { captureDone = true; break; }
            // Right Alt on a layout with AltGr arrives as Ctrl, then Alt
            if (k.vk == VK_CONTROL && i + 1 < in.keys.n && in.keys[i + 1].down && in.keys[i + 1].vk == VK_MENU &&
                (in.keys[i + 1].lp & (1 << 24))) continue;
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
    if ((modal && layer == 0) || keyNav) return false;
    for (const RectF& o : over) if (o.contains(in.mx, in.my)) return false;
    if (popupId && layer < 2 && !popupAnchor.contains(in.mx, in.my)) return false;
    if (scrollStack.n && !scrollStack.back().view.contains(in.mx, in.my)) return false;
    return mouse_in(r);
}

bool UI::clicked(const RectF& r, int btn) { return hover(r) && in.pressed[btn]; }

float& UI::anim(u32 id, int slot, float init) {
    u32 k = id * 8u + (u32)slot;
    if (!k) k = 1;                                    // 0 marks a free place
    if (animCount * 2 >= animKeys.n) {
        Vec<u32> keys;
        Vec<float> vals;
        rt_swap(keys, animKeys);
        rt_swap(vals, animVals);
        int size = rt_max(256, keys.n * 2);
        animKeys.resize(size);
        animVals.resize(size);
        for (int i = 0; i < size; i++) { animKeys[i] = 0; animVals[i] = 0; }
        for (int i = 0; i < keys.n; i++) {
            if (!keys[i]) continue;
            u32 at = (keys[i] * 2654435769u) >> 7 & (size - 1);
            while (animKeys[at]) at = (at + 1) & (size - 1);
            animKeys[at] = keys[i];
            animVals[at] = vals[i];
        }
    }
    u32 mask = animKeys.n - 1, at = (k * 2654435769u) >> 7 & mask;
    while (animKeys[at] && animKeys[at] != k) at = (at + 1) & mask;
    if (!animKeys[at]) {
        animKeys[at] = k;
        animVals[at] = init;
        animCount++;
    }
    return animVals[at];
}

bool UI::press(UINT vk, bool repeat) {
    for (int i = 0; i < in.keys.n; i++) {
        KeyEvent& k = in.keys[i];
        if (!k.down || k.vk != vk || k.ctrl || (!repeat && (k.lp & (1 << 30)))) continue;
        k.down = false;
        return true;
    }
    return false;
}

void UI::tip(u32 id, const RectF& r, const char* text) {
    if (!text || !*text) return;
    tipNext = id;
    if (tipId != id) { tipId = id; tipT = 0; }
    tipRect = r;
    tipText = text;
}

float UI::approach(u32 id, int slot, float target, float speed) {
    float& v = anim(id, slot, target);
    v = motion ? f_approach(v, target, speed, dt) : target;
    if (f_abs(v - target) > 0.002f) animating = true;
    else v = target;
    return v;
}

// ============================================================ keyboard focus
bool ui_stop(u32 id, const RectF& r, float cut) {
    if ((ui.modal && ui.layer == 0) || ui.mouseOnly || r.w <= 0) return false;
    UI::Stop stop = { id, r, ui.layer ? 1 : 0, ui.scrollStack.n ? ui.regions.n - 1 : -1 };
    ui.stops.push(stop);
    if (ui.key != id) return false;
    ui.keyRect = r;
    ui.keySeen = true;
    if (!ui.keyNav || ui.popupId) return false;
    float s = ui.s;
    RectF ring = r.inset(-4 * s);
    ui.c->glow_rect(ring.inset(2 * s), 9 * s, col_alpha(th::accent, 0.28f));
    ui.c->stroke_chamfer(ring, (cut + 2) * s, rt_max(1.0f, f_floor(1.5f * s)), th::accentHi, 0x5);
    return true;
}

void ui_split(u32 id, const RectF& r, float* at) {
    if (!ui_stop(id, r, 0)) return;
    if (ui.press(VK_LEFT, true)) *at = f_clamp01(*at - 0.04f);
    if (ui.press(VK_RIGHT, true)) *at = f_clamp01(*at + 0.04f);
}

// Moves the focus one step. A list that has more to show in that direction
// scrolls first, and the step is taken when the next control is on screen.
void UI::move_focus(const KeyEvent& k) {
    int dx = k.vk == VK_LEFT ? -1 : k.vk == VK_RIGHT ? 1 : 0;
    int dy = k.vk == VK_UP ? -1 : k.vk == VK_DOWN ? 1 : 0;
    int tab = k.vk == VK_TAB ? (k.shift ? -1 : 1) : 0;
    int top = modal ? 1 : 0, cur = -1, start = -1, first = -1, last = -1;
    for (int i = 0; i < stops.n; i++) {
        if (stops[i].layer != top) continue;
        if (stops[i].id == key) cur = i;
        if (start < 0) start = i;
        if (first < 0 && i >= firstStop[top]) first = i;
        last = i;
    }
    if (last < 0) return;
    if (first < 0) first = last;
    int next = -1;
    if (cur < 0) next = tab < 0 ? last : first;
    else {
        int region = stops[cur].region;
        const RectF a = stops[cur].r;
        float best = 1e9f, row = 1e9f;
        bool inside = false;
        // up and down in a list go to the next row, whatever is in it: how far away that is
        for (int i = 0; i < stops.n && dy && region >= 0; i++) {
            const RectF& b = stops[i].r;
            if (stops[i].layer == top && stops[i].region == region && (b.cy() - a.cy()) * dy > 2 * s)
                row = rt_min(row, (b.cy() - a.cy()) * dy);
        }
        for (int i = 0; i < stops.n; i++) {
            if (stops[i].layer != top || i == cur) continue;
            const RectF& b = stops[i].r;
            bool cross = !tab && (i < firstStop[top]) != (cur < firstStop[top]);
            if (cross && dy && !top) continue;            // up and down stay on the rail, or on the page
            float score;
            if (tab) {
                if ((i - cur) * tab <= 0) continue;
                score = (float)((i - cur) * tab);
            } else {
                float along = dx ? (b.cx() - a.cx()) * dx : (b.cy() - a.cy()) * dy;
                float room = dx ? (dx > 0 ? b.x - a.r() : a.x - b.r()) : (dy > 0 ? b.y - a.b() : a.y - b.b());
                if (along <= 2 * s || room < -0.5f * (dx ? rt_min(a.w, b.w) : rt_min(a.h, b.h))) continue;
                float side = dx ? rt_max(rt_max(b.y - a.b(), a.y - b.b()), 0.0f) : rt_max(rt_max(b.x - a.r(), a.x - b.r()), 0.0f);
                float off = dx ? f_abs(b.cy() - a.cy()) : f_abs(b.cx() - a.cx());
                score = rt_max(room, 0.0f) + side * 2.5f + off * 0.12f + (cross ? 1e5f : 0);
                if (dy && region >= 0 && stops[i].region == region) score = off + (along > row + 0.5f * rt_min(a.h, b.h) ? 1e5f + along : 0);
            }
            bool same = region >= 0 && stops[i].region == region;
            if ((same && !inside && !dx) || (score < best && (same || !inside || dx))) {
                best = score;
                next = i;
                inside = same;
            }
        }
        if (region >= 0 && !dx && (next < 0 || !inside)) {
            const Region& g = regions[region];
            float maxs = g.content - g.view.h, step = (dy ? dy : tab) * g.view.h * 0.6f;
            if (step > 0 ? g.pos < maxs - 1 : g.pos > 1) {
                if (keyWait < 40) {                       // two thirds of a second at most
                    if (!keyWait) anim(g.id, 1) = rt_clamp(g.pos + step, 0.0f, maxs);
                    keyWait++;
                    keyStep = k;
                    request_frames();
                }
                return;
            }
        }
        if (next < 0 && tab) next = tab > 0 ? start : last;
    }
    if (next < 0) return;
    key = stops[next].id;
    keyRect = stops[next].r;
    keySeen = true;
    if (stops[next].region >= 0) {                        // keep a row's worth of context in view
        const Region& g = regions[stops[next].region];
        float y = keyRect.y - g.view.y + g.pos, room = rt_min(96 * s, (g.view.h - keyRect.h) * 0.4f);
        float& target = anim(g.id, 1);
        if (y - room < target) target = y - room;
        else if (y + keyRect.h + room > target + g.view.h) target = y + keyRect.h + room - g.view.h;
        target = rt_clamp(target, 0.0f, rt_max(0.0f, g.content - g.view.h));
    }
    request_frames();
}

// ============================================================ helpers
static Font* fb(float sz) { return font_get(FACE_BOLD, f_iround(sz * ui.s)); }
static Font* fm(float sz) { return font_get(FACE_BODY, f_iround(sz * ui.s)); }
static Font* fmono(float sz) { return font_get(FACE_MONO, f_iround(sz * ui.s)); }

static Str upper(const char* s) { return Str(s).upper(); }

void ui_panel(const RectF& r, float cut, u32 fill, u32 stroke) {
    float k = cut * ui.s;
    u32 f = fill ? fill : th::panel;
    u32 top = col_lerp(f, col_with_alpha(th::olive, col_a(f)), 0.055f);
    ui.c->fill_chamfer_grad_v(r, k, top, f);
    ui.c->stroke_chamfer(r, k, 1, stroke ? stroke : th::line);
    ui.c->fill_grad_h(RectF(r.x + k, r.y, r.w * 0.48f, 1), th::lineStrong, col_alpha(th::line, 0));
}

// Inclined cuts shared by section labels, housings and the primary action.
void ui_stripes(const RectF& r, u32 col) {
    float pitch = r.h * 0.89f;
    if (pitch < 1) return;
    ui.c->push_clip(r);
    for (float x = r.x - pitch; x < r.r(); x += pitch) {
        V2 v[4] = { {x, r.b()}, {x + pitch * 0.5f, r.b()}, {x + pitch * 1.25f, r.y}, {x + pitch * 0.75f, r.y} };
        ui.c->fill_poly(v, 4, col);
    }
    ui.c->pop_clip();
}

void ui_section(float x, float y, float w, const char* title) {
    Canvas& c = *ui.c;
    float s = ui.s;
    Font* f = fb(15);
    Str t = upper(title);
    float mid = f_floor(y + 6 * s);
    ui_stripes(RectF(x, mid - 5 * s, 23 * s, 10 * s), th::accent);
    float tx = x + 33 * s;
    float end = tx + draw_text(c, f, tx, mid - f->ascent + f->capHeight * 0.5f, t.c(), th::accent, 1.8f * s) + 14 * s;
    c.fill_grad_h(RectF(end, mid, x + w - end, 1), th::lineStrong, th::line);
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
    case IC_SEARCH:
        c.arc(r.x + r.w * 0.41f, r.y + r.h * 0.41f, r.w * 0.32f, t, 0, 6.29f, col);
        ln(r, 0.65f, 0.65f, 0.95f, 0.95f, t * 1.35f, col);
        break;
    case IC_PRESETS: {
        static const float p[] = { 0, 0.26f, 0.5f, 0.03f, 1, 0.26f, 0.5f, 0.5f };
        poly(r, p, 4, col);
        for (float y = 0.48f; y < 0.8f; y += 0.23f) {
            ln(r, 0.04f, y, 0.5f, y + 0.22f, t, col);
            ln(r, 0.5f, y + 0.22f, 0.96f, y, t, col);
        }
    } break;
    case IC_STAR: {
        static const float p[] = { 0.5f, 0, 0.65f, 0.32f, 1, 0.38f, 0.74f, 0.62f, 0.81f, 0.97f,
                                   0.5f, 0.8f, 0.19f, 0.97f, 0.26f, 0.62f, 0, 0.38f, 0.35f, 0.32f };
        poly(r, p, 10, col);
    } break;
    case IC_REDO: {
        c.arc(r.cx(), r.cy(), r.w * 0.34f, t, -0.96f, 3.64f, col);
        static const float p[] = { 0.66f, 0.12f, 0.98f, 0.2f, 0.78f, 0.46f };
        poly(r, p, 3, col);
    } break;
    case IC_HOME: {
        static const float p[] = { 0.03f,0.45f, 0.5f,0.06f, 0.97f,0.45f, 0.84f,0.45f, 0.84f,0.90f,
                                   0.60f,0.90f, 0.60f,0.61f, 0.40f,0.61f, 0.40f,0.90f, 0.16f,0.90f, 0.16f,0.45f };
        poly(r, p, 11, col);
    } break;
    case IC_MAXIMIZE: c.stroke_rect(r.inset(r.w * 0.22f), t, col); break;
    case IC_RESTORE:
        c.stroke_rect(RectF(r.x + r.w * 0.17f, r.y + r.h * 0.35f, r.w * 0.48f, r.h * 0.48f), t, col);
        ln(r, 0.33f, 0.17f, 0.83f, 0.17f, t, col);
        ln(r, 0.83f, 0.13f, 0.83f, 0.67f, t, col);
        break;
    case IC_PLAY: { static const float p[] = { 0.18f, 0.06f, 0.92f, 0.5f, 0.18f, 0.94f }; poly(r, p, 3, col); } break;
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
        ui_icon(IC_CHECK, r.inset(r.w * 0.17f).offset(0, -r.h * 0.06f), th::bg);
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
static bool mouse_logic(u32 id, u32 stop, const RectF& r, bool enabled, bool& hov) {
    hov = enabled && ui.hover(r);
    if (hov) { ui.hotNext = id; ui.cursor = 1; }
    if (hov && ui.in.pressed[0]) { ui.active = id; ui.key = stop; }
    bool click = false;
    if (ui.active == id && ui.in.released[0]) {
        click = hov;
        ui.active = 0;
    }
    return click;
}
static bool button_logic(u32 id, const RectF& r, bool enabled, bool& hov, float cut = 6) {
    bool click = mouse_logic(id, id, r, enabled, hov);
    if (enabled && ui_stop(id, r, cut)) {
        hov = true;
        if (ui.press(VK_RETURN) || ui.press(VK_SPACE)) click = true;
    }
    return click;
}
bool ui_hit(u32 id, const RectF& r, bool* hot, bool enabled, float cut) {
    bool hov;
    bool click = button_logic(id, r, enabled, hov, cut);
    if (hot) *hot = hov;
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
    float s = ui.s;
    bool large = r.h >= 58 * s;
    float cut = (large ? 13 : 6) * s;
    Str t = upper(label);
    Font* f = fb(large ? 26.0f : r.h > 44 * s ? 18.0f : 15.0f);
    float track = (large ? 2.5f : 1.1f) * s;
    // Leave room for the icon on short buttons and at fractional DPI.
    float room = r.w - 12 * s - (icon ? f->capHeight * 2.1f : 0);
    if (text_width(f, t.c(), track) > room) track = 0;
    if (text_width(f, t.c()) > room) f = fb(13);
    if (text_width(f, t.c()) > room) t = text_ellipsize(f, t.c(), room);
    RectF rr = pressed ? r.offset(0, s) : r;
    if (style == BTN_PRIMARY && enabled) {
        u32 top = col_lerp(rgba(202, 249, 94), rgba(232, 255, 155), ht);
        u32 bot = col_lerp(rgba(138, 193, 40), th::accent, ht);
        if (pressed) { top = th::accentLo; bot = th::accent; }
        c.glow_rect(rr.inset(3 * s), (13 + 9 * ht) * s, col_alpha(th::accent, 0.18f + 0.26f * ht));
        c.fill_chamfer(rr.inset(-2 * s), cut + s, rgba(6, 10, 4));
        c.stroke_chamfer(rr.inset(-2 * s), cut + s, 1, col_alpha(th::accent, 0.55f + 0.35f * ht));
        c.fill_chamfer_grad_v(rr, cut, top, bot);
        c.fill_rect(RectF(rr.x + cut, rr.y, rr.w - cut, 1), rgba(248, 255, 205, 200));
        if (large) {
            ui_stripes(RectF(rr.r() - 38 * s, rr.y + 2 * s, 36 * s, 10 * s), rgba(43, 70, 4, 80));
            ui_stripes(RectF(rr.x + 2 * s, rr.b() - 12 * s, 36 * s, 10 * s), rgba(43, 70, 4, 80));
        }
        button_label(c, f, rr, t, th::bg, track, icon, th::bg);
    } else {
        u32 base = style == BTN_DANGER ? th::bad : th::accent;
        u32 tc = style == BTN_DANGER ? th::bad : style == BTN_GHOST ? th::textDim : th::text;
        if (style == BTN_GHOST) {
            if (ht > 0) c.fill_chamfer(rr, cut, col_alpha(base, 0.09f * ht));
        } else {
            c.fill_chamfer_grad_v(rr, cut, col_lerp(rgba(43, 51, 46, 242), col_mul(base, 0.26f), ht), rgba(18, 24, 22, 246));
            c.stroke_chamfer(rr, cut, 1, enabled ? col_lerp(th::lineStrong, base, ht) : th::line);
        }
        button_label(c, f, rr, t, enabled ? col_lerp(tc, base, ht) : th::textFaint, track, icon, enabled ? base : th::textFaint);
    }
    return click && enabled;
}

bool ui_icon_button(u32 id, const RectF& r, int icon, const char* tip) {
    bool hov;
    bool click = button_logic(id, r, true, hov);
    if (hov) ui.tip(id, r, tip);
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
    float s = ui.s;
    RectF well = r.inset(0, 2 * s);
    c.fill_chamfer(well, 3 * s, col_lerp(th::bg, rgba(47, 65, 23), t));
    c.stroke_chamfer(well, 3 * s, 1, col_lerp(col_lerp(th::lineStrong, th::accentLo, t), th::accentHi, ht));
    float w = r.w * 0.46f;
    RectF knob(f_lerp(r.x + 3 * s, r.r() - w - 3 * s, t), well.y + 3 * s, w, well.h - 6 * s);
    u32 light = col_lerp(th::textFaint, th::accentHi, t);
    c.fill_chamfer_grad_v(knob, 2 * s, light, col_mul(light, 0.75f));
    for (int i = -1; i <= 1; i++)
        c.fill_rect(RectF(f_floor(knob.cx() + i * 3 * s), knob.y + 3 * s, 1, knob.h - 6 * s), rgba(0, 0, 0, 96));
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
    if (hov && ui.in.pressed[0]) ui.key = id;
    if (ui_stop(id, hit.inset(0, 3 * ui.s))) {
        hov = true;
        float st = step > 0 ? step : (maxv - minv) / 100, was = *v;
        for (; ui.press(VK_RIGHT, true); ) *v += st;
        for (; ui.press(VK_LEFT, true); ) *v -= st;
        if (ui.press(VK_NEXT, true)) *v -= rt_max(st, (maxv - minv) / 10);
        if (ui.press(VK_PRIOR, true)) *v += rt_max(st, (maxv - minv) / 10);
        if (ui.press(VK_HOME)) *v = minv;
        if (ui.press(VK_END)) *v = maxv;
        if (*v != was) {                              // the focus alone leaves 3.75 from the game's config as it is
            if (step > 0) *v = minv + f_iround((*v - minv) / step) * step;
            *v = rt_clamp(*v, minv, maxv);
        }
    }
    if (f_abs(*v - old) > 1e-6f) changed = true;
    float t = f_clamp01((*v - minv) / (maxv - minv));
    float ht = ui.approach(id, 0, (hov || ui.active == id) ? 1.0f : 0.0f, 14);
    Canvas& c = *ui.c;
    c.fill_rect(track, col_alpha(th::olive, 0.26f));
    float kx = track.x + track.w * t, ky = track.cy(), s = ui.s;
    c.fill_grad_h(RectF(track.x, track.y, track.w * t, track.h), th::accentLo, th::accent);
    for (int i = 0; i <= 10; i++)
        c.fill_rect(RectF(f_floor(track.x + track.w * i * 0.1f), track.b() + 3 * s, 1, ((i % 5) ? 2 : 4) * s), th::lineStrong);
    RectF knob(kx - 5 * s, ky - 9 * s, 10 * s, 18 * s);
    c.fill_chamfer(knob.inset(-s), 3 * s, th::bg);
    c.fill_chamfer_grad_v(knob, 2 * s, col_lerp(th::accentHi, th::text, ht), th::accent);
    RectF vr(r.r() - valW, r.y, valW, r.h);
    c.fill_chamfer(vr.inset(0, 4 * s), 4 * s, rgba(0, 0, 0, 110));
    draw_text_in(c, fmono(15), vr, valueText, th::accentHi, ALIGN_CENTER);
    return changed;
}

bool ui_segmented(u32 id, const RectF& r, const char* const* labels, int n, int* sel) {
    Canvas& c = *ui.c;
    float cut = 6 * ui.s;
    c.fill_chamfer(r, cut, rgba(0, 0, 0, 70), 0x5);
    c.stroke_chamfer(r, cut, 1, th::line, 0x5);
    float sw = r.w / n;
    bool changed = false;
    if (ui_stop(id, r)) {                             // one stop: the arrows pick, Enter and Space go round
        int to = *sel;
        if (ui.press(VK_RIGHT, true)) to = rt_min(to + 1, n - 1);
        if (ui.press(VK_LEFT, true)) to = rt_max(to - 1, 0);
        if (ui.press(VK_RETURN) || ui.press(VK_SPACE)) to = (to + 1) % n;
        if (to != *sel) { *sel = to; changed = true; }
    }
    if (*sel >= 0 && *sel < n) {
        float at = ui.approach(id, 2, (float)*sel, 20);
        RectF hl(r.x + sw * at + 2 * ui.s, r.y + 2 * ui.s, sw - 4 * ui.s, r.h - 4 * ui.s);
        c.fill_chamfer_grad_v(hl, cut - 1, rgba(64, 85, 37), rgba(40, 54, 26));
        c.stroke_chamfer(hl, cut - 1, 1, col_alpha(th::accent, 0.7f));
    }
    Font* f = fb(14);
    float tracking = ui.s;
    for (int i = 0; i < n; i++) {
        Str t = upper(labels[i]);
        if (text_width(f, t.c(), tracking) > sw - 12 * ui.s) tracking = 0;
        if (text_width(f, t.c()) > sw - 10 * ui.s) f = fb(13);
    }
    for (int i = 0; i < n; i++) {
        RectF sr(r.x + sw * i, r.y, sw, r.h);
        u32 sid = ui_id2(id, i);
        bool hov;
        bool click = mouse_logic(sid, id, sr, true, hov);
        if (click && *sel != i) { *sel = i; changed = true; }
        float ht = ui.approach(sid, 0, hov ? 1.0f : 0.0f, 14);
        u32 tc = (*sel == i) ? th::accentHi : col_lerp(th::textDim, th::text, ht);
        if (*sel != i && ht > 0) c.fill_chamfer(sr.inset(2 * ui.s), cut - 1, rgba(144, 154, 73, (int)(24 * ht)), 0x5);
        draw_text_in(c, f, sr, upper(labels[i]).c(), tc, ALIGN_CENTER, tracking);
    }
    return changed;
}

int ui_tabs(u32 id, const RectF& r, const char* const* labels, int n, int sel) {
    Canvas& c = *ui.c;
    Font* f = fb(14);
    float s = ui.s, total = 0, gap = 28 * s, track = 1.3f * s;
    for (int i = 0; i < n; i++) total += text_width(f, upper(labels[i]).c(), track);
    if (n > 1) gap = rt_clamp((r.w - total) / (n - 1), 8 * s, gap);
    float line = f_floor(r.y + 29 * s), x = r.x, lx = 0, lw = 0;
    c.fill_rect(RectF(r.x, line, r.w, 1), th::line);
    int picked = -1;
    for (int i = 0; i < n; i++) {
        Str label = upper(labels[i]);
        float w = text_width(f, label.c(), track);
        bool hov;
        u32 tid = ui_id2(id, i);
        if (ui_hit(tid, RectF(x - gap * 0.4f, r.y - 2 * s, w + gap * 0.8f, 30 * s), &hov, true, 4)) picked = i;
        float t = ui.approach(tid, 1, i == sel ? 1.0f : hov ? 0.55f : 0.0f, 14);
        draw_text(c, f, x, r.y + 5 * s, label.c(), col_lerp(th::textFaint, i == sel ? th::accentHi : th::text, t), track);
        if (i == sel) { lx = x - r.x; lw = w; }
        x += w + gap;
    }
    if (lw > 0) {
        RectF light(ui.approach(id, 0, lx, 18) + r.x, line - 1 * s, ui.approach(id, 1, lw, 18), f_floor(2 * s));
        c.glow_rect(light, 6 * s, col_alpha(th::accent, 0.30f));
        c.fill_rect(light, th::accent);
    }
    return picked;
}

bool ui_dropdown(u32 id, const RectF& r, const Vec<Str>& items, int* sel, const char* placeholder) {
    bool changed = false;
    if (ui.popupId == id || ui.popupResultId == id) {      // an open list closes when its items change
        bool same = items.n == ui.popupItems.n;
        for (int i = 0; same && i < items.n; i++) same = items[i] == ui.popupItems[i];
        if (!same) {
            if (ui.popupId == id) ui.popupId = 0;
            ui.popupResult = -1;
        }
    }
    if (ui.popupResultId == id) {
        if (ui.popupResult >= 0 && ui.popupResult < items.n && ui.popupResult != *sel) { *sel = ui.popupResult; changed = true; }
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
            ui.popupLayer = ui.layer;
            ui.popupT = ui.motion ? 0.0f : 1.0f;
            ui.popupItems = items;
            ui.popupSel = *sel;
            ui.popupScroll = -1;
            ui.popupHighlight = ui.keyNav ? *sel : -1;
        }
    }
    open = ui.popupId == id;
    if (open) {
        ui.popupAnchor = r;
        ui.popupVisible = true;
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
    c.fill_rect(RectF(r.r() - 36 * ui.s, r.y + 6 * ui.s, 1, r.h - 12 * ui.s), th::line);
    ui_icon(open ? IC_CHEVRON_UP : IC_CHEVRON_DOWN, RectF(r.r() - 26 * ui.s, r.cy() - isz * 0.5f, isz, isz), open ? th::accent : th::textDim);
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

static int word_edge(const Str& text, int i, bool forward) {
    if (forward) {
        while (i < text.len() && text[i] != ' ') i = utf8_next(text, i);
        while (i < text.len() && text[i] == ' ') i++;
    } else {
        while (i > 0 && text[i - 1] == ' ') i--;
        while (i > 0 && text[i - 1] != ' ') i = utf8_prev(text, i);
    }
    return i;
}

static Str pasted_line(bool allowQuotes) {
    Str clean;
    if (!ui.clipboardOwner || !OpenClipboard(ui.clipboardOwner)) return clean;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    const wchar_t* w = data ? (const wchar_t*)GlobalLock(data) : 0;
    if (w) {
        Str paste = str_from_wide(w);
        GlobalUnlock(data);
        for (int i = 0; i < paste.len(); i++)
            if ((u8)paste[i] >= 32 && (allowQuotes || paste[i] != '"')) clean += paste[i];
    }
    CloseClipboard();
    return clean;
}

bool ui_textbox(u32 id, const RectF& r, Str* s, int maxLen, bool q4colors, const char* placeholder, bool allowQuotes, int icon) {
    bool hov = ui.hover(r);
    if (hov) { ui.hotNext = id; ui.cursor = 2; }
    Font* f = fm(16);
    RectF tr(r.x + (icon ? 42 : 12) * ui.s, r.y, r.w - (icon ? 54 : 24) * ui.s, r.h);
    bool changed = false;
    bool press = hov && ui.in.pressed[0];
    bool had = ui.key == id && ui.keySeen;
    if (press) { ui.focus = ui.active = ui.key = id; ui.caretTime = ui.time; }
    else if (ui.in.pressed[0] && ui.focus == id) ui.focus = 0;
    if (ui_stop(id, r, 5) && !had && ui.focus != id && ui.tabbed == id) { ui.focus = id; ui.caretTime = ui.time; ui.tabbed = 0; }
    bool focused = ui.focus == id;
    if (focused) {
        ui.visibleFocus = id;
        ui.animating = true;
        if (ui.editing != id) {
            ui.editing = id;
            ui.anchor = ui.caret = press ? 0 : s->len();
        }
        ui.caret = rt_clamp(ui.caret, 0, s->len());
        ui.anchor = rt_clamp(ui.anchor, 0, s->len());
        if (press || (ui.active == id && ui.in.down[0])) {
            float mx = ui.in.mx - tr.x + rt_max(0.0f, text_width(f, s->sub(0, ui.caret).c()) + 2 * ui.s - tr.w);
            int at = 0;
            float last = 0;
            while (at < s->len()) {
                int next = utf8_next(*s, at);
                float w = text_width(f, s->sub(0, next).c());
                if (mx < (last + w) * 0.5f) break;
                last = w;
                at = next;
            }
            ui.caret = at;
            if (press) ui.anchor = at;
        }
        auto replace = [&](Str insert) {
            int start = rt_min(ui.caret, ui.anchor), end = rt_max(ui.caret, ui.anchor);
            int room = rt_max(0, maxLen - (s->len() - (end - start)));
            if (insert.len() > room) {
                while (room && ((u8)insert[room] & 0xC0) == 0x80) room--;
                if (!room) return;
                insert.truncate(room);
            }
            if (insert.empty() && start == end) return;
            *s = s->sub(0, start) + insert + s->sub(end);
            ui.anchor = ui.caret = start + insert.len();
            ui.caretTime = ui.time;
            changed = true;
        };
        for (int i = 0; i < ui.in.keys.n; i++) {
            const KeyEvent& k = ui.in.keys[i];
            if (!k.down) continue;
            ui.caretTime = ui.time;
            if (k.ctrl && k.vk == 'A') { ui.anchor = 0; ui.caret = s->len(); continue; }
            if (k.ctrl && k.vk == 'V') {
                Str paste = pasted_line(allowQuotes);
                if (!paste.empty()) replace(mv(paste));
                continue;
            }
            if (k.ctrl && (k.vk == 'X' || k.vk == 'C') && ui.clipboardOwner && ui.anchor != ui.caret) {
                int a = rt_min(ui.anchor, ui.caret), b = rt_max(ui.anchor, ui.caret);
                if (sys_copy_to_clipboard(ui.clipboardOwner, s->sub(a, b - a).c()) && k.vk == 'X') replace(Str());
                continue;
            }
            if (k.vk == VK_BACK || k.vk == VK_DELETE) {
                bool forward = k.vk == VK_DELETE;
                if (ui.caret == ui.anchor)
                    ui.anchor = k.ctrl ? word_edge(*s, ui.caret, forward) :
                                forward ? utf8_next(*s, ui.caret) : utf8_prev(*s, ui.caret);
                replace(Str());
                continue;
            }
            switch (k.vk) {
            case VK_LEFT: case VK_RIGHT: {
                bool forward = k.vk == VK_RIGHT;
                if (!k.shift && ui.anchor != ui.caret)
                    ui.caret = forward ? rt_max(ui.anchor, ui.caret) : rt_min(ui.anchor, ui.caret);
                else ui.caret = k.ctrl ? word_edge(*s, ui.caret, forward) :
                                forward ? utf8_next(*s, ui.caret) : utf8_prev(*s, ui.caret);
            } break;
            case VK_HOME: ui.caret = 0; ui.in.keys[i].down = false; break;        // the page has the same keys
            case VK_END: ui.caret = s->len(); ui.in.keys[i].down = false; break;
            case VK_UP: case VK_DOWN: if (ui.layer) continue; [[fallthrough]];    // a dialog's list has these
            case VK_TAB: ui.focus = 0; ui.key = id; ui.keySeen = true; break;     // end_frame moves on
            case VK_RETURN: case VK_ESCAPE: ui.focus = 0; ui.in.keys[i].down = false; break;
            default: continue;
            }
            if (!k.shift) ui.anchor = ui.caret;
        }
        for (int i = 0; i < ui.in.chars.n; i++) {
            u32 ch = ui.in.chars[i];
            if (ch < 32 || (!allowQuotes && ch == '"') || ch == 127 || ch > 0x10FFFF || (ch >= 0xD800 && ch < 0xE000)) continue;
            wchar_t w[3] = {};
            if (ch < 0x10000) w[0] = (wchar_t)ch;
            else {
                ch -= 0x10000;
                w[0] = (wchar_t)(0xD800 + (ch >> 10));
                w[1] = (wchar_t)(0xDC00 + (ch & 1023));
            }
            replace(str_from_wide(w));
        }
    }
    Canvas& c = *ui.c;
    float cut = 5 * ui.s;
    float ht = ui.approach(id, 0, (hov || focused) ? 1.0f : 0.0f, 14);
    c.fill_chamfer(r, cut, rgba(0, 0, 0, 110), 0x5);
    c.stroke_chamfer(r, cut, 1, focused ? th::accent : col_lerp(th::lineStrong, th::accentLo, ht), 0x5);
    if (icon) ui_icon(icon, RectF(r.x + 15 * ui.s, r.cy() - 8 * ui.s, 16 * ui.s, 16 * ui.s), focused ? th::accent : th::textFaint);
    c.push_clip(tr.inset(0, 2));
    float baseY = f_floor(tr.cy() + f->capHeight * 0.5f + 0.5f) - f->ascent;
    float caretX = focused ? text_width(f, s->sub(0, ui.caret).c()) : 0;
    float left = tr.x - rt_max(0.0f, caretX + 2 * ui.s - tr.w);
    if (focused && ui.anchor != ui.caret) {
        float ax = text_width(f, s->sub(0, ui.anchor).c());
        c.fill_rect(RectF(left + rt_min(ax, caretX), tr.cy() - 11 * ui.s, f_abs(ax - caretX), 22 * ui.s), col_alpha(th::accent, 0.27f));
    }
    if (s->empty() && placeholder) draw_text(c, f, tr.x + (focused ? 3 * ui.s : 0), baseY, placeholder, th::textFaint);
    else if (q4colors && !focused) draw_text_q4(c, f, tr.x, baseY, s->c(), th::text);
    else draw_text(c, f, left, baseY, s->c(), th::text);
    if (focused && f_fmod(ui.time - ui.caretTime, 1.0f) < 0.55f) {
        float cx = left + caretX;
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
        if (!ui.captured.empty()) { ui_stop(id, r, 5); out = ui.captured; return true; }
        capturing = false;
    }
    bool hov = false;
    bool click = !capturing && button_logic(id, r, true, hov, 5);
    bool cleared = !capturing && hov && (ui.in.pressed[1] || (ui.keyNav && (ui.press(VK_DELETE) || ui.press(VK_BACK))));
    if (capturing) { ui_stop(id, r, 5); hov = true; }     // it keeps the keyboard's place
    if (click) { ui.capturing = id; ui.focus = 0; }
    if (ui.capturing == id) ui.visibleCapture = id;
    float ht = ui.approach(id, 0, hov ? 1.0f : 0.0f, 14);
    if (capturing) {
        float pulse = 0.5f + 0.5f * f_sin(ui.time * 7);
        c.glow_rect(r.inset(2), 10 * ui.s, col_alpha(th::accent, 0.2f + 0.25f * pulse));
        c.fill_chamfer(r, cut, rgba(39, 56, 20, 240), 0x5);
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
    float target = ui.anim(id, 1, *pos);
    if (*pos != ui.anim(id, 3, *pos)) target = *pos;      // moved from outside: stay there
    if (ui.mouse_in(view) && !(ui.modal && ui.layer == 0) && !ui.popupId && ui.in.wheel != 0) {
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
        *pos = ui.motion ? f_approach(*pos, target, 16, ui.dt) : target;
        if (f_abs(*pos - target) > 0.3f) ui.animating = true; else *pos = target;
        *pos = rt_clamp(*pos, 0.0f, maxs);
    }
    ui.anim(id, 1) = target;   // grabbing the thumb can reallocate the animation table
    ui.anim(id, 3) = *pos;
    ui.c->push_clip(view);
    UI::Scroll sc = { id, view, pos, contentH };
    ui.scrollStack.push(sc);
    UI::Region g = { id, view, *pos, contentH };
    ui.regions.push(g);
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
    // the keys nobody inside wanted; the first list on the page gets them
    if (!ui.modal || ui.layer) {
        float page = 0;
        for (; ui.press(VK_NEXT, true); ) page += v.h * 0.85f;
        for (; ui.press(VK_PRIOR, true); ) page -= v.h * 0.85f;
        if (ui.press(VK_HOME)) page = -1e6f;
        if (ui.press(VK_END)) page = 1e6f;
        if (page != 0) {
            float& target = ui.anim(sc.id, 1);
            target = rt_clamp(target + page, 0.0f, maxs);
            ui.animating = true;
        }
    }
    float thumbH = rt_max(30 * ui.s, v.h * v.h / sc.content);
    float ty = v.y + (v.h - thumbH) * (*sc.pos / maxs);
    RectF bar(v.r() - 6 * ui.s, v.y, 4 * ui.s, v.h);
    RectF thumb(bar.x, ty, bar.w, thumbH);
    u32 bid = ui_id2(sc.id, 77);
    RectF hit = thumb.inset(-4 * ui.s, 0);
    bool hov = ui.hover(hit);
    if (hov && ui.in.pressed[0]) { ui.active = bid; ui.anim(sc.id, 2, 0) = ui.in.my - ty; }
    if (ui.active == bid && !ui.in.down[0]) ui.active = 0;
    ui.c->fill_rect(bar, th::line);
    ui.c->fill_rect(thumb, (hov || ui.active == bid) ? th::accent : col_alpha(th::olive, 0.68f));
    if (hov || ui.active == bid) ui.cursor = 1;
}

// ============================================================ popups
void UI::end_frame() {
    // A scrolled-out or replaced widget cannot keep swallowing shortcuts.
    if (focus != visibleFocus) focus = 0;
    if (!focus) editing = 0;
    if (capturing != visibleCapture) capturing = 0;
    if (!in.down[0] && !in.down[1]) active = 0;       // Material Studio pans with the right button
    // ---- the keyboard's place
    if (!keySeen && !keyWait) key = 0;
    if (keyWait) {                                    // the list has scrolled a little further
        KeyEvent k = keyStep;
        int waited = keyWait;
        move_focus(k);
        if (keyWait == waited) keyWait = 0;
    }
    for (int i = 0; i < in.keys.n; i++) {
        KeyEvent& k = in.keys[i];
        bool step = k.vk == VK_TAB || k.vk == VK_LEFT || k.vk == VK_RIGHT || k.vk == VK_UP || k.vk == VK_DOWN;
        if (!k.down || k.ctrl || !step || focus || capturing) continue;
        k.down = false;
        bool shown = keyNav && key;
        keyNav = true;
        lastX = in.mx;
        lastY = in.my;
        keyWait = 0;
        if (shown || k.vk == VK_TAB || !key) move_focus(k);
        tabbed = key;
        request_frames();
    }
    // ---- tooltip
    if (!tipNext) tipId = 0;
    else if (!popupId) {
        tipT += dt;
        if (tipT < 0.45f) request_frames();
        else {
            Font* f = font_get(FACE_BODY, f_iround(14 * s));
            float a = rt_min(1.0f, (tipT - 0.45f) / 0.12f);
            if (a < 1) request_frames();
            float w = f_ceil(text_width(f, tipText.c())) + 20 * s, h = f_floor(27 * s);
            RectF t(f_floor(rt_clamp(tipRect.cx() - w * 0.5f, 6 * s, rt_max(6 * s, c->w - w - 6 * s))), f_floor(tipRect.b() + 7 * s), w, h);
            if (t.b() > c->h - 4 * s) t.y = f_floor(tipRect.y - h - 7 * s);
            c->shadow_rect(t.inset(2 * s), 0, 12 * s, rgba(0, 0, 0, (int)(150 * a)));
            c->fill_chamfer(t, 5 * s, col_alpha(rgba(24, 32, 28, 252), a), 0x5);
            c->stroke_chamfer(t, 5 * s, 1, col_alpha(th::lineStrong, a), 0x5);
            draw_text_in(*c, f, t, tipText.c(), col_alpha(th::text, a), ALIGN_CENTER);
        }
    }
    // A result is for the immediately following draw only.
    popupResultId = 0;
    popupResult = -1;
    if (!popupId || !popupVisible || !popupItems.n) { popupId = 0; popupRect = RectF(); return; }
    Canvas& cv = *c;
    float itemH = 30 * s;
    float below = cv.h - popupAnchor.b() - 12 * s;
    float above = popupAnchor.y - 12 * s;
    int fit = (int)((rt_max(below, above) - 8 * s) / itemH);
    int vis = rt_min(popupItems.n, rt_clamp(fit, 1, 10));
    float h = vis * itemH + 8 * s;
    RectF r(popupAnchor.x, popupAnchor.b() + 4 * s, rt_max(popupAnchor.w, 160 * s), h);
    if (h > below) r.y = popupAnchor.y - h - 4 * s;
    r.x = rt_min(r.x, cv.w - r.w - 8 * s);
    popupRect = r;
    float content = popupItems.n * itemH;
    float maxs = rt_max(0.0f, content - vis * itemH);
    if (popupScroll < 0) popupScroll = (popupSel - vis / 2) * itemH;
    popupScroll = rt_clamp(popupScroll, 0.0f, maxs);
    auto highlight = [&](int i) {
        popupHighlight = rt_clamp(i, 0, popupItems.n - 1);
        popupScroll = rt_clamp(popupScroll, (popupHighlight - vis + 1) * itemH, popupHighlight * itemH);
    };
    for (int i = 0; i < popupKeys.n; i++) {
        const KeyEvent& k = popupKeys[i];
        if (!k.down) continue;
        int next = popupHighlight < 0 ? popupSel : popupHighlight;
        switch (k.vk) {
        case VK_UP: next--; break;
        case VK_DOWN: next++; break;
        case VK_PRIOR: next -= vis - 1; break;
        case VK_NEXT: next += vis - 1; break;
        case VK_HOME: next = 0; break;
        case VK_END: next = popupItems.n - 1; break;
        case VK_RETURN: case VK_TAB:
            popupResult = next;
            popupResultId = popupId;
            popupId = 0;
            request_frames();
            return;
        case VK_ESCAPE: popupId = 0; request_frames(); return;
        default: continue;
        }
        highlight(next);
    }
    // a letter goes to the next entry that starts with it
    for (int i = 0; i < popupChars.n; i++) {
        u32 ch = popupChars[i] >= 'a' && popupChars[i] <= 'z' ? popupChars[i] - 32 : popupChars[i];
        int from = popupHighlight < 0 ? popupSel : popupHighlight;
        for (int j = 1; j <= popupItems.n; j++) {
            int at = (rt_max(from, 0) + j) % popupItems.n;
            u8 head = popupItems[at].empty() ? 0 : (u8)popupItems[at].c()[0];
            if (head >= 'a' && head <= 'z') head -= 32;
            if (ch > 32 && head == ch) { highlight(at); break; }
        }
    }
    popupT = motion ? f_approach(popupT, 1, 22, dt) : 1;
    if (popupT > 0.99f) popupT = 1; else request_frames();
    int oldLayer = layer;
    layer = 2;
    if (r.contains(in.mx, in.my) && in.wheel != 0) { popupScroll = rt_clamp(popupScroll - in.wheel * itemH * 2, 0.0f, maxs); in.wheel = 0; }
    if (popupT < 1) {                                 // unfolds from the control
        bool up = r.y < popupAnchor.y;
        float cut = f_floor(r.h * (1 - popupT));
        cv.push_clip(up ? RectF(0, r.y + cut, (float)cv.w, (float)cv.h) : RectF(0, 0, (float)cv.w, r.b() - cut));
    }
    cv.shadow_rect(r.inset(3 * s), 0, 21 * s, rgba(0, 0, 0, 160));   // tucked under the cut corners
    cv.fill_chamfer(r, 6 * s, rgba(18, 24, 22, 255), 0x5);
    cv.stroke_chamfer(r, 6 * s, 1, th::accentLo, 0x5);
    RectF inner = r.inset(4 * s);
    cv.push_clip(inner);
    Font* f = font_get(FACE_BODY, f_iround(16 * s));
    for (int i = 0; i < popupItems.n; i++) {
        RectF ir(inner.x, inner.y + i * itemH - popupScroll, inner.w, itemH);
        if (ir.b() < inner.y || ir.y > inner.b()) continue;
        bool hov = ir.contains(in.mx, in.my) && inner.contains(in.mx, in.my);
        if (hov) cursor = 1;
        if (hov || popupHighlight == i) cv.fill_rect(ir, col_alpha(th::accent, 0.14f));
        if (i == popupSel) {
            cv.fill_rect(RectF(ir.x, ir.y + 6 * s, 3 * s, ir.h - 12 * s), th::accent);
        }
        draw_text_in(cv, f, RectF(ir.x + 12 * s, ir.y, ir.w - 16 * s, ir.h), popupItems[i].c(), i == popupSel ? th::accentHi : (hov ? th::text : th::textDim));
        if (hov && in.released[0]) {
            popupResult = i;
            popupResultId = popupId;
            popupId = 0;
            request_frames();
        }
    }
    cv.pop_clip();
    if (content > inner.h) {
        float th2 = rt_max(20 * s, inner.h * inner.h / content);
        float ty = inner.y + (inner.h - th2) * (popupScroll / rt_max(1.0f, maxs));
        cv.fill_rrect(RectF(inner.r() - 3 * s, ty, 3 * s, th2), 1.5f * s, rgba(255, 255, 255, 60));
    }
    if (popupT < 1) cv.pop_clip();
    layer = oldLayer;
    // Consume the outside click without toggling the control under it.
    bool outside = (in.pressed[0] || in.pressed[1]) && !r.contains(in.mx, in.my) && !popupAnchor.contains(in.mx, in.my);
    if (outside) { popupId = 0; request_frames(); }
}
