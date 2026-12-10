// emblem.cpp - the Quake 4 Reborn logo (original artwork): the Plate emblem and the wordmark.
// The design is in tools/logo.py, which tools/make_icon.py draws as the .ico: keep them in step.
#include "app/app.h"

// ------------------------------------------------------------------ letters
// The logo's own chiseled letters (tools/logo.py, made with its pieces()): cap height 100, y
// down. Outlines turn one way and counters the other, so one fill draws a whole word.
struct LetterContour { u16 first; u8 n, outline; };
struct LetterGlyph { char ch; u8 adv, c0, nc; };

static const V2 LETTER_PTS[103] = {
    {27, 0}, {63, 0}, {90, 27}, {90, 73}, {63, 100}, {27, 100}, {0, 73}, {0, 27}, {17, 29}, {17, 71},
    {38, 92}, {52, 92}, {73, 71}, {73, 29}, {52, 8}, {38, 8}, {49, 79}, {62, 72}, {95, 115}, {79, 115},
    {-3, 0}, {20, 0}, {17, 8}, {17, 73}, {26, 83}, {56, 83}, {56, 8}, {53, 0}, {69, 0}, {66, 8}, {66, 92},
    {70, 100}, {22, 100}, {0, 81}, {0, 8}, {33, 0}, {47, 0}, {82, 100}, {61, 100}, {33, 0}, {41, 0},
    {11, 100}, {-2, 100}, {17, 63}, {55, 63}, {57.5f, 71}, {14.5f, 71}, {-3, 0}, {20, 0}, {17, 8}, {17, 92},
    {20, 100}, {-3, 100}, {0, 92}, {0, 8}, {16, 50}, {56, 0}, {72, 0}, {16, 67}, {26, 52}, {39, 42},
    {77, 100}, {54, 100}, {-3, 0}, {20, 0}, {17, 8}, {17, 92}, {20, 100}, {-3, 100}, {0, 92}, {0, 8}, {8, 0},
    {60, 0}, {56, 19}, {51, 9}, {8, 9}, {8, 45}, {43, 45}, {49, 49.5f}, {43, 54}, {8, 54}, {8, 91}, {51, 91},
    {56, 81}, {60, 100}, {8, 100}, {47, 0}, {64, 0}, {64, 8}, {64, 92}, {67.5f, 100}, {43.5f, 100}, {47, 92},
    {47, 8}, {47, 0}, {64, 0}, {12, 67}, {-1, 67}, {-1, 65}, {68, 65}, {77, 56}, {75, 75}, {-1, 75},
};
static const LetterContour LETTER_CONTOURS[17] = {
    {0, 8, 1}, {8, 8, 0}, {16, 4, 1}, {20, 15, 1}, {35, 4, 1}, {39, 4, 1}, {43, 4, 1}, {47, 8, 1}, {55, 4, 1},
    {59, 4, 1}, {63, 8, 1}, {71, 5, 1}, {76, 5, 1}, {81, 5, 1}, {86, 8, 1}, {94, 4, 1}, {98, 5, 1},
};
static const LetterGlyph LETTER_GLYPHS[6] = {
    {'Q', 90, 0, 3}, {'U', 76, 3, 1}, {'A', 80, 4, 3}, {'K', 74, 7, 3}, {'E', 62, 10, 4}, {'4', 78, 14, 3},
};

static const LetterGlyph* letter(char ch) {
    for (int i = 0; i < (int)(sizeof(LETTER_GLYPHS) / sizeof(LETTER_GLYPHS[0])); i++)
        if (LETTER_GLYPHS[i].ch == ch) return &LETTER_GLYPHS[i];
    return 0;
}

// A string's contours, placed with its cap line at (x, y).
struct Word {
    V2 p[160];
    int counts[24];
    int n = 0;
    float w = 0;
};

static void word_build(Word& o, const char* s, float x, float y, float cap, float track, float space) {
    float k = cap / 100.0f, gx = 0;
    int np = 0;
    o.n = 0;
    for (int i = 0; s[i]; i++) {
        const LetterGlyph* g = letter(s[i]);
        float adv = s[i] == ' ' ? space : g ? g->adv : 0;
        for (int j = 0; g && j < g->nc && o.n < 24; j++) {
            const LetterContour& lc = LETTER_CONTOURS[g->c0 + j];
            if (np + lc.n > 160) break;
            for (int q = 0; q < lc.n; q++) {
                const V2& v = LETTER_PTS[lc.first + q];
                o.p[np + q] = { x + (gx + v.x) * k, y + v.y * k };
            }
            np += lc.n;
            o.counts[o.n++] = lc.n;
        }
        gx += adv + (s[i + 1] && s[i] != ' ' ? track : 0);
    }
    o.w = gx * k;
}

// A fill with three gradient stops (0, mid, 1) from y0 to y1: two passes split at a whole pixel.
static void fill_grad3(Canvas& c, const V2* p, const int* counts, int nc, u32 c0, u32 c1, u32 c2, float mid,
                       float y0, float y1) {
    float ym = y0 + (y1 - y0) * mid;
    float split = f_floor(ym + 0.5f);
    RectF cl = c.clip_rect();
    c.push_clip(RectF(cl.x, cl.y, cl.w, rt_max(0.0f, split - cl.y)));
    c.fill_path_grad_v(p, counts, nc, c0, c1, y0, ym);
    c.pop_clip();
    c.push_clip(RectF(cl.x, split, cl.w, rt_max(0.0f, cl.b() - split)));
    c.fill_path_grad_v(p, counts, nc, c1, c2, ym, y1);
    c.pop_clip();
}

// Gaussian-like blur of a mask by about sigma pixels (three box passes; one small pass below 1.2).
static void blur_sigma(Vec<u8>& m, int w, int h, float sigma) {
    if (sigma < 0.6f) return;
    if (sigma < 1.2f) { mask_box_blur(m, w, h, 1, 1); return; }
    int r = f_iround((-1 + f_sqrt(1 + 4 * sigma * sigma)) * 0.5f);
    mask_box_blur(m, w, h, rt_max(1, r), 3);
}

static void mask_from(const Image& img, Vec<u8>& m) {
    m.resize(img.px.n);
    for (int i = 0; i < img.px.n; i++) m[i] = (u8)(img.px[i] & 255);
}

// ------------------------------------------------------------------ the plate
// 100 x 100 units; the corners cut at top left and bottom right, like the launcher's panels.
static const float CUT = 14;
static const float CUT_SHIFT = 0.58578644f;   // 2 - sqrt(2): moving a 45 degree cut by d shortens it this much

struct PlateSpec { float cap, top; bool full, grid; };

// What shows on a plate this many pixels across (logo.py's detail(), which the icon follows too):
// small plates get a bigger 4, a one-pixel rim and no grid or glow on the edge.
static PlateSpec plate_spec(float size) {
    PlateSpec s;
    if (size >= 128) { s.cap = 62; s.top = 19; s.full = true; s.grid = true; return s; }
    if (size >= 48) { s.cap = 64; s.top = 18; s.full = true; s.grid = size >= 64; return s; }
    s.cap = size >= 40 ? 66.0f : size >= 32 ? 68.0f : size > 16 ? 70.0f : 72.0f;
    s.top = (100 - s.cap) * 0.5f - 2;
    s.full = s.grid = false;
    return s;
}

static void chamfer_pts(float x, float y, float k, float x0, float y0, float x1, float y1, float cut, V2* o) {
    o[0] = { x + (x0 + cut) * k, y + y0 * k };
    o[1] = { x + x1 * k, y + y0 * k };
    o[2] = { x + x1 * k, y + (y1 - cut) * k };
    o[3] = { x + (x1 - cut) * k, y + y1 * k };
    o[4] = { x + x0 * k, y + y1 * k };
    o[5] = { x + x0 * k, y + (y0 + cut) * k };
}

// The plate's outline moved inward by d units (outward when negative).
static void plate_pts(float x, float y, float k, float d, V2* o) {
    chamfer_pts(x, y, k, d, d, 100 - d, 100 - d, CUT - CUT_SHIFT * d, o);
}

// The band between two outlines of six points: the inner one turned the other way cuts it out.
static void ring6(Canvas& c, const V2* a, const V2* b, u32 col) {
    V2 p[12];
    int counts[2] = { 6, 6 };
    for (int i = 0; i < 6; i++) { p[i] = a[i]; p[6 + i] = b[5 - i]; }
    c.fill_path(p, counts, 2, col);
}

static void plate_ring(Canvas& c, float x, float y, float k, float d0, float d1, u32 col) {
    V2 a[6], b[6];
    plate_pts(x, y, k, d0, a);
    plate_pts(x, y, k, d1, b);
    ring6(c, a, b, col);
}

// The 4 on the plate: its three pieces placed in a Word.
static void four_build(Word& w, float x, float y, float k, const PlateSpec& sp) {
    float s = sp.cap / 100.0f;
    word_build(w, "4", x + (50 - 78 * s * 0.5f) * k, y + sp.top * k, sp.cap * k, 0, 0);
}

// Blurred masks for one plate size, cached: the olive light behind the 4, the glow on the
// edge and the glow of the 4.
struct PlateMasks {
    int size = 0, pad = 0, W = 0;
    unsigned use = 0;
    Vec<u8> band, halo, glow;
};
static PlateMasks g_plateMasks[3];
static unsigned g_plateUse;

static const PlateMasks& plate_masks(int size) {
    PlateMasks* m = 0;
    for (int i = 0; i < 3; i++)
        if (g_plateMasks[i].size == size) m = &g_plateMasks[i];
    if (!m) {
        m = &g_plateMasks[0];
        for (int i = 1; i < 3; i++)
            if (g_plateMasks[i].use < m->use) m = &g_plateMasks[i];
        float k = size / 100.0f;
        PlateSpec sp = plate_spec((float)size);
        int pad = (int)f_ceil(6.5f * k) + 2;
        int W = size + 2 * pad;
        m->size = size;
        m->pad = pad;
        m->W = W;
        Image img;
        img.alloc(W, W);
        Canvas c;
        c.bind(img);
        float o = (float)pad;
        // band: the plate's coverage, fading out from (50, 42) to 60 units away
        c.clear(rgba(0, 0, 0));
        V2 a[6];
        plate_pts(o, o, k, 0, a);
        c.fill_poly(a, 6, rgba(255, 255, 255));
        mask_from(img, m->band);
        float cx = o + 50 * k, cy = o + 42 * k, inv = 1.0f / (60 * k);
        for (int y = 0; y < W; y++) {
            for (int x = 0; x < W; x++) {
                float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
                float f = 1 - f_sqrt(dx * dx + dy * dy) * inv;
                u8& v = m->band[y * W + x];
                v = f <= 0 ? 0 : (u8)(v * f + 0.5f);
            }
        }
        // the edge's soft olive glow
        m->halo.clear();
        if (sp.full) {
            c.clear(rgba(0, 0, 0));
            plate_ring(c, o, o, k, -1.3f, 1.3f, rgba(255, 255, 255));
            mask_from(img, m->halo);
            blur_sigma(m->halo, W, W, 1.6f * k);
        }
        // the 4's glow
        c.clear(rgba(0, 0, 0));
        Word w4;
        four_build(w4, o, o, k, sp);
        c.fill_path(w4.p, w4.counts, w4.n, rgba(255, 255, 255));
        mask_from(img, m->glow);
        blur_sigma(m->glow, W, W, 3.2f * k * (sp.full ? 1.0f : 0.6f));
    }
    m->use = ++g_plateUse;
    return *m;
}

void draw_emblem(Canvas& c, float x, float y, float size, float glow) {
    // whole pixels, so the cached masks line up with the shapes
    x = f_floor(x + 0.5f);
    y = f_floor(y + 0.5f);
    int isz = rt_max(8, f_iround(size));
    size = (float)isz;
    float k = size / 100.0f, px = 1.0f / k;      // px: one pixel in units
    PlateSpec sp = plate_spec(size);
    const PlateMasks& m = plate_masks(isz);
    int mx = (int)x - m.pad, my = (int)y - m.pad;
    V2 a[6], b[6];
    int six = 6;

    plate_pts(x, y, k, 0, a);
    fill_grad3(c, a, &six, 1, rgba(0x23, 0x2a, 0x12), rgba(0x11, 0x15, 0x0a), rgba(0x07, 0x08, 0x05), 0.5f, y, y + size);
    c.mask(m.band.d, m.W, m.W, m.W, mx, my, col_alpha(rgba(0x6f, 0x7f, 0x2c), 0.55f));
    if (sp.grid) {
        u32 gc = col_alpha(rgba(0x7d, 0x8c, 0x3a), 0.22f);
        const float arm = 1.6f, lw = 0.45f;
        for (float v = 5; v < 100; v += 10) {
            for (float u = 5; u < 100; u += 10) {
                if (u + v - arm <= CUT || u + v + arm >= 200 - CUT) continue;
                c.fill_rect(RectF(x + (u - arm) * k, y + (v - lw * 0.5f) * k, 2 * arm * k, lw * k), gc);
                c.fill_rect(RectF(x + (u - lw * 0.5f) * k, y + (v - arm) * k, lw * k, 2 * arm * k), gc);
            }
        }
    }
    // a dark ring inside the edge: the outline at 90%, stroked 4.5 units wide
    chamfer_pts(x, y, k, 2.75f, 2.75f, 97.25f, 97.25f, 13.918f, a);
    chamfer_pts(x, y, k, 7.25f, 7.25f, 92.75f, 92.75f, 11.282f, b);
    ring6(c, a, b, rgba(0, 0, 0, 128));
    if (sp.full) {
        float e = rt_max(3.4f, 1.5f * px) * 0.5f;
        plate_ring(c, x, y, k, -e, e, rgba(0x05, 0x06, 0x03));
        if (glow > 0 && m.halo.n)
            c.mask(m.halo.d, m.W, m.W, m.W, mx, my, col_alpha(rgba(0x6f, 0x7f, 0x2c), rt_min(1.0f, 0.55f * glow)));
        float r = rt_max(0.9f, px) * 0.5f;
        plate_ring(c, x, y, k, -r, r, rgba(0xb9, 0xc8, 0x6a));
        c.fill_rect(RectF(x + 16.5f * k, y + 1.55f * k, 81.5f * k, 0.7f * k), col_alpha(rgba(0xc9, 0xd5, 0x8c), 0.45f));
    } else {
        // one pixel of rim just inside the edge
        plate_ring(c, x, y, k, 0, px, col_alpha(rgba(0xb9, 0xc8, 0x6a), 0.9f));
    }
    if (glow > 0)
        c.mask(m.glow.d, m.W, m.W, m.W, mx, my, col_alpha(rgba(0xff, 0x74, 0x18), rt_min(1.0f, 0.95f * glow * (sp.full ? 1.0f : 0.7f))));
    // the 4: each piece lit from the top on its own
    Word w4;
    four_build(w4, x, y, k, sp);
    int first = 0;
    for (int i = 0; i < w4.n; i++) {
        const V2* p = w4.p + first;
        float y0 = p[0].y, y1 = p[0].y;
        for (int j = 1; j < w4.counts[i]; j++) { y0 = rt_min(y0, p[j].y); y1 = rt_max(y1, p[j].y); }
        fill_grad3(c, p, &w4.counts[i], 1, rgba(0xff, 0xfa, 0xf0), rgba(0xf4, 0xdc, 0xae), rgba(0xd4, 0x8c, 0x45), 0.5f, y0, y1);
        first += w4.counts[i];
    }
}

// The emblem as an image with alpha, for the in-game badge. The canvas only
// draws onto opaque pixels, so it is drawn on black and on white: where the
// two differ, the background showed through. The margin leaves room for the
// glow on the edge.
void emblem_image(Image& out, int size) {
    Image k, w;
    k.alloc(size, size);
    w.alloc(size, size);
    Canvas c;
    float pad = (float)(size / 16);
    c.bind(k);
    c.clear(rgba(0, 0, 0));
    draw_emblem(c, pad, pad, size - 2 * pad, 1);
    c.bind(w);
    c.clear(rgba(255, 255, 255));
    draw_emblem(c, pad, pad, size - 2 * pad, 1);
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

// ------------------------------------------------------------------ the wordmark
static const float WORD_TRACK = 40, WORD_SPACE = 60;

// The title's orange glow, blurred once per cap height and cached.
struct WordGlow { int cap = 0, pad = 0, W = 0, H = 0; Vec<u8> m; };
static WordGlow g_wordGlow;

static const WordGlow& word_glow(int cap) {
    WordGlow& g = g_wordGlow;
    if (g.cap == cap) return g;
    g.cap = cap;
    float sigma = 0.06f * cap;
    g.pad = (int)f_ceil(3 * sigma) + 2;
    Word w;
    word_build(w, "QUAKE 4", (float)g.pad, (float)g.pad, (float)cap, WORD_TRACK, WORD_SPACE);
    g.W = (int)f_ceil(w.w) + 2 * g.pad;
    g.H = (int)f_ceil(1.15f * cap) + 2 * g.pad;
    Image img;
    img.alloc(g.W, g.H);
    Canvas c;
    c.bind(img);
    c.clear(rgba(0, 0, 0));
    c.fill_path(w.p, w.counts, w.n, rgba(255, 255, 255));
    mask_from(img, g.m);
    blur_sigma(g.m, g.W, g.H, sigma);
    return g;
}

// Big "QUAKE 4 / REBORN" lockup for the home page. Returns its bounds.
RectF draw_wordmark(Canvas& c, float x, float y, float scale, float time) {
    float s = app.s * scale;
    x = f_floor(x + 0.5f);
    float top = y;
    y = f_floor(y + 16 * s + 0.5f);    // the cap line, where a font's would be
    int cap = f_iround(62 * s);
    Word w;
    word_build(w, "QUAKE 4", x, y, (float)cap, WORD_TRACK, WORD_SPACE);
    const WordGlow& g = word_glow(cap);
    c.mask(g.m.d, g.W, g.H, g.W, (int)x - g.pad, (int)y - g.pad, col_alpha(rgba(0xff, 0x74, 0x18), 0.8f));
    const u32 T0 = rgba(0xff, 0xfa, 0xf0), T1 = rgba(0xf4, 0xdc, 0xae), T2 = rgba(0xd4, 0x8c, 0x45);
    fill_grad3(c, w.p, w.counts, w.n, T0, T1, T2, 0.55f, y, y + cap);
    float period = 8.0f;
    float ph = f_fmod(time, period) / period;              // 0..1
    if (ph < 0.3f && app.animations) {
        // a soft vertical band of warm light crossing the letters
        float t = f_smooth(ph / 0.3f);
        float bw = 90 * s;
        float bx = x - bw + (w.w + bw) * t;
        const u32 hot = rgba(0xff, 0xf4, 0xe0);
        const int N = 14;
        for (int k = 0; k < N; k++) {
            float sx0 = bx + bw * k / N, sx1 = bx + bw * (k + 1) / N;
            float tri = 1 - f_abs(2 * (k + 0.5f) / N - 1);
            if (tri < 0.05f) continue;
            float f = tri * tri * 0.8f;
            c.push_clip(RectF(f_floor(sx0), y - 2, f_floor(sx1) - f_floor(sx0), 1.2f * cap));
            fill_grad3(c, w.p, w.counts, w.n, col_lerp(T0, hot, f), col_lerp(T1, hot, f), col_lerp(T2, hot, f), 0.55f, y, y + cap);
            c.pop_clip();
        }
        ui.request_frames();   // smooth while the band moves; the idle rate covers the rest
    }
    // R E B O R N ending under the 4, as on the game's menu with the badge
    // (q4badge.cpp), an olive rule leading in from the left
    Font* sub = font_get(FACE_DISPLAY, f_iround(19 * s), FW_BOLD);
    const char* sb = "REBORN";
    float spread = 13 * s;
    float rw = text_width(sub, sb, spread);
    float sx = x + w.w - rw;
    float ty = y + 1.3f * cap - (sub->ascent - sub->capHeight);   // REBORN's cap line
    float ly = ty + sub->ascent - sub->capHeight * 0.5f;
    float gap = 20 * s;
    c.fill_grad_h(RectF(x + 4 * s, f_floor(ly), sx - x - gap - 10 * s, 2 * s), col_alpha(th::olive, 0), col_alpha(th::olive, 0.85f));
    c.fill_rect(RectF(f_floor(sx - gap - 6 * s), f_floor(ly - 2 * s), f_floor(6 * s), f_floor(6 * s)), th::accent);
    draw_text_glow(c, sub, sx, ty, sb, th::accent, col_alpha(rgba(255, 110, 20), 0.6f), f_iround(10 * s), spread);
    return RectF(x, top, w.w, ty + sub->height - top);
}
