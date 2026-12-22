// chrome.cpp - what surrounds every page: the title bar with Find, the rail, the
// launch bar with whatever is running, and the notices.
#include "app/tools.h"
#include "app/hub.h"
#include "core/log.h"
#include "resource.h"

static float S(float v) { return v * app.s; }
static Font* F(int face, float sz, int weight = 0) { return font_get(face, f_iround(sz * app.s), weight); }

static const float CAPTION_BUTTON = 44;

float nav_width() { return f_floor(S(app.bw < S(1134) ? 172.0f : 210.0f) + 0.5f); }
bool save_problem() { return app.optionsSaveFailed || app.profileSaveFailed || app.applyFailed; }

// ============================================================ title bar
static RectF help_rect() { return RectF(app.bw - S(CAPTION_BUTTON * 3 + 46), S(12), S(30), S(20)); }
static RectF retry_rect() { return RectF(app.bw - S(CAPTION_BUTTON * 3 + 206), S(6), S(148), S(32)); }

// Centred in the window, unless the title or the state needs the room.
static RectF search_rect() {
    float left = S(312), right = app.bw - S(CAPTION_BUTTON * 3 + 236), tools = S(76);
    float w = f_floor(rt_min(S(350), right - left - tools));
    float x = rt_max(left, rt_min((app.bw - w) * 0.5f, right - tools - w));
    return RectF(f_floor(x), f_floor(S(7)), w, f_floor(S(30)));
}
static RectF history_rect() {
    RectF s = search_rect();
    return RectF(s.r() + S(8), s.y, S(68), s.h);
}

bool app_title_hit(int x, int y) {
    float fx = (float)x, fy = (float)y;
    if (!app.modal && (help_rect().inset(-S(5)).contains(fx, fy) || search_rect().contains(fx, fy))) return false;
    if (!app.modal && save_problem() && retry_rect().contains(fx, fy)) return false;
    if (history_visible() && history_rect().contains(fx, fy)) return false;
    return y >= 0 && y < S(TITLE_H) && x < app.bw - S(CAPTION_BUTTON * 3);
}

static void key_cap(const RectF& r, const char* text, u32 col, u32 edge) {
    app.canvas.stroke_chamfer(r, S(3), 1, edge);
    draw_text_in(app.canvas, F(FACE_MONO, 12), r, text, col, ALIGN_CENTER);
}

static void draw_search() {
    Canvas& c = app.canvas;
    RectF b = search_rect();
    bool live = !ui.modal && !app.modal, hov = false;
    if (live && ui_hit(ui_id("title_find"), b, &hov)) open_tool(MODAL_FIND);
    float t = ui.approach(ui_id("title_find"), 1, hov ? 1.0f : 0.0f, 14), dim = live ? 1.0f : 0.45f;
    c.fill_chamfer(b, S(6), rgba(4, 7, 6, 150));
    c.stroke_chamfer(b, S(6), 1, col_alpha(col_lerp(th::line, th::accent, t), dim));
    u32 ink = col_alpha(col_lerp(th::textFaint, th::text, t), dim);
    ui_icon(IC_SEARCH, RectF(b.x + S(11), b.cy() - S(7), S(14), S(14)), col_alpha(col_lerp(th::textFaint, th::accentHi, t), dim));
    Font* f = F(FACE_BODY, 15);
    const char* hint = "Search settings, missions, actions";
    if (text_width(f, hint) > b.w - S(100)) hint = "Search everything";
    draw_text_in(c, f, RectF(b.x + S(34), b.y, b.w - S(100), b.h), text_ellipsize(f, hint, b.w - S(100)).c(), ink);
    if (b.w > S(170)) draw_text_in(c, F(FACE_MONO, 12), b.inset(S(11), 0), "Ctrl K", ink, ALIGN_RIGHT);
}

static void draw_history_buttons() {
    if (!history_visible()) return;
    RectF box = history_rect();
    for (int i = 0; i < 2; i++) {
        RectF b = box.cut_left(S(34)).inset(S(1), 0);
        bool can = i ? history_can(1) : history_can(-1), hov = false;
        if (can && ui_hit(ui_id("title_undo", i), b, &hov)) history_step(i ? 1 : -1);
        if (hov) {
            app.canvas.fill_chamfer(b, S(5), col_alpha(th::accent, 0.12f));
            ui.tip(ui_id("title_undo", i), b, i ? "Redo  (Ctrl Y)" : "Undo  (Ctrl Z)");
        }
        ui_icon(i ? IC_REDO : IC_UNDO, RectF(b.cx() - S(8), b.cy() - S(8), S(16), S(16)),
                !can ? th::lineStrong : hov ? th::accentHi : th::textDim);
    }
}

void draw_titlebar() {
    Canvas& c = app.canvas;
    RectF r(0, 0, (float)app.bw, f_floor(S(TITLE_H) + 0.5f));
    c.fill_grad_v(r, rgba(28, 34, 31), rgba(13, 17, 16));
    c.fill_rect(RectF(0, 0, r.w, 1), th::line);
    c.fill_rect(RectF(0, r.b() - 1, r.w, 1), th::lineStrong);
    draw_emblem(c, S(14), S(6), S(32));
    Font* f = F(FACE_DISPLAY, 13, FW_BOLD);
    float x = S(55);
    float y = r.cy() - f->ascent + f->capHeight * 0.5f;
    x += draw_text(c, f, x, y, "QUAKE 4", th::text, S(2.5f)) + S(8);
    x += draw_text(c, f, x, y, "REBORN", th::accent, S(2.5f));
    draw_text_in(c, F(FACE_MONO, 13), RectF(x + S(12), 0, S(100), r.h), "v" Q4R_VERSION_STR, th::textFaint);

    ui.mouseOnly = true;             // Tab stays with the page: everything here has a shortcut
    draw_search();
    draw_history_buttons();
    bool live = !ui.modal && !app.modal;
    RectF help = help_rect();
    if (live) {
        bool hov = false;
        if (ui_hit(ui_id("title_help"), help.inset(-S(5)), &hov)) open_tool(MODAL_SHORTCUTS);
        if (hov) ui.tip(ui_id("title_help"), help, "Help and keyboard shortcuts");
        key_cap(help, "F1", hov ? th::accentHi : th::textFaint, hov ? th::accent : th::lineStrong);
    }

    // ---- how things stand
    bool running = app.externalPlay || q4_session_active(app.session);
    bool missing = app.modal == MODAL_NOTFOUND || !app.inst.ok;
    bool retry = save_problem(), recent = ui.time < app.savedUntil;
    if (recent) ui.request_frames();
    const char* state = retry ? "SAVE FAILED" : missing ? "GAME NOT FOUND" : running ? "IN GAME" :
                        app.oqNeedsSetup ? "CHECK OPENQ4" : app.profileDirty ? "SAVING" : app.applyAfterPlay ? "APPLY ON PLAY" :
                        recent ? "SETTINGS SAVED" : "READY TO PLAY";
    u32 col = retry ? th::bad : missing || app.oqNeedsSetup ? th::warn : running ? th::info : th::accent;
    float end = help.x - S(20);
    if (retry && live) {
        if (ui_button(ui_id("retry_save"), retry_rect(), "Retry save", BTN_DANGER, !ui.capturing, IC_REFRESH)) save_shortcut();
    } else {
        Font* sf = F(FACE_BOLD, 13);
        draw_text_in(c, sf, RectF(0, 0, end, r.h), state, retry ? th::bad : th::textDim, ALIGN_RIGHT, S(1.6f));
        float lx = end - text_width(sf, state, S(1.6f)) - S(13);
        c.glow_rect(RectF(lx - S(3), r.cy() - S(3), S(6), S(6)), S(7), col_alpha(col, 0.36f));
        c.fill_circle(lx, r.cy(), S(3.3f), col);
    }

    // ---- window buttons. Posted, so that WM_SIZE doesn't re-enter this frame mid-draw.
    float w = S(CAPTION_BUTTON);
    RectF buttons = r.cut_right(3 * w);
    c.fill_rect(RectF(f_floor(buttons.x), S(10), 1, r.h - S(20)), th::line);
    bool zoomed = app.hwnd && IsZoomed(app.hwnd);
    if (ui_icon_button(ui_id("win_min"), buttons.cut_left(w), IC_MINIMIZE)) PostMessageW(app.hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    if (ui_icon_button(ui_id("win_zoom"), buttons.cut_left(w), zoomed ? IC_RESTORE : IC_MAXIMIZE))
        PostMessageW(app.hwnd, WM_SYSCOMMAND, zoomed ? SC_RESTORE : SC_MAXIMIZE, 0);
    if (ui_icon_button(ui_id("win_close"), buttons, IC_CLOSE)) PostMessageW(app.hwnd, WM_CLOSE, 0, 0);
    ui.mouseOnly = false;
}

// ============================================================ the rail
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
    c.fill_rect(RectF(f_floor(r.r() - S(5)), r.y, 1, r.h), th::line);
    c.fill_rect(RectF(r.r() - 1, r.y, 1, r.h), th::lineStrong);
    for (int i = 0; i < 2; i++) {
        float y = i ? r.b() - S(32) : r.y + S(14);
        c.fill_rect(RectF(r.r() - S(4), y, S(3), S(18)), th::olive);
    }
}

int page_icon(int p) {
    static const int icons[P_COUNT] = { IC_HOME, IC_STAR, IC_OPTIMIZE, IC_DISPLAY, IC_GRAPHICS, IC_AUDIO, IC_CONTROLS, IC_GAMEPLAY, IC_MODS, IC_SETTINGS };
    return p >= 0 && p < P_COUNT ? icons[p] : IC_CHIP;
}

struct NavItem { int page; const char* label; const char* key; int icon, tool; };
static const NavItem NAV[] = {
    { P_HOME, "Home", "Ctrl 1" }, { P_HUB, "Play Hub", "F3" },
    { P_OPTIMIZE, "Optimize", "Ctrl 3" }, { P_DISPLAY, "Display", "Ctrl 4" }, { P_GRAPHICS, "Graphics", "Ctrl 5" },
    { P_AUDIO, "Audio", "Ctrl 6" }, { P_CONTROLS, "Controls", "Ctrl 7" }, { P_GAMEPLAY, "Gameplay", "Ctrl 8" },
    { P_MODS, "Mods", "Ctrl 9" }, { -1, "openQ4", "Ctrl E", IC_CHIP, MODAL_ENGINE }, { -1, "Presets", "Ctrl P", IC_PRESETS, MODAL_PRESETS },
    { P_SETTINGS, "Launcher", "Ctrl 0" },
};
static const struct { int before; const char* title; } NAV_GROUPS[] = { { 0, "PLAY" }, { 2, "TUNE" }, { 8, "EXTEND" } };

void draw_nav() {
    Canvas& c = app.canvas;
    RectF r(0, f_floor(S(TITLE_H) + 0.5f), nav_width(), 0);
    r.h = app.bh - r.y;
    nav_housing(r);
    bool compact = r.w < S(200);
    const int N = COUNTOF(NAV);
    float head = S(25), top = r.y + S(14);
    float ih = f_floor(rt_clamp((r.h - S(14 + 26 + 14) - 3 * head) / N, S(30), S(42)));
    float at[N];
    float y = top;
    int g = 0;
    for (int i = 0; i < N; i++) {
        if (g < COUNTOF(NAV_GROUPS) && NAV_GROUPS[g].before == i) {
            if (g) y += S(4);
            RectF line(S(23), y, r.w - S(48), S(22));
            Font* hf = F(FACE_BOLD, 12);
            float tw = draw_text(c, hf, line.x, line.y + S(5), NAV_GROUPS[g].title, th::textFaint, S(2.5f));
            c.fill_rect(RectF(f_floor(line.x + tw + S(8)), f_floor(line.y + S(12)), line.r() - line.x - tw - S(8), 1), th::line);
            y += head;
            g++;
        }
        at[i] = f_floor(y);
        y += ih;
    }
    at[N - 1] = f_floor(r.b() - ih - S(14));                  // Launcher keeps to the bottom
    ui_stripes(RectF(S(24), at[N - 1] - S(14), r.w - S(52), S(7)), th::line);

    // the selection slides to the page it belongs to
    int sel = -1;
    for (int i = 0; i < N; i++) if (NAV[i].page == app.page) sel = i;
    RectF item(S(10), 0, r.w - S(24), ih - S(4));
    if (sel >= 0) {
        float sy = f_iround(ui.approach(ui_id("nav_at"), 0, at[sel] - r.y, 20)) + r.y;
        RectF ir(item.x, sy + S(2), item.w, item.h);
        c.fill_chamfer_grad_v(ir, S(8), rgba(57, 76, 32), rgba(33, 49, 22));
        c.stroke_chamfer(ir, S(8), 1, col_alpha(th::accent, 0.54f));
        RectF light(ir.x, ir.y + S(8), S(3), ir.h - S(8));
        c.glow_rect(light, S(9), col_alpha(th::accent, 0.35f));
        c.fill_rect(light, th::accent);
    }
    Font* f = F(FACE_BOLD, compact ? 16.0f : 17.0f);
    for (int i = 0; i < N; i++) {
        const NavItem& it = NAV[i];
        RectF ir(item.x, at[i] + S(2), item.w, item.h);
        u32 id = ui_id("nav", i);
        bool hov = false;
        if (ui_hit(id, ir, &hov)) {
            if (it.page >= 0) app_go_to(it.page);
            else if (it.tool == MODAL_ENGINE) open_oq_settings();
            else open_tool(it.tool);
        }
        bool on = i == sel;
        float ht = ui.approach(id, 1, hov ? 1.0f : 0.0f, 16), lit = ui.approach(id, 2, on ? 1.0f : 0.0f, 16);
        if (ht > 0) c.fill_chamfer(ir, S(8), col_alpha(th::olive, 0.12f * ht));
        u32 col = col_lerp(col_lerp(th::textDim, th::text, ht), th::accentHi, lit);
        ui_icon(it.page >= 0 ? page_icon(it.page) : it.icon, RectF(compact ? S(20) : S(25), ir.cy() - S(9), S(18), S(18)), col_lerp(col, th::accent, lit));
        draw_text_in(c, f, RectF(compact ? S(47) : S(58), ir.y, S(110), ir.h), it.tool == MODAL_ENGINE ? "openQ4" : Str(it.label).upper().c(),
                     col, ALIGN_LEFT, compact ? S(0.9f) : S(1.4f));
        u32 bc;
        int n = it.page == P_OPTIMIZE ? issue_badge(&bc) : 0;
        float right = ir.r() - S(compact ? 7.0f : 11.0f);
        if (n) {
            RectF br(right - S(23), ir.cy() - S(10), S(23), S(20));
            c.fill_chamfer(br, S(4), col_alpha(bc, 0.15f));
            c.stroke_chamfer(br, S(4), 1, col_alpha(bc, 0.65f));
            draw_text_in(c, F(FACE_BOLD, 15), br, str_from_int(n).c(), bc, ALIGN_CENTER);
        } else if (ht > 0.02f && !compact) {
            draw_text_in(c, F(FACE_MONO, 12), RectF(ir.x, ir.y, right - ir.x, ir.h), it.key, col_alpha(th::textFaint, ht), ALIGN_RIGHT);
        } else if (it.tool == MODAL_ENGINE && (app.oq.active || app.oqNeedsSetup)) {   // the engine Play uses
            u32 led = app.oqNeedsSetup ? th::warn : th::accent;
            c.glow_rect(RectF(right - S(9), ir.cy() - S(3), S(6), S(6)), S(7), col_alpha(led, 0.36f));
            c.fill_circle(right - S(6), ir.cy(), S(3.3f), led);
        } else if (on && !compact) {
            ui_stripes(RectF(right - S(17), ir.cy() - S(5), S(17), S(10)), col_alpha(th::accent, 0.75f * lit));
        }
        if (hov && compact) ui.tip(id, ir, it.key);
    }
}

// ============================================================ the launch bar
// What is at work in the background, wherever the player goes meanwhile.
static bool current_task(TaskInfo& t) {
    RemasterStatus st;
    if (app_remaster_status(st)) {
        remaster_progress(st, t.title, t.detail, t.part);
        t.cancel = app_remaster_stop;
        t.cancelLabel = "Stop";
        t.page = P_MODS;
        return true;
    }
    if (app.esrganDl.thread) {
        t.title = "Downloading Real-ESRGAN";
        t.detail = "45 MB from GitHub";
        t.part = app.esrganDl.permille / 1000.0f;
        t.cancel = app_esrgan_cancel;
        t.page = P_MODS;
        return true;
    }
    if (app.copy.thread) {
        t.title = "Adding a pack";
        t.detail = app.copy.info.name;
        t.part = app.copy.permille / 1000.0f;
        t.cancel = [] { InterlockedExchange(&app.copy.cancel, 1); };
        t.page = P_MODS;
        return true;
    }
    return hub_task(t);
}

static bool open_task(const TaskInfo& t, u32 id, const RectF& r) {
    if (t.page < 0 || (app.page == t.page && (t.tab < 0 || hub::h.tab == t.tab))) return false;
    bool hov = false;
    if (ui_hit(id, r, &hov)) {
        if (t.tab >= 0) hub_open(t.tab);
        else app_go_to(t.page);
    }
    return hov;
}
static void task_bar(const RectF& r, float part) {
    Canvas& c = app.canvas;
    c.fill_rect(r, col_alpha(th::olive, 0.26f));
    if (part >= 0) {
        RectF done(r.x, r.y, r.w * f_clamp01(part), r.h);
        c.glow_rect(done, S(5), col_alpha(th::accent, 0.25f));
        c.fill_rect(done, th::accent);
    } else {                                                  // no telling how long: a light runs along
        float q = f_fmod(ui.time * 0.7f, 1.3f) - 0.15f, a = f_clamp01(q - 0.13f), b = f_clamp01(q + 0.13f);
        c.fill_rect(RectF(r.x + r.w * a, r.y, r.w * (b - a), r.h), th::accent);
    }
    ui.request_frames();
}

void draw_task_line(const RectF& r) {
    TaskInfo task;
    if (!app.inst.ok || q4_session_active(app.session) || !current_task(task)) return;
    Canvas& c = app.canvas;
    bool hov = open_task(task, ui_id("task_line"), r);
    Font* f = F(FACE_BOLD, 13);
    Font* fd = F(FACE_BODY, 14);
    float mid = r.y + (r.h - S(3)) * 0.5f, x = r.x;
    ui_spinner(x + S(6), mid, S(5), th::accent);
    x += S(20);
    Str title = task.title.upper();
    draw_text_in(c, f, RectF(x, mid - S(10), r.w, S(20)), title.c(), hov ? th::accentHi : th::accent, ALIGN_LEFT, S(1.4f));
    x += text_width(f, title.c(), S(1.4f)) + S(12);
    Str pct = task.part >= 0 ? Str::fmt("%d%%", (int)(task.part * 100)) : Str();
    float w = r.r() - x - S(50);
    if (w > S(60)) draw_text_in(c, fd, RectF(x, mid - S(10), w, S(20)), text_ellipsize(fd, task.detail.c(), w).c(), hov ? th::text : th::textDim);
    draw_text_in(c, f, RectF(r.x, mid - S(10), r.w, S(20)), pct.c(), th::accentHi, ALIGN_RIGHT);
    task_bar(RectF(r.x, r.b() - f_floor(S(3)), r.w, f_floor(S(3))), task.part);
}

// What Play starts now: the game or mod, and the picture it will have.
void launch_summary(Str& name, Str& look) {
    if (app.oq.active) {
        name = "openQ4";
        look = Str(OQ_OPTIONS[OQ_API].choices[app.oq.values[OQ_API]]);
        look = Str(oq_look_name(app.oq)) + (app.oq.values[OQ_API] ? "  \xC2\xB7  " + look : Str());
        return;
    }
    Str mod = hub_mod();
    name = !mod.empty() ? mod : app.inst.version.empty() ? Str("Quake 4") : Str("Quake 4  ") + app.inst.version;
    DisplaySel d;
    q4_display_get(app.profile, app.borderless, d);
    int aa = app.profile.ivalue("r_multiSamples");
    look = Str::fmt("%d \xC3\x97 %d  \xC2\xB7  %s  \xC2\xB7  %d\xC2\xB0", d.w, d.h, aa > 1 ? Str::fmt("%dx AA", aa).c() : "No AA",
                    f_iround(app.profile.fvalue("g_fov")));
}

void draw_footer() {
    Canvas& c = app.canvas;
    float top = f_floor(app.bh - S(FOOTER_H));
    RectF r(nav_width(), top, app.bw - nav_width(), app.bh - top);
    c.fill_grad_v(r, rgba(23, 29, 27), th::bg);
    c.fill_rect(RectF(r.x, r.y, r.w, 1), th::lineStrong);
    c.fill_rect(RectF(r.x + S(28), r.y, S(110), f_floor(S(2))), th::accentLo);
    bool running = q4_session_active(app.session), outside = !running && app.externalPlay;
    Font* f = F(FACE_BOLD, 15);
    Font* fd = F(FACE_BODY, 15);

    RectF play(r.r() - S(236), r.cy() - S(23), S(208), S(46));
    if (running || outside) {
        ui_button(ui_id("footer_play"), play, "Running", BTN_SECONDARY, false);
        ui_spinner(play.x + S(26), play.cy(), S(8), th::info);
    } else if (ui_button(ui_id("footer_play"), play, app.oq.active ? "Play openQ4" : hub_mod().empty() ? "Play Quake 4" : "Play mod", BTN_PRIMARY, app.inst.ok, IC_PLAY)) {
        app_launch(hub_mod().c());
    }

    float x = r.x + S(56), room = play.x - S(20) - x;
    TaskInfo task;
    bool calm = app.inst.ok && !save_problem() && !running && !outside && !app.oqNeedsSetup;
    if (app.inst.ok && !save_problem() && !running && current_task(task)) {
        bool sure = task.part >= 0;
        ui_spinner(r.x + S(37), r.cy(), S(8), th::accent);
        float bw = task.cancel ? S(92) : 0, w = rt_min(room - bw - S(14), S(470));
        RectF bar(x, f_floor(r.cy() - S(1)), w, f_floor(S(3)));
        RectF whole(r.x + S(20), r.y + S(6), x + w - r.x - S(14), r.h - S(12));
        bool hov = open_task(task, ui_id("task_open"), whole);
        Str pct = sure ? Str::fmt("%d%%", (int)(task.part * 100)) : Str();
        float pw = sure ? text_width(f, pct.c()) + S(10) : 0;
        draw_text(c, f, x, r.cy() - S(24), text_ellipsize(f, task.title.upper().c(), w - pw, S(1.4f)).c(), hov ? th::accentHi : th::accent, S(1.4f));
        if (sure) draw_text_in(c, f, RectF(x, r.cy() - S(26), w, S(24)), pct.c(), th::accentHi, ALIGN_RIGHT);
        task_bar(bar, task.part);
        draw_text(c, fd, x, r.cy() + S(5), text_ellipsize(fd, task.detail.c(), w).c(), th::textDim);
        if (task.cancel && ui_button(ui_id("task_cancel"), RectF(x + w + S(14), r.cy() - S(17), bw, S(34)), task.cancelLabel, BTN_GHOST)) task.cancel();
        return;
    }

    u32 sc = !app.inst.ok || save_problem() ? th::bad : running || outside ? th::info : app.oqNeedsSetup ? th::warn : th::good;
    Str line1, line2;
    if (!app.inst.ok) { line1 = "QUAKE 4 NOT FOUND"; line2 = "Choose your game folder to continue"; }
    else if (save_problem()) {
        line1 = app.applyFailed ? "GAME SETTINGS NOT APPLIED" : "CHANGES NOT SAVED";
        line2 = "Check folder permissions, then press Ctrl+S to retry";
    } else if (running) {
        int sec = (int)(sys_time() - app.session.startTime);
        line1 = app.session.openQ4 ? "OPENQ4 IS RUNNING" : "QUAKE 4 IS RUNNING";
        line2 = Str::fmt(app.session.openQ4 ? "%d:%02d  \xC2\xB7  separate settings and saves" : "%d:%02d  \xC2\xB7  your settings are applied and watched", sec / 60, sec % 60);
    } else if (outside) {
        line1 = "QUAKE 4 IS RUNNING";
        line2 = "Started outside Reborn. Changes are checked when it closes.";
    } else if (app.oqNeedsSetup) {
        line1 = "CHECK OPENQ4";
        line2 = "Open Engine setup to check your files or switch back to Quake 4.";
    } else if (app.oq.active) {
        line1 = "OPENQ4 SELECTED";
        line2 = app.oq.packs.active() ? Str::fmt("%d visual pack%s selected", app.oq.packs.ids.n, app.oq.packs.ids.n == 1 ? "" : "s")
                                      : Str("Its settings and saves are separate from Quake 4's");
    } else {
        int cv = 0;
        for (int i = 0; i < app.profile.cfg.e.n; i++) if (app.profile.cfg.e[i].kind == CfgEntry::CVAR) cv++;
        Vec<KeyBind> b;
        app.profile.binds(b);
        line1 = app.guardHook ? "SETTINGS GUARD ACTIVE" : "SETTINGS PROTECTED ON PLAY";
        line2 = Str::fmt("%d settings and %d key bindings, %s", cv, b.n, app.guardHook ? "however the game starts" : "when you start from here");
    }
    float isz = S(18);
    ui_icon(app.oq.active ? IC_CHIP : !app.guardHook && calm ? IC_INFO : IC_SHIELD, RectF(r.x + S(28), r.cy() - isz * 0.5f, isz, isz), sc);
    float w1 = draw_text(c, f, x, r.cy() - S(19), text_ellipsize(f, line1.c(), room, S(1.4f)).c(), sc, S(1.4f));
    float w2 = draw_text(c, fd, x, r.cy() + S(1), text_ellipsize(fd, line2.c(), room).c(), th::textDim);
    if (!calm) return;
    Str name, look;
    launch_summary(name, look);
    float w = rt_max(text_width(f, name.c()), text_width(fd, look.c()));
    if (rt_max(w1, w2) + w + S(44) > room) return;
    c.fill_rect(RectF(f_floor(play.x - S(22) - w - S(18)), r.cy() - S(16), 1, S(32)), th::line);
    draw_text_in(c, f, RectF(r.x, r.cy() - S(21), play.x - S(20) - r.x, S(22)), name.c(), th::text, ALIGN_RIGHT);
    draw_text_in(c, fd, RectF(r.x, r.cy() - S(1), play.x - S(20) - r.x, S(22)), look.c(), th::textDim, ALIGN_RIGHT);
}

// ============================================================ notices
void app_toast(const char* text, u32 col, bool undo) {
    Toast t;
    t.text = text;
    t.col = col ? col : th::accent;
    t.t = 0;
    t.undo = undo ? history_undo_mark() : 0;
    app.toasts.push(mv(t));
    if (app.toasts.n > 3) app.toasts.remove(0);
    log_write("Toast: %s", text);
}

void draw_toasts(float dt) {
    Canvas& c = app.canvas;
    ui.layer = ui.modal ? 1 : 0;
    ui.over.clear();                                          // of last frame's: these are the notices themselves
    Vec<RectF> over;
    float y = f_floor(app.bh - S(app.modal ? 14 : app.page == P_HOME ? 195 : FOOTER_H + 14));    // clear of a dialog's buttons
    Font* f = F(FACE_BODY, 15.5f);
    Font* fb = F(FACE_BOLD, 14);
    bool undone = false;
    for (int i = app.toasts.n - 1; i >= 0; i--) {
        Toast& t = app.toasts[i];
        bool undo = t.undo && t.undo == history_mark() && !app.modal;
        float uw = undo ? text_width(fb, "UNDO", S(1.2f)) + S(26) : 0;
        Vec<Str> lines;
        float room = rt_min(S(520), app.bw - nav_width() - S(60)) - S(62) - uw;
        text_wrap(f, t.text.c(), room, lines);
        if (lines.n > 4) lines.resize(4);
        float tw = 0;
        for (int k = 0; k < lines.n; k++) tw = rt_max(tw, text_width(f, lines[k].c()));
        float life = 4.2f + 0.035f * t.text.len(), w = f_floor(tw + S(66) + uw), h = f_floor(lines.n * S(20) + S(22));
        RectF r(f_floor(app.bw - w - S(28)), y - h, w, h);
        bool hov = ui.hover(r);
        if (!hov || t.closing) t.t += dt;                     // reading takes the time it takes
        else t.t = rt_min(t.t, life - 0.8f);
        if (t.t > life) { app.toasts.remove(i); ui.request_frames(); continue; }
        float a = t.t < 0.2f ? t.t / 0.2f : (t.t > life - 0.4f ? (life - t.t) / 0.4f : 1);
        ui.request_frames();
        if (ui.motion) r.x += f_floor((1 - f_smooth(rt_min(1.0f, t.t / 0.25f))) * S(30));
        over.push(r);
        c.shadow_rect(r.inset(S(3)), 0, S(19), col_alpha(rgba(0, 0, 0), 0.5f * a));   // tucked under the cut corners
        c.fill_chamfer(r, S(6), col_alpha(rgba(18, 25, 22, 252), a), 0x5);
        c.fill_rect(RectF(r.x, r.y + S(6), f_floor(S(3)), r.h - S(12)), col_alpha(t.col, a));
        c.stroke_chamfer(r, S(6), 1, col_alpha(t.col, 0.35f * a), 0x5);
        float left = f_clamp01(1 - t.t / life);
        c.fill_rect(RectF(r.x + S(3), r.b() - f_floor(S(2)), (r.w - S(9)) * left, f_floor(S(2))), col_alpha(t.col, 0.45f * a));
        int icon = t.col == th::bad ? IC_ERROR : t.col == th::warn ? IC_WARN : t.col == th::info ? IC_INFO : IC_CHECK;
        ui_icon(icon, RectF(r.x + S(16), r.y + S(13), S(16), S(16)), col_alpha(t.col, a));
        for (int k = 0; k < lines.n; k++) draw_text(c, f, r.x + S(44), r.y + S(11) + k * S(20), lines[k].c(), col_alpha(th::text, a));
        if (undo) {
            RectF b(r.r() - uw - S(8), r.y + S(6), uw, r.h - S(12));
            bool uh = ui.hover(b);
            c.fill_rect(RectF(f_floor(b.x), r.y + S(12), 1, r.h - S(24)), col_alpha(th::line, a));
            draw_text_in(c, fb, b, "UNDO", col_alpha(uh ? th::accentHi : th::accent, a), ALIGN_CENTER, S(1.2f));
            if (uh) {
                ui.cursor = 1;
                if (ui.in.pressed[0]) undone = true;
            }
        }
        if (hov && ui.in.pressed[0] && !undone) { t.closing = true; t.t = rt_max(t.t, life - 0.4f); }   // a click puts it away
        y -= h + S(10);
    }
    ui.over = mv(over);
    ui.layer = 0;
    if (undone) history_step(-1);
}
