// hubview.cpp - the Play Hub page: the campaign with its saves and screenshots,
// mods, collections and profiles, and the remaster, benchmark and engine tools.
// Each has a tab, and lays itself out in the room below the tabs.
#include "app/hub.h"
#include "core/dds.h"
#include "core/fs.h"
#include "resource.h"

namespace hub {
static float S(float x) { return x * app.s; }
static Font* F(int face, float size) { return font_get(face, f_iround(S(size))); }

// ============================================================ helpers
static const char NOT_SAVED[] = "Could not save launcher.ini. Check the launcher's data folder.";

static void words(const RectF& r, const Str& s, u32 col = th::text, float size = 17, int face = FACE_BOLD, int align = ALIGN_LEFT) {
    Font* f = F(face, size);
    draw_text_in(app.canvas, f, r, text_ellipsize(f, s.c(), r.w).c(), col, align);
}
static void caps(const RectF& r, const Str& s, u32 col = th::accent, int align = ALIGN_LEFT) {
    Font* f = F(FACE_BOLD, 13);
    draw_text_in(app.canvas, f, r, text_ellipsize(f, s.upper().c(), r.w, S(1.6f)).c(), col, align, S(1.6f));
}
static float paragraph(float x, float y, float w, const Str& s, u32 col = th::textDim, float size = 16, int most = 9) {
    Font* f = F(FACE_BODY, size);
    Vec<Str> lines;
    text_wrap(f, s.c(), w, lines);
    for (int i = 0; i < lines.n && i < most; i++, y += S(size * 1.32f))
        draw_text(app.canvas, f, x, y, (i == most - 1 && lines.n > most ? text_ellipsize(f, (lines[i] + " ...").c(), w) : lines[i]).c(), col);
    return y;
}
static bool button(const char* id, const RectF& r, const char* text, int icon = 0, int style = BTN_SECONDARY, bool enabled = true) {
    return ui_button(ui_id(id), r, text, style, enabled, icon);
}
static RectF whole(const RectF& r) {      // on whole pixels, so that edges and bars stay sharp
    float x = f_floor(r.x + 0.5f), y = f_floor(r.y + 0.5f);
    return RectF(x, y, f_floor(r.r() + 0.5f) - x, f_floor(r.b() + 0.5f) - y);
}
static void plate(const RectF& r, bool on, float hot) {
    Canvas& c = app.canvas;
    c.fill_chamfer(r, S(7), on ? rgba(36, 51, 25, 238) : col_lerp(rgba(17, 23, 22, 236), rgba(31, 41, 34, 244), hot), 0x5);
    c.stroke_chamfer(r, S(7), 1, on ? col_alpha(th::accent, 0.72f) : col_lerp(th::line, th::lineStrong, hot), 0x5);
    if (on) c.fill_rect(RectF(r.x, r.y + S(9), f_floor(S(3)), r.h - S(18)), th::accent);
}
// Equal buttons side by side; w is what each gets.
static RectF slice(RectF r, int i, int n, float gap = 12) {
    float w = (r.w - S(gap) * (n - 1)) / n;
    return RectF(f_floor(r.x + (w + S(gap)) * i), r.y, f_floor(w), r.h);
}
// A quiet place with one thing to do, for a list with nothing in it yet.
static bool nothing(const RectF& r, int icon, const char* title, const char* text, const char* action = 0, int actionIcon = 0) {
    ui_panel(r, 12);
    ui_grid(r.inset(S(10)), S(24), col_alpha(th::olive, 0.10f));
    Canvas& c = app.canvas;
    float y = f_floor(r.cy() - S(action ? 92.0f : 62.0f));
    RectF badge(r.cx() - S(28), y, S(56), S(56));
    c.fill_chamfer(badge, S(12), rgba(34, 47, 25, 230));
    c.stroke_chamfer(badge, S(12), 1, col_alpha(th::accent, 0.5f));
    ui_icon(icon, badge.inset(S(16)), th::accent);
    words(RectF(r.x + S(20), y + S(66), r.w - S(40), S(30)), title, th::text, 21, FACE_BOLD, ALIGN_CENTER);
    Font* f = F(FACE_BODY, 16);
    Vec<Str> lines;
    text_wrap(f, text, rt_min(r.w - S(60), S(470)), lines);
    y += S(98);
    for (int i = 0; i < lines.n; i++, y += S(21)) words(RectF(r.x + S(20), y, r.w - S(40), S(21)), lines[i], th::textDim, 16, FACE_BODY, ALIGN_CENTER);
    return action && button("hub_empty", whole(RectF(r.cx() - S(115), y + S(14), S(230), S(41))), action, actionIcon, BTN_PRIMARY);
}

// A list of rows that can be picked; returns the one that was.
template <class Row>
static int rows(const char* id, const RectF& r, int n, float height, int sel, float* scroll, Row draw) {
    u32 key = ui_id(id);
    int picked = -1;
    bool bar = n * height > r.h + 1;
    float y = f_floor(ui_scroll_begin(key, r, scroll, n * height) + 0.5f);
    for (int i = 0; i < n; i++, y += height) {
        if (y + height < r.y || y > r.b()) continue;
        RectF row(r.x, y, r.w - (bar ? S(14) : 0), height - S(7));
        bool hot;
        u32 rid = ui_id2(key, i);
        if (ui_hit(rid, row, &hot)) picked = i;
        plate(row, i == sel, ui.approach(rid, 1, hot ? 1.0f : 0.0f, 16));
        draw(i, row, hot);
    }
    ui_scroll_end();
    return picked;
}

// ============================================================ pictures
// Saves and screenshots come from disk, and a screenshot can be a 4K TGA: a thread
// loads one at a time and scales it to the place it is shown in.
struct Shot {
    Str path;
    u64 stamp = 0;
    int w = 0, h = 0;
    bool cover = false;
    float seen = 0;
    Image img;
};
static struct { Vec<Shot*> kept; Shot* busy = 0; HANDLE thread = 0; } album;

static DWORD WINAPI load_shot(LPVOID arg) {
    Shot& s = *(Shot*)arg;
    Image im;
    if (s.path.starts_with("docs:")) docs_picture(s.path.sub(5).to_int(), im);
    else picture(s.path, im);
    if (!im.ok()) return 0;
    if (s.cover) img_scale_cover(im, s.img, s.w, s.h, (float)im.w / im.h);
    else {
        float k = rt_min((float)s.w / im.w, (float)s.h / im.h);
        img_scale(im, s.img, rt_max(1, f_iround(k * im.w)), rt_max(1, f_iround(k * im.h)));
    }
    return 0;
}
static void keep_shot(Shot* s) {
    s->seen = ui.time;
    album.kept.push(s);
    for (;;) {
        int old = -1, pixels = 0;
        for (int i = 0; i < album.kept.n; i++) {
            pixels += album.kept[i]->img.w * album.kept[i]->img.h;
            if (old < 0 || album.kept[i]->seen < album.kept[old]->seen) old = i;
        }
        if (pixels < 16000000 || old < 0 || album.kept[old]->seen > ui.time - 1) return;      // 64 MB
        delete album.kept[old];
        album.kept.remove(old);
    }
}
// done: there is nothing more to wait for, and null means it can't be shown.
static const Image* shot(const Str& path, u64 stamp, const RectF& r, bool cover, bool& done) {
    int w = f_iround(r.w), height = f_iround(r.h);
    done = path.empty() || w < 2 || height < 2;
    if (done) return 0;
    if (album.thread && WaitForSingleObject(album.thread, 0) == WAIT_OBJECT_0) {
        CloseHandle(album.thread);
        album.thread = 0;
        keep_shot(album.busy);
        album.busy = 0;
    }
    for (Shot* s : album.kept)
        if (s->w == w && s->h == height && s->cover == cover && s->stamp == stamp && s->path == path) {
            s->seen = ui.time;
            done = true;
            return s->img.ok() ? &s->img : 0;
        }
    ui.request_frames();
    if (album.thread) return 0;
    Shot* s = new Shot();
    s->path = path;
    s->stamp = stamp;
    s->w = w;
    s->h = height;
    s->cover = cover;
    if (app.headless) {                    // screenshots wait for the picture
        load_shot(s);
        keep_shot(s);
        done = true;
        return s->img.ok() ? &s->img : 0;
    }
    album.busy = s;
    album.thread = CreateThread(0, 0, load_shot, s, 0, 0);
    if (!album.thread) {
        keep_shot(s);
        album.busy = 0;
    } else SetThreadPriority(album.thread, THREAD_PRIORITY_BELOW_NORMAL);
    return 0;
}
void picturesEnd() {
    if (album.thread) {
        WaitForSingleObject(album.thread, INFINITE);
        CloseHandle(album.thread);
        album.thread = 0;
        delete album.busy;
        album.busy = 0;
    }
}
static bool photo(const RectF& at, const Str& path, u64 stamp, bool cover, int icon = IC_GRAPHICS) {
    Canvas& c = app.canvas;
    RectF r = whole(at);
    c.fill_rect(r, rgba(5, 9, 9));
    bool done;
    const Image* im = shot(path, stamp, r, cover, done);
    if (im) {
        c.push_clip(r);
        c.blit(*im, f_iround(r.cx() - im->w * 0.5f), f_iround(r.cy() - im->h * 0.5f));
        c.pop_clip();
    } else if (!done) ui_spinner(r.cx(), r.cy(), rt_min(S(11), r.h * 0.2f), th::accentLo);
    else {
        float s = rt_min(r.h * 0.36f, S(38));
        ui_grid(r.inset(S(4)), S(16), col_alpha(th::olive, 0.13f));
        ui_icon(icon, RectF(r.cx() - s * 0.5f, r.cy() - s * 0.5f, s, s), col_alpha(th::olive, 0.55f));
    }
    c.stroke_rect(r, 1, im ? rgba(0, 0, 0, 150) : th::line);
    return im != 0;
}
// Two pictures with a divider that follows the pointer.
static void divider(const RectF& at, const Image* left, const Image* right, const char* a, const char* b) {
    Canvas& c = app.canvas;
    RectF r = whole(at);
    c.fill_rect(r, rgba(5, 9, 9));
    if (!left || !right) {
        ui_spinner(r.cx(), r.cy(), S(11), th::accentLo);
        return;
    }
    u32 id = ui_id("hub_divider");
    bool over = ui.hover(r);
    if (over) ui.cursor = 3;
    float split = ui.approach(id, 0, over ? f_clamp01((ui.in.mx - r.x) / r.w) : 0.5f, 18);
    float x = f_floor(r.x + r.w * split);
    auto put = [&](const Image& im) { c.blit(im, f_iround(r.cx() - im.w * 0.5f), f_iround(r.cy() - im.h * 0.5f)); };
    c.push_clip(RectF(r.x, r.y, x - r.x, r.h));
    put(*left);
    c.pop_clip();
    c.push_clip(RectF(x, r.y, r.r() - x, r.h));
    put(*right);
    c.pop_clip();
    c.glow_rect(RectF(x - 1, r.y, 2, r.h), S(7), col_alpha(th::accent, over ? 0.55f : 0.32f));
    c.fill_rect(RectF(x - f_floor(S(1)), r.y, f_floor(S(2)), r.h), th::accentHi);
    float k = S(over ? 11.0f : 9.0f);
    c.fill_circle(x, r.cy(), k, rgba(12, 18, 10, 235));
    c.stroke_circle(x, r.cy(), k, S(1.5f), th::accentHi);
    for (int d = -1; d <= 1; d += 2) {
        V2 p[] = { { x + d * k * 0.62f, r.cy() }, { x + d * k * 0.22f, r.cy() - k * 0.36f }, { x + d * k * 0.22f, r.cy() + k * 0.36f } };
        c.fill_poly(p, 3, th::accentHi);
    }
    Font* f = F(FACE_BOLD, 12);
    for (int i = 0; i < 2; i++) {
        const char* t = i ? b : a;
        float w = text_width(f, t, S(1.1f)) + S(18);
        RectF chip(i ? r.r() - w - S(8) : r.x + S(8), r.y + S(8), w, S(22));
        c.fill_chamfer(chip, S(5), i ? col_alpha(th::accent, 0.94f) : rgba(9, 13, 12, 218), i ? 0xA : 0x5);
        draw_text_in(c, f, chip, t, i ? rgba(16, 24, 6) : th::text, ALIGN_CENTER, S(1.1f));
    }
    c.stroke_rect(r, 1, rgba(0, 0, 0, 150));
}

static Str context() {
    Str mod = hub_mod();
    return app.oq.active ? Str("openQ4") : mod.empty() ? Str("Quake 4") : mod;
}
static void go_engine(OqPage page = OQ_MAIN_PAGE) { open_oq_settings(page); }

// ============================================================ missions
static const struct { int first; const char* name; } LEGS[] = {
    { 0, "Landing" }, { 6, "Convoy" }, { 10, "Nexus" }, { 12, "Strogg facilities" }, { 18, "MCC" }, { 19, "Data towers" }, { 27, "The core" },
};
static const Entry* autosave(int map) {
    for (const Entry& e : h.saves) if (mission(e.id) == map) return &e;
    return 0;
}

// A mission's name on two short lines: what its region or the picture says already can go.
static void routeName(Font* f, const char* full, float w, Vec<Str>& lines) {
    text_wrap(f, full, w, lines);
    if (lines.n < 3) return;
    Str name = full;
    int space = name.find_char(' '), last = name.rfind_char(' ');
    name = name.starts_with("Data ") ? name.sub(space + 1) : name.sub(0, last);
    lines.clear();
    text_wrap(f, name.c(), w, lines);
}
// The campaign as a route: three rows, read there and back like a road on a map.
static void route(const RectF& r, int here) {
    Canvas& c = app.canvas;
    ui_panel(r, 12);
    ui_grid(r.inset(S(9)), S(24), col_alpha(th::olive, 0.10f));
    const int PER = 10, ROWS = (levelCount + PER - 1) / PER;
    RectF in = r.inset(S(26), 0);
    in.cut_top(S(18));
    in.cut_bottom(S(4));
    float px = in.w / PER, py = in.h / ROWS, tw = f_floor(S(36)), th_ = f_floor(S(24));
    auto at = [&](int i) {
        int row = i / PER, k = row & 1 ? PER - 1 - i % PER : i % PER;
        return V2{ f_floor(in.x + px * (k + 0.5f)), f_floor(in.y + py * row + S(26)) };
    };
    // the way from a mission to the next; round the end of a row it takes the outside
    auto leg = [&](int i, V2* p) {
        V2 a = at(i), b = at(i + 1);
        if (a.y == b.y) { p[0] = a; p[1] = b; return 2; }
        float side = a.x > r.cx() ? 1.0f : -1.0f, x = a.x + side * (px * 0.5f + S(4)), cut = S(9);
        p[0] = a;
        p[1] = { x - side * cut, a.y };
        p[2] = { x, a.y + cut };
        p[3] = { x, b.y - cut };
        p[4] = { x - side * cut, b.y };
        p[5] = b;
        return 6;
    };
    for (int i = 0; i + 1 < levelCount; i++) {
        V2 p[6];
        int n = leg(i, p);
        bool done = i < here;
        c.stroke_poly(p, n, f_floor(S(done ? 3.0f : 2.0f)), done ? th::accentLo : rgba(62, 74, 62), false);
    }
    // a light runs from the start to where the player is
    if (here > 0 && app.animations && !app.bgStill) {
        float t = f_fmod(ui.time * 5, here + 6.0f);
        if (t < here) {
            V2 p[6];
            int i = (int)t, n = leg(i, p);
            float len = 0, q = t - i;
            for (int k = 0; k + 1 < n; k++) len += f_abs(p[k + 1].x - p[k].x) + f_abs(p[k + 1].y - p[k].y);
            q *= len;
            for (int k = 0; k + 1 < n; k++) {
                float d = f_abs(p[k + 1].x - p[k].x) + f_abs(p[k + 1].y - p[k].y);
                if (q > d) { q -= d; continue; }
                V2 e = { p[k].x + (p[k + 1].x - p[k].x) * q / d, p[k].y + (p[k + 1].y - p[k].y) * q / d };
                c.glow_rect(RectF(e.x - S(2), e.y - S(2), S(4), S(4)), S(12), col_alpha(th::accent, 0.7f));
                c.fill_circle(e.x, e.y, S(2.5f), th::accentHi);
                break;
            }
        }
        ui.request_frames();
    }
    Font* num = F(FACE_BOLD, 14);
    Font* name = F(FACE_BODY, 13);
    for (float z = 12; z >= 11 && text_width(name, "Recomposition") > px - S(8); z--) name = F(FACE_BODY, z);
    Font* part = F(FACE_BOLD, 11);
    bool roomy = py >= S(77);          // or the names of one row meet the regions of the next
    int g = 0;
    for (int i = 0; i < levelCount; i++) {
        V2 p = at(i);
        RectF tile(p.x - f_floor(tw * 0.5f), p.y - f_floor(th_ * 0.5f), tw, th_);
        RectF area(p.x - px * 0.5f + S(2), tile.y - S(5), px - S(4), rt_min(S(65), py - S(20)));
        u32 id = ui_id("route", i);
        bool hot, sel = h.map == i;
        if (ui_hit(id, area, &hot)) {
            h.map = i;
            selectMap();
        }
        float t = ui.approach(id, 1, hot ? 1.0f : 0.0f, 16);
        if (sel || t > 0.01f) {
            c.fill_chamfer(area, S(6), col_alpha(th::accent, sel ? 0.11f : 0.06f * t));
            if (sel) ui_brackets(area, S(7), th::accent);
        }
        if (g < COUNTOF(LEGS) && LEGS[g].first == i) {
            if (roomy || i < PER) draw_text(c, part, area.x + S(4), tile.y - S(19), Str(LEGS[g].name).upper().c(), i <= here ? th::accent : th::textFaint, S(1.3f));
            g++;
        }
        if (i == here) {
            float pulse = app.animations && !app.bgStill ? 0.5f + 0.5f * f_sin(ui.time * 3) : 0.6f;
            c.glow_rect(tile, S(8 + 6 * pulse), col_alpha(th::accent, 0.30f + 0.25f * pulse));
            c.fill_chamfer_grad_v(tile, S(6), rgba(214, 250, 128), th::accent);
        } else {
            c.fill_chamfer(tile, S(6), i < here ? rgba(52, 74, 26) : rgba(20, 27, 25));
            c.stroke_chamfer(tile, S(6), 1, i < here ? th::accentLo : col_lerp(rgba(92, 106, 90), th::accent, t));
        }
        draw_text_in(c, num, tile, str_from_int(i + 1).c(), i == here ? rgba(16, 24, 6) : i < here ? th::accentHi : col_lerp(th::textFaint, th::text, t), ALIGN_CENTER);
        Vec<Str> lines;
        routeName(name, levels[i], area.w - S(4), lines);
        for (int k = 0; k < lines.n && k < 2; k++)
            draw_text_in(c, name, RectF(area.x, tile.b() + S(4 + 14.0f * k), area.w, S(16)), lines[k].c(),
                         sel ? th::text : i <= here ? col_lerp(th::textDim, th::text, t) : col_lerp(th::textFaint, th::text, t), ALIGN_CENTER);
    }
}
static void levelPage(RectF b) {
    int here = reached();
    RectF map = b.cut_top(f_floor(rt_clamp(b.h * 0.60f, S(226), S(336))));
    route(map, here);
    b.cut_top(S(14));
    b = whole(b);
    ui_panel(b, 12);
    b = b.inset(S(20), S(b.h > S(170) ? 18.0f : 12.0f));
    int i = h.map;
    const Entry* save = autosave(i);
    // ---- the mission
    RectF info = b.cut_left(f_floor(b.w * 0.44f));
    b.cut_left(S(24));
    int g = COUNTOF(LEGS) - 1;
    while (LEGS[g].first > i) g--;
    caps(RectF(info.x, info.y, info.w, S(18)), Str::fmt("Mission %d of %d  \xC2\xB7  %s", i + 1, levelCount, LEGS[g].name));
    words(RectF(info.x, info.y + S(20), info.w, S(32)), levels[i], th::text, 25);
    words(RectF(info.x, info.y + S(53), info.w, S(22)),
          Str(maps[i]) + "  \xC2\xB7  " + (save ? "Autosave from " + ago_text(save->time).lower() : Str(i <= here ? "Played, no autosave kept" : "Not reached yet")),
          th::textDim, 16, FACE_BODY);
    bool can = supported() && app.oq.active;
    RectF act(info.x, info.b() - S(42), info.w, S(42));
    if (save) {
        RectF one = can ? slice(act, 0, 2) : act;
        one.w = rt_min(one.w, S(250));
        if (button("mission_load", one, i == here ? "Continue" : "Load autosave", IC_PLAY, BTN_PRIMARY, !hub_busy()) && ready()) {
            app_launch(hub_mod().c(), save->id.c());
            return;
        }
    }
    if (can || !save) {
        RectF one = save ? slice(act, 1, 2) : act;
        one.w = rt_min(one.w, S(250));
        if (button("playmap", one, "Start mission", IC_PLAY, save ? BTN_SECONDARY : BTN_PRIMARY, can && !hub_busy()) && ready()) {
            h.activeMap = maps[i];
            app_launch();
            h.activeMap.clear();
            return;
        }
    }
    // ---- how it starts
    app.canvas.fill_rect(RectF(b.x - S(12), b.y, 1, b.h), th::line);
    b.cut_left(S(12));
    if (!can) {
        ui_icon(IC_CHIP, RectF(b.x, b.y + S(2), S(18), S(18)), th::warn);
        paragraph(b.x + S(30), b.y, b.w - S(30),
                  supported() ? "openQ4 is connected, but Play starts Quake 4. Select openQ4 to start at any mission, choose its lighting and show the overlay."
                              : "Starting at a mission, its lighting and the performance overlay need openQ4 0.15 or newer. Autosaves load without it.",
                  th::textDim, 16, 4);
        RectF one(b.x + S(30), b.b() - S(42), rt_min(b.w - S(30), S(220)), S(42));
        if (button("mapEngine", one, supported() ? "Engine setup" : "Get openQ4", IC_CHIP)) {
            if (supported()) go_engine();
            else choose(ENGINES);
        }
        return;
    }
    static const char* const LOOKS[] = { "As set", "Clear", "Soft glow", "Volumetric" };
    static const char* const MODES[] = { "Off", "FPS", "Detailed" };
    float label = S(84), row = rt_min(S(46), b.h * 0.33f);
    for (int k = 0; k < 2; k++) {
        RectF line(b.x, b.y + k * row, b.w, S(36));
        words(RectF(line.x, line.y, label, line.h), k ? "Overlay" : "Lighting", th::textDim, 16);
        line.cut_left(label);
        int v = k ? rt_clamp(app.ini.get_int("hub", "overlay"), 0, 2) : h.lighting;
        if (ui_segmented(ui_id(k ? "overlay" : "levelLighting"), line, k ? MODES : LOOKS, k ? 3 : 4, &v)) {
            if (k) app.ini.set_int("hub", "overlay", v);
            else app.ini.set_int("mapLighting", maps[h.map], h.lighting = v);
            app_save_options();
        }
    }
    if (b.h > 2 * row + S(24))
        paragraph(b.x, b.y + 2 * row + S(4), b.w, "The lighting belongs to this mission, and applies when you start it or load its autosave.", th::textFaint, 15, 2);
}

// ============================================================ saves
static void save_copy(const Entry& e, bool backup) {
    if (!ready()) return;
    Str err, id = backup ? e.id.sub(0, 56) + "_" + Str::fmt("%u_%u", (u32)(e.time >> 32), GetTickCount()) : h.name.trim();
    if (!backup) {
        // the games look for a save under its name with these turned into "_"
        for (int i = 0; i < id.len(); i++)
            if (id[i] == ' ' || id[i] == '-' || id[i] == '(' || id[i] == ')') id.p[i] = '_';
        if (id.ieq("quick")) id = "quick_save";   // loadGame "quick" means the newest quick save
        if (!slot(id)) {
            notify("Use letters, numbers, spaces or underscores for the new save.", true);
            return;
        }
        for (const auto& existing : h.saves)
            if (existing.id.ieq(id.c())) {
                notify("Choose a different name to keep the existing save.", true);
                return;
            }
    }
    if (!copySave(e, saveDir(backup, id), id, err, !backup)) {
        notify(err, true);
        return;
    }
    h.name.clear();
    int source = backup ? h.source : 0;
    refresh();
    h.source = source;
    notify(backup ? "Backed up. Backups has a copy to restore." : "Saved a new copy. The original is unchanged.");
}
static void savePage(RectF b) {
    Str tabs[] = { Str::fmt("Saves  %d", h.saves.n), Str::fmt("Backups  %d", h.backups.n) };
    const char* modes[] = { tabs[0].c(), tabs[1].c() };
    RectF top = b.cut_top(S(36));
    b.cut_top(S(12));
    if (ui_segmented(ui_id("savetabs"), RectF(top.x, top.y, S(300), top.h), modes, 2, &h.source)) {
        h.selected = 0;
        h.scroll = 0;
        h.name.clear();
    }
    words(RectF(top.x + S(318), top.y, top.w - S(318 + 130), top.h),
          context() + (playtime().empty() ? Str() : "  \xC2\xB7  " + playtime()), th::textDim, 16, FACE_BODY);
    if (button("refreshsaves", RectF(top.r() - S(120), top.y, S(120), top.h), "Refresh", IC_REFRESH, BTN_GHOST)) refresh();
    auto& list = h.source ? h.backups : h.saves;
    if (!list.n) {
        nothing(whole(b), IC_SHIELD, h.source ? "No backups yet" : "No saves here yet",
                h.source ? "Back up a save and a copy waits here, whatever happens to the original."
                         : "Play the campaign and its saves appear. Each engine and each mod has a list of its own.");
        return;
    }
    RectF left = b.cut_left(f_floor(b.w * 0.46f));
    b.cut_left(S(14));
    int pick = rows("saves", left, list.n, S(71), h.selected, &h.scroll, [&](int i, const RectF& r, bool hot) {
        const Entry& e = list[i];
        RectF pic(r.x + S(8), r.y + S(7), S(88), r.h - S(14));
        photo(pic, e.image, e.time, true, IC_SHIELD);
        float x = pic.r() + S(14), w = r.r() - x - S(12);
        int m = mission(e.id);
        words(RectF(x, r.y + S(9), w, S(24)), e.name, i == h.selected || hot ? th::text : th::textDim, 17.5f);
        words(RectF(x, r.y + S(33), w, S(21)), ago_text(e.time) + (m >= 0 ? Str::fmt("  \xC2\xB7  Autosave, mission %d", m + 1) : Str()), th::textFaint, 15, FACE_BODY);
    });
    if (pick >= 0) {
        h.selected = pick;
        h.name.clear();
    }
    if (h.selected >= list.n) h.selected = 0;
    Entry e = list[h.selected];
    b = whole(b);
    ui_panel(b, 12);
    RectF in = b.inset(S(16));
    RectF acts = in.cut_bottom(S(42));
    in.cut_bottom(S(10));
    RectF copy = in.cut_bottom(S(38));
    in.cut_bottom(S(14));
    RectF text = in.cut_bottom(S(54));
    in.cut_bottom(S(12));
    photo(in, e.image, e.time, true, IC_SHIELD);
    words(RectF(text.x, text.y, text.w, S(30)), e.name, th::text, 22);
    words(RectF(text.x, text.y + S(29), text.w, S(22)), sys_format_filetime(e.time) + "  \xC2\xB7  " + e.id, th::textDim, 15, FACE_MONO);
    RectF make = copy.cut_right(S(150));
    copy.cut_right(S(10));
    ui_textbox(ui_id("save_as"), copy, &h.name, 48, false, h.source ? "Name for the restored save" : "Name for a copy");
    if (button("saveCopy", make, h.source ? "Restore" : "Save a copy", h.source ? IC_UNDO : IC_PLUS, h.source ? BTN_PRIMARY : BTN_SECONDARY,
               !h.name.trim().empty())) {
        save_copy(e, false);
        return;
    }
    if (h.source) {
        if (button("backupFolder", RectF(acts.x, acts.y, S(200), acts.h), "Show in folder", IC_FOLDER, BTN_GHOST) && app_writes_allowed())
            sys_explore_select(e.path.c());
        return;
    }
    if (button("continueSave", slice(acts, 0, 2), "Load save", IC_PLAY, BTN_PRIMARY, !hub_busy()) && ready()) {
        app_launch(hub_mod().c(), e.id.c());
        return;
    }
    if (button("backUp", slice(acts, 1, 2), "Back up", IC_SHIELD)) save_copy(e, true);
}

// ============================================================ gallery
static void gallery(RectF b) {
    if (!h.shots.n) {
        if (nothing(whole(b), IC_GRAPHICS, "Your screenshots land here",
                    "Press the screenshot key in game, then come back. Two of them can be compared with a divider.", "Refresh", IC_REFRESH)) refresh();
        return;
    }
    if (h.selected >= h.shots.n) h.selected = 0;
    bool pair = h.compare >= 0 && h.compare < h.shots.n && h.compare != h.selected;
    RectF side = b.cut_right(f_floor(S(b.w > S(900) ? 262.0f : 222.0f)));
    b.cut_right(S(14));
    b = whole(b);
    ui_panel(b, 12);
    RectF in = b.inset(S(12)), bar = in.cut_bottom(S(40));
    in.cut_bottom(S(10));
    const Entry& a = h.shots[h.selected];
    if (pair) {
        const Entry& o = h.shots[h.compare];
        bool da, db;
        RectF r = whole(in);
        const Image* x = shot(a.image, a.time, r, false, da);
        const Image* y = shot(o.image, o.time, r, false, db);
        if (da && db && (!x || !y)) photo(in, Str(), 0, false);
        else divider(in, x, y, "LEFT", "RIGHT");
    } else photo(in, a.image, a.time, false);
    RectF folder = bar.cut_right(S(44));
    bar.cut_right(S(10));
    RectF mode = bar.cut_right(S(170));
    bar.cut_right(S(12));
    words(RectF(bar.x, bar.y, bar.w, S(22)), path_file(a.path.c()) + (pair ? "   \xC2\xB7   " + path_file(h.shots[h.compare].path.c()) : Str()), th::text, 16);
    words(RectF(bar.x, bar.y + S(20), bar.w, S(20)), pair ? Str("Pick another picture for the right side") : sys_format_filetime(a.time), th::textDim, 14.5f, FACE_BODY);
    if (button("galleryPair", mode, pair ? "One picture" : "Compare two", pair ? IC_CLOSE : IC_GRAPHICS, BTN_SECONDARY, h.shots.n > 1))
        h.compare = pair ? -1 : (h.selected + 1) % h.shots.n;
    if (ui_button(ui_id("showCapture"), folder, "", BTN_SECONDARY, true, IC_FOLDER) && app_writes_allowed()) sys_explore_select(a.path.c());
    // ---- all of them, two abreast
    RectF head = side.cut_top(S(30));
    caps(head, Str::fmt("%d screenshot%s", h.shots.n, h.shots.n == 1 ? "" : "s"), th::textFaint);
    if (ui_icon_button(ui_id("galleryRefresh"), RectF(head.r() - S(30), head.y, S(30), S(26)), IC_REFRESH, "Refresh")) { refresh(); return; }
    float gap = S(8), w = f_floor((side.w - S(14) - gap) * 0.5f), hh = f_floor(w * 0.62f);
    int lines = (h.shots.n + 1) / 2;
    float y = ui_scroll_begin(ui_id("gallery_list"), side, &h.scroll, lines * (hh + gap));
    for (int i = 0; i < h.shots.n; i++) {
        RectF r(side.x + (i & 1) * (w + gap), f_floor(y + (i / 2) * (hh + gap)), w, hh);
        if (r.b() < side.y || r.y > side.b()) continue;
        u32 id = ui_id("gallery_shot", i);
        bool hot, on = i == h.selected || (pair && i == h.compare);
        if (ui_hit(id, r, &hot)) {
            if (pair && i != h.selected) h.compare = i;
            else if (!pair) h.selected = i;
        }
        photo(r, h.shots[i].image, h.shots[i].time, true);
        if (on || hot) app.canvas.stroke_rect(whole(r), f_floor(S(on ? 2.0f : 1.0f)), on ? th::accent : th::lineStrong);
        if (pair && on) {
            RectF chip(r.x + S(5), r.y + S(5), S(20), S(18));
            app.canvas.fill_rect(chip, th::accent);
            draw_text_in(app.canvas, F(FACE_BOLD, 13), chip, i == h.selected ? "L" : "R", rgba(16, 24, 6), ALIGN_CENTER);
        }
    }
    ui_scroll_end();
}

// ============================================================ mods
static void addZip() {
    Vec<Str> files;
    if (!app_writes_allowed() || !sys_open_files(app.hwnd, "Choose a mod ZIP or asset packs", "ZIP or PK4", "*.zip;*.pk4", files) || !files.n) return;
    if (files.n == 1 && hub_offer(files[0])) return;
    app_go_to(P_MODS);
    app_packs_add(files);
}
static void offerPage(const RectF& b) {
    Bundle& o = h.offer;
    RectF r = whole(RectF(b.x, b.y, b.w, rt_min(b.h, S(310))));
    ui_panel(r, 12);
    RectF in = r.inset(S(26), S(22));
    caps(RectF(in.x, in.y, in.w, S(18)), o.update ? "Update a mod" : "Install a mod");
    words(RectF(in.x, in.y + S(20), in.w, S(34)), o.title + (o.version.empty() ? Str() : "  " + o.version), th::text, 27);
    words(RectF(in.x, in.y + S(56), in.w, S(22)), path_file(o.source.c()) + Str::fmt("  \xC2\xB7  %d pak file%s  \xC2\xB7  ", o.packs, o.packs == 1 ? "" : "s") + pack_size_text(o.size) +
              "  \xC2\xB7  goes into " + o.folder, th::textDim, 16, FACE_BODY);
    float y = in.y + S(94);
    bool ok = o.reason.empty();
    ui_icon(ok ? IC_INFO : IC_WARN, RectF(in.x, y + S(2), S(18), S(18)), ok ? th::info : th::warn);
    y = paragraph(in.x + S(30), y, in.w - S(30), ok ? Str("Install mods you trust: their scripts and assets can change how the game behaves.") : o.reason, ok ? th::text : th::warn);
    if (ok)
        paragraph(in.x + S(30), y + S(6), in.w - S(30), o.update ? "The installed version is archived first. Its settings, screenshots and saves carry over."
                                                                 : "It gets a folder of its own beside q4base. Quake 4's own files stay as they are.");
    RectF acts(in.x, in.b() - S(42), in.w, S(42));
    if (button("installMod", RectF(acts.x, acts.y, S(240), acts.h), o.update ? "Update" : "Install", IC_PLUS, BTN_PRIMARY, !hub_busy() && ok)) start(INSTALL);
    if (button("backMod", RectF(acts.x + S(254), acts.y, S(150), acts.h), "Cancel", 0, BTN_SECONDARY, !hub_busy())) h.offer = Bundle();
}
// A mod's extra files, read when it is selected.
static void readMod(const ModFolder& m) {
    Str dir = join(app.inst.dir, m.folder);
    if (h.loadedMod == dir) return;
    h.loadedMod = dir;
    h.version.clear();
    h.cover = join(dir, "cover.png");
    if (!fs_exists(h.cover.c())) h.cover = join(dir, "cover.tga");
    if (!fs_exists(h.cover.c())) h.cover.clear();
    u32 size = 0;
    Str file = join(dir, "version.txt");
    if (plain(file) && fs_file_info(file.c(), 0, &size) && size < 2048) fs_read_text(file.c(), h.version);
}
static void modPage(RectF b) {
    if (h.offer.full) {
        offerPage(b);
        return;
    }
    RectF left = b.cut_left(f_floor(b.w * 0.42f));
    b.cut_left(S(14));
    RectF add = left.cut_bottom(S(42));
    left.cut_bottom(S(10));
    if (button("zip", slice(add, 0, 2, 10), "Install ZIP", IC_PLUS, BTN_PRIMARY, !hub_busy())) {
        addZip();
        return;
    }
    if (button("modCheck", slice(add, 1, 2, 10), "Check conflicts", IC_SEARCH, BTN_SECONDARY,
               !hub_busy() && h.selected > 0 && h.selected <= h.mods.n)) {
        start(OVERLAPS);
        return;
    }
    // the campaign first, then the mods, then what was archived
    Str plays = hub_mod();
    int total = 1 + h.mods.n + h.archive.n;
    int pick = rows("mods_list", left, total, S(63), h.selected, &h.scroll, [&](int i, const RectF& r, bool hot) {
        bool base = !i, old = i > h.mods.n;
        const ModFolder* m = base || old ? 0 : &h.mods[i - 1];
        RectF ic(r.x + S(14), r.cy() - S(11), S(22), S(22));
        bool on = !app.oq.active && (base ? plays.empty() : m && m->folder.ieq(plays.c()));
        ui_icon(base ? IC_PLAY : old ? IC_FOLDER : IC_MODS, ic, on ? th::accent : th::textDim);
        float x = ic.r() + S(14), w = r.r() - x - S(on ? 88.0f : 12.0f);
        words(RectF(x, r.y + S(6), w, S(24)), base ? Str("Quake 4") : old ? path_file(h.archive[i - 1 - h.mods.n].path.c()) : m->title,
              i == h.selected || hot ? th::text : th::textDim, 17.5f);
        int n = m ? app.ini.get_int("recentCount", scope(app.inst, false, m->folder).c()) : 0;
        words(RectF(x, r.y + S(28), w, S(21)),
              base ? Str("The campaign")
              : old ? Str("Archived  \xC2\xB7  ") + ago_text(h.archive[i - 1 - h.mods.n].time)
              : !m->problem.empty() ? Str("Can't start") : m->folder + (n ? Str::fmt("  \xC2\xB7  played %d time%s", n, n == 1 ? "" : "s") : Str()),
              m && !m->problem.empty() ? th::bad : th::textFaint, 15, FACE_BODY);
        if (on) ui_badge(r.r() - S(12) - ui_badge_width("Plays"), r.cy() - S(9), "Plays", th::accent);
    });
    if (pick >= 0) {
        h.selected = pick;
        h.confirm = false;
    }
    if (h.selected >= total) h.selected = 0;
    b = whole(b);
    ui_panel(b, 12);
    RectF in = b.inset(S(16));
    RectF acts = in.cut_bottom(S(42));
    bool base = !h.selected, old = h.selected > h.mods.n;
    if (old) {
        const Archived& a = h.archive[h.selected - 1 - h.mods.n];
        caps(RectF(in.x, in.y, in.w, S(18)), "Archived");
        words(RectF(in.x, in.y + S(20), in.w, S(32)), a.folder, th::text, 25);
        paragraph(in.x, in.y + S(60), in.w, "Set aside with its settings, screenshots and saves. Restore puts it back beside q4base, unless a mod with this folder is there already.");
        if (button("unarchive", RectF(acts.x, acts.y, S(220), acts.h), "Restore", IC_UNDO, BTN_PRIMARY, !hub_busy()) && ready()) {
            Str err;
            if (!restore(app.inst, a, err)) {
                notify(err, true);
                return;
            }
            refresh();
            notify("Mod restored with its saved games.");
        }
        return;
    }
    const ModFolder* m = base ? 0 : &h.mods[h.selected - 1];
    if (m) readMod(*m);
    RectF pic = in.cut_top(f_floor(rt_min(in.h * 0.50f, in.w * 0.50f)));
    Canvas& c = app.canvas;
    if (!m || h.cover.empty()) {      // the hub's own art stands in
        static Image art;
        RectF r = whole(pic);
        if (art.w != f_iround(r.w) || art.h != f_iround(r.h))
            if (app.marine.ok()) img_scale_cover(app.marine, art, f_iround(r.w), f_iround(r.h), (float)app.marine.w / app.marine.h, 0.7f, 0.25f);
        if (art.ok()) c.blit(art, f_iround(r.x), f_iround(r.y));
        if (m) c.fill_rect(r, rgba(6, 10, 9, 120));
        c.stroke_rect(r, 1, rgba(0, 0, 0, 150));
    } else photo(pic, h.cover, 0, true, IC_MODS);
    in.cut_top(S(14));
    words(RectF(in.x, in.y, in.w, S(32)), m ? m->title : Str("Quake 4"), th::text, 25);
    Str where = m ? m->folder + (h.version.trim().empty() ? Str() : "  \xC2\xB7  version " + h.version.trim()) + Str::fmt("  \xC2\xB7  %d pak file%s", m->paks, m->paks == 1 ? "" : "s")
                  : Str("q4base") + (playtime().empty() ? Str() : "  \xC2\xB7  " + playtime());
    words(RectF(in.x, in.y + S(33), in.w, S(22)), where, th::accent, 15, FACE_MONO);
    Str about = m ? m->description.trim() : Str("The campaign, with your settings, packs and key bindings. Mods run beside it and keep their own saves.");
    if (m) {
        int end = about.find_char('\n');
        about = end >= 0 ? about.sub(end + 1).trim() : Str();
        if (!m->problem.empty()) about = m->problem;
        else if (about.empty()) about = "No description supplied.";
        else if (app.oq.active) about += " Play switches back to Quake 4: mods need the retail game.";
    }
    float left_ = in.b() - (in.y + S(60)) - S(8);
    paragraph(in.x, in.y + S(60), in.w, about, m && !m->problem.empty() ? th::warn : th::textDim, 16, rt_max(1, (int)(left_ / S(21.2f))));
    // ---- what to do with it
    bool ours = m && fs_exists(join(join(app.inst.dir, m->folder), "reborn-managed.ini").c());
    RectF more = acts.cut_right(m ? S(ours ? 212.0f : 54.0f) : 0);
    if (m) acts.cut_right(S(10));
    bool chosen = !app.oq.active && (m ? m->folder.ieq(plays.c()) : plays.empty());
    bool play = button("modPlay", slice(acts, 0, 2, 10), "Play", IC_PLAY, BTN_PRIMARY, (!m || m->problem.empty()) && app.inst.ok && !hub_busy());
    bool use = button("modHome", slice(acts, 1, 2, 10), chosen ? "On Home" : "Use on Home", chosen ? IC_CHECK : IC_HOME, BTN_SECONDARY, !chosen && !hub_busy());
    if ((play || use) && ready()) {
        OqSettings s = app.oq;
        s.active = false;
        if (app.oq.active && !app_apply_engine(s)) {
            notify(NOT_SAVED, true);
            return;
        }
        Str folder = m ? m->folder : Str();
        setMod(folder);
        if (play) app_launch(folder.c());
        else notify(m ? "Home's Play now starts " + m->title + "." : Str("Home's Play now starts the campaign."));
        return;
    }
    if (!m) return;
    RectF dir = more.cut_right(S(54));
    if (ui_button(ui_id("modFolder"), dir, "", BTN_SECONDARY, true, IC_FOLDER) && app_writes_allowed()) sys_shell_open(join(app.inst.dir, m->folder).c());
    if (!ours) return;
    more.cut_right(S(10));
    if (button("modArchive", more, h.confirm ? "Sure?" : "Uninstall", IC_TRASH, BTN_DANGER, !hub_busy()) && ready()) {
        if (!h.confirm) {
            h.confirm = true;
            notify("Select again to move this mod and its saves to Reborn-archive.");
            return;
        }
        Str at, folder = m->folder;
        if (!retire(app.inst, folder, at)) {
            notify("Could not move this mod. Check permissions and the managed marker.", true);
            return;
        }
        if (folder.ieq(app.ini.get("playMod", folderKey().c()))) setMod("");
        if (folder.ieq(app.ini.get("recent", folderKey().c()))) {
            app.ini.remove("recent", folderKey().c());
            app_save_options();
        }
        refresh();
        notify("Archived with its saves. It is at the end of the list if you want it back.");
    }
}

// ============================================================ collections
static void packPage(RectF b) {
    RectF acts = b.cut_bottom(S(42));
    b.cut_bottom(S(12));
    paragraph(b.x, b.y, b.w, app.oq.active ? "What openQ4 loads. Order and details sets which pack wins."
                                           : "Everything in your library, with the parts of a remaster under one switch.", th::textDim, 16, 1);
    b.cut_top(S(30));
    if (!h.groups.n) {
        if (nothing(whole(b), IC_MODS, "No packs yet", "Build a remaster of the game's own textures, or add a .pk4 you downloaded.", "Build a remaster", IC_OPTIMIZE)) choose(WIZARD);
    } else {
        int cols = b.w > S(700) ? 2 : 1, lines = (h.groups.n + cols - 1) / cols;
        float gap = S(12), rowH = S(74);
        float y = ui_scroll_begin(ui_id("group_scroll"), b, &h.scroll, rowH * lines);
        float w = f_floor((b.w - S(14) - gap * (cols - 1)) / cols);
        for (int i = 0; i < h.groups.n; i++) {
            Group& g = h.groups[i];
            RectF r(b.x + (i % cols) * (w + gap), f_floor(y + (i / cols) * rowH), w, S(64));
            if (r.b() < b.y || r.y > b.b()) continue;
            int active = 0;
            u64 size = 0;
            for (auto& id : g.ids) {
                int j = pack_find_id(app.packs, id.c());
                if (j >= 0) size += app.packs.packs[j].size;
                if (app.oq.active ? (app.oq.packs.active() && app.oq.packs.index(id.c()) >= 0) : (j >= 0 && app.packs.packs[j].enabled)) active++;
            }
            bool on = active == g.ids.n;
            u32 id = ui_id("group", i);
            bool hot = ui.hover(r) || ui.has_key(r);
            float t = ui.approach(id, 3, active ? 1.0f : 0.0f, 14);
            Canvas& c = app.canvas;
            c.fill_chamfer(r, S(8), col_lerp(rgba(17, 23, 22, 236), rgba(29, 41, 25, 240), t), 0x5);
            c.stroke_chamfer(r, S(8), 1, col_lerp(hot ? th::lineStrong : th::line, col_alpha(th::accent, 0.55f), t), 0x5);
            ui_icon(g.preset >= 0 ? IC_OPTIMIZE : IC_MODS, RectF(r.x + S(16), r.cy() - S(11), S(22), S(22)), col_lerp(th::textDim, th::accent, t));
            float x = r.x + S(52), tw = r.w - S(52 + 76);
            words(RectF(x, r.y + S(9), tw, S(24)), g.title, th::text, 17.5f);
            words(RectF(x, r.y + S(33), tw, S(21)),
                  (g.ids.n > 1 ? Str::fmt("%d of %d parts on  \xC2\xB7  ", active, g.ids.n) : Str(active ? "On  \xC2\xB7  " : "Off  \xC2\xB7  ")) + pack_size_text(size),
                  th::textDim, 15, FACE_BODY);
            if (ui_toggle(id, RectF(r.r() - S(62), r.cy() - S(12), S(46), S(24)), &on)) {
                groupSwitch(g, on);
                break;
            }
        }
        ui_scroll_end();
    }
    if (button("packadd", slice(acts, 0, 3), "Add packs", IC_PLUS, h.groups.n ? BTN_PRIMARY : BTN_SECONDARY)) addZip();
    if (button("manage", slice(acts, 1, 3), "Order and details", IC_MODS, BTN_SECONDARY, !hub_busy())) {
        if (app.oq.active) go_engine(OQ_PACK_PAGE);
        else app_go_to(P_MODS);
    }
    if (h.groups.n && button("startWizard", slice(acts, 2, 3), "Build a remaster", IC_OPTIMIZE)) choose(WIZARD);
}

// ============================================================ profiles
static void profiles(RectF b) {
    RectF left = b.cut_left(f_floor(b.w * 0.42f));
    b.cut_left(S(14));
    RectF bring = left.cut_bottom(S(42));
    left.cut_bottom(S(10));
    if (!h.profiles.n)
        nothing(whole(left), IC_PRESETS, "No profiles yet", "Save the setup on the right under a name, and switch back to it with one click.");
    else {
        int pick = rows("profiles", left, h.profiles.n, S(63), h.selected, &h.scroll, [&](int i, const RectF& r, bool hot) {
            ui_icon(IC_PRESETS, RectF(r.x + S(16), r.cy() - S(9), S(18), S(18)), i == h.selected ? th::accent : th::textDim);
            words(RectF(r.x + S(48), r.y + S(6), r.w - S(60), S(24)), h.profiles[i], i == h.selected || hot ? th::text : th::textDim, 17.5f);
            words(RectF(r.x + S(48), r.y + S(28), r.w - S(60), S(21)), h.profileNotes[i], th::textFaint, 15, FACE_BODY);
        });
        if (pick >= 0) {
            h.selected = pick;
            h.name = h.profiles[pick];
            h.confirm = false;
        }
    }
    if (button("profile_load", slice(bring, 0, 2, 10), "Load", IC_CHECK, BTN_PRIMARY, h.profiles.n && !hub_busy())) {
        profileLoad();
        return;
    }
    if (button("profile_import", slice(bring, 1, 2, 10), "Import file", IC_PLUS)) {
        profileImport();
        return;
    }
    b = whole(b);
    ui_panel(b, 12);
    RectF in = b.inset(S(22), S(18));
    caps(RectF(in.x, in.y, in.w, S(18)), "This setup");
    in.cut_top(S(26));
    RectF acts = in.cut_bottom(S(42));
    in.cut_bottom(S(10));
    RectF box = in.cut_bottom(S(40));
    in.cut_bottom(S(12));
    Str name, look;
    launch_summary(name, look);
    struct { int icon; const char* label; Str value; } facts[] = {
        { IC_CHIP, "Engine", app.oq.active ? Str("openQ4") : name },
        { IC_DISPLAY, "Picture", look },
        { IC_MODS, "Packs", Str::fmt("%d on for Quake 4, %d for openQ4", pack_enabled_count(app.packs), app.oq.packs.ids.n) },
        { IC_CONTROLS, "Keys", Str("Stay yours: profiles never carry bindings") },
    };
    float row = rt_min(S(36), in.h / 5);
    for (int i = 0; i < COUNTOF(facts); i++) {
        RectF r(in.x, in.y + i * row, in.w, row);
        ui_icon(facts[i].icon, RectF(r.x, r.cy() - S(9), S(18), S(18)), th::accent);
        words(RectF(r.x + S(32), r.y, S(80), r.h), facts[i].label, th::textDim, 16);
        words(RectF(r.x + S(114), r.y, r.w - S(114), r.h), facts[i].value, th::text, 16, FACE_BODY);
    }
    RectF mod(in.x, in.y + 4 * row, in.w, S(36));
    ui_icon(IC_GAMEPLAY, RectF(mod.x, mod.cy() - S(9), S(18), S(18)), th::accent);
    words(RectF(mod.x + S(32), mod.y, S(80), mod.h), "Mod", th::textDim, 16);
    if (app.oq.active) words(RectF(mod.x + S(114), mod.y, mod.w - S(114), mod.h), "openQ4 plays the campaign", th::text, 16, FACE_BODY);
    else {
        Vec<Str> mods;
        mods.push("The campaign");
        int selected = 0;
        for (auto& m : h.mods) {
            mods.push(m.title);
            if (m.folder.ieq(h.mod.c())) selected = mods.n - 1;
        }
        if (ui_dropdown(ui_id("profile_mod"), RectF(mod.x + S(114), mod.y, mod.w - S(114), mod.h), mods, &selected))
            h.mod = selected ? h.mods[selected - 1].folder : Str();
    }
    if (ui_textbox(ui_id("profile_name"), box, &h.name, 42, false, "Name this setup")) h.confirm = false;
    if (button("profile_save", slice(acts, 0, 2), "Save profile", IC_PRESETS, h.profiles.n ? BTN_SECONDARY : BTN_PRIMARY)) {
        profileSave(false);
        return;
    }
    if (button("profile_export", slice(acts, 1, 2), "Export to a file", IC_FOLDER, BTN_GHOST)) profileSave(true);
}

// ============================================================ remaster
static void sample(const RectF& r) {
    if (!h.captures[0].empty() && !h.captures[1].empty()) {
        bool a, b;
        RectF at = whole(r);
        const Image* x = shot(h.captures[0], 0, at, true, a);
        const Image* y = shot(h.captures[1], 0, at, true, b);
        if (!(a && b) || (x && y)) {
            divider(r, x, y, "CLASSIC", "CURRENT");
            return;
        }
    }
    // a texture of the launcher's own, through the same finish
    static Image raw[2], fit[2];
    if (!raw[0].ok()) {
        RmEntry entry;
        entry.w = entry.h = 1024;
        entry.bytes = 1024 * 1024;
        RmComparison result;
        docs_material_preview(entry, 0, RM_REFINED, result);
        raw[0] = mv(result.original);
        raw[1] = mv(result.result);
    }
    RectF at = whole(r);
    int w = f_iround(at.w), height = f_iround(at.h);
    for (int i = 0; i < 2; i++)
        if (fit[i].w != w || fit[i].h != height) img_scale_cover(raw[i], fit[i], w, height, (float)raw[i].w / raw[i].h);
    divider(r, &fit[0], &fit[1], "ORIGINAL", "REFINED");
}
static void remaster(RectF b) {
    static const struct { const char* name; const char* what; const char* facts[3]; } SETS[] = {
        { "Original", "Quake 4 as it shipped", { "Nothing to build or download", "Your packs and saves stay", "Back in a few seconds" } },
        { "Reborn", "Every texture at 2x", { "Up to 2048 px, Refined finish", "About 3.6 GB, 1 to 4 hours", "Vulkan, soft shadows, GTAO" } },
        { "Reborn Ultra", "Every texture at 4x", { "Up to 4096 px, Refined finish", "About 15 GB, 2 to 8 hours", "8 GB of video memory or more" } },
    };
    Canvas& c = app.canvas;
    int best = recommended();
    RectF top = b.cut_top(rt_min(S(156), b.h * 0.42f));
    b.cut_top(S(14));
    for (int i = 0; i < 3; i++) {
        RectF r = whole(slice(top, i, 3, 14));
        u32 id = ui_id("edition", i);
        bool hot, on = h.edition == i;
        if (ui_hit(id, r, &hot, !hub_busy()) && !hub_busy()) h.edition = i;
        float t = ui.approach(id, 1, on ? 1.0f : 0.0f, 14), q = ui.approach(id, 2, hot ? 1.0f : 0.0f, 14);
        if (t > 0.01f) c.glow_rect(r.inset(S(6)), S(12), col_alpha(th::accent, 0.13f * t));
        c.fill_chamfer_grad_v(r, S(12), col_lerp(col_lerp(rgba(23, 30, 28, 242), rgba(33, 43, 36, 246), q), rgba(52, 73, 30, 250), t), rgba(13, 18, 17, 245));
        c.stroke_chamfer(r, S(12), 1, col_lerp(col_lerp(th::line, th::lineStrong, q), th::accent, t));
        RectF in = r.inset(S(18), S(12));
        words(RectF(in.x, in.y, in.w, S(28)), SETS[i].name, col_lerp(th::text, th::accentHi, t), 22);
        if (i == best) ui_badge(in.r() - ui_badge_width("Best for this PC"), in.y + S(4), "Best for this PC", th::accent, on);
        words(RectF(in.x, in.y + S(27), in.w, S(22)), SETS[i].what, th::textDim, 16, FACE_BODY);
        float line = rt_min(S(23), (in.h - S(56)) / 3), y = in.y + S(56);
        for (int k = 0; k < 3; k++, y += line) {
            c.fill_circle(in.x + S(4), y + line * 0.5f, S(2.2f), col_lerp(th::olive, th::accent, t));
            words(RectF(in.x + S(16), y, in.w - S(16), line), SETS[i].facts[k], col_lerp(th::textDim, th::text, t), 15.5f, FACE_BODY);
        }
    }
    RectF pic = b.cut_right(f_floor(b.w * 0.52f));
    b.cut_right(S(18));
    sample(pic);
    // ---- what will happen
    b = whole(b);
    ui_panel(b, 12);
    b = b.inset(S(20), S(15));
    RectF acts = b.cut_bottom(S(46));
    b.cut_bottom(S(8));
    bool ultra = h.edition == 2, reuse = false;
    if (h.edition)
        for (const auto& g : h.groups)
            if (g.preset == RM_EVERYTHING && complete(g, ultra ? 4 : 2)) reuse = true;
    Str gpu = app.sys.gpu.renderer.empty() ? app.sys.gpu.adapter : app.sys.gpu.renderer;
    int cut = gpu.find_char('/');
    if (cut > 0) gpu.truncate(cut);
    if (gpu.empty()) gpu = app.gpuProbing ? "Checking your graphics card" : "Your graphics card";
    int vram = app.sys.gpu.vramMB;
    caps(RectF(b.x, b.y, b.w, S(18)), gpu + (vram > 0 ? Str::fmt("  \xC2\xB7  %d GB", (vram + 512) / 1024) : Str()), th::textFaint);
    float y = b.y + S(25);
    Str plan = !h.edition ? "Plays the campaign with the retail engine and its own textures. Everything you built stays in your library."
               : reuse    ? "This set is already in your library. Using it takes a moment."
                          : "Reads the game's own files, never changes them, and rebuilds each texture with Real-ESRGAN on your graphics card. "
                            "openQ4 then plays with the result. You can stop and carry on later.";
    if (int skipped = h.edition && !reuse ? app.rmExcluded.n : 0)
        plan += Str::fmt(" %d texture%s skipped in Material Studio stay%s the game's own.", skipped, skipped == 1 ? "" : "s", skipped == 1 ? "s" : "");
    y = paragraph(b.x, y, b.w, plan, th::textDim, 16, rt_max(2, (int)((b.h - S(25 + 34)) / S(21.2f))));
    if (h.edition) {
        ui_checkbox(ui_id("wizardFog"), RectF(b.x, y + S(6), rt_min(b.w, S(240)), S(28)), &h.volumes, "Add volumetric light");
        y += S(38);
        bool missing = !reuse && !supported() && !app.docs;
        if (y + S(20) < b.b())
            paragraph(b.x, y, b.w, missing ? Str("openQ4 and the upscaler are downloaded first.")
                                  : Str(ultra ? "Allow 32 GB free while it works" : "Allow 9 GB free while it works") +
                                        (h.available ? "; " + pack_size_text(h.available) + " are." : Str(".")),
                      missing ? th::warn : th::textFaint, 15, 2);
    }
    if (button("build_wizard", RectF(acts.x, acts.y, rt_min(acts.w, S(300)), acts.h),
               !h.edition ? "Use the original" : reuse ? "Use this set" : h.confirm ? "Replace and build" : "Build it", IC_OPTIMIZE, BTN_PRIMARY, !hub_busy() && !app.remaster))
        wizard();
}

// ============================================================ benchmark
static void bars(RectF r, const char* title, const char* unit, const float* v, const char* const* names, bool more, const char* meaning) {
    Canvas& c = app.canvas;
    float most = 0;
    for (int i = 0; i < 2; i++) most = rt_max(most, v[i]);
    caps(RectF(r.x, r.y, r.w, S(18)), title, th::textFaint);
    words(RectF(r.x, r.y, r.w, S(18)), more ? "more is better" : "less is better", th::textFaint, 13.5f, FACE_BODY, ALIGN_RIGHT);
    for (int i = 0; i < 2; i++) {
        RectF row(r.x, r.y + S(23 + i * 27.0f), r.w, S(22));
        words(RectF(row.x, row.y, S(66), row.h), names[i], i ? th::accentHi : th::textDim, 15);
        RectF bar(row.x + S(72), row.y + S(5), row.w - S(72 + 78), S(12));
        c.fill_rect(bar, col_alpha(th::olive, 0.16f));
        float w = most > 0 ? bar.w * ui.approach(ui_id(title, i), 0, v[i] / most, 7) : 0;
        if (w > 0) c.fill_grad_h(RectF(bar.x, bar.y, w, bar.h), i ? th::accentLo : rgba(84, 98, 84), i ? th::accent : rgba(136, 152, 134));
        Str text = v[i] <= 0 ? Str("-") : more ? Str::fmt("%d %s", f_iround(v[i]), unit) : Str::fmt("%d.%d %s", (int)v[i], (int)(v[i] * 10) % 10, unit);
        words(RectF(row.r() - S(72), row.y, S(72), row.h), text, i ? th::text : th::textDim, 15, FACE_MONO, ALIGN_RIGHT);
    }
    if (r.h > S(110)) words(RectF(r.x, r.y + S(80), r.w, S(20)), meaning, th::textFaint, 15, FACE_BODY);
}
// What the run says, with the one number that matters in front.
static void benchNote(RectF r, const Str& number, u32 tone, const char* title, const char* text) {
    r = whole(r);
    ui_panel(r, 12);
    float x = r.x + S(20), lead = number.empty() ? S(44) : text_width(F(FACE_DISPLAY, 27), number.c());
    if (number.empty()) {
        RectF badge(x, f_floor(r.cy() - S(22)), S(44), S(44));
        app.canvas.fill_chamfer(badge, S(10), rgba(34, 47, 25, 230));
        app.canvas.stroke_chamfer(badge, S(10), 1, col_alpha(th::accent, 0.5f));
        ui_icon(IC_INFO, badge.inset(S(12)), tone);
    } else words(RectF(x, r.y, lead + 1, r.h), number, tone, 27, FACE_DISPLAY);
    x = f_floor(x + lead + S(20));
    float w = r.r() - S(18) - x;
    Vec<Str> lines;
    text_wrap(F(FACE_BODY, 16), text, w, lines);
    int n = rt_min(lines.n, 3);
    float y = f_floor(r.cy() - S(27 + 21.0f * n) * 0.5f);
    words(RectF(x, y, w, S(25)), title, th::text, 19);
    paragraph(x, y + S(28), w, text, th::textDim, 16, n);
}
static void benchPage(RectF b) {
    bool running = h.test.process != 0;
    static const char* const NAMES[] = { "Classic", "Yours" };
    RectF acts = b.cut_bottom(S(42));
    b.cut_bottom(S(14));
    RectF right = b.cut_right(f_floor(b.w * 0.42f));
    b.cut_right(S(14));
    bool have = !h.captures[0].empty() && !h.captures[1].empty();
    bool a = true, z = true;
    RectF at = whole(b.cut_top(rt_min(f_floor(b.w * 9 / 16), b.h - S(112))));      // the shape of the pictures
    b.cut_top(S(14));
    const Image* x = have ? shot(h.captures[0], 0, at, true, a) : 0;
    const Image* y = have ? shot(h.captures[1], 0, at, true, z) : 0;
    if (have && !(a && z && !(x && y))) divider(at, x, y, "CLASSIC", "YOURS");
    else {
        ui_panel(at, 12);
        ui_grid(at.inset(S(10)), S(24), col_alpha(th::olive, 0.10f));
        if (running) ui_spinner(at.cx(), at.cy() - S(26), S(15), th::accent);
        else ui_icon(IC_DISPLAY, RectF(at.cx() - S(20), at.cy() - S(48), S(40), S(40)), col_alpha(th::accent, 0.7f));
        words(RectF(at.x + S(20), at.cy() + S(4), at.w - S(40), S(28)), running ? "Playing the first mission" : "See what your settings cost", th::text, 20, FACE_BOLD, ALIGN_CENTER);
        words(RectF(at.x + S(20), at.cy() + S(32), at.w - S(40), S(22)), "The same scene twice: classic settings, then yours",
              th::textDim, 16, FACE_BODY, ALIGN_CENTER);
    }
    const Sample& classic = h.samples[0], & yours = h.samples[1];
    if (running) benchNote(b, Str(), th::accent, h.pass ? "Second run: your settings" : "First run: classic settings", "Out of sight and without sound. Let it finish for a fair result.");
    else if (!yours.frames) benchNote(b, Str(), th::accent, "Your settings aren't touched", "openQ4 runs twice at 1280 x 720, out of sight and with settings of its own.");
    else {
        int cost = yours.average10 - classic.average10, size = rt_max(cost, -cost);
        bool slow = yours.slow10 > 220;
        benchNote(b, Str::fmt("%s%d.%d ms", cost > 0 ? "+" : cost ? "-" : "", size / 10, size % 10), slow ? th::warn : th::accentHi,
                  cost > 0 ? "What your look costs per frame" : "Your look costs nothing here",
                  app.docs ? "Illustrative sample. Your PC shows its own numbers."
                  : slow ? "Some frames take long. Try 85% render scale in Engine setup."
                         : "Runs smoothly. The test's fixed step can hold the frame rate back.");
    }
    right = whole(right);
    ui_panel(right, 12);
    RectF in = right.inset(S(20), S(16));
    float v[3][2];
    for (int i = 0; i < 2; i++) {
        const Sample& s = h.samples[i];
        v[0][i] = (float)s.fps;
        v[1][i] = s.average10 / 10.0f;
        v[2][i] = s.slow10 / 10.0f;
    }
    float block = f_floor(rt_min(S(210), in.h / 3));
    bars(RectF(in.x, in.y, in.w, block), "Frames per second", "fps", v[0], NAMES, true, "The average over the whole run");
    bars(RectF(in.x, in.y + block, in.w, block), "Average frame", "ms", v[1], NAMES, false, "How long one picture takes to draw");
    bars(RectF(in.x, in.y + 2 * block, in.w, block), "Slowest 5%", "ms", v[2], NAMES, false, "A high number here is what you feel as stutter");
    if (button("runBench", slice(acts, 0, 3), running ? "Stop" : have ? "Run it again" : "Run the benchmark", running ? IC_CLOSE : IC_PLAY, BTN_PRIMARY, running || !hub_busy())) {
        if (running) {
            oq_test_poll(h.test, true);
            notify("Benchmark stopped.");
        } else benchmark();
    }
    if (button("benchSettings", slice(acts, 1, 3), "Tune the visuals", IC_SETTINGS, BTN_SECONDARY, !running)) go_engine(OQ_ADVANCED_PAGE);
    if (button("benchLog", slice(acts, 2, 3), "Show the log", IC_FOLDER, BTN_GHOST, h.test.hasLog) && app_writes_allowed()) sys_explore_select(h.test.log.c());
}

// ============================================================ engines
static void useEngine(const Str& dir) {
    if (!ready()) return;
    auto test = oq_inspect(dir.c());
    if (!test.ok()) {
        notify(test.problem, true);
        return;
    }
    OqSettings next = app.oq;
    next.active = true;
    next.dir = dir;
    if (app_apply_engine(next)) {
        refresh();
        notify("openQ4 selected. Your previous engine folder is unchanged.");
    } else notify(NOT_SAVED, true);
}
static void engines(RectF b) {
    Canvas& c = app.canvas;
    RectF foot = b.cut_bottom(S(58));
    b.cut_bottom(S(12));
    RectF left = b.cut_left(f_floor(b.w * 0.44f));
    b.cut_left(S(14));
    // ---- what Play uses
    left = whole(left);
    ui_panel(left, 12);
    RectF in = left.inset(S(20), S(16));
    caps(RectF(in.x, in.y, in.w, S(18)), "Play uses");
    bool ok = h.engine.ok(), oq = app.oq.active;
    words(RectF(in.x, in.y + S(20), in.w, S(32)), oq ? ok ? "openQ4 " + h.engine.version : Str("openQ4") : Str("Quake 4 ") + app.inst.version, th::text, 25);
    float y = in.y + S(60), line = rt_min(S(29), (in.h - S(60 + 54)) / 4);
    auto fact = [&](bool good, const Str& text) {
        ui_icon(good ? IC_CHECK : IC_DOT, RectF(in.x, y + S(3), S(16), S(16)), good ? th::good : th::lineStrong);
        words(RectF(in.x + S(28), y, in.w - S(28), S(22)), text, good ? th::text : th::textDim, 16, FACE_BODY);
        y += line;
    };
    fact(ok, ok ? Str(oq ? "openQ4 is connected" : "openQ4 is connected, not selected") : Str("openQ4 isn't connected"));
    fact(supported(), "Any mission, its lighting and the overlay");
    fact(supported(), "Benchmark and comparison pictures");
    bool update = ok && h.feed.n && newer(h.feed[0].tag, h.engine.version);
    if (update) {
        ui_icon(IC_INFO, RectF(in.x, y + S(3), S(16), S(16)), th::info);
        words(RectF(in.x + S(28), y, in.w - S(28), S(22)), h.feed[0].tag + " is available", th::info, 16, FACE_BODY);
    } else fact(ok && !oq_unsupported(), "Vulkan and OpenGL renderers");
    if (button("engineSetup", RectF(in.x, in.b() - S(42), rt_min(in.w, S(240)), S(42)), "Engine setup", IC_SETTINGS, oq || !ok ? BTN_SECONDARY : BTN_PRIMARY, !hub_busy())) {
        go_engine();
        return;
    }
    // ---- builds from GitHub
    RectF head = b.cut_top(S(30));
    caps(head, "openQ4 builds", th::textFaint);
    if (ui_button(ui_id("checkOpen"), RectF(head.r() - S(130), head.y - S(3), S(130), S(30)), "Refresh", BTN_GHOST, !hub_busy(), IC_REFRESH)) start(RELEASES);
    if (h.release >= h.feed.n) h.release = 0;
    Vec<Str> dirs;
    for (auto& r : h.feed) dirs.push(join(location("Engines"), r.tag));
    int act = -1;
    int pick = rows("release", b, h.feed.n, S(79), h.release, &h.scroll, [&](int i, const RectF& r, bool) {
        const Release& rel = h.feed[i];
        bool here = fs_dir_exists(dirs[i].c()), used = path_ieq(app.oq.dir.c(), dirs[i].c());
        bool same = ok && !newer(rel.tag, h.engine.version) && !newer(h.engine.version, rel.tag);    // in a folder of the player's own
        words(RectF(r.x + S(18), r.y + S(9), S(170), S(26)), "openQ4 " + rel.tag, th::text, 18.5f);
        words(RectF(r.x + S(18), r.y + S(36), r.w - S(200), S(20)), "SHA-256  " + rel.hash.sub(0, 12) + "...", th::textFaint, 13.5f, FACE_MONO);
        if (used || (same && !here)) ui_badge(r.x + S(150), r.y + S(13), oq ? "In use" : "Connected", th::accent);
        else if (here) ui_badge(r.x + S(150), r.y + S(13), "Installed", th::info);
        RectF go(r.r() - S(166), r.cy() - S(19), S(120), S(38)), notes(r.r() - S(42), r.cy() - S(19), S(34), S(38));
        if (ui_button(ui_id("download", i), go, here ? "Use" : "Download", here || same ? BTN_SECONDARY : BTN_PRIMARY, !hub_busy() && !oq_unsupported() && !(used && oq))) act = i;
        if (ui_icon_button(ui_id("engineNotes", i), notes, IC_INFO, "Release notes") && app_writes_allowed())
            sys_shell_open(("https://github.com/themuffinator/openQ4/releases/tag/" + rel.tag).c());
    });
    if (pick >= 0) h.release = pick;
    if (act >= 0) {
        h.release = act;
        if (fs_dir_exists(dirs[act].c()) && oq_inspect(dirs[act].c()).ok()) useEngine(dirs[act]);
        else start(DOWNLOAD);
        return;
    }
    // ---- the launcher itself
    foot = whole(foot);
    ui_panel(foot, 10);
    draw_emblem(c, foot.x + S(14), foot.cy() - S(17), S(34));
    words(RectF(foot.x + S(60), foot.y + S(8), S(300), S(23)), "Quake 4 Reborn " Q4R_VERSION_STR, th::text, 17);
    words(RectF(foot.x + S(60), foot.y + S(29), S(300), S(21)), h.newTag.empty() ? Str("This is the launcher you are using") : h.newTag + " is available",
          h.newTag.empty() ? th::textDim : th::info, 15, FACE_BODY);
    RectF go(foot.r() - S(170), foot.cy() - S(19), S(154), S(38));
    if (ui_button(ui_id("rebornCheck"), go, h.newTag.empty() ? "Check now" : "Get it", h.newTag.empty() ? BTN_SECONDARY : BTN_PRIMARY, !hub_busy(), IC_REFRESH)) {
        if (h.newTag.empty()) start(CHECK);
        else if (app_writes_allowed()) sys_shell_open(Q4R_REPO_URL "/releases/latest");
    }
    bool on = app.ini.get_bool("hub", "updates");
    if (ui_checkbox(ui_id("updates"), RectF(go.x - S(238), foot.cy() - S(16), S(226), S(32)), &on, "Check when Reborn starts") && app_writes_allowed()) {
        app.ini.set_bool("hub", "updates", on);
        app_save_options();
    }
}

// ============================================================ help
static void help(RectF b) {
    struct Tip { const char* topic; const char* answer; const char* go; int page, tab; };
    static const Tip tips[] = {
        { "Game not found", "Choose the folder that holds Quake4.exe and q4base.", "Launcher", P_SETTINGS, -1 },
        { "Low or uneven frame rate", "Run the benchmark. In openQ4, 85% render scale and no bounced light help most.", "Benchmark", P_HUB, BENCH },
        { "The light looks foggy", "openQ4 only: switch off bloom there, and volumetric light and reflections under Advanced.", "Engine setup", -1, -1 },
        { "Saves are missing", "Quake 4, openQ4 and every mod keep their own. Select the one you played.", "Mods", P_HUB, MODS },
        { "A mod clashes with a pack", "Check conflicts lists the files both change. A mod's own files win over packs.", "Mods", P_HUB, MODS },
        { "A mod's ZIP is refused", "It needs one folder with .pk4 files in it. Unpack anything else by hand.", 0, 0, 0 },
        { "A download fails", "Check the connection and free space. Engine setup also takes a copy you downloaded yourself.", "Engines", P_HUB, ENGINES },
        { "The remaster was interrupted", "Nothing is lost: Carry on picks it up where it stopped.", "Mods page", P_MODS, -1 },
        { "openQ4 doesn't start", "Run the test in Engine setup, then try OpenGL and no visual packs.", "Engine setup", -1, -1 },
        { "Settings change while I play", "The report after a session shows each change. Restore yours or keep the game's.", "Launcher", P_SETTINGS, -1 },
        { "Black bars or a stretched picture", "Pick your screen's own resolution. The field of view is on the same page.", "Display", P_DISPLAY, -1 },
        { "The game closes at start", "Turn off all packs and extra arguments, then add them back one at a time.", "Mods page", P_MODS, -1 },
    };
    RectF top = b.cut_top(S(40));
    b.cut_top(S(14));
    RectF sound = top.cut_right(S(290));
    top.cut_right(S(18));
    if (ui_textbox(ui_id("help_filter"), top, &h.search, 56, false, "What's wrong? Try frame rate, saves or mods")) h.scroll = 0;
    static const char* const KEYS[] = { "sounds", "music" };
    static const char* const NAMES[] = { "Menu sounds", "Ambient music" };
    for (int i = 0; i < 2; i++) {
        bool on = app.ini.get_bool("hub", KEYS[i]);
        if (ui_checkbox(ui_id(KEYS[i]), slice(sound, i, 2, 10), &on, NAMES[i]) && app_writes_allowed()) {
            app.ini.set_bool("hub", KEYS[i], on);
            app_save_options();
            audio();
        }
    }
    Vec<int> hits;
    for (int i = 0; i < COUNTOF(tips); i++)
        if (h.search.trim().empty() || (Str(tips[i].topic) + " " + tips[i].answer).lower().find(h.search.trim().lower().c()) >= 0) hits.push(i);
    if (!hits.n) {
        nothing(whole(b), IC_SEARCH, "Nothing on that", "Try a shorter word, or press Ctrl+K to search every setting.");
        return;
    }
    int cols = b.w > S(700) ? 2 : 1;
    float gap = S(12), rowH = S(cols == 2 ? 110.0f : 92.0f);
    float y = ui_scroll_begin(ui_id("troubleshooting"), b, &h.scroll, rowH * ((hits.n + cols - 1) / cols));
    float w = f_floor((b.w - S(14) - gap * (cols - 1)) / cols);
    for (int k = 0; k < hits.n; k++) {
        const Tip& t = tips[hits[k]];
        RectF r(b.x + (k % cols) * (w + gap), f_floor(y + (k / cols) * rowH), w, rowH - S(10));
        if (r.b() < b.y || r.y > b.b()) continue;
        ui_panel(r, 8);
        words(RectF(r.x + S(16), r.y + S(9), r.w - S(32), S(24)), t.topic, th::accentHi, 17.5f);
        paragraph(r.x + S(16), r.y + S(35), r.w - S(t.go ? 150.0f : 32.0f), t.answer, th::text, 15.5f, 3);
        if (t.go && ui_button(ui_id("help_go", hits[k]), RectF(r.r() - S(140), r.b() - S(42), S(132), S(34)), t.go, BTN_GHOST, true, IC_ARROW_RIGHT)) {
            if (t.page < 0) go_engine();
            else if (t.tab >= 0) choose(t.tab);
            else app_go_to(t.page);
            break;
        }
    }
    ui_scroll_end();
}
} // namespace hub

using namespace hub;
void page_hub(const RectF& r) {
    // in the order they are used, whatever their numbers
    static const struct { int tab; const char* name; } TABS[] = {
        { LEVELS, "Missions" }, { SAVES, "Saves" }, { SHOTS, "Gallery" }, { MODS, "Mods" }, { PACKS, "Collections" },
        { PROFILES, "Profiles" }, { WIZARD, "Remaster" }, { BENCH, "Benchmark" }, { ENGINES, "Engines" }, { HELP, "Help" },
    };
    page_heading(r, P_HUB);
    const char* names[COUNT];
    int sel = 0;
    for (int i = 0; i < COUNT; i++) {
        names[i] = TABS[i].name;
        if (TABS[i].tab == h.tab) sel = i;
    }
    int go = ui_tabs(ui_id("hub_tabs"), RectF(r.x, r.y + S(35), r.w, S(32)), names, COUNT, sel);
    if (go >= 0 && TABS[go].tab != h.tab) {
        if (app_writes_allowed() && app.ini.get_bool("hub", "sounds")) MessageBeep(MB_OK);
        choose(TABS[go].tab);
    }
    if (app.modal == MODAL_NONE && app_writes_allowed() && app.inst.ok && !app.session.process && h.key != scopeKey()) scanSaves();
    RectF b = r;
    b.cut_top(S(80));
    b = whole(b);
    switch (h.tab) {
    case WIZARD: remaster(b); break;
    case MODS: modPage(b); break;
    case PACKS: packPage(b); break;
    case PROFILES: profiles(b); break;
    case SAVES: savePage(b); break;
    case SHOTS: gallery(b); break;
    case BENCH: benchPage(b); break;
    case LEVELS: levelPage(b); break;
    case ENGINES: engines(b); break;
    case HELP: help(b); break;
    }
}
