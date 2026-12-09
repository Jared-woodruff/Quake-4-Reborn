// emblem.cpp - the Quake 4 Reborn emblem and wordmark (original artwork).
// The polygons match tools/make_icon.py, which builds the .ico from them.
#include "app/app.h"

// 100 x 100 design space
static const V2 OCTAGON[8] = { {14, 0}, {86, 0}, {100, 14}, {100, 86}, {86, 100}, {14, 100}, {0, 86}, {0, 14} };
static const V2 FOUR[3][4] = {
    { {52, 17}, {68, 17}, {37, 57}, {21, 57} },   // diagonal
    { {55, 17}, {70, 17}, {70, 84}, {55, 84} },   // stem
    { {21, 57}, {81, 57}, {81, 69}, {21, 69} },   // crossbar
};

static void xform(const V2* in, int n, float x, float y, float k, V2* out) {
    for (int i = 0; i < n; i++) out[i] = { x + in[i].x * k, y + in[i].y * k };
}

static void inset_oct(float d, V2* out) {
    for (int i = 0; i < 8; i++) {
        float vx = OCTAGON[i].x - 50, vy = OCTAGON[i].y - 50;
        float ln = f_sqrt(vx * vx + vy * vy);
        if (ln < 1e-3f) ln = 1;
        out[i] = { OCTAGON[i].x - vx / ln * d * 1.08f, OCTAGON[i].y - vy / ln * d * 1.08f };
    }
}

// Glow mask of the "4", blurred once per size and cached.
struct GlowCache { int size = 0; int pad = 0; Vec<u8> m; };
static GlowCache g_glow;

static const GlowCache& glow_mask(int size) {
    if (g_glow.size == size) return g_glow;
    g_glow.size = size;
    int pad = rt_max(2, size / 5);
    int W = size + pad * 2;
    Image img;
    img.alloc(W, W);
    for (int i = 0; i < img.px.n; i++) img.px[i] = 0xFF000000u;
    Canvas c;
    c.bind(img);
    float k = size / 100.0f;
    for (int p = 0; p < 3; p++) {
        V2 q[4];
        xform(FOUR[p], 4, (float)pad, (float)pad, k, q);
        c.fill_poly(q, 4, rgba(255, 255, 255));
    }
    g_glow.m.resize(W * W);
    for (int i = 0; i < W * W; i++) g_glow.m[i] = (u8)(img.px[i] & 255);
    mask_box_blur(g_glow.m, W, W, rt_max(1, size / 14), 3);
    g_glow.pad = pad;
    return g_glow;
}

void draw_emblem(Canvas& c, float x, float y, float size, float glow) {
    float k = size / 100.0f;
    V2 p[8];
    if (glow > 0) {
        const GlowCache& g = glow_mask(f_iround(size));
        int W = g.size + g.pad * 2;
        c.mask(g.m.d, W, W, W, f_iround(x) - g.pad, f_iround(y) - g.pad, col_alpha(rgba(255, 110, 20), 0.55f * glow), true);
    }
    xform(OCTAGON, 8, x, y, k, p);
    c.fill_poly(p, 8, th::accent);
    V2 in[8], q[8];
    inset_oct(5.5f, in);
    xform(in, 8, x, y, k, q);
    c.fill_poly_grad_v(q, 8, rgba(46, 52, 28), rgba(13, 15, 8), y, y + size);
    if (glow > 0) {
        const GlowCache& g = glow_mask(f_iround(size));
        int W = g.size + g.pad * 2;
        c.push_clip(RectF(x + 4 * k, y + 4 * k, size - 8 * k, size - 8 * k));
        c.mask(g.m.d, W, W, W, f_iround(x) - g.pad, f_iround(y) - g.pad, col_alpha(rgba(255, 120, 20), 0.75f * glow), true);
        c.pop_clip();
    }
    for (int i = 0; i < 3; i++) {
        V2 f4[4];
        xform(FOUR[i], 4, x, y, k, f4);
        c.fill_poly(f4, 4, rgba(255, 170, 60));
    }
}

// The emblem as an image with alpha, for the in-game badge. The canvas only
// draws onto opaque pixels, so it is drawn on black and on white: where the
// two differ, the background showed through.
void emblem_image(Image& out, int size) {
    Image k, w;
    k.alloc(size, size);
    w.alloc(size, size);
    Canvas c;
    float pad = (float)(size / 32);
    c.bind(k);
    c.clear(rgba(0, 0, 0));
    draw_emblem(c, pad, pad, size - 2 * pad, 0);
    c.bind(w);
    c.clear(rgba(255, 255, 255));
    draw_emblem(c, pad, pad, size - 2 * pad, 0);
    out.alloc(size, size);
    for (int i = 0; i < size * size; i++) {
        u32 p = k.px[i], q = w.px[i];
        int pr = (p >> 16) & 255, pg = (p >> 8) & 255, pb = p & 255;
        int a = 255 - ((int)((q >> 16) & 255) - pr + (int)((q >> 8) & 255) - pg + (int)(q & 255) - pb) / 3;
        a = rt_clamp(a, 0, 255);
        if (!a) { out.px[i] = 0; continue; }
        // on black the pixel is colour * alpha
        int r = rt_min(255, pr * 255 / a), g = rt_min(255, pg * 255 / a), b = rt_min(255, pb * 255 / a);
        out.px[i] = ((u32)a << 24) | ((u32)r << 16) | ((u32)g << 8) | (u32)b;
    }
}

// Big "QUAKE 4 / REBORN" lockup for the home page. Returns its bounds.
RectF draw_wordmark(Canvas& c, float x, float y, float scale, float time) {
    float s = app.s * scale;
    Font* big = font_get(FACE_DISPLAY, f_iround(70 * s), FW_BLACK);
    Font* sub = font_get(FACE_DISPLAY, f_iround(22 * s), FW_BOLD);
    const char* title = "QUAKE 4";
    float track = 16 * s;   // wide-spaced, like the game's own title
    float tw = text_width(big, title, track) - track;
    // soft orange bloom behind the title, then the title with a slow light sweep
    draw_text_glow(c, big, x, y, title, rgba(240, 242, 232), col_alpha(rgba(255, 120, 20), 0.55f), f_iround(18 * s), track);
    float period = 8.0f;
    float ph = f_fmod(time, period) / period;              // 0..1
    if (ph < 0.3f && app.animations) {
        // a soft vertical band of warm light crossing the letters
        float t = f_smooth(ph / 0.3f);
        float bw = 90 * s;
        float bx = x - bw + (tw + bw) * t;
        const int N = 14;
        for (int k = 0; k < N; k++) {
            float sx0 = bx + bw * k / N, sx1 = bx + bw * (k + 1) / N;
            float tri = 1 - f_abs(2 * (k + 0.5f) / N - 1);
            if (tri < 0.05f) continue;
            c.push_clip(RectF(f_floor(sx0), y, f_floor(sx1) - f_floor(sx0), (float)big->height));
            draw_text(c, big, x, y, title, col_lerp(rgba(240, 242, 232), rgba(255, 196, 120), tri * tri), track);
            c.pop_clip();
        }
        ui.request_frames();   // smooth while the band moves; the idle rate covers the rest
    }
    float ty = y + big->ascent + 14 * s;
    // R E B O R N ending under the 4, as on the game's menu with the badge
    // (q4badge.cpp), an olive rule leading in from the left
    const char* sb = "REBORN";
    float spread = 15 * s;
    float rw = text_width(sub, sb, spread) - spread;
    float sx = x + tw - rw;
    float ly = ty + sub->ascent - sub->capHeight * 0.5f;
    float gap = 20 * s;
    c.fill_grad_h(RectF(x + 4 * s, f_floor(ly), sx - x - gap - 10 * s, 2 * s), col_alpha(th::olive, 0), col_alpha(th::olive, 0.85f));
    c.fill_rect(RectF(f_floor(sx - gap - 6 * s), f_floor(ly - 2 * s), f_floor(6 * s), f_floor(6 * s)), th::accent);
    draw_text_glow(c, sub, sx, ty, sb, th::accent, col_alpha(rgba(255, 110, 20), 0.6f), f_iround(10 * s), spread);
    return RectF(x, y, tw, ty + sub->height - y);
}
