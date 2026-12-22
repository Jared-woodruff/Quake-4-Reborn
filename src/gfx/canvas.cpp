#include "gfx/canvas.h"

RectF rect_intersect(const RectF& a, const RectF& b) {
    float x0 = rt_max(a.x, b.x), y0 = rt_max(a.y, b.y);
    float x1 = rt_min(a.r(), b.r()), y1 = rt_min(a.b(), b.b());
    return RectF(x0, y0, rt_max(0.0f, x1 - x0), rt_max(0.0f, y1 - y0));
}

// ============================================================ colours
u32 col_alpha(u32 c, float mul) {
    int a = f_iround(col_a(c) * mul);
    return (c & 0xFFFFFF) | ((u32)rt_clamp(a, 0, 255) << 24);
}
u32 col_with_alpha(u32 c, int a) { return (c & 0xFFFFFF) | ((u32)rt_clamp(a, 0, 255) << 24); }
u32 col_lerp(u32 a, u32 b, float t) {
    t = f_clamp01(t);
    int ti = f_iround(t * 256);
    auto ch = [&](int s) { int x = (a >> s) & 255, y = (b >> s) & 255; return (u32)((x * (256 - ti) + y * ti) >> 8) << s; };
    return ch(24) | ch(16) | ch(8) | ch(0);
}
u32 col_mul(u32 c, float k) {
    int r = rt_min(255, f_iround(col_r(c) * k)), g = rt_min(255, f_iround(col_g(c) * k)), b = rt_min(255, f_iround(col_b(c) * k));
    return rgba(rt_max(0, r), rt_max(0, g), rt_max(0, b), col_a(c));
}
static int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = to_lower(c);
    return (c >= 'a' && c <= 'f') ? c - 'a' + 10 : 0;
}
u32 col_hex(const char* s) {
    if (*s == '#') s++;
    int n = str_len(s);
    int v[8] = { 0, 0, 0, 0, 0, 0, 15, 15 };
    for (int i = 0; i < n && i < 8; i++) v[i] = hexv(s[i]);
    return rgba(v[0] * 16 + v[1], v[2] * 16 + v[3], v[4] * 16 + v[5], n >= 8 ? v[6] * 16 + v[7] : 255);
}

// ============================================================ pixel ops
static inline void blend_px(u32* d, u32 c, u32 a) {   // a: 0..256
    u32 dst = *d, ia = 256 - a;
    u32 rb = (((c & 0xFF00FF) * a + (dst & 0xFF00FF) * ia) >> 8) & 0xFF00FF;
    u32 g = (((c & 0x00FF00) * a + (dst & 0x00FF00) * ia) >> 8) & 0x00FF00;
    *d = 0xFF000000u | rb | g;
}
static inline void add_px(u32* d, u32 c, u32 a) {
    u32 dst = *d;
    u32 rb = (dst & 0xFF00FF) + ((((c & 0xFF00FF) * a) >> 8) & 0xFF00FF);
    u32 g = (dst & 0x00FF00) + ((((c & 0x00FF00) * a) >> 8) & 0x00FF00);
    u32 ov = rb & 0x01000100;
    rb = (rb | (ov - (ov >> 8))) & 0xFF00FF;
    u32 og = g & 0x00010000;
    g = (g | (og - (og >> 8))) & 0x00FF00;
    *d = 0xFF000000u | rb | g;
}
static inline void put(u32* d, u32 c, u32 a, bool add) {
    if (!a) return;
    if (add) add_px(d, c, a);
    else if (a >= 256) *d = c | 0xFF000000u;
    else blend_px(d, c, a);
}
// Coverage times alpha (0..256) as put()'s alpha, rounded half up. A float to u32 cast
// calls the x87 helper _ftol2 (SSE1 converts only to 32-bit signed int), which switches
// the FPU's rounding mode twice per pixel; f_itrunc is one instruction. The cast's sum
// ran in the x87's double precision, so a few edge pixels in a million come out one
// step brighter or darker. Anything below zero, or NaN, gives 0, as NaN did before.
static inline u32 cov_alpha(float a) { int i = f_itrunc(a + 0.5f); return i > 0 ? (u32)i : 0; }

// ============================================================ canvas basics
void Canvas::bind(u32* p, int W, int H) {
    px = p; w = W; h = H;
    cx0 = cy0 = 0; cx1 = W; cy1 = H;
    clipStack.clear();
}

void Canvas::push_clip(const RectF& r) {
    clipStack.push(clip_rect());
    RectF c = rect_intersect(clip_rect(), r);
    if (c.w <= 0 || c.h <= 0) { cx1 = cx0; cy1 = cy0; return; }   // nothing in common: an empty clip
    cx0 = rt_clamp(f_ifloor(c.x), 0, w);
    cy0 = rt_clamp(f_ifloor(c.y), 0, h);
    cx1 = rt_clamp((int)f_ceil(c.r()), cx0, w);
    cy1 = rt_clamp((int)f_ceil(c.b()), cy0, h);
}

void Canvas::pop_clip() {
    if (clipStack.empty()) { cx0 = cy0 = 0; cx1 = w; cy1 = h; return; }
    RectF c = clipStack.back();
    clipStack.pop();
    cx0 = (int)c.x; cy0 = (int)c.y; cx1 = (int)c.r(); cy1 = (int)c.b();
}

void Canvas::clear(u32 c) {
    for (int y = cy0; y < cy1; y++) {
        u32* row = px + y * w;
        for (int x = cx0; x < cx1; x++) row[x] = c | 0xFF000000u;
    }
}

// Horizontal span [x0, x1) on row y with fractional ends; rowCov in 0..1.
static void span(Canvas& cv, int y, float x0, float x1, float rowCov, u32 c, bool add) {
    if (y < cv.cy0 || y >= cv.cy1 || rowCov <= 0) return;
    x0 = rt_max(x0, (float)cv.cx0);
    x1 = rt_min(x1, (float)cv.cx1);
    if (x1 <= x0) return;
    float ca = col_a(c) * rowCov;    // 0..255
    u32* row = cv.px + y * cv.w;
    int ix0 = f_ifloor(x0), ix1 = f_ifloor(x1);
    if (ix0 == ix1) {
        put(row + ix0, c, (u32)f_iround((x1 - x0) * ca * (256.0f / 255.0f)), add);
        return;
    }
    float left = (float)(ix0 + 1) - x0;
    put(row + ix0, c, (u32)f_iround(left * ca * (256.0f / 255.0f)), add);
    u32 a = (u32)f_iround(ca * (256.0f / 255.0f));
    if (a >= 256 && !add) for (int x = ix0 + 1; x < ix1; x++) row[x] = c | 0xFF000000u;
    else if (a && add) for (int x = ix0 + 1; x < ix1; x++) add_px(row + x, c, a);
    else if (a) {   // blend_px with the colour's share worked out once
        u32 crb = (c & 0xFF00FF) * a, cg = (c & 0x00FF00) * a, ia = 256 - a;
        for (u32 *d = row + ix0 + 1, *e = row + ix1; d < e; d++) {
            u32 v = *d;
            *d = 0xFF000000u | (((crb + (v & 0xFF00FF) * ia) >> 8) & 0xFF00FF) | (((cg + (v & 0x00FF00) * ia) >> 8) & 0x00FF00);
        }
    }
    float right = x1 - (float)ix1;
    if (right > 0 && ix1 < cv.cx1) put(row + ix1, c, (u32)f_iround(right * ca * (256.0f / 255.0f)), add);
}

// Panels, outlines and 1 px lines go on whole pixels. At 125 % most of them
// would start or end between two, where a 1 px edge is two dim rows.
static RectF snapped(const RectF& r) {
    float x = f_floor(r.x + 0.5f), y = f_floor(r.y + 0.5f);
    return RectF(x, y, f_floor(r.r() + 0.5f) - x, f_floor(r.b() + 0.5f) - y);
}

static void rect_impl(Canvas& cv, RectF r, u32 top, u32 bottom, bool grad, bool add) {
    if (r.w == 1) r.x = f_floor(r.x + 0.5f);
    if (r.h == 1) r.y = f_floor(r.y + 0.5f);
    if (r.w <= 0 || r.h <= 0) return;
    float y0 = rt_max(r.y, (float)cv.cy0), y1 = rt_min(r.b(), (float)cv.cy1);
    if (y1 <= y0) return;
    int iy0 = f_ifloor(y0), iy1 = (int)f_ceil(y1);
    for (int y = iy0; y < iy1; y++) {
        float cov = rt_min((float)y + 1, y1) - rt_max((float)y, y0);
        u32 c = grad ? col_lerp(top, bottom, ((float)y + 0.5f - r.y) / r.h) : top;
        span(cv, y, r.x, r.r(), cov, c, add);
    }
}

void Canvas::fill_rect(const RectF& r, u32 c) { if (col_a(c)) rect_impl(*this, r, c, c, false, false); }
void Canvas::fill_rect_add(const RectF& r, u32 c) { if (col_a(c)) rect_impl(*this, r, c, c, false, true); }
void Canvas::fill_grad_v(const RectF& r, u32 t, u32 b) { rect_impl(*this, r, t, b, true, false); }

void Canvas::fill_grad_h(const RectF& r0, u32 l, u32 rr) {
    RectF r = r0;
    if (r.h == 1) r.y = f_floor(r.y + 0.5f);
    RectF c = rect_intersect(r, clip_rect());
    if (c.w <= 0 || c.h <= 0) return;
    int ix0 = f_ifloor(c.x), ix1 = (int)f_ceil(c.r());
    int iy0 = f_ifloor(c.y), iy1 = (int)f_ceil(c.b());
    int n = ix1 - ix0;
    // colour and alpha (0..256, with edge coverage) per column, then plain rows
    static Vec<u32> cols;
    static Vec<u16> alphas;
    cols.resize(n);
    alphas.resize(n);
    for (int i = 0; i < n; i++) {
        float x = (float)(ix0 + i);
        float cov = rt_min(x + 1, c.r()) - rt_max(x, c.x);
        u32 col = col_lerp(l, rr, (x + 0.5f - r.x) / r.w);
        cols[i] = col;
        alphas[i] = (u16)rt_clamp(f_iround(col_a(col) * cov * (256.0f / 255.0f)), 0, 256);
    }
    for (int y = iy0; y < iy1; y++) {
        int rowCov = rt_clamp(f_iround((rt_min((float)y + 1, c.b()) - rt_max((float)y, c.y)) * 256.0f), 0, 256);
        if (!rowCov) continue;
        u32* row = px + y * w + ix0;
        for (int i = 0; i < n; i++) {
            u32 a = ((u32)alphas[i] * (u32)rowCov) >> 8;
            if (a) put(row + i, cols[i], a, false);
        }
    }
}

void Canvas::stroke_rect(const RectF& r0, float th, u32 c) {
    RectF r = snapped(r0);
    fill_rect(RectF(r.x, r.y, r.w, th), c);
    fill_rect(RectF(r.x, r.b() - th, r.w, th), c);
    fill_rect(RectF(r.x, r.y + th, th, r.h - 2 * th), c);
    fill_rect(RectF(r.r() - th, r.y + th, th, r.h - 2 * th), c);
}

// ============================================================ polygon rasterizer
// Signed-area accumulation (font-rs): each edge deposits its exact area
// contribution into a buffer; a running sum along each row gives coverage.
struct Raster {
    float* a; int bw, bh;
    // Edges that cross the left or right side of the buffer are cut there, so
    // each row still gets its exact area.
    void line(float x0, float y0, float x1, float y1) {
        float ax = x0, ay = y0;
        for (int k = 0; k < 2; k++) {
            float c = (k == 0) == (x0 < x1) ? 0.0f : (float)bw;
            if ((ax < c && x1 > c) || (ax > c && x1 < c)) {
                float ym = y0 + (c - x0) * (y1 - y0) / (x1 - x0);
                edge(ax, ay, c, ym);
                ax = c; ay = ym;
            }
        }
        edge(ax, ay, x1, y1);
    }
    void edge(float x0, float y0, float x1, float y1) {
        if (y0 == y1) return;
        float dir = 1;
        if (y0 > y1) { dir = -1; float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
        float dxdy = (x1 - x0) / (y1 - y0);
        float x = x0;
        int ys = y0 < 0 ? 0 : (int)y0;
        if (y0 < 0) x -= y0 * dxdy;
        int ye = rt_min(bh, (int)f_ceil(y1));
        for (int y = ys; y < ye; y++) {
            float* row = a + y * (bw + 2);
            float dy = rt_min((float)y + 1, y1) - rt_max((float)y, y0);
            float xnext = x + dxdy * dy;
            float d = dy * dir;
            float xa = rt_clamp(x, 0.0f, (float)bw), xb = rt_clamp(xnext, 0.0f, (float)bw);
            float lo = xa < xb ? xa : xb, hi = xa < xb ? xb : xa;
            float lof = f_floor(lo);
            int loi = (int)lof;
            float hic = f_ceil(hi);
            int hii = (int)hic;
            if (hii <= loi + 1) {
                float xmf = 0.5f * (xa + xb) - lof;
                row[loi] += d - d * xmf;
                row[loi + 1] += d * xmf;
            } else {
                float s = 1.0f / (hi - lo);
                float x0f = lo - lof;
                float a0 = 0.5f * s * (1 - x0f) * (1 - x0f);
                float x1f = hi - hic + 1;
                float am = 0.5f * s * x1f * x1f;
                row[loi] += d * a0;
                if (hii == loi + 2) {
                    row[loi + 1] += d * (1 - a0 - am);
                } else {
                    float a1 = s * (1.5f - x0f);
                    row[loi + 1] += d * (a1 - a0);
                    for (int xi = loi + 2; xi < hii - 1; xi++) row[xi] += d * s;
                    float a2 = a1 + (float)(hii - loi - 3) * s;
                    row[hii - 1] += d * (1 - a2 - am);
                }
                row[hii] += d * am;
            }
            x = xnext;
        }
    }
};

static void path_fill(Canvas& cv, const V2* p, const int* counts, int ncont, u32 top, u32 bottom,
                      float gy0, float gy1, bool grad, bool add) {
    int total = 0;
    for (int i = 0; i < ncont; i++) total += counts[i];
    if (total < 3) return;
    float minx = p[0].x, maxx = p[0].x, miny = p[0].y, maxy = p[0].y;
    for (int i = 1; i < total; i++) {
        minx = rt_min(minx, p[i].x); maxx = rt_max(maxx, p[i].x);
        miny = rt_min(miny, p[i].y); maxy = rt_max(maxy, p[i].y);
    }
    int bx0 = rt_max(cv.cx0, f_ifloor(minx)), by0 = rt_max(cv.cy0, f_ifloor(miny));
    int bx1 = rt_min(cv.cx1, (int)f_ceil(maxx)), by1 = rt_min(cv.cy1, (int)f_ceil(maxy));
    if (bx1 <= bx0 || by1 <= by0) return;
    int bw = bx1 - bx0, bh = by1 - by0;
    int need = (bw + 2) * bh;
    if (cv.acc.n < need) cv.acc.resize(need);
    memset(cv.acc.d, 0, sizeof(float) * need);
    Raster r = { cv.acc.d, bw, bh };
    int base = 0;
    for (int c = 0; c < ncont; c++) {
        int n = counts[c];
        for (int i = 0; i < n; i++) {
            const V2& a = p[base + i];
            const V2& b = p[base + (i + 1) % n];
            r.line(a.x - bx0, a.y - by0, b.x - bx0, b.y - by0);
        }
        base += n;
    }
    for (int y = 0; y < bh; y++) {
        float* row = cv.acc.d + y * (bw + 2);
        u32* dst = cv.px + (by0 + y) * cv.w + bx0;
        u32 c = top;
        if (grad) c = col_lerp(top, bottom, ((float)(by0 + y) + 0.5f - gy0) / rt_max(1.0f, gy1 - gy0));
        float ca = col_a(c) * (256.0f / 255.0f);
        float s = 0;
        for (int x = 0; x < bw; x++) {
            s += row[x];
            float cov = s < 0 ? -s : s;
            if (cov < 0.002f) continue;
            if (cov > 1) cov = 1;
            put(dst + x, c, cov_alpha(cov * ca), add);
        }
    }
}

void Canvas::fill_poly(const V2* p, int n, u32 c, bool additive) {
    if (col_a(c)) path_fill(*this, p, &n, 1, c, c, 0, 1, false, additive);
}

void Canvas::fill_poly_grad_v(const V2* p, int n, u32 top, u32 bottom, float y0, float y1) {
    path_fill(*this, p, &n, 1, top, bottom, y0, y1, true, false);
}

void Canvas::fill_path(const V2* p, const int* counts, int ncont, u32 c) {
    if (col_a(c)) path_fill(*this, p, counts, ncont, c, c, 0, 1, false, false);
}

void Canvas::fill_path_grad_v(const V2* p, const int* counts, int ncont, u32 top, u32 bottom, float y0, float y1) {
    path_fill(*this, p, counts, ncont, top, bottom, y0, y1, true, false);
}

void Canvas::line(float x0, float y0, float x1, float y1, float th, u32 c) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = f_sqrt(dx * dx + dy * dy);
    if (len < 1e-4f) return;
    float nx = -dy / len * th * 0.5f, ny = dx / len * th * 0.5f;
    V2 q[4] = { { x0 + nx, y0 + ny }, { x1 + nx, y1 + ny }, { x1 - nx, y1 - ny }, { x0 - nx, y0 - ny } };
    fill_poly(q, 4, c);
}

void Canvas::stroke_poly(const V2* p, int n, float th, u32 c, bool closed) {
    int segs = closed ? n : n - 1;
    for (int i = 0; i < segs; i++) {
        const V2& a = p[i];
        const V2& b = p[(i + 1) % n];
        line(a.x, a.y, b.x, b.y, th, c);
    }
}

// ============================================================ rounded rects
static inline float rr_dist(float px, float py, float cx, float cy, float hw, float hh, float rad) {
    float qx = f_abs(px - cx) - (hw - rad), qy = f_abs(py - cy) - (hh - rad);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float outside = (ox > 0 || oy > 0) ? f_sqrt(ox * ox + oy * oy) : 0;
    float inside = rt_min(rt_max(qx, qy), 0.0f);
    return outside + inside - rad;
}

static void rrect_impl(Canvas& cv, const RectF& r, float rad, u32 top, u32 bottom, bool grad) {
    if (r.w <= 0 || r.h <= 0) return;
    rad = rt_min(rad, rt_min(r.w, r.h) * 0.5f);
    if (rad < 0.5f) { if (grad) cv.fill_grad_v(r, top, bottom); else cv.fill_rect(r, top); return; }
    float cx = r.cx(), cy = r.cy(), hw = r.w * 0.5f, hh = r.h * 0.5f;
    int iy0 = rt_max(cv.cy0, f_ifloor(r.y)), iy1 = rt_min(cv.cy1, (int)f_ceil(r.b()));
    int ix0 = rt_max(cv.cx0, f_ifloor(r.x)), ix1 = rt_min(cv.cx1, (int)f_ceil(r.r()));
    for (int y = iy0; y < iy1; y++) {
        float py = (float)y + 0.5f;
        u32 c = grad ? col_lerp(top, bottom, (py - r.y) / r.h) : top;
        if (py > r.y + rad + 0.5f && py < r.b() - rad - 0.5f) {
            span(cv, y, r.x, r.r(), 1.0f, c, false);
            continue;
        }
        float ca = col_a(c) * (256.0f / 255.0f);
        u32* row = cv.px + y * cv.w;
        for (int x = ix0; x < ix1; x++) {
            float d = rr_dist((float)x + 0.5f, py, cx, cy, hw, hh, rad);
            float cov = 0.5f - d;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            put(row + x, c, cov_alpha(cov * ca), false);
        }
    }
}

void Canvas::fill_rrect(const RectF& r, float rad, u32 c) { if (col_a(c)) rrect_impl(*this, r, rad, c, c, false); }
void Canvas::fill_rrect_grad_v(const RectF& r, float rad, u32 t, u32 b) { rrect_impl(*this, r, rad, t, b, true); }

void Canvas::stroke_rrect(const RectF& r, float rad, float th, u32 c) {
    if (!col_a(c) || r.w <= 0 || r.h <= 0) return;
    rad = rt_min(rad, rt_min(r.w, r.h) * 0.5f);
    float cx = r.cx(), cy = r.cy(), hw = r.w * 0.5f, hh = r.h * 0.5f;
    float irad = rt_max(0.0f, rad - th);
    int iy0 = rt_max(cy0, f_ifloor(r.y)), iy1 = rt_min(cy1, (int)f_ceil(r.b()));
    int ix0 = rt_max(cx0, f_ifloor(r.x)), ix1 = rt_min(cx1, (int)f_ceil(r.r()));
    float ca = col_a(c) * (256.0f / 255.0f);
    int edge = (int)f_ceil(rt_max(rad, th)) + 2;
    for (int y = iy0; y < iy1; y++) {
        float py = (float)y + 0.5f;
        u32* row = px + y * w;
        bool middle = py > r.y + edge && py < r.b() - edge;
        for (int x = ix0; x < ix1; x++) {
            if (middle && x == ix0 + edge && ix1 - edge > x) { x = ix1 - edge - 1; continue; }   // skip the empty middle
            float fx = (float)x + 0.5f;
            float d = rr_dist(fx, py, cx, cy, hw, hh, rad);
            float din = rr_dist(fx, py, cx, cy, hw - th, hh - th, irad);
            float cov = f_clamp01(0.5f - d) - f_clamp01(0.5f - din);
            if (cov <= 0.002f) continue;
            put(row + x, c, cov_alpha(cov * ca), false);
        }
    }
}

void Canvas::fill_circle(float x, float y, float rad, u32 c, bool additive) {
    if (!col_a(c) || rad <= 0) return;
    int iy0 = rt_max(cy0, f_ifloor(y - rad - 1)), iy1 = rt_min(cy1, (int)f_ceil(y + rad + 1));
    int ix0 = rt_max(cx0, f_ifloor(x - rad - 1)), ix1 = rt_min(cx1, (int)f_ceil(x + rad + 1));
    float ca = col_a(c) * (256.0f / 255.0f);
    for (int j = iy0; j < iy1; j++) {
        float dy = (float)j + 0.5f - y;
        u32* row = px + j * w;
        for (int i = ix0; i < ix1; i++) {
            float dx = (float)i + 0.5f - x;
            float cov = rad + 0.5f - f_sqrt(dx * dx + dy * dy);
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            put(row + i, c, cov_alpha(cov * ca), additive);
        }
    }
}

void Canvas::stroke_circle(float x, float y, float rad, float th, u32 c) {
    arc(x, y, rad, th, 0, 2 * PI_F + 0.01f, c);
}

void Canvas::arc(float x, float y, float rad, float th, float a0, float a1, u32 c) {
    if (!col_a(c)) return;
    float ro = rad + th * 0.5f + 1;
    int iy0 = rt_max(cy0, f_ifloor(y - ro)), iy1 = rt_min(cy1, (int)f_ceil(y + ro));
    int ix0 = rt_max(cx0, f_ifloor(x - ro)), ix1 = rt_min(cx1, (int)f_ceil(x + ro));
    float ca = col_a(c) * (256.0f / 255.0f);
    bool full = a1 - a0 >= 2 * PI_F;
    for (int j = iy0; j < iy1; j++) {
        float dy = (float)j + 0.5f - y;
        u32* row = px + j * w;
        for (int i = ix0; i < ix1; i++) {
            float dx = (float)i + 0.5f - x;
            float dist = f_sqrt(dx * dx + dy * dy);
            float cov = th * 0.5f + 0.5f - f_abs(dist - rad);
            if (cov <= 0) continue;
            if (!full) {
                float ang = f_atan2(dy, dx);       // -pi..pi, 0 = +x, clockwise on screen
                float t = f_fmod(ang - a0 + 4 * PI_F, 2 * PI_F);
                if (t > a1 - a0) continue;
            }
            if (cov > 1) cov = 1;
            put(row + i, c, cov_alpha(cov * ca), false);
        }
    }
}

// ============================================================ chamfered panels
static int chamfer_pts(const RectF& r, float cut, int corners, V2* p) {
    int n = 0;
    float x0 = r.x, y0 = r.y, x1 = r.r(), y1 = r.b();
    cut = rt_min(cut, rt_min(r.w, r.h) * 0.5f);
    if (corners & 1) { p[n++] = { x0, y0 + cut }; p[n++] = { x0 + cut, y0 }; } else p[n++] = { x0, y0 };
    if (corners & 2) { p[n++] = { x1 - cut, y0 }; p[n++] = { x1, y0 + cut }; } else p[n++] = { x1, y0 };
    if (corners & 4) { p[n++] = { x1, y1 - cut }; p[n++] = { x1 - cut, y1 }; } else p[n++] = { x1, y1 };
    if (corners & 8) { p[n++] = { x0 + cut, y1 }; p[n++] = { x0, y1 - cut }; } else p[n++] = { x0, y1 };
    return n;
}

static void chamfer_fill(Canvas& cv, const RectF& r0, float cut, u32 top, u32 bottom, bool grad, int corners) {
    RectF r = snapped(r0);
    if (r.w <= 0 || r.h <= 0) return;
    cut = rt_min(cut, rt_min(r.w, r.h) * 0.5f);
    // bands with diagonal corners go through the rasterizer, the middle is spans
    float yt = f_ceil(r.y + cut), yb = f_floor(r.b() - cut);
    if (yb <= yt || cut < 0.5f) {
        V2 p[8];
        int n = chamfer_pts(r, cut, corners, p);
        path_fill(cv, p, &n, 1, top, bottom, r.y, r.b(), grad, false);
        return;
    }
    V2 p[8];
    int n = chamfer_pts(r, cut, corners, p);
    float top0 = f_floor(r.y) - 1;   // whole numbers: the bands must not overlap
    cv.push_clip(RectF(r.x - 1, top0, r.w + 2, yt - top0));
    path_fill(cv, p, &n, 1, top, bottom, r.y, r.b(), grad, false);
    cv.pop_clip();
    cv.push_clip(RectF(r.x - 1, yb, r.w + 2, r.b() - yb + 1));
    path_fill(cv, p, &n, 1, top, bottom, r.y, r.b(), grad, false);
    cv.pop_clip();
    for (int y = (int)yt; y < (int)yb; y++) {
        u32 c = grad ? col_lerp(top, bottom, ((float)y + 0.5f - r.y) / r.h) : top;
        span(cv, y, r.x, r.r(), 1.0f, c, false);
    }
}

void Canvas::fill_chamfer(const RectF& r, float cut, u32 c, int corners) { if (col_a(c)) chamfer_fill(*this, r, cut, c, c, false, corners); }
void Canvas::fill_chamfer_grad_v(const RectF& r, float cut, u32 t, u32 b, int corners) { chamfer_fill(*this, r, cut, t, b, true, corners); }

void Canvas::stroke_chamfer(const RectF& r0, float cut, float th, u32 c, int corners) {
    if (!col_a(c)) return;
    RectF r = snapped(r0);
    // outer contour + inner contour (reversed): exact ring coverage
    V2 p[16];
    int n0 = chamfer_pts(r, cut, corners, p);
    RectF in = r.inset(th);
    float icut = rt_max(0.0f, cut - th * 0.58578644f);   // 2 - sqrt(2): the cut edges stay th wide
    V2 q[8];
    int n1 = chamfer_pts(in, icut, corners, q);
    for (int i = 0; i < n1; i++) p[n0 + i] = q[n1 - 1 - i];
    int counts[2] = { n0, n1 };
    // rasterize in horizontal strips so the accumulation buffer stays small
    float y = f_floor(r.y) - 1;    // integer strips: clips must not overlap
    while (y < r.b() + 1) {
        float hgt = (y < r.y + cut + th + 2 || y > r.b() - cut - th - 4) ? 8.0f : rt_max(8.0f, f_floor(r.b() - cut - th - 4 - y));
        push_clip(RectF(r.x - 1, y, r.w + 2, hgt));
        if (y < r.y + cut + th + 2 || y + hgt > r.b() - cut - th - 4) {
            path_fill(*this, p, counts, 2, c, c, 0, 1, false, false);
        } else {   // middle strip: only the two vertical edges
            fill_rect(RectF(r.x, y, th, hgt), c);
            fill_rect(RectF(r.r() - th, y, th, hgt), c);
        }
        pop_clip();
        y += hgt;
    }
}

// ============================================================ shadows / glows
static void soft_rect(Canvas& cv, const RectF& r, float rad, float blur, u32 c, bool add) {
    if (!col_a(c) || blur <= 0) return;
    RectF o = r.inset(-blur);
    float cx = r.cx(), cy = r.cy(), hw = r.w * 0.5f, hh = r.h * 0.5f;
    rad = rt_min(rad, rt_min(hw, hh));
    int iy0 = rt_max(cv.cy0, f_ifloor(o.y)), iy1 = rt_min(cv.cy1, (int)f_ceil(o.b()));
    int ix0 = rt_max(cv.cx0, f_ifloor(o.x)), ix1 = rt_min(cv.cx1, (int)f_ceil(o.r()));
    float ca = col_a(c) * (256.0f / 255.0f);
    float inv = 1.0f / blur;
    for (int y = iy0; y < iy1; y++) {
        float py = (float)y + 0.5f;
        u32* row = cv.px + y * cv.w;
        bool inRows = py > r.y + rad && py < r.b() - rad;
        for (int x = ix0; x < ix1; x++) {
            float fx = (float)x + 0.5f;
            if (inRows && fx > r.x && fx < r.r()) {   // outside only: jump past the rectangle
                int nx = (int)f_ceil(r.r() - 0.5f) - 1;
                if (nx > x) x = nx;
                continue;
            }
            float d = rr_dist(fx, py, cx, cy, hw, hh, rad);
            if (d <= 0 || d >= blur) continue;
            float t = 1 - d * inv;
            float a = t * t * t;   // fast falloff
            put(row + x, c, cov_alpha(a * ca), add);
        }
    }
}

void Canvas::shadow_rect(const RectF& r, float rad, float blur, u32 c) { soft_rect(*this, r, rad, blur, c, false); }
void Canvas::glow_rect(const RectF& r, float blur, u32 c) { soft_rect(*this, r, 0, blur, c, true); }

// ============================================================ images
void Canvas::blit(const Image& img, int x, int y, int alpha) {
    int sx0 = rt_max(0, cx0 - x), sy0 = rt_max(0, cy0 - y);
    int sx1 = rt_min(img.w, cx1 - x), sy1 = rt_min(img.h, cy1 - y);
    for (int j = sy0; j < sy1; j++) {
        const u32* s = img.row(j);
        u32* d = px + (y + j) * w + x;
        for (int i = sx0; i < sx1; i++) {
            u32 a = ((s[i] >> 24) * (u32)alpha) >> 8;
            if (a) put(d + i, s[i], a + (a >> 7), false);
        }
    }
}

void Canvas::blit_rect(const Image& img, int sx, int sy, int sw, int sh, int dx, int dy) {
    for (int j = 0; j < sh; j++) {
        int ty = dy + j, syy = sy + j;
        if (ty < cy0 || ty >= cy1 || syy < 0 || syy >= img.h) continue;
        int x0 = rt_max(cx0, dx), x1 = rt_min(cx1, dx + sw);
        if (x1 <= x0) continue;
        int srcx = sx + (x0 - dx);
        if (srcx < 0 || srcx + (x1 - x0) > img.w) continue;
        memcpy(px + ty * w + x0, img.row(syy) + srcx, (x1 - x0) * 4);
    }
}

void Canvas::blit_scaled(const Image& img, const RectF& dst, int alpha, bool additive) {
    if (!img.ok() || dst.w <= 0 || dst.h <= 0) return;
    RectF c = rect_intersect(dst, clip_rect());
    if (c.w <= 0 || c.h <= 0) return;
    int x0 = f_ifloor(c.x), y0 = f_ifloor(c.y), x1 = (int)f_ceil(c.r()), y1 = (int)f_ceil(c.b());
    // 16.16 fixed point source coordinates of pixel centres
    int stepx = (int)((float)img.w / dst.w * 65536.0f), stepy = (int)((float)img.h / dst.h * 65536.0f);
    int ox = (int)((((float)x0 + 0.5f - dst.x) * img.w / dst.w - 0.5f) * 65536.0f);
    int oy = (int)((((float)y0 + 0.5f - dst.y) * img.h / dst.h - 0.5f) * 65536.0f);
    for (int y = y0, fy = oy; y < y1; y++, fy += stepy) {
        int sy = fy >> 16, wy = (fy >> 8) & 255;
        if (fy < 0) { sy = 0; wy = 0; }
        int sy1 = rt_min(sy + 1, img.h - 1);
        sy = rt_min(sy, img.h - 1);
        const u32* r0 = img.row(sy);
        const u32* r1 = img.row(sy1);
        u32* d = px + y * w;
        for (int x = x0, fx = ox; x < x1; x++, fx += stepx) {
            int sx = fx >> 16, wx = (fx >> 8) & 255;
            if (fx < 0) { sx = 0; wx = 0; }
            int sx1 = rt_min(sx + 1, img.w - 1);
            sx = rt_min(sx, img.w - 1);
            u32 p00 = r0[sx], p01 = r0[sx1], p10 = r1[sx], p11 = r1[sx1];
            u32 out = 0;
            for (int s = 0; s < 32; s += 8) {
                int a = (p00 >> s) & 255, b = (p01 >> s) & 255, cc = (p10 >> s) & 255, dd = (p11 >> s) & 255;
                int top = a * 256 + (b - a) * wx, bot = cc * 256 + (dd - cc) * wx;
                int v = (top * 256 + (bot - top) * wy) >> 16;
                out |= (u32)rt_clamp(v, 0, 255) << s;
            }
            u32 a = ((out >> 24) * (u32)alpha) >> 8;
            if (a) put(d + x, out, a + (a >> 7), additive);
        }
    }
}

void Canvas::mask(const u8* m, int mw, int mh, int pitch, int x, int y, u32 c, bool additive) {
    int ca = col_a(c);
    if (!ca) return;
    int sx0 = rt_max(0, cx0 - x), sy0 = rt_max(0, cy0 - y);
    int sx1 = rt_min(mw, cx1 - x), sy1 = rt_min(mh, cy1 - y);
    for (int j = sy0; j < sy1; j++) {
        const u8* s = m + j * pitch;
        u32* d = px + (y + j) * w + x;
        for (int i = sx0; i < sx1; i++) {
            u32 a = s[i];
            if (!a) continue;
            a = (a * (u32)ca) / 255;
            put(d + i, c, a + (a >> 7), additive);
        }
    }
}

void Canvas::darken(const RectF& r, float amount) {
    RectF c = rect_intersect(r, clip_rect());
    if (c.w <= 0 || c.h <= 0) return;
    u32 k = (u32)(256 - rt_clamp(f_iround(amount * 256), 0, 256));
    int x0 = f_ifloor(c.x), x1 = (int)f_ceil(c.r()), y0 = f_ifloor(c.y), y1 = (int)f_ceil(c.b());
    for (int y = y0; y < y1; y++) {
        u32* p = px + y * w + x0;
        u32* end = px + y * w + x1;
        for (; p < end; p++) {
            u32 v = *p;
            *p = 0xFF000000u | ((((v & 0xFF00FF) * k) >> 8) & 0xFF00FF) | ((((v & 0x00FF00) * k) >> 8) & 0x00FF00);
        }
    }
}

// ============================================================ image ops
void img_box_blur(Image& img, int radius, int passes) {
    if (radius < 1 || !img.ok()) return;
    int W = img.w, H = img.h, n = rt_max(W, H);
    Vec<u32> tmp;
    tmp.resize(n);
    int div = radius * 2 + 1;
    for (int pass = 0; pass < passes; pass++) {
        for (int dir = 0; dir < 2; dir++) {
            int lines = dir == 0 ? H : W, len = dir == 0 ? W : H;
            for (int l = 0; l < lines; l++) {
                u32* base = dir == 0 ? img.row(l) : img.px.d + l;
                int step = dir == 0 ? 1 : W;
                u32 sa = 0, sr = 0, sg = 0, sb = 0;
                for (int i = -radius; i <= radius; i++) {
                    u32 v = base[rt_clamp(i, 0, len - 1) * step];
                    sa += v >> 24; sr += (v >> 16) & 255; sg += (v >> 8) & 255; sb += v & 255;
                }
                for (int i = 0; i < len; i++) {
                    tmp[i] = ((sa / div) << 24) | ((sr / div) << 16) | ((sg / div) << 8) | (sb / div);
                    u32 out = base[rt_clamp(i - radius, 0, len - 1) * step];
                    u32 in = base[rt_clamp(i + radius + 1, 0, len - 1) * step];
                    sa += (in >> 24) - (out >> 24);
                    sr += ((in >> 16) & 255) - ((out >> 16) & 255);
                    sg += ((in >> 8) & 255) - ((out >> 8) & 255);
                    sb += (in & 255) - (out & 255);
                }
                for (int i = 0; i < len; i++) base[i * step] = tmp[i];
            }
        }
    }
}

void mask_box_blur(Vec<u8>& m, int W, int H, int radius, int passes) {
    if (radius < 1) return;
    Vec<u8> tmp;
    tmp.resize(rt_max(W, H));
    int div = radius * 2 + 1;
    for (int pass = 0; pass < passes; pass++) {
        for (int dir = 0; dir < 2; dir++) {
            int lines = dir == 0 ? H : W, len = dir == 0 ? W : H;
            for (int l = 0; l < lines; l++) {
                u8* base = dir == 0 ? m.d + l * W : m.d + l;
                int step = dir == 0 ? 1 : W;
                int s = 0;
                for (int i = -radius; i <= radius; i++) s += base[rt_clamp(i, 0, len - 1) * step];
                for (int i = 0; i < len; i++) {
                    tmp[i] = (u8)(s / div);
                    s += base[rt_clamp(i + radius + 1, 0, len - 1) * step] - base[rt_clamp(i - radius, 0, len - 1) * step];
                }
                for (int i = 0; i < len; i++) base[i * step] = tmp[i];
            }
        }
    }
}

// The source pixels each destination pixel covers and how much of each, in 1/256.
struct BoxTaps { int most; Vec<int> first, count, w; };
static void box_taps(float start, float len, int in, int out, BoxTaps& t) {
    t.most = (int)f_ceil(len / out) + 1;
    t.first.resize(out);
    t.count.resize(out);
    t.w.resize(out * t.most);
    for (int i = 0; i < out; i++) {
        float a = rt_clamp(start + len * i / out, 0.0f, (float)in), b = rt_clamp(start + len * (i + 1) / out, 0.0f, (float)in);
        int i0 = rt_min((int)a, in - 1), n = rt_clamp((int)f_ceil(b) - i0, 1, t.most), left = 256;
        for (int k = 0; k < n; k++) {
            float part = rt_min(b, i0 + k + 1.0f) - rt_max(a, (float)(i0 + k));
            int w = k == n - 1 ? left : rt_clamp(f_iround(part / rt_max(b - a, 1e-6f) * 256), 0, left);
            t.w[i * t.most + k] = w;
            left -= w;
        }
        t.first[i] = i0;
        t.count[i] = n;
    }
}
static void box_shrink(const Image& src, float sx, float sy, float sw, float sh, Image& dst, int W, int H) {
    BoxTaps tx, ty;
    box_taps(sx, sw, src.w, W, tx);
    box_taps(sy, sh, src.h, H, ty);
    int top = ty.first[0], rows = ty.first[H - 1] + ty.count[H - 1] - top;
    Image mid;
    mid.alloc(W, rows);
    for (int y = 0; y < rows; y++) {
        const u32* s = src.row(top + y);
        u32* d = mid.row(y);
        for (int x = 0; x < W; x++) {
            const u32* p = s + tx.first[x];
            const int* w = &tx.w[x * tx.most];
            u32 rb = 0x800080, ag = 0x800080;   // rounding
            for (int k = 0; k < tx.count[x]; k++) { rb += (p[k] & 0xFF00FF) * (u32)w[k]; ag += ((p[k] >> 8) & 0xFF00FF) * (u32)w[k]; }
            d[x] = ((rb >> 8) & 0xFF00FF) | (ag & 0xFF00FF00);
        }
    }
    for (int y = 0; y < H; y++) {
        u32* d = dst.row(y);
        const int* w = &ty.w[y * ty.most];
        for (int x = 0; x < W; x++) {
            const u32* p = mid.row(ty.first[y] - top) + x;
            u32 rb = 0x800080, ag = 0x800080;
            for (int k = 0; k < ty.count[y]; k++, p += W) { rb += (*p & 0xFF00FF) * (u32)w[k]; ag += ((*p >> 8) & 0xFF00FF) * (u32)w[k]; }
            d[x] = ((rb >> 8) & 0xFF00FF) | (ag & 0xFF00FF00);
        }
    }
}

static void scale_region(const Image& src, float sx, float sy, float sw, float sh, Image& dst, int W, int H) {
    dst.alloc(W, H);
    if (!src.ok() || W <= 0 || H <= 0) return;
    // box filter when shrinking, bilinear (all four channels) otherwise
    if (sw / W > 1.25f || sh / H > 1.25f) {
        box_shrink(src, sx, sy, sw, sh, dst, W, H);
        return;
    }
    // 16.16 fixed point source coordinates of each destination pixel centre
    Vec<int> xs0, xw;
    xs0.resize(W);
    xw.resize(W);
    for (int x = 0; x < W; x++) {
        float fx = sx + (x + 0.5f) * sw / W - 0.5f;
        if (fx < 0) fx = 0;
        if (fx > src.w - 1) fx = (float)(src.w - 1);
        int i0 = (int)fx;
        xs0[x] = i0;
        xw[x] = (int)((fx - i0) * 256);
    }
    for (int y = 0; y < H; y++) {
        float fy = sy + (y + 0.5f) * sh / H - 0.5f;
        if (fy < 0) fy = 0;
        if (fy > src.h - 1) fy = (float)(src.h - 1);
        int j0 = (int)fy, j1 = rt_min(j0 + 1, src.h - 1);
        u32 wy = (u32)f_itrunc((fy - j0) * 256), iwy = 256 - wy;
        const u32* r0 = src.row(j0);
        const u32* r1 = src.row(j1);
        u32* d = dst.row(y);
        for (int x = 0; x < W; x++) {
            int i0 = xs0[x], i1 = rt_min(i0 + 1, src.w - 1);
            u32 wx = (u32)xw[x], iwx = 256 - wx;
            u32 p00 = r0[i0], p01 = r0[i1], p10 = r1[i0], p11 = r1[i1];
            // red/blue and alpha/green in parallel, 8-bit weights
            u32 rb0 = ((p00 & 0xFF00FF) * iwx + (p01 & 0xFF00FF) * wx) >> 8 & 0xFF00FF;
            u32 rb1 = ((p10 & 0xFF00FF) * iwx + (p11 & 0xFF00FF) * wx) >> 8 & 0xFF00FF;
            u32 ag0 = (((p00 >> 8) & 0xFF00FF) * iwx + ((p01 >> 8) & 0xFF00FF) * wx) >> 8 & 0xFF00FF;
            u32 ag1 = (((p10 >> 8) & 0xFF00FF) * iwx + ((p11 >> 8) & 0xFF00FF) * wx) >> 8 & 0xFF00FF;
            u32 rb = (rb0 * iwy + rb1 * wy) >> 8 & 0xFF00FF;
            u32 ag = (ag0 * iwy + ag1 * wy) >> 8 & 0xFF00FF;
            d[x] = rb | (ag << 8);
        }
    }
}

void img_scale(const Image& src, Image& dst, int W, int H) {
    scale_region(src, 0, 0, (float)src.w, (float)src.h, dst, W, H);
}

void img_scale_cover(const Image& src, Image& dst, int W, int H, float srcAspect, float anchorX, float anchorY) {
    // the source pixels represent an image of aspect srcAspect (e.g. 4:3 art stored as 512x512)
    float vw = (float)src.h * srcAspect, vh = (float)src.h;
    float scale = rt_max((float)W / vw, (float)H / vh);
    float cw = W / scale, ch = H / scale;               // visible part in virtual units
    float cx = (vw - cw) * anchorX, cy = (vh - ch) * anchorY;
    float kx = (float)src.w / vw;                         // virtual -> source pixels
    scale_region(src, cx * kx, cy, cw * kx, ch, dst, W, H);
}
