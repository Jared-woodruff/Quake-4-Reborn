// preview.cpp - see preview.h.
#include "app/tools.h"
#include "app/preview.h"
#include "app/hub.h"
#include "game/q4badge.h"
#include "gfx/scene.h"
#include "core/dds.h"
#include "resource.h"

static float S(float v) { return v * app.s; }
static Font* F(int face, float sz, int weight = 0) { return font_get(face, f_iround(sz * app.s), weight); }

namespace {

// ============================================================ scene pictures
// One picture is drawn at a time, on a thread of its own. A small draft comes
// first, so a slider moves the picture as it is dragged; the full one follows
// when the setting rests. The last few stay: going back to a row is instant.
struct Shot {
    SceneLook look;
    int w = 0, h = 0, zoom = 1;      // zoom 2: half the size, each pixel shown as four
    bool draft = false;
    Image img;
    float seen = 0;
};
struct Studio {
    Vec<Shot*> shots;
    Shot* busy = 0;                  // the thread's, while it runs
    HANDLE thread = 0;
    volatile LONG stop = 0, ok = 0;
    volatile LONG cost = 0;          // microseconds for each thousand pixels, from the last picture
};
Studio studio;
const int DRAFT = 3;                 // a draft has a third of the width and height

void enlarge(const Image& from, Image& to, bool smooth) {
    for (int y = 0; y < to.h; y++) {
        int fy = smooth ? rt_clamp((y * 2 + 1) * from.h * 128 / to.h - 128, 0, (from.h - 1) * 256) : y * from.h / to.h * 256;
        const u32 *a = from.row(fy >> 8), *b = from.row(rt_min((fy >> 8) + 1, from.h - 1));
        u32 ky = fy & 255, *out = to.row(y);
        for (int x = 0; x < to.w; x++) {
            if (!smooth) { out[x] = a[x * from.w / to.w]; continue; }
            int fx = rt_clamp((x * 2 + 1) * from.w * 128 / to.w - 128, 0, (from.w - 1) * 256), x0 = fx >> 8, x1 = rt_min(x0 + 1, from.w - 1);
            u32 kx = fx & 255, col = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8) {
                u32 top = ((a[x0] >> sh) & 255) * (256 - kx) + ((a[x1] >> sh) & 255) * kx;
                u32 low = ((b[x0] >> sh) & 255) * (256 - kx) + ((b[x1] >> sh) & 255) * kx;
                col |= ((top * (256 - ky) + low * ky) >> 16) << sh;
            }
            out[x] = col;
        }
    }
}
bool make_shot(Shot& s, volatile LONG* stop) {
    int part = s.zoom * (s.draft ? DRAFT : 1), w = rt_max(16, s.w / part), h = rt_max(9, s.h / part);
    DWORD t0 = GetTickCount();
    Image small;
    Image& to = part > 1 ? small : s.img;
    if (!scene_render(s.look, w, h, to, stop)) return false;
    if (!s.draft) studio.cost = (LONG)((GetTickCount() - t0) * 1000 / (DWORD)rt_max(1, w * h / 1000));
    if (part > 1) {
        s.img.alloc(s.w, s.h);
        enlarge(small, s.img, s.zoom == 1);
    }
    return true;
}
DWORD WINAPI shot_thread(LPVOID p) {
    studio.ok = make_shot(*(Shot*)p, &studio.stop) ? 1 : 0;
    return 0;
}
void keep_shot(Shot* s) {
    for (int i = studio.shots.n - 1; i >= 0; i--) {        // a full picture replaces its draft
        Shot* o = studio.shots[i];
        if (o->draft && o->w == s->w && o->h == s->h && o->zoom == s->zoom && o->look == s->look) { delete o; studio.shots.remove(i); }
    }
    s->seen = ui.time;
    studio.shots.push(s);
    for (;;) {
        int old = -1, pixels = 0;
        for (int i = 0; i < studio.shots.n; i++) {
            pixels += studio.shots[i]->w * studio.shots[i]->h;
            if (i < studio.shots.n - 2 && (old < 0 || studio.shots[i]->seen < studio.shots[old]->seen)) old = i;
        }
        if (old < 0 || (pixels < 5000000 && studio.shots.n <= 24)) return;     // 20 MB
        delete studio.shots[old];
        studio.shots.remove(old);
    }
}
void poll_shots() {
    if (!studio.thread) return;
    if (WaitForSingleObject(studio.thread, 0) != WAIT_OBJECT_0) { ui.request_frames(); return; }
    CloseHandle(studio.thread);
    studio.thread = 0;
    if (studio.ok) keep_shot(studio.busy);
    else delete studio.busy;
    studio.busy = 0;
    ui.request_frames();
}
Shot* find_shot(const SceneLook& look, int w, int h, int zoom) {
    Shot* found = 0;
    for (int i = 0; i < studio.shots.n; i++) {
        Shot* s = studio.shots[i];
        if (s->w == w && s->h == h && s->zoom == zoom && s->look == look && (!found || !s->draft)) found = s;
    }
    if (found) found->seen = ui.time;
    return found;
}
void start_shot(const SceneLook& look, int w, int h, int zoom, bool draft) {
    dxt_init();
    Shot* s = new Shot();
    s->look = look;
    s->w = w;
    s->h = h;
    s->zoom = zoom;
    s->draft = draft;
    if (app.headless) {              // screenshots wait for the picture
        make_shot(*s, 0);
        keep_shot(s);
        return;
    }
    DWORD tid;
    studio.stop = 0;
    studio.busy = s;
    studio.thread = CreateThread(0, 0, shot_thread, s, 0, &tid);
    if (!studio.thread) { delete s; studio.busy = 0; return; }
    SetThreadPriority(studio.thread, THREAD_PRIORITY_BELOW_NORMAL);
    ui.request_frames();
}
// Finds the pictures for one or two looks, and starts on what is missing.
// out[i] is null until there is something to show.
void pictures(const SceneLook* look, int n, int w, int h, int zoom, Shot** out) {
    static u32 item = 0;
    static float since = 0;
    u32 now = ui_id(app.intel ? app.intel->id : app.intelView.c(), app.page);
    if (item != now) { item = now; since = ui.time; }      // the pointer may only be passing by
    bool wait = !app.headless && ui.time - since < 0.06f;
    if (wait) ui.request_frames();
    bool slow = !app.headless && studio.cost / 1000.0f * w * h / 1000 > 40;       // milliseconds
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < n; i++) {
            out[i] = find_shot(look[i], w, h, zoom);
            bool draft = pass == 0 && slow;
            if (wait || studio.thread || (out[i] && (draft || !out[i]->draft))) continue;
            if (pass == 0 && !slow) continue;
            start_shot(look[i], w, h, zoom, draft);
            out[i] = find_shot(look[i], w, h, zoom);
        }
}
const Image* picture(const SceneLook& look, int w, int h) {
    Shot* s = 0;
    pictures(&look, 1, w, h, 1, &s);
    return s ? &s->img : 0;
}

// The picture on screen, and the one it replaces while they cross-fade.
struct Screen {
    Image now, last;
    SceneLook a, b;
    const Shot *shotA = 0, *shotB = 0;
    float fade = 1;
};
Screen screen;

// ============================================================ what the profile looks like
SceneLook look_from(const Profile& p) {
    SceneLook k;
    k.fov = rt_clamp(p.fvalue("g_fov"), 60.0f, 140.0f);
    k.samples = rt_max(1, p.ivalue("r_multiSamples"));
    k.alphaToCoverage = k.samples > 1 && p.ivalue("r_alphaToCoverage") != 0;
    k.aniso = rt_max(1, p.ivalue("image_anisotropy"));
    k.lodBias = p.fvalue("image_lodbias");
    k.compressed = p.ivalue("image_useCompression") != 0 || p.ivalue("image_usePrecompressedTextures") != 0;
    k.packedNormals = p.ivalue("image_useNormalCompression") != 0;
    if (p.ivalue("image_downSize")) k.texels = p.ivalue("image_downSizeLimit");
    if (p.ivalue("image_downSizeBump")) k.bumpTexels = p.ivalue("image_downSizeBumpLimit");
    if (p.ivalue("image_downSizeSpecular")) k.glossTexels = p.ivalue("image_downSizeSpecularLimit");
    k.shadows = p.ivalue("r_shadows") != 0;
    k.specular = p.ivalue("r_skipSpecular") == 0;
    k.bump = p.ivalue("r_skipBump") == 0;
    k.ambient = p.ivalue("r_skipNewAmbient") == 0;
    k.flatLight = p.fvalue("r_forceAmbient");
    k.brightness = p.fvalue("r_brightness") / 1.2f;     // Quake 4 starts at 1.2: its intended look
    k.gamma = p.fvalue("r_gamma");
    return k;
}
int shells(int seconds) { return seconds <= 0 ? 0 : seconds == 1 ? 3 : seconds == 2 ? 5 : seconds <= 5 ? 9 : 12; }

// Moves the camera, and adds what the setting is about, for one value of it.
// False for a setting the scene has nothing to say about.
bool stage(const char* id, const Profile& p, SceneLook& k) {
    auto is = [&](const char* a) { return str_eq(id, a); };
    bool on = p.fvalue(id) != 0;
    if (is("r_multiSamples")) { k.shot = SHOT_CABLES; k.fov = 42; }
    else if (is("r_alphaToCoverage")) { k.shot = SHOT_CABLES; k.fov = 42; k.samples = rt_max(k.samples, 4); k.alphaToCoverage = on; }
    else if (is("image_anisotropy") || is("image_lodbias")) { k.shot = SHOT_FLOOR; k.fov = 84; }
    else if (is("textures") || is("r_skipSpecular") || is("r_skipBump") || str_istarts(id, "image_")) { k.shot = SHOT_PANEL; k.fov = 84; }
    else if (str_istarts(id, "rm_")) { k.shot = SHOT_PANEL; k.fov = 84; k.compressed = k.packedNormals = false; k.aniso = 16; }
    else if (is("set_dpi")) { k.shot = SHOT_CABLES; k.samples = 8; }
    else if (is("set_badge")) k.brightness = 0.55f;
    else if (is("r_swapInterval")) k.tear = !on;
    else if (is("g_fov") || is("r_brightness") || is("r_gamma") || is("com_showFPS") || is("r_shadows") || is("r_skipNewAmbient") ||
             is("r_forceAmbient") || is("ui_showGun") || is("g_gunViewStyle") || is("g_showHud") || is("g_showHudPopups") ||
             is("g_showProjectilePct") || is("net_clientLagOMeter")) {}
    else if (is("g_projectileLights")) k.bolt = on ? 2 : 1;
    else if (is("g_muzzleFlash")) k.flash = on ? 2 : 1;
    else if (is("bse_scale")) k.sparks = p.fvalue(id);
    else if (is("bse_rateLimit")) { k.shot = SHOT_BARRIER; k.fov = 84; k.impacts = rt_clamp(f_iround(p.fvalue(id) * 10 / 3), 1, 10); k.decals = p.ivalue("g_decals") != 0; }
    else if (is("g_decals")) { k.shot = SHOT_BARRIER; k.fov = 84; k.decals = on; }
    else if (is("g_brassTime")) k.brass = shells(p.ivalue(id));
    else if (is("g_doubleVision")) k.doubleVision = on;
    else if (is("g_showPlayerShadow")) { k.player = on ? 2 : 1; k.fov = rt_min(k.fov, 96.0f); }
    else if (is("r_skipSky")) { k.shot = SHOT_DOOR; k.fov = 84; k.sky = true; k.blackSky = on; }
    else if (is("preset") || is("all")) {
        k.sparks = p.fvalue("bse_scale");
        k.brass = shells(p.ivalue("g_brassTime"));
        k.bolt = p.ivalue("g_projectileLights") ? 2 : 1;
    } else return false;
    return true;
}

// ============================================================ drawing helpers
struct View {
    RectF r;
    const char* id = "";
    const Setting* st = 0;
    Str caption;
    float X(float u) const { return r.x + r.w * u; }
    float Y(float v) const { return r.y + r.h * v; }
};

// Words over the picture's lower edge.
void caption(const View& v, const char* text) {
    if (!text || !*text) return;
    Canvas& c = app.canvas;
    float h = S(38);
    c.fill_grad_v(RectF(v.r.x, v.r.b() - h, v.r.w, h), rgba(6, 9, 8, 0), rgba(6, 9, 8, 225));
    Font* f = F(FACE_BODY, 13.5f);
    draw_text(c, f, v.r.x + S(12), v.r.b() - S(21), text_ellipsize(f, text, v.r.w - S(24)).c(), rgba(222, 228, 214, 235));
}
// Which side is which; the player's own is lit. Clicking the other one picks it.
bool tag(const View& v, const char* text, bool right, bool mine, bool canPick) {
    Canvas& c = app.canvas;
    Font* f = F(FACE_BOLD, 12);
    float w = text_width(f, text, S(1.1f)) + S(18), h = S(22);
    bool low = str_eq(v.id, "com_showFPS");       // the counter has the corner
    RectF r(right ? v.r.r() - w - S(8) : v.r.x + S(8), low ? v.r.b() - h - S(8) : v.r.y + S(8), w, h);
    int corners = right ? 0x2 | 0x8 : 0x5;
    u32 id = ui_id("preview_tag", right);
    bool hov, pick = ui_hit(id, r, &hov, canPick && !mine, 5);
    float t = ui.approach(id, 0, hov ? 1.0f : 0.0f, 16);
    c.fill_chamfer(r, S(5), mine ? col_alpha(th::accent, 0.94f) : col_lerp(rgba(9, 13, 12, 212), rgba(52, 68, 38, 245), t), corners);
    if (!mine) c.stroke_chamfer(r, S(5), 1, col_lerp(th::lineStrong, th::accentHi, t), corners);
    draw_text_in(c, f, r, text, mine ? rgba(12, 18, 8) : col_lerp(th::textDim, th::text, t), ALIGN_CENTER, S(1.1f));
    return pick;
}
void board(const RectF& r) {
    Canvas& c = app.canvas;
    c.fill_grad_v(r, rgba(9, 13, 12), rgba(17, 24, 22));
    c.push_clip(r);
    ui_grid(r, S(20), col_alpha(th::line, 0.55f));
    c.pop_clip();
}
void words(float x, float y, float w, const char* s, u32 col, int align = ALIGN_CENTER, float px = 13, int face = FACE_BODY) {
    draw_text_in(app.canvas, F(face, px), RectF(x, y - S(px * 0.75f), w, S(px * 1.5f)), s, col, align);
}
void arrow(float x0, float y0, float x1, float y1, float th, u32 col) {
    float dx = x1 - x0, dy = y1 - y0, l = f_sqrt(dx * dx + dy * dy);
    if (l < 1) return;
    dx /= l;
    dy /= l;
    float a = th * 3.2f;
    app.canvas.line(x0, y0, x1 - dx * a * 0.8f, y1 - dy * a * 0.8f, th, col);
    V2 p[] = { { x1, y1 }, { x1 - dx * a - dy * a * 0.62f, y1 - dy * a + dx * a * 0.62f }, { x1 - dx * a + dy * a * 0.62f, y1 - dy * a - dx * a * 0.62f } };
    app.canvas.fill_poly(p, 3, col);
}
bool animate() { return ui.motion && app.animations; }

// ---- things drawn over the bay
// An original rifle, held low on the right. raise lifts it towards the eye.
void weapon(const RectF& r, float raise) {
    Canvas& c = app.canvas;
    float k = r.h, mx = r.x + r.w * SCENE_MUZZLE_X, my = r.y + r.h * SCENE_MUZZLE_Y;
    // along runs from the muzzle to the stock, side across it; both in picture heights
    float bx = r.r() + k * 0.10f, by = r.b() + k * (0.20f - raise * 0.20f), dx = bx - mx, dy = by - my, l = f_sqrt(dx * dx + dy * dy);
    dx /= l;
    dy /= l;
    auto at = [&](float along, float side) {
        float grow = 0.34f + 1.05f * along;            // perspective: nearer is bigger
        return V2{ mx + dx * l * along - dy * side * k * grow, my + dy * l * along + dx * side * k * grow };
    };
    auto slab = [&](float a0, float a1, float s0, float s1, u32 col) {
        V2 p[] = { at(a0, s0), at(a1, s0), at(a1, s1), at(a0, s1) };
        c.fill_poly(p, 4, col);
    };
    slab(0.02f, 1.1f, -0.095f, 0.13f, rgba(8, 10, 10, 150));     // its shadow on the picture
    slab(0.00f, 0.42f, -0.040f, 0.045f, rgba(33, 37, 36));       // barrel
    slab(0.00f, 0.42f, -0.040f, -0.012f, rgba(84, 92, 87));
    slab(0.00f, 0.045f, -0.058f, 0.060f, rgba(58, 64, 61));      // muzzle ring
    slab(0.00f, 0.045f, -0.058f, -0.026f, rgba(132, 141, 130));
    slab(0.12f, 0.40f, 0.030f, 0.085f, rgba(24, 27, 27));        // lower rail
    slab(0.30f, 1.10f, -0.105f, 0.140f, rgba(40, 46, 43));       // receiver
    slab(0.30f, 1.10f, -0.105f, -0.045f, rgba(96, 105, 97));
    slab(0.33f, 1.10f, -0.045f, -0.036f, rgba(17, 20, 19));
    slab(0.36f, 0.62f, 0.000f, 0.060f, rgba(20, 24, 23));        // magazine window
    for (int i = 0; i < 4; i++) slab(0.38f + i * 0.058f, 0.41f + i * 0.058f, 0.010f, 0.050f, col_alpha(th::accent, 0.95f));
    slab(0.42f, 0.74f, -0.150f, -0.105f, rgba(29, 33, 32));      // sight
    slab(0.42f, 0.74f, -0.150f, -0.132f, rgba(110, 119, 110));
    slab(0.66f, 0.96f, 0.012f, 0.026f, rgba(18, 21, 20));
    slab(0.66f, 0.96f, 0.046f, 0.060f, rgba(18, 21, 20));
}
void hud(const RectF& r, bool popup) {
    Canvas& c = app.canvas;
    u32 ink = rgba(198, 232, 150, 235), dim = rgba(198, 232, 150, 120);
    float h = r.h * 0.125f, y = r.b() - h - r.h * 0.08f;
    auto cell = [&](float x, float w, const char* n, float fill, bool right) {
        c.fill_chamfer(RectF(x, y, w, h), h * 0.3f, rgba(8, 13, 10, 165), right ? 0x2 | 0x8 : 0x5);
        c.fill_rect(RectF(x + h * 0.35f, y + h * 0.80f, (w - h * 0.7f) * fill, rt_max(1.0f, h * 0.09f)), ink);
        draw_text_in(c, F(FACE_DISPLAY, h * 0.55f / app.s, FW_BOLD), RectF(x, y, w, h * 0.84f), n, ink, ALIGN_CENTER, 0);
    };
    cell(r.x + r.w * 0.035f, r.w * 0.15f, "100", 1.0f, false);
    cell(r.x + r.w * 0.20f, r.w * 0.13f, "50", 0.5f, false);
    cell(r.r() - r.w * 0.185f, r.w * 0.15f, "40", 0.8f, true);
    if (popup) {
        RectF b(r.x + r.w * 0.545f, r.y + r.h * 0.21f, r.w * 0.41f, r.h * 0.19f);
        c.fill_chamfer(b, S(6), rgba(8, 13, 10, 190), 0x5);
        c.stroke_chamfer(b, S(6), 1, dim, 0x5);
        draw_text_in(c, F(FACE_BOLD, 11), RectF(b.x, b.y + b.h * 0.06f, b.w, b.h * 0.45f), "NEW OBJECTIVE", ink, ALIGN_CENTER, S(1.4f));
        draw_text_in(c, F(FACE_BODY, 11.5f), RectF(b.x, b.y + b.h * 0.47f, b.w, b.h * 0.45f), "Open the freight door", rgba(225, 235, 210, 230), ALIGN_CENTER);
    }
}
void crosshair(const Profile& p, float x, float y, float size) {
    if (draw_player_crosshair(p, x, y, size)) return;
    Canvas& c = app.canvas;       // no game files here: a plain one, in the player's colour
    Vec<Str> t;
    q4_tokenize(p.value("g_crosshairColor").c(), t);
    u32 col = rgba(255, 255, 255);
    if (t.n >= 3) {
        int v[3];
        for (int i = 0; i < 3; i++) v[i] = rt_clamp(f_iround(t[i].to_float() * 255), 0, 255);
        col = rgba(v[0], v[1], v[2]);
    }
    float a = size * 0.18f, b = size * 0.46f, w = rt_max(1.0f, size * 0.055f);
    for (int k = 0; k < 2; k++) {      // a dark edge first
        u32 q = k ? col : rgba(0, 0, 0, 130);
        float e = k ? 0 : rt_max(1.0f, w * 0.5f);
        c.fill_rect(RectF(x - b - e, y - w / 2 - e, b - a + 2 * e, w + 2 * e), q);
        c.fill_rect(RectF(x + a - e, y - w / 2 - e, b - a + 2 * e, w + 2 * e), q);
        c.fill_rect(RectF(x - w / 2 - e, y - b - e, w + 2 * e, b - a + 2 * e), q);
        c.fill_rect(RectF(x - w / 2 - e, y + a - e, w + 2 * e, b - a + 2 * e), q);
        c.fill_circle(x, y, w * 0.7f + e, q);
    }
}
void fps_counter(const RectF& r) {
    draw_text_in(app.canvas, F(FACE_MONO, r.h * 0.085f / app.s), RectF(r.x, r.y + r.h * 0.035f, r.w - r.h * 0.05f, r.h * 0.1f), "60fps", rgba(255, 255, 255), ALIGN_RIGHT);
}
// The game's own things over one side of the picture.
void overlay(const View& v, const Profile& p) {
    const char* id = v.id;
    auto is = [&](const char* a) { return str_eq(id, a); };
    bool on = p.fvalue(id) != 0;
    if (is("g_muzzleFlash") || is("g_doubleVision") || is("g_projectileLights")) weapon(v.r, 0);
    if (is("ui_showGun") && on) weapon(v.r, 0);
    if (is("g_gunViewStyle")) weapon(v.r, p.ivalue(id) ? 1.0f : 0.0f);
    if (is("com_showFPS") && on) fps_counter(v.r);
    if (is("g_showHud")) { weapon(v.r, 0); crosshair(p, v.r.cx(), v.r.cy(), v.r.h * 0.10f); if (on) hud(v.r, false); }
    if (is("g_showHudPopups")) { weapon(v.r, 0); hud(v.r, on); }
    if (is("g_showProjectilePct") && on)
        draw_text_in(app.canvas, F(FACE_BOLD, 15), RectF(v.r.x, v.Y(0.24f), v.r.w * 0.96f, S(20)), "Accuracy 43%", rgba(255, 255, 255), ALIGN_RIGHT);
    if (is("net_clientLagOMeter") && on) {
        RectF b(v.X(0.72f), v.Y(0.55f), v.r.w * 0.24f, v.r.h * 0.22f);
        app.canvas.fill_rect(b, rgba(0, 0, 0, 150));
        for (int i = 0; i < 24; i++) {
            float q = 0.22f + 0.14f * f_sin(i * 1.7f) + (i % 11 == 7 ? 0.45f : 0);
            app.canvas.fill_rect(RectF(b.x + b.w * i / 24, b.b() - b.h * q, b.w / 24 - 1, b.h * q), i % 11 == 7 ? th::warn : th::accent);
        }
    }
    if (is("all_game")) {
        if (p.ivalue("ui_showGun")) weapon(v.r, p.ivalue("g_gunViewStyle") ? 1.0f : 0.0f);
        crosshair(p, v.r.cx(), v.r.cy(), v.r.h * p.fvalue("g_crosshairSize") / 480 * 1.6f);
        if (p.ivalue("g_showHud")) hud(v.r, p.ivalue("g_showHudPopups") != 0);
    }
    if ((is("all") || is("all_screen")) && p.ivalue("com_showFPS")) fps_counter(v.r);
}

// ============================================================ before and after
struct Side {
    Str label;
    Profile p;
    bool mine = false;
    int texels = 0;          // the remaster: its texture size in place of the profile's
    float sharpness = 1;     // Windows' scaling: the picture's own pixels per screen pixel
};
// The two values worth comparing: a toggle's off and on, else the player's
// against the recommendation, or against the game's default once that is met.
int sides(const Setting& st, Side& a, Side& b) {
    a.p = app.profile;
    if (st.kind == SK_TOGGLE) {
        bool on = q4_toggle_on(st, app.profile);
        b.p = app.profile;
        q4_toggle_set(st, a.p, false);
        q4_toggle_set(st, b.p, true);
        a.label = "OFF";
        b.label = "ON";
        a.mine = !on;
        b.mine = on;
        return 2;
    }
    auto name = [&](const char* who, const Str& value) { return Str(who) + "  " + value.upper(); };
    if (st.kind == SK_BUNDLE) {
        int m = q4_bundle_match(app.profile, st.bundle), rec = -1, other;
        for (int i = 0; st.bundle[i].label; i++) if (st.rec && str_ieq(st.bundle[i].label, st.rec)) rec = i;
        other = m == rec ? 0 : rec;
        a.label = name("YOURS", m >= 0 ? Str(st.bundle[m].label) : Str("Custom"));
        a.mine = true;
        if (other < 0 || other == m) return 1;
        b.p = app.profile;
        q4_bundle_apply(b.p, st.bundle[other]);
        b.label = name(other == rec ? "BEST" : "AGAINST", Str(st.bundle[other].label));
        if (other != rec) { rt_swap(a.label, b.label); rt_swap(a.p, b.p); a.mine = false; b.mine = true; }
        return 2;
    }
    Str mine = app.profile.value(st.id);
    a.label = name("YOURS", setting_value_label(st, mine.c()));
    a.mine = true;
    bool hasRec = st.rec && *st.rec;
    bool met = !hasRec || q4_value_eq(mine.c(), st.rec) || ((st.flags & SF_ATLEAST) && mine.to_float() >= Str(st.rec).to_float());
    const char* other = met ? st.def : st.rec;
    if (!other || !*other || q4_value_eq(mine.c(), other)) return 1;
    b.p = app.profile;
    b.p.set(st.id, other);
    b.label = name(met ? "DEFAULT" : "BEST", setting_value_label(st, other));
    if (met) { rt_swap(a.label, b.label); rt_swap(a.p, b.p); a.mine = false; b.mine = true; }   // before on the left, after on the right
    return 2;
}

Str scene_caption(const char* id, const Profile& p) {
    auto is = [&](const char* a) { return str_eq(id, a); };
    if (is("r_multiSamples")) return "Magnified. Look at the cables.";
    if (is("r_alphaToCoverage")) return "Magnified. Look at the wire mesh.";
    if (is("image_anisotropy") || is("image_lodbias")) return "Follow the deck plates into the distance.";
    if (is("r_swapInterval")) return "Off, two frames can share the screen.";
    if (is("g_fov")) {
        // what a wider screen adds at its sides
        float half = p.fvalue("g_fov") * PI_F / 360, aspect = (float)app.sys.desktop.w / rt_max(1, app.sys.desktop.h);
        float wide = f_atan2(f_sin(half) / f_cos(half) * 0.75f * aspect, 1) * 360 / PI_F;
        return Str::fmt("%d\xC2\xB0 across on your %d \xC3\x97 %d screen", f_iround(wide), app.sys.desktop.w, app.sys.desktop.h);
    }
    if (is("bse_rateLimit")) return "One shotgun blast, and the hits you see.";
    if (is("g_brassTime")) return "What a burst leaves on the floor.";
    if (is("g_showPlayerShadow")) return "A lamp stands behind you.";
    if (is("r_skipSky")) return "The view out of the open door.";
    if (is("rm_what") || is("rm_detail") || is("rm_style")) return "The idea, on a texture of our own. Preview shows yours.";
    if (is("set_dpi")) return "What Windows does to a game it scales.";
    if (is("set_badge")) return "On the main menu. Loading screens get it too.";
    if (is("preset")) return "Textures, filtering and effects together.";
    if (is("all") || is("all_screen")) return "Drawn with your settings.";
    return "";
}

// The strip Reborn adds to the game's main menu.
void draw_badge(const View& v) {
    Canvas& c = app.canvas;
    BadgeInfo b;
    badge_info_for(app.profile, app.borderless, app.packs, Q4R_VERSION_STR, b);
    float k = v.r.h / 480, x = v.r.x + 26 * k, y = v.r.b() - S(62), e = S(26);
    if (!app.badge) { words(v.r.x, v.r.cy(), v.r.w, "Not shown", th::textDim, ALIGN_CENTER, 15); return; }
    draw_emblem(c, x, y, e);
    draw_text(c, F(FACE_BOLD, 14.5f), x + e + S(8), y - S(1), "QUAKE 4 REBORN  " Q4R_VERSION_STR, rgba(255, 255, 255, 225), S(1.2f));
    Font* f = F(FACE_BOLD, 12);
    draw_text(c, f, x + e + S(8), y + S(14), text_ellipsize(f, badge_utf8(badge_status_text(b, 0)).c(), v.r.r() - x - e - S(18)).c(), th::accent);
}

// Lays the two pictures side by side with a divider that follows the pointer.
void draw_scene(const View& v, const Side* a, const Side* b) {
    Canvas& c = app.canvas;
    int x = f_iround(v.r.x), y = f_iround(v.r.y), w = f_iround(v.r.r()) - x, h = f_iround(v.r.b()) - y;
    int zoom = str_eq(v.id, "r_multiSamples") || str_eq(v.id, "r_alphaToCoverage") ? rt_max(2, f_iround(1.5f * app.s)) : 1;
    const char* on = str_eq(v.id, "all_screen") || str_eq(v.id, "all_game") ? "g_fov" : v.id;
    SceneLook look[2];
    Shot* shot[2] = { 0, 0 };
    for (int i = 0; i < (b ? 2 : 1); i++) {
        const Side& s = i ? *b : *a;
        look[i] = look_from(s.p);
        stage(on, s.p, look[i]);
        if (s.texels) look[i].texels = look[i].bumpTexels = look[i].glossTexels = s.texels;
        look[i].sharpness = s.sharpness;
    }
    if (!b) look[1] = look[0];
    pictures(look, b ? 2 : 1, w, h, zoom, shot);
    if (!b) shot[1] = shot[0];
    bool ready = shot[0] && shot[1];
    if (ready && (shot[0] != screen.shotA || shot[1] != screen.shotB || screen.now.w != w || screen.now.h != h)) {
        // a sharper copy of the same picture just takes its place
        bool same = screen.a == look[0] && screen.b == look[1] && screen.now.w == w && screen.now.h == h;
        if (!same) {
            screen.last = mv(screen.now);
            screen.now.alloc(w, h);
            screen.fade = screen.last.w == w && screen.last.h == h && animate() && !ui.active ? 0.0f : 1.0f;
        }
        screen.a = look[0];
        screen.b = look[1];
        screen.shotA = shot[0];
        screen.shotB = shot[1];
    }
    bool over = b && ui.hover(v.r);
    float split = ui.approach(ui_id("preview_split"), 0, over ? f_clamp01((ui.in.mx - v.r.x) / v.r.w) : 0.5f, 18);
    int cut = b ? rt_clamp(f_iround(split * w), 0, w) : w;
    if (ready)
        for (int j = 0; j < h; j++) {
            u32* to = screen.now.row(j);
            memcpy(to, shot[0]->img.row(j), cut * 4);
            memcpy(to + cut, shot[1]->img.row(j) + cut, (w - cut) * 4);
        }
    if (screen.fade < 1) {
        screen.fade = rt_min(1.0f, screen.fade + ui.dt / 0.14f);
        ui.request_frames();
    }
    if (screen.now.w != w || screen.now.h != h) {
        board(v.r);
        ui_spinner(v.r.cx(), v.r.cy(), S(13), th::accent);
    } else if (screen.fade < 1 && screen.last.w == w && screen.last.h == h) {
        c.blit(screen.last, x, y);
        c.blit(screen.now, x, y, f_iround(screen.fade * 256));
    } else c.blit(screen.now, x, y);

    if (!b) { overlay(v, a->p); return; }
    RectF left(v.r.x, v.r.y, (float)cut, v.r.h), right(v.r.x + cut, v.r.y, v.r.w - cut, v.r.h);
    c.push_clip(left);
    overlay(v, a->p);
    c.pop_clip();
    c.push_clip(right);
    overlay(v, b->p);
    c.pop_clip();
    float lx = v.r.x + cut;
    c.glow_rect(RectF(lx - 1, v.r.y, 2, v.r.h), S(7), col_alpha(th::accent, over ? 0.55f : 0.32f));
    c.fill_rect(RectF(lx - S(0.75f), v.r.y, S(1.5f), v.r.h), th::accentHi);
    float ky = v.r.y + v.r.h * 0.5f, k = S(over ? 11.0f : 9.0f);
    c.fill_circle(lx, ky, k, rgba(12, 18, 10, 235));
    c.stroke_circle(lx, ky, k, S(1.5f), th::accentHi);
    for (int d = -1; d <= 1; d += 2) {
        V2 p[] = { { lx + d * k * 0.62f, ky }, { lx + d * k * 0.22f, ky - k * 0.36f }, { lx + d * k * 0.22f, ky + k * 0.36f } };
        c.fill_poly(p, 3, th::accentHi);
    }
    bool toA = tag(v, a->label.c(), false, a->mine, v.st != 0), toB = tag(v, b->label.c(), true, b->mine, v.st != 0);
    if (toA || toB) {
        app.profile = toA ? a->p : b->p;
        app_mark_dirty(v.st->label);
    }
}

// ============================================================ diagrams: screen
void screen_rect(const View& v, float dw, float dh, RectF& m) {
    Canvas& c = app.canvas;
    float h = v.r.h * 0.70f, w = h * dw / dh, maxw = v.r.w * 0.78f;
    if (w > maxw) { h *= maxw / w; w = maxw; }
    m = RectF(f_floor(v.r.cx() - w / 2), f_floor(v.r.y + v.r.h * 0.07f + (v.r.h * 0.70f - h) / 2), f_floor(w), f_floor(h));
    V2 foot[] = { { m.cx() - S(16), m.b() }, { m.cx() + S(16), m.b() }, { m.cx() + S(22), m.b() + S(17) }, { m.cx() - S(22), m.b() + S(17) } };
    c.fill_poly(foot, 4, rgba(38, 44, 42));
    c.fill_chamfer(RectF(m.cx() - S(38), m.b() + S(15), S(76), S(5)), S(2), rgba(70, 78, 73), 0x3);
    c.fill_chamfer(m.inset(-S(5)), S(5), rgba(28, 33, 31), 15);
    c.stroke_chamfer(m.inset(-S(5)), S(5), 1, th::lineStrong, 15);
    c.fill_rect(m, rgba(3, 4, 4));
}
void draw_monitor(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    DisplaySel d;
    q4_display_get(app.profile, app.borderless, d);
    float dw = (float)rt_max(1, app.sys.desktop.w), dh = (float)rt_max(1, app.sys.desktop.h);
    RectF m, g;
    screen_rect(v, dw, dh, m);
    g = m;
    if (d.mode == DM_WINDOWED) {
        c.fill_grad_v(m, rgba(28, 52, 62), rgba(16, 28, 34));
        c.fill_rect(RectF(m.x, m.b() - S(6), m.w, S(6)), rgba(9, 13, 15));
        for (int i = 0; i < 4; i++) c.fill_rect(RectF(m.x + S(4 + i * 6.0f), m.b() - S(4), S(3), S(2)), i == 1 ? th::accent : rgba(130, 150, 158));
        float w = m.w * rt_min(1.0f, d.w / dw), h = m.h * rt_min(1.0f, d.h / dh);
        g = RectF(m.cx() - w / 2, m.cy() - h / 2, w, h);
        float bar = rt_min(S(7), h * 0.12f);
        c.shadow_rect(g, 0, S(8), rgba(0, 0, 0, 170));
        c.fill_rect(RectF(g.x, g.y, g.w, bar), rgba(214, 220, 214));
        c.fill_rect(RectF(g.r() - bar, g.y, bar, bar), th::bad);
        g.cut_top(bar);
    } else if (d.mode == DM_FULLSCREEN) {      // other shapes leave bars at the sides, or above and below
        float a = (float)d.w / rt_max(1, d.h);
        if (a < dw / dh) { float w = m.h * a; g = RectF(m.cx() - w / 2, m.y, w, m.h); }
        else { float h = m.w / a; g = RectF(m.x, m.cy() - h / 2, m.w, h); }
    }
    int x = f_iround(g.x), y = f_iround(g.y), w = rt_max(16, f_iround(g.w)), h = rt_max(9, f_iround(g.h));
    SceneLook k = look_from(app.profile);
    k.sharpness = d.mode == DM_WINDOWED ? 1 : rt_clamp(rt_min(d.w / dw, d.h / dh), 0.25f, 1.0f);
    if (const Image* im = picture(k, w, h)) c.blit(*im, x, y);
    else ui_spinner(g.cx(), g.cy(), S(10), th::accent);
    if (d.mode == DM_BORDERLESS) v.caption = "Covers the desktop. Alt+Tab is instant.";
    else if (d.mode == DM_WINDOWED) v.caption = Str::fmt("%d \xC3\x97 %d in a window.", d.w, d.h);
    else if (d.w == app.sys.desktop.w && d.h == app.sys.desktop.h) v.caption = "Native: every pixel of your screen.";
    else v.caption = Str::fmt("%d%% of your screen's pixels, stretched.", rt_max(1, f_iround(100.0f * d.w * d.h / (dw * dh))));
}
// How the game's 60 frames a second land on the display's refreshes.
void draw_refresh(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    DisplaySel d;
    q4_display_get(app.profile, app.borderless, d);
    int hz = d.mode == DM_FULLSCREEN && d.hz ? d.hz : app.sys.desktop.hz;
    if (hz <= 1) hz = 60;
    float x0 = v.X(0.06f), w = v.r.w * 0.88f, span = 0.2f;        // 200 ms from left to right
    Font* f = F(FACE_BOLD, 12);
    draw_text(c, f, x0, v.Y(0.13f), "QUAKE 4", th::textDim, S(1.2f));
    draw_text_in(c, F(FACE_MONO, 12.5f), RectF(x0, v.Y(0.13f) - S(3), w, S(20)), "60 frames a second", th::textDim, ALIGN_RIGHT);
    float y = v.Y(0.25f), h = v.r.h * 0.15f;
    for (int i = 0; i < 12; i++)
        c.fill_rect(RectF(x0 + w * i / 12 + 1, y, w / 12 - 2, h), i & 1 ? rgba(88, 100, 92) : rgba(118, 132, 121));
    draw_text(c, f, x0, v.Y(0.49f), "YOUR SCREEN", th::accentHi, S(1.2f));
    draw_text_in(c, F(FACE_MONO, 12.5f), RectF(x0, v.Y(0.49f) - S(3), w, S(20)), Str::fmt("%d Hz", hz).c(), th::accentHi, ALIGN_RIGHT);
    y = v.Y(0.61f);
    // refresh n shows the newest finished frame; each block is one frame's time on screen
    int n = rt_min(400, f_iround(span * hz)), per = -1, start = 0;
    bool even = true;
    auto frame = [&](int i) { return (int)((i * 60 + hz / 1000) / hz); };
    for (int i = 1; i <= n; i++) {
        if (i < n && frame(i) == frame(start)) continue;
        int len = i - start;
        if (i < n) { if (per < 0) per = len; else if (len != per) even = false; }
        bool odd = frame(start) & 1, off = per > 0 && len != per && i < n;
        RectF b(x0 + w * start / n + 1, y, w * len / n - 2, h);
        c.fill_rect(b, off ? th::warn : odd ? col_mul(th::accent, 0.62f) : th::accent);
        for (int j = 1; j < len; j++) c.fill_rect(RectF(x0 + w * (start + j) / n, y, 1, h), rgba(0, 0, 0, 90));
        start = i;
    }
    if (hz < 60) v.caption = Str::fmt("%d Hz can't show every frame.", hz);
    else if (even) v.caption = "Every frame stays up equally long.";
    else v.caption = "Amber frames stay up a different time.";
}

// ============================================================ diagrams: sound
float loudness(int i) { return 0.24f + 0.76f * f_abs(f_sin(i * 0.61f + 0.4f) * f_cos(i * 0.23f + 1.1f)); }
void draw_volume(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    float vol = v.st ? app.profile.fvalue(v.st->id) : 1, top = v.st ? v.st->maxv : 1;
    const int N = 44;
    float x0 = v.X(0.07f), w = v.r.w * 0.86f, mid = v.Y(0.47f), amp = v.r.h * 0.33f;
    c.fill_rect(RectF(x0, mid, w, 1), th::line);
    for (int i = 0; i < N; i++) {
        float e = loudness(i);
        if (animate()) e *= 0.86f + 0.14f * f_sin(ui.time * 5 + i * 1.3f);
        float full = amp * e * (top > 1 ? 0.62f : 1.0f), h = rt_max(S(1), full * vol), bx = x0 + w * i / N, bw = w / N - S(2.5f);
        c.fill_rect(RectF(bx, mid - full, bw, full * 2), rgba(255, 255, 255, 14));
        h = rt_min(h, amp);
        c.fill_grad_v(RectF(bx, mid - h, bw, h * 2), vol > 1.001f ? th::warn : th::accentHi, vol > 1.001f ? col_mul(th::warn, 0.7f) : th::accentLo);
    }
    Str t = Str::fmt("%d%%", f_iround(vol * 100));
    Font* big = F(FACE_DISPLAY, 22, FW_BOLD);
    float tw = text_width(big, t.c(), S(1)) + S(26);
    RectF plate(v.r.cx() - tw / 2, mid - S(18), tw, S(36));
    c.fill_chamfer(plate, S(7), rgba(9, 13, 12, 236), 0x5);
    c.stroke_chamfer(plate, S(7), 1, vol > 1.001f ? th::warn : th::accentLo, 0x5);
    draw_text_in(c, big, plate, t.c(), th::text, ALIGN_CENTER, S(1));
    if (vol > 1.001f) v.caption = "Above 100% loud sounds can distort.";
    else if (vol <= 0.001f) v.caption = "Silent.";
}
void head(float x, float y, float s, float a, u32 col) {
    Canvas& c = app.canvas;
    float dx = f_sin(a), dy = -f_cos(a);
    V2 nose[] = { { x + dx * s * 1.45f, y + dy * s * 1.45f }, { x - dy * s * 0.55f + dx * s * 0.7f, y + dx * s * 0.55f + dy * s * 0.7f },
                  { x + dy * s * 0.55f + dx * s * 0.7f, y - dx * s * 0.55f + dy * s * 0.7f } };
    c.fill_poly(nose, 3, col);
    c.fill_circle(x, y, s, col);
    c.fill_circle(x - dy * s, y + dx * s, s * 0.32f, col);
    c.fill_circle(x + dy * s, y - dx * s, s * 0.32f, col);
}
void waves(float x, float y, float ang, float reach, int n, u32 col, float power) {
    for (int i = 0; i < n; i++) {
        float t = (i + 1.0f) / n, move = animate() ? f_fmod(ui.time * 0.7f, 1.0f) / n : 0;
        float q = t + move - 1.0f / n;
        if (q <= 0) continue;
        app.canvas.arc(x, y, reach * q, S(1.6f), ang - 0.42f, ang + 0.42f, col_alpha(col, power * (1 - q * 0.75f)));
    }
}
void speaker(float x, float y, float tx, float ty, float s, bool on, const char* label = 0) {
    Canvas& c = app.canvas;
    float dx = tx - x, dy = ty - y, l = f_sqrt(dx * dx + dy * dy);
    dx /= l;
    dy /= l;
    u32 col = on ? th::accent : rgba(74, 82, 78);
    V2 p[] = { { x - dx * s - dy * s * 0.55f, y - dy * s + dx * s * 0.55f }, { x - dx * s + dy * s * 0.55f, y - dy * s - dx * s * 0.55f },
               { x + dy * s * 1.05f, y - dx * s * 1.05f }, { x - dy * s * 1.05f, y + dx * s * 1.05f } };
    c.fill_poly(p, 4, col);
    if (on) waves(x, y, f_atan2(dy, dx), l * 0.62f, 3, th::accentHi, 0.75f);
    if (label) words(x - dx * s * 2.6f - S(20), y - dy * s * 2.6f, S(40), label, on ? th::text : th::textFaint, ALIGN_CENTER, 12, FACE_BOLD);
}
void draw_speakers(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    bool surround = app.profile.ivalue("s_numberOfSpeakers") >= 6, swap = app.profile.ivalue("s_reverse") != 0;
    float x = v.r.cx(), y = v.Y(0.53f), rad = v.r.h * 0.34f;
    c.stroke_circle(x, y, rad, 1, th::line);
    static const float ANG[5] = { -30, 30, 0, -112, 112 };
    static const char* const NAME[5] = { "L", "R", "C", "LS", "RS" };
    for (int i = 0; i < 5; i++) {
        float a = ANG[i] * PI_F / 180;
        bool on = surround || i < 2;
        speaker(x + f_sin(a) * rad * 1.12f, y - f_cos(a) * rad * 1.12f, x, y, S(8), on, NAME[swap && i < 2 ? 1 - i : i]);
    }
    float sub = surround ? 1.0f : 0.0f;
    RectF box(v.X(0.80f), v.Y(0.18f), S(24), S(24));
    c.fill_chamfer(box, S(4), sub > 0 ? col_alpha(th::accent, 0.9f) : rgba(74, 82, 78), 0x5);
    c.fill_circle(box.cx(), box.cy(), S(8), rgba(13, 18, 14));
    c.fill_circle(box.cx(), box.cy(), S(3), sub > 0 ? th::accentHi : rgba(74, 82, 78));
    words(box.x - S(20), box.b() + S(9), S(64), "SUB", sub > 0 ? th::text : th::textFaint, ALIGN_CENTER, 12, FACE_BOLD);
    head(x, y, S(9), 0, rgba(214, 220, 206));
    if (swap) v.caption = "Left and right are swapped.";
    else v.caption = surround ? "Sounds come from behind you too." : "Two channels, or headphones.";
}
// A sound source, a wall and the player, from above.
void draw_room(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    const char* id = v.id;
    const Profile& p = app.profile;
    bool on = p.fvalue(id) != 0, al = str_eq(id, "s_useOpenAL"), echo = str_eq(id, "s_useEAXReverb");
    RectF room(v.X(0.08f), v.Y(0.10f), v.r.w * 0.84f, v.r.h * 0.68f);
    c.stroke_rect(room, S(2), rgba(118, 132, 121));
    float hx = room.x + room.w * 0.24f, hy = room.cy(), sx = room.x + room.w * 0.80f, sy = room.y + room.h * (al || echo ? 0.34f : 0.5f);
    c.fill_circle(sx, sy, S(5), th::warn);
    c.stroke_circle(sx, sy, S(9), S(1.2f), col_alpha(th::warn, 0.6f));
    float ang = f_atan2(hy - sy, hx - sx), dist = f_sqrt((hx - sx) * (hx - sx) + (hy - sy) * (hy - sy));
    if (al) {
        waves(sx, sy, ang, dist * 0.92f, on ? 6 : 3, on ? th::accentHi : th::textFaint, on ? 0.95f : 0.45f);
        head(hx, hy, S(10), PI_F * 0.5f, rgba(214, 220, 206));
        if (on) arrow(hx + S(18), hy - S(3), hx + S(54), hy - S(12), S(2), th::accentHi);
        v.caption = on ? "Sounds have a place around you." : "Sounds are only left, right or between.";
    } else if (echo) {
        waves(sx, sy, ang, dist * 0.92f, 5, th::accentHi, 0.9f);
        if (on) {
            c.line(sx, sy, room.x + room.w * 0.52f, room.y, S(1.4f), col_alpha(th::info, 0.75f));
            c.line(room.x + room.w * 0.52f, room.y, hx, hy, S(1.4f), col_alpha(th::info, 0.45f));
            c.line(sx, sy, room.x + room.w * 0.46f, room.b(), S(1.4f), col_alpha(th::info, 0.75f));
            c.line(room.x + room.w * 0.46f, room.b(), hx, hy, S(1.4f), col_alpha(th::info, 0.45f));
        }
        head(hx, hy, S(10), PI_F * 0.5f, rgba(214, 220, 206));
        v.caption = on ? "Walls send echoes back." : "Only the direct sound, in every room.";
    } else {      // occlusion
        float wx = room.x + room.w * 0.54f;
        c.fill_rect(RectF(wx - S(5), room.y, S(10), room.h * 0.86f), rgba(118, 132, 121));
        ui_stripes(RectF(wx - S(4), room.y + S(4), S(8), room.h * 0.86f - S(8)), rgba(30, 36, 33, 160));
        c.push_clip(RectF(wx + S(6), room.y, room.w, room.h));
        waves(sx, sy, ang, dist * 1.05f, 6, th::accentHi, 0.95f);
        c.pop_clip();
        c.push_clip(RectF(room.x, room.y, wx - S(6) - room.x, room.h));
        waves(sx, sy, ang, dist * 1.05f, 6, on ? th::textFaint : th::accentHi, on ? 0.85f : 1.6f);
        c.pop_clip();
        head(hx, hy, S(10), PI_F * 0.5f, rgba(214, 220, 206));
        v.caption = on ? "The wall muffles what is behind it." : "Sounds pass through walls unchanged.";
    }
}
void draw_channels(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    int n = app.profile.ivalue("s_maxChannelsMixed");
    float cell = v.r.w * 0.86f / 16, x0 = v.X(0.07f), y0 = v.Y(0.40f) - cell * 2;
    for (int i = 0; i < 64; i++) {
        RectF b(x0 + (i % 16) * cell + S(2), y0 + (i / 16) * cell + S(2), cell - S(4), cell - S(4));
        float beat = animate() && i < n ? 0.78f + 0.22f * f_sin(ui.time * 4 + i * 2.1f) : 1;
        c.fill_chamfer(b, S(3), i < n ? col_mul(th::accent, beat) : rgba(255, 255, 255, 18), 0x5);
    }
    v.caption = Str::fmt("Up to %d sounds at the same time.", n);
}

// ============================================================ diagrams: hands
// The desk a full turn takes. Quake 4 turns 0.022 degrees for each mouse count.
void draw_sensitivity(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    float sens = rt_max(0.01f, app.profile.fvalue("sensitivity")), counts = 360 / (0.022f * sens);
    float cx = v.X(0.17f), cy = v.Y(0.43f), rad = v.r.h * 0.23f, lead = animate() ? f_fmod(ui.time * 0.5f, 1.0f) : 0.86f;
    c.stroke_circle(cx, cy, rad, S(5), rgba(255, 255, 255, 20));
    c.arc(cx, cy, rad, S(5), -PI_F / 2, -PI_F / 2 + 2 * PI_F * lead, th::accent);
    head(cx, cy, S(8), 2 * PI_F * lead, rgba(214, 220, 206));
    float x0 = v.X(0.38f), w = v.r.w * 0.55f, longest = 60;       // 60 cm of desk
    static const int DPI[3] = { 400, 800, 1600 };
    for (int i = 0; i < 3; i++) {
        float cm = counts / DPI[i] * 2.54f, y = v.Y(0.13f + i * 0.22f), len = w * rt_min(1.0f, cm / longest);
        Str t = cm >= 100 ? Str::fmt("%.1f m", cm / 100) : Str::fmt("%.1f cm", cm);
        draw_text(c, F(FACE_BOLD, 12), x0, y - S(1), Str::fmt("%d DPI", DPI[i]).c(), i == 1 ? th::text : th::textDim, S(1));
        draw_text_in(c, F(FACE_MONO, 13), RectF(x0, y - S(5), w, S(20)), t.c(), i == 1 ? th::accentHi : th::textDim, ALIGN_RIGHT);
        c.fill_rect(RectF(x0, y + S(17), w, S(5)), rgba(255, 255, 255, 18));
        c.fill_rect(RectF(x0, y + S(17), rt_max(S(2), len), S(5)), cm > longest ? th::warn : i == 1 ? th::accent : th::accentLo);
    }
    v.caption = "How far the mouse moves for one full turn.";
}
void draw_smoothing(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    int n = rt_max(1, app.profile.ivalue("m_smooth"));
    const int N = 46;
    float hx[N], hy[N];
    for (int i = 0; i < N; i++) {
        float t = (float)i / (N - 1);
        hx[i] = v.X(0.08f + 0.80f * t);
        float jag = (((i * 37) % 11) / 10.0f - 0.5f) * 0.085f;
        hy[i] = v.Y(0.62f - 0.40f * f_smooth(t * 1.25f - 0.1f) + 0.10f * f_sin(t * 9) + jag);
    }
    for (int i = 1; i < N; i++) c.line(hx[i - 1], hy[i - 1], hx[i], hy[i], S(1.2f), rgba(190, 200, 190, 130));
    float px = 0, py = 0;
    for (int i = 0; i < N; i++) {      // what the game acts on: the average of the last n readings
        float x = 0, y = 0;
        for (int j = 0; j < n; j++) { x += hx[rt_max(0, i - j)]; y += hy[rt_max(0, i - j)]; }
        x /= n;
        y /= n;
        if (i) c.line(px, py, x, y, S(2.4f), th::accent);
        px = x;
        py = y;
    }
    c.fill_circle(hx[N - 1], hy[N - 1], S(4), rgba(214, 220, 206));
    c.fill_circle(px, py, S(4.5f), th::accentHi);
    if (n == 1) v.caption = "Your aim follows your hand exactly.";
    else v.caption = Str::fmt("Steadier, but up to %d frames behind.", n - 1);
}
void draw_accel(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    float a = app.profile.fvalue("m_accel");
    RectF g(v.X(0.12f), v.Y(0.10f), v.r.w * 0.78f, v.r.h * 0.64f);
    c.line(g.x, g.y, g.x, g.b(), 1, th::lineStrong);
    c.line(g.x, g.b(), g.r(), g.b(), 1, th::lineStrong);
    c.line(g.x, g.b(), g.r(), g.b() - g.h * 0.45f, S(1.4f), rgba(190, 200, 190, 120));
    float lx = g.x, ly = g.b();
    for (int i = 1; i <= 30; i++) {
        float t = i / 30.0f, y = rt_min(1.0f, t * (0.45f + a * t * 1.1f));
        float x1 = g.x + g.w * t, y1 = g.b() - g.h * y;
        c.line(lx, ly, x1, y1, S(2.6f), a > 0 ? th::warn : th::accent);
        lx = x1;
        ly = y1;
        if (y >= 1) break;
    }
    draw_text(c, F(FACE_BODY, 12), g.x + S(6), g.y, "view speed", th::textFaint);
    draw_text_in(c, F(FACE_BODY, 12), RectF(g.x, g.b() - S(20), g.w - S(4), S(18)), "hand speed", th::textFaint, ALIGN_RIGHT);
    v.caption = a > 0 ? "Faster hands turn further." : "The same distance always turns the same.";
}
void mouse(float x, float y, float s, u32 col, u32 lit = 0, int button = 0) {
    Canvas& c = app.canvas;
    RectF b(x - s * 0.62f, y - s, s * 1.24f, s * 2);
    c.fill_rrect(b, s * 0.6f, rgba(20, 27, 24));
    if (button) {
        c.push_clip(RectF(button == 1 ? b.x : b.cx(), b.y, b.w / 2, s * 0.85f));
        c.fill_rrect(b, s * 0.6f, lit);
        c.pop_clip();
    }
    c.stroke_rrect(b, s * 0.6f, S(1.6f), col);
    c.line(b.x, y - s * 0.15f, b.r(), y - s * 0.15f, 1, col);
    c.line(x, b.y, x, y - s * 0.15f, 1, col);
    c.fill_rrect(RectF(x - s * 0.1f, y - s * 0.72f, s * 0.2f, s * 0.4f), s * 0.1f, col);
}
void draw_invert(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    bool on = app.profile.fvalue("m_pitch") < 0;
    float mx = v.X(0.20f), my = v.Y(0.47f), s = S(24);
    mouse(mx, my, s, rgba(190, 200, 190));
    arrow(mx + s * 1.35f, my + s * 0.8f, mx + s * 1.35f, my - s * 0.9f, S(2.6f), th::accentHi);
    RectF g(v.X(0.44f), v.Y(0.12f), v.r.w * 0.46f, v.r.h * 0.62f);
    float shift = g.h * 0.20f * (on ? -1.0f : 1.0f);
    c.push_clip(g);
    c.fill_grad_v(g, rgba(34, 44, 47), rgba(18, 24, 25));
    c.fill_grad_v(RectF(g.x, g.cy() + shift, g.w, g.h), rgba(62, 70, 58), rgba(20, 25, 21));
    c.fill_rect(RectF(g.x, g.cy() + shift, g.w, S(1.5f)), th::lineStrong);
    c.pop_clip();
    ui_brackets(g, S(9), th::lineStrong);
    crosshair(app.profile, g.cx(), g.cy(), S(20));
    arrow(g.r() - S(18), g.cy(), g.r() - S(18), g.cy() - shift * 1.25f, S(2.6f), th::accentHi);
    v.caption = on ? "Push forward to look down." : "Push forward to look up.";
}
void draw_freelook(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    bool on = app.profile.ivalue("in_freeLook") != 0;
    float mx = v.X(0.20f), my = v.Y(0.45f), s = S(24);
    mouse(mx, my, s, rgba(190, 200, 190));
    float cx = v.X(0.68f), cy = v.Y(0.45f), k = v.r.h * 0.25f;
    crosshair(app.profile, cx, cy, S(22));
    for (int i = 0; i < 4; i++) {
        float a = i * PI_F / 2, dx = f_cos(a), dy = f_sin(a);
        bool lit = on || i == 0 || i == 2;
        arrow(cx + dx * k * 0.5f, cy + dy * k * 0.5f, cx + dx * k * 1.15f, cy + dy * k * 1.15f, S(2.4f), lit ? th::accentHi : rgba(255, 255, 255, 40));
    }
    arrow(mx + s * 1.3f, my, cx - k * 1.5f, cy, S(1.6f), th::textFaint);
    v.caption = on ? "The mouse looks in every direction." : "Up and down only with Mouse Look held.";
}
void draw_zoom(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    float pct = app.profile.fvalue("pm_zoomedSlow") / 100;
    auto lane = [&](float y, const char* name, float k, u32 col) {
        draw_text(c, F(FACE_BOLD, 12), v.X(0.08f), y - S(18), name, th::textDim, S(1.1f));
        float w = v.r.w * 0.84f;
        c.fill_rect(RectF(v.X(0.08f), y, w, S(8)), rgba(255, 255, 255, 18));
        c.fill_rect(RectF(v.X(0.08f), y, w * k, S(8)), col);
        float at = animate() ? f_fmod(ui.time * k * 0.6f, 1.0f) : k;
        c.fill_circle(v.X(0.08f) + w * at, y + S(4), S(6), th::text);
    };
    lane(v.Y(0.30f), "NORMAL VIEW", 1, rgba(118, 132, 121));
    lane(v.Y(0.60f), "ZOOMED IN", pct, th::accent);
    v.caption = Str::fmt("Zoomed in, you turn at %d%% speed.", f_iround(pct * 100));
}
void draw_turn(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    float speed = rt_max(1.0f, app.profile.fvalue("in_yawspeed")), cx = v.r.cx(), cy = v.Y(0.45f), rad = v.r.h * 0.28f;
    float sweep = rt_min(359.0f, speed) * PI_F / 180;
    c.stroke_circle(cx, cy, rad, S(6), rgba(255, 255, 255, 18));
    c.arc(cx, cy, rad, S(6), -PI_F / 2, -PI_F / 2 + sweep, th::accent);
    head(cx, cy, S(10), sweep, rgba(214, 220, 206));
    v.caption = Str::fmt("%d\xC2\xB0 a second. Turning round: %.1f s.", f_iround(speed), 180 / speed);
}
// A key's time line above, what the marine does below.
void draw_press(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    bool on = app.profile.ivalue(v.id) != 0;
    const char *key = "CROUCH KEY", *state = "CROUCHED";
    if (str_eq(v.id, "in_toggleZoom")) { key = "ZOOM KEY"; state = "ZOOMED IN"; }
    if (str_eq(v.id, "in_toggleRun")) { key = "RUN KEY"; state = "RUNNING"; }
    float x0 = v.X(0.08f), w = v.r.w * 0.84f, h = v.r.h * 0.13f;
    Font* f = F(FACE_BOLD, 12);
    draw_text(c, f, x0, v.Y(0.11f), key, th::textDim, S(1.2f));
    draw_text(c, f, x0, v.Y(0.46f), state, th::accentHi, S(1.2f));
    RectF a(x0, v.Y(0.22f), w, h), b(x0, v.Y(0.57f), w, h);
    c.fill_rect(a, rgba(255, 255, 255, 14));
    c.fill_rect(b, rgba(255, 255, 255, 14));
    float t0 = 0.12f, t1 = 0.72f;
    if (on) {
        c.fill_rect(RectF(a.x + w * t0, a.y, w * 0.05f, h), rgba(214, 220, 206));
        c.fill_rect(RectF(a.x + w * t1, a.y, w * 0.05f, h), rgba(214, 220, 206));
    } else c.fill_rect(RectF(a.x + w * t0, a.y, w * (t1 - t0), h), rgba(214, 220, 206));
    c.fill_grad_h(RectF(b.x + w * t0, b.y, w * (t1 - t0), h), th::accent, th::accentLo);
    float now = animate() ? f_fmod(ui.time * 0.28f, 1.0f) : 0.45f;
    c.fill_rect(RectF(x0 + w * now, a.y - S(5), S(1.5f), b.b() - a.y + S(10)), th::warn);
    v.caption = on ? "Press once to start, once more to stop." : "Active for as long as the key is held.";
}
void draw_run(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    bool on = app.profile.ivalue("in_alwaysRun") != 0;
    auto lane = [&](float y, const char* name, bool run) {
        draw_text(c, F(FACE_BOLD, 12), v.X(0.08f), y - S(20), name, th::textDim, S(1.1f));
        draw_text_in(c, F(FACE_BOLD, 13), RectF(v.X(0.08f), y - S(22), v.r.w * 0.84f, S(20)), run ? "RUN" : "WALK", run ? th::accentHi : th::text, ALIGN_RIGHT, S(1.2f));
        c.fill_rect(RectF(v.X(0.08f), y, v.r.w * 0.84f, S(20)), rgba(255, 255, 255, 12));
        float gap = S(run ? 18.0f : 40.0f), off = animate() ? f_fmod(ui.time * (run ? 90.0f : 38.0f) * app.s, gap) : 0, h = S(6);
        c.push_clip(RectF(v.X(0.08f), y, v.r.w * 0.84f, S(20)));
        for (float x = v.X(0.08f) - gap + off; x < v.X(0.92f); x += gap) {
            V2 p[] = { { x, y + S(10) - h }, { x + S(4), y + S(10) - h }, { x + S(10), y + S(10) }, { x + S(4), y + S(10) + h }, { x, y + S(10) + h }, { x + S(6), y + S(10) } };
            c.fill_poly(p, 6, run ? th::accent : rgba(150, 162, 150));
        }
        c.pop_clip();
    };
    lane(v.Y(0.24f), "JUST MOVING", on);
    lane(v.Y(0.58f), "HOLDING WALK / RUN", !on);
    v.caption = on ? "You run. Hold the key to slow down." : "You walk. Hold the key to run.";
}

// ---- the keyboard, with what is bound. The rows are a US board; keys that type a character
// (scan codes from sc on, one after the other) are named by the player's own layout.
struct KeyCap { const char* key; float w; };
const KeyCap ROW0[] = { { "ESCAPE", 1.5f }, { "F1", 1 }, { "F2", 1 }, { "F3", 1 }, { "F4", 1 }, { "F5", 1 }, { "F6", 1 }, { "F7", 1 }, { "F8", 1 }, { "F9", 1 }, { "F10", 1 }, { "F11", 1 }, { "F12", 1 }, { 0, 0 } };
const KeyCap ROW1[] = { { "`", 1 }, { "1", 1 }, { "2", 1 }, { "3", 1 }, { "4", 1 }, { "5", 1 }, { "6", 1 }, { "7", 1 }, { "8", 1 }, { "9", 1 }, { "0", 1 }, { "-", 1 }, { "=", 1 }, { "BACKSPACE", 1.5f }, { 0, 0 } };
const KeyCap ROW2[] = { { "TAB", 1.5f }, { "q", 1 }, { "w", 1 }, { "e", 1 }, { "r", 1 }, { "t", 1 }, { "y", 1 }, { "u", 1 }, { "i", 1 }, { "o", 1 }, { "p", 1 }, { "[", 1 }, { "]", 1 }, { "BACKSLASH", 1 }, { 0, 0 } };
const KeyCap ROW3[] = { { "CAPSLOCK", 1.75f }, { "a", 1 }, { "s", 1 }, { "d", 1 }, { "f", 1 }, { "g", 1 }, { "h", 1 }, { "j", 1 }, { "k", 1 }, { "l", 1 }, { "SEMICOLON", 1 }, { "APOSTROPHE", 1 }, { "ENTER", 1.75f }, { 0, 0 } };
const KeyCap ROW4[] = { { "LEFTSHIFT", 2.25f }, { "z", 1 }, { "x", 1 }, { "c", 1 }, { "v", 1 }, { "b", 1 }, { "n", 1 }, { "m", 1 }, { ",", 1 }, { ".", 1 }, { "/", 1 }, { "RIGHTSHIFT", 2.25f }, { 0, 0 } };
const KeyCap ROW5[] = { { "LEFTCTRL", 1.5f }, { "LWIN", 1 }, { "LEFTALT", 1.5f }, { "SPACE", 6 }, { "RIGHTALT", 1.5f }, { "MENU", 1 }, { "RIGHTCTRL", 2 }, { 0, 0 } };
void draw_keys(View& v, const char* cmd) {
    static const KeyCap* const ROWS[] = { ROW0, ROW1, ROW2, ROW3, ROW4, ROW5 };
    static const int FIRST[] = { 0, 0x01, 0x0F, 0x1D, 0x2B, 0 };     // the scan code before the row's second key
    Canvas& c = app.canvas;
    board(v.r);
    Vec<KeyBind> binds;
    app.profile.binds(binds);
    auto state = [&](const char* key) {        // 0 free, 1 bound, 2 the action pointed at
        for (int i = 0; i < binds.n; i++) if (q4_key_eq(binds[i].key.c(), key)) return cmd && binds[i].cmd.ieq(cmd) ? 2 : 1;
        return 0;
    };
    float room = v.r.h - S(30), unit = rt_min(v.r.w * 0.80f / 14.5f, room * 0.92f / 6.2f);   // the caption is below
    float x0 = v.r.x + rt_max(v.r.w * 0.035f, (v.r.w * 0.875f - unit * 14.5f) * 0.5f), y = v.r.y + (room - unit * 6.2f) * 0.55f, top = y;
    Font* f = F(FACE_BOLD, rt_min(11.5f, unit * 0.52f / app.s));
    for (int r = 0; r < 6; r++) {
        float x = x0;
        for (const KeyCap* k = ROWS[r]; k->key; k++) {
            RectF b(x + 1, y + 1, unit * k->w - 2, unit - 2);
            int n = (int)(k - ROWS[r]);
            bool types = FIRST[r] && n && k->w == 1;
            Str key = k->key;
            if (types) key = q4_key_from_scan(r == 2 && n == 13 ? 0x2B : FIRST[r] + n);
            int st = key.empty() ? 0 : state(key.c());
            if (st == 2) c.glow_rect(b, S(8), col_alpha(th::accent, 0.55f));
            c.fill_rrect(b, S(2.5f), st == 2 ? th::accent : st ? rgba(70, 92, 48) : rgba(255, 255, 255, 16));
            if (types || (key.n <= 3 && key[0] == 'F'))
                draw_text_in(c, f, b, q4_key_display(key.c()).c(), st == 2 ? rgba(14, 20, 8) : st ? rgba(214, 236, 180) : rgba(150, 160, 150, 130), ALIGN_CENTER);
            x += unit * k->w;
        }
        y += unit * (r == 0 ? 1.2f : 1);
    }
    // the mouse beside it: buttons and wheel
    float s = unit * 1.15f, mx = rt_min(v.X(0.918f), x0 + unit * 14.5f + s * 1.2f), my = top + unit * 3.1f;
    RectF b(mx - s * 0.68f, my - s, s * 1.36f, s * 2);
    auto tint = [&](int st) { return st == 2 ? th::accent : st ? rgba(70, 92, 48) : rgba(255, 255, 255, 16); };
    auto part = [&](const RectF& clip, u32 col) { c.push_clip(clip); c.fill_rrect(b, s * 0.6f, col); c.pop_clip(); };
    part(RectF(b.x, b.y, b.w / 2 - 1, s * 0.86f), tint(state("MOUSE1")));
    part(RectF(b.cx() + 1, b.y, b.w / 2, s * 0.86f), tint(state("MOUSE2")));
    part(RectF(b.x, b.y + s * 0.9f, b.w, b.h), rgba(255, 255, 255, 16));
    c.fill_rrect(RectF(mx - s * 0.15f, my - s * 0.78f, s * 0.30f, s * 0.52f), s * 0.12f, rgba(12, 17, 15));
    c.fill_rrect(RectF(mx - s * 0.10f, my - s * 0.73f, s * 0.20f, s * 0.42f), s * 0.1f, tint(rt_max(state("MOUSE3"), rt_max(state("MWHEELUP"), state("MWHEELDOWN")))));
    c.fill_rect(RectF(b.x - S(2), my + s * 0.02f, S(3), s * 0.34f), tint(state("MOUSE5")));
    c.fill_rect(RectF(b.x - S(2), my + s * 0.42f, S(3), s * 0.34f), tint(state("MOUSE4")));
    if (!cmd) { v.caption = Str::fmt("%d keys and buttons do something.", binds.n); return; }
    Str keys;
    for (int i = 0; i < binds.n; i++) if (binds[i].cmd.ieq(cmd)) { if (!keys.empty()) keys += "  or  "; keys += q4_key_display(binds[i].key.c()); }
    v.caption = keys.empty() ? Str("Not bound to any key.") : keys;
}

// ============================================================ diagrams: mods and launcher
// The order Quake 4 looks for a file in, with the player's own packs: the mod,
// the packs from the top of the list down, the game itself.
void draw_loadorder(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    struct Layer { Str name; u32 col; int icon; };
    Vec<Layer> l;
    Str mod = hub_mod();
    if (!mod.empty()) l.push({ mod, th::info, IC_GAMEPLAY });
    int on = 0, most = 4;
    for (int i = 0; i < app.packs.packs.n; i++) if (app.packs.packs[i].enabled) on++;
    for (int i = 0, k = 0; i < app.packs.packs.n; i++) {
        if (!app.packs.packs[i].enabled || k > most - (on > most)) continue;
        bool rest = on > most && k == most - 1;
        l.push({ rest ? Str::fmt("%d more packs", on - k) : app.packs.packs[i].name, th::accent, IC_MODS });
        k++;
        if (rest) break;
    }
    l.push({ "Quake 4", th::olive, IC_PLAY });
    float w = v.r.w * 0.44f, h = rt_min(v.r.h * 0.13f, S(26)), skew = h * 1.5f, room = v.r.h - S(34) - h * 1.3f;
    float step = l.n > 1 ? rt_min(room / (l.n - 1), h * 1.7f) : 0, y0 = v.r.y + (room + h - step * (l.n - 1)) * 0.5f, x = v.X(0.10f);
    int lit = animate() ? (int)f_fmod(ui.time * 1.4f, l.n + 1.5f) : 0;       // the search, from the top down
    for (int i = l.n - 1; i >= 0; i--) {
        float y = y0 + step * i, t = ui.approach(ui_id("layer", i), 0, i == lit ? 1.0f : 0.0f, 9);
        V2 p[] = { { x + skew, y }, { x + w + skew, y }, { x + w, y + h }, { x, y + h } };
        V2 edge[] = { { x, y + h }, { x + w, y + h }, { x + w, y + h + S(3) }, { x, y + h + S(3) } };
        c.fill_poly(p, 4, col_lerp(rgba(20, 28, 24, 245), l[i].col, 0.20f + 0.38f * t));
        c.fill_poly(edge, 4, col_mul(l[i].col, 0.45f + 0.4f * t));
        c.stroke_poly(p, 4, 1, col_alpha(l[i].col, 0.55f + 0.45f * t), true);
        ui_icon(l[i].icon, RectF(x + w * 0.5f + skew * 0.5f - h * 0.34f, y + h * 0.16f, h * 0.68f, h * 0.68f), col_lerp(l[i].col, rgba(255, 255, 255), t * 0.6f));
        float lx = x + w + skew + S(10);
        c.fill_rect(RectF(x + w + skew * 0.55f, y + h * 0.5f, lx - S(4) - x - w - skew * 0.55f, 1), col_alpha(l[i].col, 0.5f));
        Font* f = F(FACE_BOLD, 14);
        draw_text_in(c, f, RectF(lx, y - S(2), v.r.r() - lx - S(8), h + S(4)), text_ellipsize(f, l[i].name.c(), v.r.r() - lx - S(8)).c(), col_lerp(th::textDim, th::text, t), ALIGN_LEFT);
    }
    v.caption = on ? "The first match from the top wins." : "Packs you add go between a mod and the game.";
}

// What the guard does with the settings, once around: sent, compared, and
// whatever the player chose to happen to the difference.
void draw_guard(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    float w = v.r.w * 0.25f, h = v.r.h * 0.25f;
    static const char* const LAST[] = { "you decide", "yours go back", "the game's stay" };
    struct { float x, y; int icon; const char* name; } n[3] = {
        { v.X(0.21f), v.Y(0.27f), IC_SHIELD, "Your settings" }, { v.X(0.79f), v.Y(0.27f), IC_PLAY, "Quake 4" }, { v.X(0.50f), v.Y(0.68f), IC_SEARCH, "Changes?" } };
    float t = animate() ? f_fmod(ui.time * 0.42f, 3.0f) : 0.5f;
    int leg = (int)t;
    V2 a[3] = { { n[0].x + w * 0.56f, n[0].y }, { n[1].x, n[1].y + h * 0.60f }, { n[2].x - w * 0.56f, n[2].y } };
    V2 b[3] = { { n[1].x - w * 0.56f, n[1].y }, { n[2].x + w * 0.56f, n[2].y }, { n[0].x, n[0].y + h * 0.60f } };
    for (int i = 0; i < 3; i++) arrow(a[i].x, a[i].y, b[i].x, b[i].y, S(2), i == leg ? th::accent : th::accentLo);
    V2 at = { a[leg].x + (b[leg].x - a[leg].x) * (t - leg), a[leg].y + (b[leg].y - a[leg].y) * (t - leg) };
    c.glow_rect(RectF(at.x - S(2), at.y - S(2), S(4), S(4)), S(9), col_alpha(th::accent, 0.7f));
    c.fill_circle(at.x, at.y, S(3.5f), th::accentHi);
    for (int i = 0; i < 3; i++) {
        RectF r(n[i].x - w * 0.5f, n[i].y - h * 0.5f, w, h);
        c.fill_chamfer(r, S(7), rgba(18, 26, 21, 250), 0x5);
        c.stroke_chamfer(r, S(7), 1, i == leg ? th::accent : th::lineStrong, 0x5);
        ui_icon(n[i].icon, RectF(r.cx() - S(9), r.y + h * 0.14f, S(18), S(18)), i == leg ? th::accentHi : th::textDim);
        words(r.x, r.y + h * 0.76f, r.w, n[i].name, th::text, ALIGN_CENTER, 13);
    }
    words(a[0].x, a[0].y - S(11), b[0].x - a[0].x, "every start", th::textDim, ALIGN_CENTER, 12.5f);
    words(v.X(0.76f), v.Y(0.58f), v.r.w * 0.22f, "you quit", th::textDim, ALIGN_LEFT, 12.5f);
    words(v.X(0.02f), v.Y(0.58f), v.r.w * 0.22f, LAST[rt_clamp(app.policy, 0, 2)], th::textDim, ALIGN_RIGHT, 12.5f);
    v.caption = !app.inst.ok ? "Active once Quake 4 is found." : app.guardHook ? "However you start Quake 4." : "When you start Quake 4 from here.";
}

// ============================================================ diagrams: steps
struct Step { int icon; const char* text; };
void draw_steps(View& v, const Step* s, int n, int lit, const char* text) {
    Canvas& c = app.canvas;
    board(v.r);
    float bw = v.r.w * (n == 2 ? 0.33f : 0.25f), gap = (v.r.w * 0.90f - bw * n) / rt_max(1, n - 1), x = v.X(0.05f), y = v.Y(0.16f), h = v.r.h * 0.52f;
    for (int i = 0; i < n; i++) {
        RectF b(x, y, bw, h);
        bool on = i == lit;
        c.fill_chamfer(b, S(8), on ? col_alpha(th::accent, 0.14f) : rgba(255, 255, 255, 9), 0x5);
        c.stroke_chamfer(b, S(8), on ? S(1.5f) : 1, on ? th::accent : th::lineStrong, 0x5);
        ui_icon(s[i].icon, RectF(b.cx() - S(13), b.y + h * 0.15f, S(26), S(26)), on ? th::accentHi : th::textDim);
        Font* f = F(FACE_BODY, 13.5f);
        Vec<Str> lines;
        text_wrap(f, s[i].text, bw - S(10), lines);
        for (int j = 0; j < lines.n && j < 2; j++)
            draw_text_in(c, f, RectF(b.x, b.y + h * 0.50f + j * S(16), b.w, S(17)), lines[j].c(), on ? th::text : th::textDim, ALIGN_CENTER);
        if (i + 1 < n) arrow(b.r() + S(4), b.cy(), b.r() + gap - S(4), b.cy(), S(2), th::textFaint);
        x += bw + gap;
    }
    v.caption = text;
}
bool draw_flow(View& v) {
    auto is = [&](const char* a) { return str_eq(v.id, a); };
    const Profile& p = app.profile;
    bool on = p.fvalue(v.id) != 0;
    if (is("ui_autoSwitch")) {
        Step s[] = { { IC_PLUS, "Pick up a new weapon" }, { on ? IC_GAMEPLAY : IC_MODS, on ? "It is in your hands" : "It goes in your pack" } };
        draw_steps(v, s, 2, 1, on ? "You switch to it at once." : "You keep the weapon you were using.");
    } else if (is("ui_autoReload")) {
        Step s[] = { { IC_WARN, "Clip empty" }, { on ? IC_REFRESH : IC_CONTROLS, on ? "Reloads by itself" : "Waits for you" } };
        draw_steps(v, s, 2, 1, on ? "Your trigger finger can rest." : "Press Reload when it suits you.");
    } else if (is("com_skipLevelLoadPause")) {
        Step on3[] = { { IC_REFRESH, "Level loads" }, { IC_PLAY, "You're in" } }, off3[] = { { IC_REFRESH, "Level loads" }, { IC_CONTROLS, "Press a key" }, { IC_PLAY, "You're in" } };
        if (on) draw_steps(v, on3, 2, 1, "Straight into the level.");
        else draw_steps(v, off3, 3, 1, "The game waits for a key press.");
    } else if (is("com_purgeAll")) {
        Step s[] = { { IC_MODS, "Leave a level" }, { on ? IC_TRASH : IC_MODS, on ? "Memory cleared" : "Kept in memory" }, { IC_PLAY, "Next level loads" } };
        draw_steps(v, s, 3, 1, on ? "Slower to load, safe with Ultra." : "Faster to load, but memory fills up.");
    } else if (is("net_clientDownload")) {
        int m = p.ivalue(v.id);
        Step s[] = { { IC_MODS, "Server needs a file" }, { m == 0 ? IC_CLOSE : m == 1 ? IC_INFO : IC_CHECK, m == 0 ? "Not downloaded" : m == 1 ? "Asks you first" : "Downloaded" } };
        draw_steps(v, s, 2, 1, m == 2 ? "Any server can send you files." : m == 1 ? "You decide for each server." : "Only servers whose files you have.");
    } else if (is("com_allowConsole")) {
        int m = p.ivalue(v.id);
        Step s[] = { { IC_CONTROLS, m < 0 ? "Any key" : m == 0 ? "Ctrl + Alt + ~" : "~" }, { m < 0 ? IC_CLOSE : IC_CHECK, m < 0 ? "Stays closed" : "Console opens" } };
        draw_steps(v, s, 2, 1, m < 0 ? "The console can't be opened." : m == 0 ? "Harder to open by accident." : "One key, next to 1.");
    } else if (is("s_voiceChatSend")) {
        Step s[] = { { IC_AUDIO, "Your microphone" }, { on ? IC_CHECK : IC_CLOSE, on ? "Your team hears you" : "Nobody hears you" } };
        draw_steps(v, s, 2, 1, on ? "While you hold the Voice Chat key." : "Your microphone is never sent.");
    } else if (is("s_voiceChatReceive")) {
        Step s[] = { { IC_AUDIO, "Other players talk" }, { on ? IC_CHECK : IC_CLOSE, on ? "You hear them" : "Muted" } };
        draw_steps(v, s, 2, 1, on ? "Set how loud under Voice Chat Volume." : "All voices are off.");
    } else if (is("com_machineSpec")) {
        Str tier = p.ivalue(v.id) < 0 ? Str("Not chosen yet") : setting_value_label(*v.st, p.value(v.id).c());
        Step s[] = { { IC_PRESETS, "Preset chosen here" }, { IC_DISPLAY, tier.c() } };
        draw_steps(v, s, 2, 1, "Only what the game's own menu shows.");
    } else if (is("set_policy")) {
        static const int IC[] = { IC_INFO, IC_UNDO, IC_CHECK };
        static const char* const DO[] = { "You see what changed", "Your settings go back", "The change is kept" };
        static const char* const CAP[] = { "Restore or keep, for each change.", "Nothing to do. You get a short note.", "Reborn takes over what the game wrote." };
        int m = rt_clamp(app.policy, 0, 2);
        Step s[] = { { IC_SETTINGS, "A setting changes" }, { IC_CLOSE, "You quit" }, { IC[m], DO[m] } };
        draw_steps(v, s, 3, 2, CAP[m]);
    } else if (is("set_guard")) {
        bool g = app.guardHook;
        Step s[] = { { IC_PLAY, "Started from Galaxy or Steam" }, { g ? IC_SHIELD : IC_CLOSE, g ? "Your settings are loaded" : "Nothing checks them" } };
        draw_steps(v, s, 2, 1, g ? "One line in autoexec.cfg does it." : "Only Play here applies your settings.");
    } else if (is("set_after")) {
        static const int IC[] = { IC_MINIMIZE, IC_MONITOR, IC_CLOSE };
        static const char* const DO[] = { "Reborn minimizes", "Reborn stays open", "Reborn closes" };
        int m = rt_clamp(app.afterLaunch, 0, 2);
        Step s[] = { { IC_PLAY, "Quake 4 starts" }, { IC[m], DO[m] }, { IC_SEARCH, m == 2 ? "Checked next time" : "Checked when you quit" } };
        draw_steps(v, s, 3, 1, m == 2 ? "Uses no memory while you play." : "Changes are reported right after the game.");
    } else if (is("set_reimport")) {
        Step s[] = { { IC_FOLDER, "Quake4Config.cfg" }, { IC_SHIELD, "Your settings here" } };
        draw_steps(v, s, 2, 1, "For a config you edited by hand.");
    } else if (is("set_reset")) {
        Step s[] = { { IC_SETTINGS, "All settings" }, { IC_STAR, "As recommended" }, { IC_CONTROLS, "Keys stay yours" } };
        draw_steps(v, s, 3, 1, "At your desktop resolution.");
    } else if (is("pack_add")) {
        Step s[] = { { IC_MODS, "A .pk4 or .zip" }, { IC_FOLDER, "Reborn's library" }, { IC_PLAY, "Loaded by Play" } };
        draw_steps(v, s, 3, 1, "Your game folder stays as it is.");
    } else if (is("r_ignoreHWGamma")) {
        Step s[] = { { IC_DISPLAY, "Brightness and gamma" }, { on ? IC_GRAPHICS : IC_CHIP, on ? "Detection skipped" : "Graphics card" } };
        draw_steps(v, s, 2, 1, on ? "For screens where the sliders did nothing." : "The usual way.");
    } else return false;
    return true;
}
void draw_cores(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    bool on = app.profile.ivalue("r_useSMP") != 0;
    float x0 = v.X(0.24f), w = v.r.w * 0.68f, h = v.r.h * 0.17f;
    auto lane = [&](float y, const char* name) {
        draw_text_in(c, F(FACE_BOLD, 12), RectF(v.X(0.05f), y, x0 - v.X(0.05f), h), name, th::textDim, ALIGN_LEFT, S(1));
        c.fill_rect(RectF(x0, y, w, h), rgba(255, 255, 255, 12));
    };
    float y1 = v.Y(0.18f), y2 = v.Y(0.46f);
    lane(y1, "CORE 1");
    lane(y2, "CORE 2");
    Font* f = F(FACE_BOLD, 11);
    auto block = [&](float y, float a, float b, bool draw) {
        RectF r(x0 + w * a + 1, y, w * (b - a) - 2, h);
        c.fill_rect(r, draw ? th::accent : rgba(120, 180, 196));
        if (r.w > S(40)) draw_text_in(c, f, r, draw ? "DRAW" : "GAME", rgba(12, 18, 14), ALIGN_CENTER, S(0.8f));
    };
    if (on) for (int i = 0; i < 3; i++) { block(y1, i * 0.27f, i * 0.27f + 0.24f, false); block(y2, i * 0.27f + 0.13f, i * 0.27f + 0.38f, true); }
    else for (int i = 0; i < 2; i++) { block(y1, i * 0.5f, i * 0.5f + 0.24f, false); block(y1, i * 0.5f + 0.24f, i * 0.5f + 0.49f, true); }
    v.caption = on ? "Game and drawing overlap on two cores." : "One after the other on one core.";
}
void draw_vram(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    int mb = app.profile.ivalue("com_videoRam"), n = rt_clamp(mb / 64, 1, 32);
    float cell = v.r.w * 0.84f / 16, x0 = v.X(0.08f), y0 = v.Y(0.24f);
    for (int i = 0; i < 32; i++) {
        RectF b(x0 + (i % 16) * cell + S(2), y0 + (i / 16) * cell * 1.5f + S(2), cell - S(4), cell * 1.5f - S(4));
        c.fill_chamfer(b, S(3), i < n ? th::accent : rgba(255, 255, 255, 18), 0x5);
    }
    v.caption = Str::fmt("%d MB. Each block is 64 MB.", mb);
}
void draw_protection(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    bool on = app.profile.ivalue("g_useDynamicProtection") != 0;
    float x0 = v.X(0.08f), w = v.r.w * 0.84f, h = v.r.h * 0.14f;
    auto bar = [&](float y, const char* name, float k, float lost) {
        draw_text(c, F(FACE_BOLD, 12), x0, y - S(18), name, th::textDim, S(1.1f));
        c.fill_rect(RectF(x0, y, w, h), rgba(255, 255, 255, 14));
        c.fill_rect(RectF(x0, y, w * k, h), k < 0.35f ? th::warn : th::accent);
        c.fill_rect(RectF(x0 + w * k, y, w * lost, h), col_alpha(th::bad, 0.45f));
    };
    bar(v.Y(0.24f), "HEALTH, IN TROUBLE", 0.42f, 0);
    bar(v.Y(0.58f), "AFTER THE NEXT HIT", on ? 0.26f : 0.12f, on ? 0.16f : 0.30f);
    v.caption = on ? "Hits hurt less when you are in trouble." : "Every hit does its full damage.";
}
void draw_items(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    bool on = app.profile.ivalue("g_simpleItems") != 0;
    float s = v.r.h * 0.20f, y = v.Y(0.42f);
    for (int k = 0; k < 2; k++) {
        float x = v.X(k ? 0.72f : 0.28f);
        bool flat = k == 1, lit = flat == on;
        u32 a = lit ? th::accent : rgba(110, 122, 112), b = lit ? th::accentLo : rgba(66, 74, 68), d = lit ? col_mul(th::accentLo, 0.62f) : rgba(42, 48, 44);
        if (flat) {
            c.stroke_circle(x, y, s * 1.12f, S(2), a);
            c.fill_rect(RectF(x - s * 0.18f, y - s * 0.62f, s * 0.36f, s * 1.24f), a);
            c.fill_rect(RectF(x - s * 0.62f, y - s * 0.18f, s * 1.24f, s * 0.36f), a);
        } else {
            V2 top[] = { { x, y - s }, { x + s, y - s * 0.5f }, { x, y }, { x - s, y - s * 0.5f } };
            V2 left[] = { { x - s, y - s * 0.5f }, { x, y }, { x, y + s }, { x - s, y + s * 0.5f } };
            V2 right[] = { { x + s, y - s * 0.5f }, { x, y }, { x, y + s }, { x + s, y + s * 0.5f } };
            c.fill_poly(top, 4, a);
            c.fill_poly(left, 4, b);
            c.fill_poly(right, 4, d);
        }
        words(x - v.r.w * 0.2f, v.Y(0.74f), v.r.w * 0.4f, flat ? "Flat icon" : "3D model", lit ? th::text : th::textFaint);
    }
}
// Names can carry the game's colour codes.
void draw_name(View& v) {
    Canvas& c = app.canvas;
    board(v.r);
    float x = v.X(0.06f), w = v.r.w * 0.88f, y = v.Y(0.12f), h = v.r.h * 0.155f;
    Font* f = F(FACE_BOLD, 15);
    Font* m = F(FACE_MONO, 13);
    Str me = str_from_acp(app.profile.value("ui_name").c());
    const char* names[4] = { "^3Hazard", me.c(), "^5Relay 9", "Corporal" };
    static const char* const SCORE[4] = { "31", "28", "17", "9" };
    for (int i = 0; i < 4; i++) {
        RectF b(x, y + i * (h + S(3)), w, h);
        c.fill_rect(b, i == 1 ? col_alpha(th::accent, 0.16f) : rgba(255, 255, 255, 10));
        if (i == 1) c.fill_rect(RectF(b.x, b.y, S(3), b.h), th::accent);
        c.push_clip(b);
        draw_text_q4(c, f, b.x + S(14), b.cy() - (f->ascent - f->capHeight * 0.5f), names[i], th::text);
        draw_text_in(c, m, b.inset(S(12), 0), SCORE[i], th::textDim, ALIGN_RIGHT);
        c.pop_clip();
    }
    v.caption = "Your name as other players see it.";
}
void draw_xhair(View& v) {
    Canvas& c = app.canvas;
    Side now;
    now.p = app.profile;
    View scene = v;
    scene.id = "g_fov";
    draw_scene(scene, &now, 0);
    c.fill_rect(v.r, rgba(0, 0, 0, 70));
    float size = app.profile.fvalue("g_crosshairSize");
    if (size <= 0) size = 32;
    crosshair(app.profile, v.r.cx(), v.Y(0.47f), v.r.h * size / 480 * 3);
    v.caption = app.profile.ivalue("g_crosshairCustom") ? Str("For every weapon. Shown at 3 times its size.")
                                                         : Str("Each weapon has its own. Shown at 3x.");
}
void draw_lights(View& v) {
    // the four looks Atmosphere offers, as pools of light on a wall
    Canvas& c = app.canvas;
    board(v.r);
    static const u32 COL[4] = { 0xFFFFB45A, 0xFF7FD4FF, 0xFFE8F0E8, 0xFFFFF3D0 };
    float w = v.r.w / 4;
    for (int i = 0; i < 4; i++) {
        float x = v.r.x + w * (i + 0.5f);
        c.push_clip(RectF(v.r.x + w * i, v.r.y, w, v.r.h));
        for (int k = 0; k < 7; k++) {
            float t = k / 6.0f, spread = i == 2 ? 0.55f : i == 3 ? 1.25f : 0.9f;
            V2 p[] = { { x - S(5), v.Y(0.13f) }, { x + S(5), v.Y(0.13f) }, { x + w * 0.42f * spread * (1 - t * 0.7f), v.Y(0.80f) }, { x - w * 0.42f * spread * (1 - t * 0.7f), v.Y(0.80f) } };
            c.fill_poly(p, 4, col_alpha(COL[i], 0.055f), true);
        }
        c.fill_chamfer(RectF(x - S(12), v.Y(0.10f), S(24), S(7)), S(2), rgba(70, 78, 73), 15);
        c.fill_rect(RectF(x - S(8), v.Y(0.10f) + S(6), S(16), S(2)), COL[i]);
        c.pop_clip();
    }
    v.caption = "Warm, cool or hard light.";
}

// ============================================================ which one
typedef void (*Diagram)(View& v);
struct Entry { const char* id; Diagram draw; };
const Entry DIAGRAMS[] = {
    { "disp_mode", draw_monitor }, { "disp_res", draw_monitor }, { "disp_hz", draw_refresh },
    { "s_volume", draw_volume }, { "s_musicVolume", draw_volume }, { "s_radioChatterFraction", draw_volume }, { "s_voiceVolume", draw_volume },
    { "s_subFraction", draw_volume }, { "all_audio", draw_speakers }, { "s_numberOfSpeakers", draw_speakers }, { "s_reverse", draw_speakers },
    { "s_earSeperationAlgo", draw_speakers }, { "s_useOpenAL", draw_room }, { "s_useEAXReverb", draw_room }, { "s_useOcclusion", draw_room },
    { "s_useEAXOcclusion", draw_room }, { "s_maxChannelsMixed", draw_channels },
    { "sensitivity", draw_sensitivity }, { "m_smooth", draw_smoothing }, { "m_accel", draw_accel }, { "m_invert", draw_invert },
    { "in_freeLook", draw_freelook }, { "pm_zoomedSlow", draw_zoom }, { "in_yawspeed", draw_turn }, { "in_alwaysRun", draw_run },
    { "in_toggleCrouch", draw_press }, { "in_toggleZoom", draw_press }, { "in_toggleRun", draw_press },
    { "r_useSMP", draw_cores }, { "com_videoRam", draw_vram }, { "g_useDynamicProtection", draw_protection }, { "g_simpleItems", draw_items },
    { "ui_name", draw_name }, { "g_crosshairCustom", draw_xhair }, { "g_crosshairSize", draw_xhair }, { "g_crosshairColor", draw_xhair },
    { "xhair_pick", draw_xhair }, { "light_pack", draw_lights }, { "all_packs", draw_loadorder }, { "mods_dir", draw_loadorder },
    { "all_guard", draw_guard },
};
const char* const FLOWS[] = { "ui_autoSwitch", "ui_autoReload", "com_skipLevelLoadPause", "com_purgeAll", "net_clientDownload",
                              "com_allowConsole", "s_voiceChatSend", "s_voiceChatReceive", "com_machineSpec", "r_ignoreHWGamma",
                              "set_policy", "set_guard", "set_after", "set_reimport", "set_reset", "pack_add" };
// Pictures for rows that aren't settings of the game.
const char* const PICTURES[] = { "all", "all_screen", "all_game", "rm_what", "rm_detail", "rm_style", "set_dpi", "set_badge" };

}  // namespace

bool preview_has(const char* id) {
    if (!id || !*id) return false;
    if (str_istarts(id, "bind:") || str_eq(id, "all_keys")) return true;
    for (int i = 0; i < COUNTOF(PICTURES); i++) if (str_eq(PICTURES[i], id)) return true;
    for (int i = 0; i < COUNTOF(DIAGRAMS); i++) if (str_eq(DIAGRAMS[i].id, id)) return true;
    for (int i = 0; i < COUNTOF(FLOWS); i++) if (str_eq(FLOWS[i], id)) return true;
    SceneLook k;
    return q4_setting(id) && stage(id, app.profile, k);
}

bool preview_draw(const char* id, const RectF& r) {
    poll_shots();
    if (r.w < 16 || r.h < 9 || !preview_has(id)) return false;
    Canvas& c = app.canvas;
    View v;
    v.r = r;
    v.id = id;
    v.st = q4_setting(id);
    c.push_clip(r);
    bool done = false;
    if (str_istarts(id, "bind:")) { draw_keys(v, id + 5); done = true; }
    else if (str_eq(id, "all_keys")) { draw_keys(v, 0); done = true; }
    for (int i = 0; !done && i < COUNTOF(DIAGRAMS); i++)
        if (str_eq(DIAGRAMS[i].id, id)) { DIAGRAMS[i].draw(v); done = true; }
    if (!done) done = draw_flow(v);
    if (!done) {
        Side a, b;
        int n = 1;
        if (v.st) n = sides(*v.st, a, b);
        else a.p = b.p = app.profile;
        if (str_istarts(id, "rm_")) {
            int k = app.rmScale == 4 ? 4 : 2;
            a.label = "GAME";
            a.texels = 128;
            b.label = Str::fmt("%dX", k);
            b.texels = 128 * k;
            b.mine = true;
            n = 2;
        } else if (str_eq(id, "set_dpi")) {
            a.label = "OFF";
            a.sharpness = 0.55f;
            b.label = "ON";
            a.mine = !app.dpiFix;
            b.mine = app.dpiFix;
            n = 2;
        }
        draw_scene(v, &a, n > 1 ? &b : 0);
        if (str_eq(id, "set_badge")) draw_badge(v);
        if (v.st && n == 1) tag(v, a.label.c(), false, true, false);
        v.caption = scene_caption(id, app.profile);
    }
    caption(v, v.caption.c());
    c.pop_clip();
    return true;
}

void preview_shutdown() {
    if (studio.thread) {
        InterlockedExchange(&studio.stop, 1);
        WaitForSingleObject(studio.thread, INFINITE);
        CloseHandle(studio.thread);
        studio.thread = 0;
        delete studio.busy;
        studio.busy = 0;
    }
    for (int i = 0; i < studio.shots.n; i++) delete studio.shots[i];
    studio.shots.clear();
    screen = Screen();
}
