// home.cpp - the Home page: the wordmark and Play over the artwork, the campaign
// so far, and the state of the engine, display, guard and optimizer.
#include "app/tools.h"
#include "app/hub.h"
#include "core/fs.h"

static float S(float v) { return v * app.s; }
static Font* F(int face, float sz, int weight = 0) { return font_get(face, f_iround(sz * app.s), weight); }

// "Just now", "3 h ago", "Yesterday", "12 days ago" for a file time.
Str ago_text(u64 fileTime) {
    u64 now = sys_filetime();
    if (!fileTime || fileTime > now) return Str("Just now");
    // shifted down first: this runtime has no 64-bit division
    int min = (int)((u32)((now - fileTime) >> 23) / 71.5256f + 0.5f);
    if (min < 1) return Str("Just now");
    if (min < 60) return Str::fmt("%d min ago", min);
    int hours = min / 60, days = hours / 24;
    if (hours < 24) return Str::fmt("%d h ago", hours);
    if (days == 1) return Str("Yesterday");
    if (days < 60) return Str::fmt("%d days ago", days);
    return Str::fmt("%d months ago", days / 30);
}

// ============================================================ the stage
// A point of the marine illustration, as draw_cover (app.cpp) places it.
static V2 art_point(const RectF& r, float ax, float ay) {
    float vw = (float)app.marine.w, vh = (float)app.marine.h;
    if (vw < 1 || vh < 1) return { r.x, r.y };
    float k = rt_max(r.w / vw, r.h / vh);
    return { r.x + (ax * vw - (vw - r.w / k) * 0.69f) * k, r.y + (ay * vh - (vh - r.h / k) * 0.33f) * k };
}

// The visor and the furnaces behind it are alive while animations are on.
static void draw_life(const RectF& r) {
    if (!app.animations || app.bgStill) return;
    Canvas& c = app.canvas;
    float t = ui.time, k = art_point(r, 1, 0).x - art_point(r, 0, 0).x;
    c.push_clip(r);
    float pulse = 0.5f + 0.5f * f_sin(t * 1.3f), blink = f_fmod(t + 2, 9.0f) < 0.13f ? 0.15f : 1.0f;
    V2 a0 = art_point(r, 0.698f, 0.310f), a1 = art_point(r, 0.740f, 0.279f), b = art_point(r, 0.649f, 0.338f);
    u32 eye = rgba(150, 255, 40, (int)(30 * (0.35f + 0.65f * pulse) * blink));
    for (int i = 0; i < 5; i++) {        // along the slit, which runs uphill
        float q = i / 4.0f, x = a0.x + (a1.x - a0.x) * q, y = a0.y + (a1.y - a0.y) * q;
        c.glow_rect(RectF(x - k * 0.002f, y - k * 0.002f, k * 0.004f, k * 0.004f), k * 0.017f, eye);
    }
    c.glow_rect(RectF(b.x - k * 0.006f, b.y - k * 0.002f, k * 0.012f, k * 0.004f), k * 0.013f, col_mul(eye, 1.3f));
    static const float FIRE[][3] = { { 0.538f, 0.43f, 0.040f }, { 0.900f, 0.21f, 0.075f }, { 0.505f, 0.70f, 0.045f } };
    for (int i = 0; i < COUNTOF(FIRE); i++) {
        V2 p = art_point(r, FIRE[i][0], FIRE[i][1]);
        float q = 0.55f + 0.25f * f_sin(t * 3.1f + i * 2.1f) + 0.20f * f_sin(t * 7.7f + i);
        c.glow_rect(RectF(p.x - k * 0.006f, p.y - k * 0.010f, k * 0.012f, k * 0.020f), k * FIRE[i][2], rgba(255, 110, 24, (int)(26 * q)));
    }
    c.pop_clip();
}

// A band of light that crosses the Play button now and then.
static void draw_sheen(const RectF& r, float cut) {
    if (!app.animations || app.bgStill) return;
    float t = f_fmod(ui.time + 3, 5.5f) / 0.9f;
    if (t > 1) return;
    Canvas& c = app.canvas;
    float w = r.h * 0.7f, x = r.x - w * 2 + (r.w + w * 3) * f_smooth(t);
    c.push_clip(r.inset(cut, S(2)));
    for (int i = 0; i < 3; i++) {
        float q = w * (1 - i * 0.28f), o = (w - q) * 0.5f;
        V2 p[] = { { x + o + r.h * 0.5f, r.y }, { x + o + q + r.h * 0.5f, r.y }, { x + o + q, r.b() }, { x + o, r.b() } };
        c.fill_poly(p, 4, rgba(255, 255, 255, 22), true);
    }
    c.pop_clip();
}

// ============================================================ status cells
static void status_cell(const RectF& r, int icon, const char* title, const Str& value, const Str& sub, u32 col, int page, bool alert = false) {
    Canvas& c = app.canvas;
    u32 id = ui_id(title);
    bool hov;
    if (ui_hit(id, r, &hov, true, 0)) {
        if (page == P_COUNT) open_tool(MODAL_ENGINE);
        else if (page > P_COUNT) hub_open(hub::ENGINES);     // the launcher's own update
        else app_go_to(page);
    }
    float ht = ui.approach(id, 0, hov ? 1.0f : 0.0f, 14);
    c.fill_grad_v(r, col_alpha(col, 0.02f * ht), col_alpha(col, 0.13f * ht));
    c.fill_rect(RectF(r.x + r.w * 0.5f * (1 - ht), r.b() - S(2), r.w * ht, S(2)), col);
    float pad = r.w < S(210) ? S(12) : S(18), x = r.x + pad, w = r.w - pad * 2;
    ui_icon(icon, RectF(x, r.y + S(14), S(16), S(16)), col);
    draw_text_in(c, F(FACE_BOLD, 13), RectF(x + S(23), r.y + S(10), w, S(24)), title, th::textFaint, ALIGN_LEFT, S(1.4f));
    ui_icon(IC_ARROW_RIGHT, RectF(r.r() - pad - S(13) + ht * S(3), r.y + S(16), S(13), S(13)), col_lerp(rgba(255, 255, 255, 40), col, ht));
    Font* vf = F(FACE_BOLD, r.w < S(210) ? 18.0f : 20.0f);
    draw_text(c, vf, x, r.y + S(33), text_ellipsize(vf, value.c(), w).c(), th::text);
    Font* sf = F(FACE_BODY, 14.5f);
    draw_text(c, sf, x, r.y + S(56), text_ellipsize(sf, sub.c(), w).c(), alert ? th::warn : th::textDim);
}

// ============================================================ campaign
// Twenty-nine missions, one mark each: played, here, ahead.
static void mission_track(const RectF& r, int at) {
    Canvas& c = app.canvas;
    static float shown = 1;              // the marks fill in from the left on a fresh page
    if (app.pageT < 0.1f) shown = 0;
    if (shown < 1) {
        shown = app.animations ? rt_min(1.0f, shown + ui.dt / 0.9f) : 1;
        ui.request_frames();
    }
    const int N = hub::levelCount;
    float step = r.w / N, bar = rt_max(S(2), step - S(3.5f)), h = S(13);
    int over = -1;
    bool open = false;
    for (int i = 0; i < N; i++) {
        RectF hit(r.x + step * i, r.y - S(8), step, r.h + S(16));
        if (ui.hover(hit)) over = i;
    }
    if (over >= 0) {
        ui.hotNext = ui_id("mission", over);
        ui.cursor = 1;
        open = ui.in.pressed[0];
    }
    static int mark = -1;                // where the keyboard is on it
    if (ui_stop(ui_id("mission_track"), r.inset(-S(3), -S(5)), 4)) {
        if (mark < 0) mark = rt_max(0, at);
        if (ui.press(VK_LEFT, true)) mark = rt_max(0, mark - 1);
        if (ui.press(VK_RIGHT, true)) mark = rt_min(N - 1, mark + 1);
        if (ui.press(VK_RETURN) || ui.press(VK_SPACE)) open = true;
        over = mark;
    } else mark = -1;
    for (int i = 0; i < N; i++) {
        bool now = i == at;
        u32 id = ui_id("mission", i);
        float ht = ui.approach(id, 0, over == i ? 1.0f : 0.0f, 18), grow = (now ? S(5) : 0) + ht * S(5);
        float show = f_clamp01(shown * 2.4f - (float)i / N * 1.4f);
        RectF b(f_floor(r.x + step * i + (step - bar) * 0.5f), r.cy() - (h + grow) * 0.5f, bar, h + grow);
        u32 col = i < at ? col_lerp(th::accentLo, th::accent, (float)i / rt_max(1, at)) : rgba(255, 255, 255, 30);
        if (now) {
            float p = app.animations && !app.bgStill ? 0.5f + 0.5f * f_sin(ui.time * 2.6f) : 1;
            c.glow_rect(b, S(10), col_alpha(th::accent, 0.30f + 0.30f * p));
            col = th::accentHi;
        }
        col = col_lerp(rgba(255, 255, 255, 30), col, show);
        if (ht > 0) col = col_lerp(col, i <= at ? rgba(255, 255, 255) : th::textDim, ht * 0.7f);
        c.fill_chamfer(b, rt_min(S(3), bar * 0.4f), col, 0x5);
    }
    if (over < 0) return;
    if (open) {
        hub_open(hub::LEVELS);
        hub::h.map = over;
        hub::selectMap();
        return;
    }
    Font* f = F(FACE_BOLD, 15);
    Str name = Str::fmt("%02d   ", over + 1) + hub::levels[over];
    float w = text_width(f, name.c()) + S(24), x = rt_clamp(r.x + step * (over + 0.5f) - w * 0.5f, r.x, r.r() - w);
    RectF tip(x, r.y - S(42), w, S(28));
    c.shadow_rect(tip.inset(S(3)), 0, S(13), rgba(0, 0, 0, 150));
    c.fill_chamfer(tip, S(6), rgba(22, 30, 25, 252), 0x5);
    c.stroke_chamfer(tip, S(6), 1, over <= at ? th::accent : th::lineStrong, 0x5);
    draw_text_in(c, f, tip, name.c(), th::text, ALIGN_CENTER);
}

static void campaign_row(const RectF& r) {
    Canvas& c = app.canvas;
    using namespace hub;
    bool docs = app.docs;
    if ((docs && !h.saves.n) || (app.modal == MODAL_NONE && app_writes_allowed() && app.inst.ok && !app.session.process &&
                                 (h.key != scopeKey() || sys_time() > h.nextScan)))
        scanSaves();
    int at = -1;
    for (int i = 0; i < h.saves.n && at < 0; i++) at = mission(h.saves[i].id);
    Str recent = app.ini.get("recent", folderKey().c()), mod = hub_mod();
    bool save = h.saves.n && app.inst.ok, running = q4_session_active(app.session);
    float pad = r.w < S(820) ? S(12) : S(18), bw = S(150), left = rt_clamp(r.w * 0.29f, S(214), S(340));
    float x = r.x + pad;

    // what was played last
    Str where = app.oq.active ? Str("openQ4") : mod.empty() ? Str("CAMPAIGN") : mod;
    float cw = draw_text(c, F(FACE_BOLD, 13), x, r.y + S(12), where.upper().c(), th::accent, S(1.6f));
    if (save) {
        Font* tf = F(FACE_BODY, 14);
        Str t = ago_text(h.saves[0].time);
        if (x + cw + S(10) + text_width(tf, t.c()) < r.x + left) draw_text(c, tf, x + cw + S(10), r.y + S(11.5f), t.c(), th::textFaint);
    }
    Font* nf = F(FACE_BOLD, 21);
    Str name = !app.inst.ok ? Str("Quake 4 not found") : at >= 0 ? Str(levels[at]) : save ? h.saves[0].name : Str("29 missions ahead");
    float nx = x;
    if (at >= 0) nx += draw_text(c, nf, nx, r.y + S(30), Str::fmt("%02d", at + 1).c(), th::accentHi) + S(10);
    float ny = r.y + S(30) + nf->ascent;
    if (text_width(nf, name.c()) > r.x + left - nx) nf = F(FACE_BOLD, 17);
    draw_text(c, nf, nx, ny - nf->ascent, text_ellipsize(nf, name.c(), r.x + left - nx).c(), th::text);
    Font* sf = F(FACE_BODY, 14.5f);
    Str sub = !save ? Str(app.inst.ok ? "Start a campaign and it shows up here" : "Choose your game folder first")
              : playtime().empty() ? Str("Your newest save") : playtime();
    draw_text(c, sf, x, r.y + S(56), text_ellipsize(sf, sub.c(), left - pad).c(), th::textDim);

    // the way there
    RectF track(r.x + left + S(14), r.y + S(26), r.r() - pad - bw - S(26) - (r.x + left + S(14)), S(18));
    draw_text(c, F(FACE_MONO, 12.5f), track.x, r.y + S(56), at >= 0 ? Str::fmt("%d of %d", at + 1, levelCount).c() : "01", th::textFaint);
    Font* lf = F(FACE_BOLD, 14);
    if (!app.oq.active && mod.empty() && !recent.empty() && app.inst.ok) {
        Str t = "Last mod: " + recent.sub(0, 24);
        float w = text_width(lf, t.c());
        if (w < track.w * 0.6f && ui_link(ui_id("recent_mod"), track.r() - w, r.y + S(55), t.c(), lf, th::textDim)) hub_open(MODS);
    } else draw_text_in(c, F(FACE_MONO, 12.5f), RectF(track.x, r.y + S(52), track.w, S(20)), Str::fmt("%d", levelCount).c(), th::textFaint, ALIGN_RIGHT);
    mission_track(track, at);

    RectF b(r.r() - pad - bw, r.y + S(20), bw, S(44));
    if (save) {
        if (ui_button(ui_id("continue"), b, "Continue", BTN_SECONDARY, !hub_busy() && !running, IC_PLAY)) {
            Entry e = h.saves[0];
            if (library::plain(e.path) || docs) app_launch(mod.c(), e.id.c());
            else scanSaves();
        }
    } else if (ui_button(ui_id("home_missions"), b, "Missions", BTN_SECONDARY, app.inst.ok, IC_GAMEPLAY)) hub_open(LEVELS);
}

// ============================================================ the page
void page_home(const RectF& r) {
    Canvas& c = app.canvas;
    DisplaySel d;
    q4_display_get(app.profile, app.borderless, d);
    bool running = q4_session_active(app.session), probing = app.gpuProbing, maxed = !probing && !app.maxPlan.fixes.n;
    draw_life(r);

    float pad = rt_clamp(r.w * 0.033f, S(20), S(56)), in = f_smooth(f_clamp01(app.pageT)), lift = (1 - in) * S(18);
    RectF strip(r.x + pad, r.b() - S(188) + lift, r.w - 2 * pad, S(166));
    float heroH = r.b() - S(188) - r.y;
    float scale = rt_clamp(rt_min(r.w / S(1030), heroH / S(500)), 0.78f, 1.4f), wide = rt_max(0.9f, scale);

    // the mark, Play and what it will start, in one column clear of the helmet
    float bw = S(376) * wide, markW = S(440) * scale, colX = r.x + rt_max(pad, r.w * 0.034f) + rt_max(0.0f, (markW - bw) * 0.5f) - lift * 1.4f;
    float tall = S(142) * scale + S(24) * scale + S(66) * wide + S(38) + S(44) + S(28);
    float top = r.y + rt_max(S(14), (heroH - tall) * 0.46f);
    RectF wm = draw_wordmark(c, colX + bw * 0.5f, top, scale * 0.94f);
    RectF play(colX, wm.b() + S(24) * scale, bw, S(66) * wide);
    if (!app.inst.ok) {
        if (ui_button(ui_id("locate"), play, "Find Quake 4", BTN_PRIMARY, true, IC_FOLDER)) app_select_folder();
    } else if (running) {
        ui_button(ui_id("home_play"), play, "Running", BTN_SECONDARY, false);
        ui_spinner(play.x + S(40), play.cy(), S(11), th::info);
    } else {
        if (ui_button(ui_id("home_play"), play, app.oq.active ? "Play openQ4" : hub_mod().empty() ? "Play Quake 4" : "Play mod", BTN_PRIMARY, true, IC_PLAY))
            app_launch(hub_mod().c());
        draw_sheen(play, S(8));
    }
    Font* sf = F(FACE_BODY, 16);
    RectF line(play.x, play.b() + S(6), play.w, S(26));
    if (app.inst.ok) {
        int ms = app.profile.ivalue("r_multiSamples");
        Str aa = ms > 1 ? Str::fmt("%dx MSAA", ms) : Str("MSAA off");
        Str options = Str::fmt("%d \xC3\x97 %d   /   %s   /   %d\xC2\xB0 FOV", d.w, d.h, aa.c(), app.profile.ivalue("g_fov"));
        if (app.oq.active) {
            const char* api = app.oq.values[OQ_API] ? OQ_OPTIONS[OQ_API].choices[app.oq.values[OQ_API]] : "In-game renderer";
            Str look = oq_visual_name(app.oq);
            if (look == "In game")
                options = app.oq.values[OQ_API] ? Str::fmt("%s   /   In-game visuals", api) : Str("Renderer and effects set in openQ4");
            else options = Str::fmt("%s   /   %s", api, look.c());
        }
        draw_text_in(c, sf, line, text_ellipsize(sf, options.c(), line.w).c(), th::text, ALIGN_CENTER);

        // two ways on: the best this PC can do, and everything there is to play
        float half = (play.w - S(10)) * 0.5f;
        RectF a(play.x, line.b() + S(8), half, S(44)), b = a.offset(half + S(10), 0);
        if (app.oq.active) {
            if (ui_button(ui_id("home_engine"), a, "Engine setup", BTN_SECONDARY, !running, IC_CHIP)) open_tool(MODAL_ENGINE);
        } else if (maxed) {
            c.fill_chamfer(a, S(8), col_alpha(th::good, 0.10f), 0x5);
            c.stroke_chamfer(a, S(8), 1, col_alpha(th::good, 0.45f), 0x5);
            Font* f = F(FACE_BOLD, 15);
            float w = text_width(f, "MAXED OUT", S(1.5f)), x = a.cx() - (w + S(26)) * 0.5f;
            ui_icon(IC_CHECK, RectF(x, a.cy() - S(9), S(18), S(18)), th::good);
            draw_text_in(c, f, RectF(x + S(26), a.y, w + S(4), a.h), "MAXED OUT", th::good, ALIGN_LEFT, S(1.5f));
        } else if (ui_button(ui_id("home_max"), a, probing ? "Checking..." : "Max out", BTN_SECONDARY, !probing && !running, IC_MAX)) {
            app_max_out(MAX_ALL);
        }
        if (ui_button(ui_id("home_hub"), b, "Play Hub", BTN_SECONDARY, true, IC_STAR)) hub_open();
        Str what = probing ? Str("Checking your graphics card...") : max_summary(app.maxPlan);
        if (app.oq.active) {
            int n = app.oq.packs.active() ? app.oq.packs.ids.n : 0;
            what = app.oqNeedsSetup ? Str("Check your openQ4 installation") :
                   n ? Str::fmt("%d visual pack%s   /   Separate saves", n, n == 1 ? "" : "s") :
                   Str("Separate settings and saves");
        }
        line.y = a.b() + S(4);
        draw_text_in(c, sf, line, text_ellipsize(sf, what.c(), line.w).c(), th::textDim, ALIGN_CENTER);
    } else {
        draw_text_in(c, sf, line, "The launcher needs your copy of the game.", th::textDim, ALIGN_CENTER);
    }

    // campaign and status, on one plate
    ui_panel(strip, 12, rgba(11, 16, 15, 232), th::lineStrong);
    RectF camp(strip.x, strip.y, strip.w, S(84)), cells(strip.x, camp.b(), strip.w, strip.h - S(84));
    c.fill_rect(RectF(cells.x + S(1), cells.y, cells.w - S(2), 1), th::line);
    float cw = strip.w / 4;
    for (int i = 1; i < 4; i++) c.fill_rect(RectF(f_floor(strip.x + cw * i), cells.y + S(14), 1, cells.h - S(28)), th::line);
    RectF cell(cells.x, cells.y + 1, cw, cells.h - 1);
    bool update = !hub::h.newTag.empty();
    if (app.inst.ok)
        status_cell(cell, app.oqNeedsSetup ? IC_ERROR : IC_CHIP, "GAME ENGINE", app.oq.active ? Str("openQ4") : Str::fmt("%s  %s", app.inst.source.ieq("Manual") ? "Quake 4" : app.inst.source.c(), app.inst.version.c()),
                    app.oqNeedsSetup ? Str("Check installation") : update ? "Reborn " + hub::h.newTag + " is available" : Str(app.oq.active ? "Choose engine" : "Try openQ4"),
                    app.oqNeedsSetup ? th::warn : th::good, update && !app.oqNeedsSetup ? P_COUNT + 1 : P_COUNT, update || app.oqNeedsSetup);
    else
        status_cell(cell, IC_ERROR, "GAME", "Not found", "Choose your game folder", th::bad, P_SETTINGS);
    if (app.inst.ok && app.oq.active) {
        int api = app.oq.values[OQ_API];
        status_cell(cell.offset(cw, 0), IC_MONITOR, "RENDERER", api ? OQ_OPTIONS[OQ_API].choices[api] : "In game", "Change renderer", th::olive, P_COUNT);
        Str detail = oq_detail(app.oq) == OQ_INHERIT ? Str("Tune openQ4") : Str::fmt("Advanced   /   %s", oq_detail_name(app.oq));
        status_cell(cell.offset(2 * cw, 0), IC_GRAPHICS, "VISUALS", oq_look_name(app.oq), detail, th::olive, P_COUNT);
        status_cell(cell.offset(3 * cw, 0), IC_FOLDER, "GAME DATA", app.inst.source.ieq("Manual") ? Str("Your folder") : app.inst.source, app.inst.dir, th::olive, P_SETTINGS);
    } else {
        static const char* const MODE[] = { "Fullscreen", "Borderless", "Windowed" };
        Str ds = MODE[rt_clamp(d.mode, 0, 2)];
        if (d.mode == DM_FULLSCREEN) ds += d.hz ? Str::fmt("  /  %d Hz", d.hz) : Str("  /  Desktop Hz");
        status_cell(cell.offset(cw, 0), IC_MONITOR, "DISPLAY", Str::fmt("%d \xC3\x97 %d", d.w, d.h), ds, th::olive, P_DISPLAY);
        int cv = 0;
        for (int i = 0; i < app.profile.cfg.e.n; i++) if (app.profile.cfg.e[i].kind == CfgEntry::CVAR) cv++;
        Vec<KeyBind> b;
        app.profile.binds(b);
        const char* guard = !app.inst.ok ? "Inactive" : app.guardHook ? "Active everywhere" : "Launcher only";
        status_cell(cell.offset(2 * cw, 0), IC_SHIELD, "SETTINGS GUARD", guard, Str::fmt("%d settings, %d bindings", cv, b.n),
                    app.inst.ok ? th::good : th::textFaint, P_SETTINGS);
        int probs = 0, recs = 0;
        for (int i = 0; i < app.issues.n; i++) {
            if (app.issues[i].severity >= 2) probs++;
            else if (app.issues[i].severity == 1) recs++;
        }
        if (probs + recs)
            status_cell(cell.offset(3 * cw, 0), IC_OPTIMIZE, "OPTIMIZER", Str::fmt("%d to fix", probs + recs),
                        probs ? Str::fmt("%d problem%s, %d recommended", probs, probs == 1 ? "" : "s", recs) : Str::fmt("%d recommended", recs),
                        probs ? th::bad : th::warn, P_OPTIMIZE);
        else status_cell(cell.offset(3 * cw, 0), IC_CHECK, "OPTIMIZER", "All good", "Tuned for this PC", th::good, P_OPTIMIZE);
    }
    campaign_row(camp);
    draw_task_line(RectF(strip.x, strip.b() + S(1), strip.w, r.b() - strip.b() - S(1)));
}
