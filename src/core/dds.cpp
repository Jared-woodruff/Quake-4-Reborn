#include "core/dds.h"

static const u32 DDPF_ALPHAPIXELS = 0x1, DDPF_FOURCC = 0x4, DDPF_RGB = 0x40;

static u32 rd32(const u8* p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static void wr32(u8* p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
static u32 fourcc(const char* s) { return (u32)(u8)s[0] | ((u32)(u8)s[1] << 8) | ((u32)(u8)s[2] << 16) | ((u32)(u8)s[3] << 24); }
static inline int expand5(int v) { return (v << 3) | (v >> 2); }
static inline int expand6(int v) { return (v << 2) | (v >> 4); }

const char* dds_format_name(int f) {
    static const char* const N[] = { "?", "DXT1", "DXT3", "DXT5", "RXGB", "RGBA", "RGB" };
    return N[rt_clamp(f, 0, COUNTOF(N) - 1)];
}

bool dds_info(const u8* d, int n, DdsInfo& out) {
    out = DdsInfo();
    if (n < 128 || memcmp(d, "DDS ", 4) != 0) return false;
    out.h = (int)rd32(d + 12);
    out.w = (int)rd32(d + 16);
    out.mips = (int)rd32(d + 28);
    if (out.mips < 1) out.mips = 1;
    u32 pf = rd32(d + 80), cc = rd32(d + 84), bits = rd32(d + 88);
    if (pf & DDPF_FOURCC) {
        if (cc == fourcc("DXT1")) out.format = DDS_DXT1;
        else if (cc == fourcc("DXT3")) out.format = DDS_DXT3;
        else if (cc == fourcc("DXT5")) out.format = DDS_DXT5;
        else if (cc == fourcc("RXGB")) out.format = DDS_RXGB;
    } else if (bits == 32) {
        out.format = DDS_RGBA;
    } else if (bits == 24) {
        out.format = DDS_RGB;
    }
    if (out.w <= 0 || out.h <= 0 || out.w > 16384 || out.h > 16384) out.format = DDS_UNKNOWN;
    return out.format != DDS_UNKNOWN;
}

// ============================================================ decoding
static void color_palette(const u8* b, bool dxt1, u32 pal[4]) {
    int c0 = b[0] | (b[1] << 8), c1 = b[2] | (b[3] << 8);
    int r0 = expand5(c0 >> 11), g0 = expand6((c0 >> 5) & 63), b0 = expand5(c0 & 31);
    int r1 = expand5(c1 >> 11), g1 = expand6((c1 >> 5) & 63), b1 = expand5(c1 & 31);
    pal[0] = 0xFF000000u | (r0 << 16) | (g0 << 8) | b0;
    pal[1] = 0xFF000000u | (r1 << 16) | (g1 << 8) | b1;
    if (c0 > c1 || !dxt1) {   // DXT3/5 colour blocks always have four colours
        pal[2] = 0xFF000000u | (((2 * r0 + r1) / 3) << 16) | (((2 * g0 + g1) / 3) << 8) | ((2 * b0 + b1) / 3);
        pal[3] = 0xFF000000u | (((r0 + 2 * r1) / 3) << 16) | (((g0 + 2 * g1) / 3) << 8) | ((b0 + 2 * b1) / 3);
    } else {
        pal[2] = 0xFF000000u | (((r0 + r1) / 2) << 16) | (((g0 + g1) / 2) << 8) | ((b0 + b1) / 2);
        pal[3] = 0;           // transparent black
    }
}

static void alpha_palette(int a0, int a1, int pal[8]) {
    pal[0] = a0;
    pal[1] = a1;
    if (a0 > a1) {
        for (int i = 1; i < 7; i++) pal[i + 1] = ((7 - i) * a0 + i * a1) / 7;
    } else {
        for (int i = 1; i < 5; i++) pal[i + 1] = ((5 - i) * a0 + i * a1) / 5;
        pal[6] = 0;
        pal[7] = 255;
    }
}

void dxt_decode_block(const u8* block, int format, u32 out[16]) {
    bool dxt1 = format == DDS_DXT1;
    const u8* cb = dxt1 ? block : block + 8;
    u32 pal[4];
    color_palette(cb, dxt1, pal);
    u32 idx = rd32(cb + 4);
    for (int i = 0; i < 16; i++) out[i] = pal[(idx >> (2 * i)) & 3];
    if (format == DDS_DXT3) {
        for (int i = 0; i < 16; i++) {
            int a = (block[i >> 1] >> ((i & 1) * 4)) & 15;
            out[i] = (out[i] & 0xFFFFFF) | ((u32)(a * 17) << 24);
        }
    } else if (format == DDS_DXT5 || format == DDS_RXGB) {
        int ap[8];
        alpha_palette(block[0], block[1], ap);
        u64 bits = 0;
        for (int i = 0; i < 6; i++) bits |= (u64)block[2 + i] << (8 * i);
        for (int i = 0; i < 16; i++) out[i] = (out[i] & 0xFFFFFF) | ((u32)ap[(bits >> (3 * i)) & 7] << 24);
    }
}

static int mask_shift(u32 m) { int s = 0; if (!m) return 0; while (!(m & 1)) { m >>= 1; s++; } return s; }
static u32 mask_get(u32 v, u32 m, int s, u32 def) {
    if (!m) return def;
    u32 x = (v & m) >> s, top = m >> s;
    return top == 255 ? x : (x * 255 + top / 2) / top;
}

bool dds_decode(const u8* d, int n, Image& out) {
    DdsInfo info;
    if (!dds_info(d, n, info)) return false;
    int w = info.w, h = info.h;
    const u8* p = d + 128;
    const u8* end = d + n;
    int plain = info.format == DDS_RGBA ? 4 : info.format == DDS_RGB ? 3 : 0;
    i64 need = plain ? (i64)w * h * plain : (i64)((w + 3) / 4) * ((h + 3) / 4) * (info.format == DDS_DXT1 ? 8 : 16);
    if (end - p < need) return false;   // before reserving memory for a size the file only claims
    out.alloc(w, h);
    if (info.format == DDS_RGBA || info.format == DDS_RGB) {
        int bpp = info.format == DDS_RGBA ? 4 : 3;
        u32 rm = rd32(d + 92), gm = rd32(d + 96), bm = rd32(d + 100), am = rd32(d + 104);
        if (!(rd32(d + 80) & DDPF_ALPHAPIXELS)) am = 0;
        int rs = mask_shift(rm), gs = mask_shift(gm), bs = mask_shift(bm), as = mask_shift(am);
        for (int y = 0; y < h; y++) {
            u32* o = out.row(y);
            for (int x = 0; x < w; x++, p += bpp) {
                u32 v = bpp == 4 ? rd32(p) : (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16);
                o[x] = (mask_get(v, am, as, 255) << 24) | (mask_get(v, rm, rs, 0) << 16) | (mask_get(v, gm, gs, 0) << 8) | mask_get(v, bm, bs, 0);
            }
        }
        return true;
    }
    int bsize = info.format == DDS_DXT1 ? 8 : 16;
    int bw = (w + 3) / 4, bh = (h + 3) / 4;
    u32 px[16];
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++, p += bsize) {
            dxt_decode_block(p, info.format, px);
            for (int y = 0; y < 4 && by * 4 + y < h; y++) {
                u32* o = out.row(by * 4 + y) + bx * 4;
                for (int x = 0; x < 4 && bx * 4 + x < w; x++) o[x] = px[y * 4 + x];
            }
        }
    if (info.format == DDS_RXGB) {
        u32* q = out.px.d;
        for (int i = 0; i < w * h; i++) q[i] = 0xFF000000u | ((q[i] >> 24) << 16) | (q[i] & 0xFFFF);
    }
    return true;
}

// ============================================================ colour blocks
// Single colours: for each 8-bit value, the endpoint pair (5 or 6 bits) whose
// one-third point (four-colour mode) or midpoint (three-colour mode) comes
// closest to it. A flat block then gets the best colour the format can make.
namespace {
struct OneFit { u8 e0, e1; float err; };
OneFit g_fit4[2][256], g_fit3[2][256];   // [0]: 5 bits, [1]: 6 bits
bool g_dxtInit = false;

void build_fit(int bits, OneFit* t4, OneFit* t3) {
    int n = 1 << bits;
    for (int v = 0; v < 256; v++) {
        float b4 = 1e9f, b3 = 1e9f;
        int s4 = 1 << 20, s3 = 1 << 20;
        for (int a = 0; a < n; a++) {
            int ea = bits == 5 ? expand5(a) : expand6(a);
            for (int b = 0; b < n; b++) {
                int eb = bits == 5 ? expand5(b) : expand6(b);
                int spread = ea > eb ? ea - eb : eb - ea;
                float e4 = f_abs((2.0f * ea + eb) * (1.0f / 3.0f) - v);
                if (e4 < b4 - 1e-4f || (e4 < b4 + 1e-4f && spread < s4)) { b4 = e4; s4 = spread; t4[v].e0 = (u8)a; t4[v].e1 = (u8)b; t4[v].err = e4; }
                float e3 = f_abs((ea + eb) * 0.5f - v);
                if (e3 < b3 - 1e-4f || (e3 < b3 + 1e-4f && spread < s3)) { b3 = e3; s3 = spread; t3[v].e0 = (u8)a; t3[v].e1 = (u8)b; t3[v].err = e3; }
            }
        }
    }
}

// The block's distinct colours (0..255 per channel) with how many pixels have each.
struct ColorSet {
    int n = 0;
    float p[16][4];        // r, g, b, 0
    float w[16];
    int of[16];            // pixel -> colour, -1 outside the image
};

void make_set(const u32* px, u32 mask, ColorSet& s) {
    s.n = 0;
    u32 seen[16];
    for (int i = 0; i < 16; i++) {
        s.of[i] = -1;
        if (!(mask & (1u << i))) continue;
        u32 c = px[i] & 0xFFFFFF;
        int k = 0;
        while (k < s.n && seen[k] != c) k++;
        if (k == s.n) {
            seen[k] = c;
            s.p[k][0] = (float)(int)((c >> 16) & 255);
            s.p[k][1] = (float)(int)((c >> 8) & 255);
            s.p[k][2] = (float)(int)(c & 255);
            s.p[k][3] = 0;
            s.w[k] = 0;
            s.n++;
        }
        s.w[k] += 1;
        s.of[i] = k;
    }
}

void principal_axis(const ColorSet& s, float ax[3]) {
    float m[3] = { 0, 0, 0 }, tw = 0;
    for (int i = 0; i < s.n; i++) {
        for (int c = 0; c < 3; c++) m[c] += s.p[i][c] * s.w[i];
        tw += s.w[i];
    }
    for (int c = 0; c < 3; c++) m[c] /= tw;
    float cov[3][3] = {};
    for (int i = 0; i < s.n; i++) {
        float d[3] = { s.p[i][0] - m[0], s.p[i][1] - m[1], s.p[i][2] - m[2] };
        for (int a = 0; a < 3; a++)
            for (int b = 0; b < 3; b++) cov[a][b] += d[a] * d[b] * s.w[i];
    }
    int r = 0;
    if (cov[1][1] > cov[r][r]) r = 1;
    if (cov[2][2] > cov[r][r]) r = 2;
    float v[3] = { cov[r][0], cov[r][1], cov[r][2] };
    for (int it = 0; it < 8; it++) {
        float t[3];
        for (int a = 0; a < 3; a++) t[a] = cov[a][0] * v[0] + cov[a][1] * v[1] + cov[a][2] * v[2];
        float mx = rt_max(f_abs(t[0]), rt_max(f_abs(t[1]), f_abs(t[2])));
        if (mx < 1e-12f) break;
        for (int a = 0; a < 3; a++) v[a] = t[a] / mx;
    }
    if (f_abs(v[0]) + f_abs(v[1]) + f_abs(v[2]) < 1e-12f) { v[0] = v[1] = v[2] = 1; }
    ax[0] = v[0]; ax[1] = v[1]; ax[2] = v[2];
}

// Colours ordered along an axis; false when the order is the same as before.
bool order_by(const ColorSet& s, const float ax[3], u8* order) {
    float d[16];
    u8 o[16];
    for (int i = 0; i < s.n; i++) { d[i] = s.p[i][0] * ax[0] + s.p[i][1] * ax[1] + s.p[i][2] * ax[2]; o[i] = (u8)i; }
    for (int i = 1; i < s.n; i++) {
        u8 x = o[i];
        int j = i - 1;
        while (j >= 0 && d[o[j]] > d[x]) { o[j + 1] = o[j]; j--; }
        o[j + 1] = x;
    }
    bool changed = false;
    for (int i = 0; i < s.n; i++) if (order[i] != o[i]) { changed = true; order[i] = o[i]; }
    return changed;
}

struct Ends { float a[4], b[4]; };   // 0..255

inline __m128 clamp255(__m128 v) { return _mm_min_ps(_mm_max_ps(v, _mm_setzero_ps()), _mm_set1_ps(255.0f)); }
inline float sum3(__m128 e) {
    __m128 t = _mm_add_ps(e, _mm_movehl_ps(e, e));   // (r + b, g + 0, ...)
    t = _mm_add_ss(t, _mm_shuffle_ps(t, t, _MM_SHUFFLE(1, 1, 1, 1)));
    return _mm_cvtss_f32(t);
}

// Cluster fit: every split of the ordered colours into the palette's points,
// with the least-squares endpoints for each (as in squish's ClusterFit).
// four: clusters at 1, 2/3, 1/3, 0 of the way from b to a; else 1, 1/2, 0.
float cluster_fit(const ColorSet& s, const u8* order, bool four, Ends& out) {
    __m128 S[17];
    float SW[17];
    S[0] = _mm_setzero_ps();
    SW[0] = 0;
    for (int t = 0; t < s.n; t++) {
        int k = order[t];
        S[t + 1] = _mm_add_ps(S[t], _mm_mul_ps(_mm_loadu_ps(s.p[k]), _mm_set1_ps(s.w[k])));
        SW[t + 1] = SW[t] + s.w[k];
    }
    int n = s.n;
    __m128 T = S[n];
    float TW = SW[n];
    float best = 3.0e38f;
    __m128 ba = _mm_setzero_ps(), bb = _mm_setzero_ps();
    const __m128 two = _mm_set1_ps(2.0f);
    if (four) {
        const __m128 c23 = _mm_set1_ps(2.0f / 3.0f), c13 = _mm_set1_ps(1.0f / 3.0f);
        for (int i = 0; i <= n; i++)
            for (int j = i; j <= n; j++) {
                __m128 X01 = _mm_add_ps(S[i], _mm_mul_ps(_mm_sub_ps(S[j], S[i]), c23));
                float W0 = SW[i], W1 = SW[j] - SW[i];
                for (int k = j; k <= n; k++) {
                    float W2 = SW[k] - SW[j], W3 = TW - SW[k];
                    float A = W0 + (4.0f / 9.0f) * W1 + (1.0f / 9.0f) * W2;
                    float B = (1.0f / 9.0f) * W1 + (4.0f / 9.0f) * W2 + W3;
                    float C = (2.0f / 9.0f) * (W1 + W2);
                    float det = A * B - C * C;
                    if (det < 1e-3f) continue;   // all in one cluster: no line to fit
                    __m128 X = _mm_add_ps(X01, _mm_mul_ps(_mm_sub_ps(S[k], S[j]), c13));
                    __m128 Y = _mm_sub_ps(T, X);
                    __m128 vA = _mm_set1_ps(A), vB = _mm_set1_ps(B), vC = _mm_set1_ps(C), f = _mm_set1_ps(1.0f / det);
                    __m128 a = clamp255(_mm_mul_ps(_mm_sub_ps(_mm_mul_ps(X, vB), _mm_mul_ps(Y, vC)), f));
                    __m128 b = clamp255(_mm_mul_ps(_mm_sub_ps(_mm_mul_ps(Y, vA), _mm_mul_ps(X, vC)), f));
                    __m128 e = _mm_add_ps(_mm_mul_ps(_mm_mul_ps(a, a), vA), _mm_mul_ps(_mm_mul_ps(b, b), vB));
                    __m128 e2 = _mm_sub_ps(_mm_mul_ps(_mm_mul_ps(a, b), vC), _mm_add_ps(_mm_mul_ps(a, X), _mm_mul_ps(b, Y)));
                    float err = sum3(_mm_add_ps(e, _mm_mul_ps(two, e2)));
                    if (err < best) { best = err; ba = a; bb = b; }
                }
            }
    } else {
        const __m128 half = _mm_set1_ps(0.5f);
        for (int i = 0; i <= n; i++)
            for (int j = i; j <= n; j++) {
                float W0 = SW[i], W1 = SW[j] - SW[i], W2 = TW - SW[j];
                float A = W0 + 0.25f * W1, B = 0.25f * W1 + W2, C = 0.25f * W1;
                float det = A * B - C * C;
                if (det < 1e-3f) continue;
                __m128 X = _mm_add_ps(S[i], _mm_mul_ps(_mm_sub_ps(S[j], S[i]), half));
                __m128 Y = _mm_sub_ps(T, X);
                __m128 vA = _mm_set1_ps(A), vB = _mm_set1_ps(B), vC = _mm_set1_ps(C), f = _mm_set1_ps(1.0f / det);
                __m128 a = clamp255(_mm_mul_ps(_mm_sub_ps(_mm_mul_ps(X, vB), _mm_mul_ps(Y, vC)), f));
                __m128 b = clamp255(_mm_mul_ps(_mm_sub_ps(_mm_mul_ps(Y, vA), _mm_mul_ps(X, vC)), f));
                __m128 e = _mm_add_ps(_mm_mul_ps(_mm_mul_ps(a, a), vA), _mm_mul_ps(_mm_mul_ps(b, b), vB));
                __m128 e2 = _mm_sub_ps(_mm_mul_ps(_mm_mul_ps(a, b), vC), _mm_add_ps(_mm_mul_ps(a, X), _mm_mul_ps(b, Y)));
                float err = sum3(_mm_add_ps(e, _mm_mul_ps(two, e2)));
                if (err < best) { best = err; ba = a; bb = b; }
            }
    }
    _mm_storeu_ps(out.a, ba);
    _mm_storeu_ps(out.b, bb);
    return best;
}

struct Quant { int a[3], b[3]; };

void quantize(const float* c, int* q) {
    q[0] = rt_clamp(f_iround(c[0] * (31.0f / 255.0f)), 0, 31);
    q[1] = rt_clamp(f_iround(c[1] * (63.0f / 255.0f)), 0, 63);
    q[2] = rt_clamp(f_iround(c[2] * (31.0f / 255.0f)), 0, 31);
}
inline void dequant(const int* q, float* c) { c[0] = (float)expand5(q[0]); c[1] = (float)expand6(q[1]); c[2] = (float)expand5(q[2]); }
inline int pack565(const int* q) { return (q[0] << 11) | (q[1] << 5) | q[2]; }

// Palette in endpoint order: four colours a, 2/3 a + 1/3 b, 1/3 a + 2/3 b, b;
// three colours a, (a + b) / 2, b. Picks the nearest for each colour.
float assign(const ColorSet& s, const Quant& q, bool four, u8* idx) {
    float a[3], b[3], pal[4][3];
    dequant(q.a, a);
    dequant(q.b, b);
    int np = four ? 4 : 3;
    for (int c = 0; c < 3; c++) {
        pal[0][c] = a[c];
        pal[np - 1][c] = b[c];
        if (four) { pal[1][c] = (2 * a[c] + b[c]) * (1.0f / 3.0f); pal[2][c] = (a[c] + 2 * b[c]) * (1.0f / 3.0f); }
        else pal[1][c] = (a[c] + b[c]) * 0.5f;
    }
    float total = 0;
    for (int i = 0; i < s.n; i++) {
        float bd = 3.0e38f;
        int bi = 0;
        for (int k = 0; k < np; k++) {
            float dr = s.p[i][0] - pal[k][0], dg = s.p[i][1] - pal[k][1], db = s.p[i][2] - pal[k][2];
            float d = dr * dr + dg * dg + db * db;
            if (d < bd) { bd = d; bi = k; }
        }
        idx[i] = (u8)bi;
        total += bd * s.w[i];
    }
    return total;
}

// Least-squares endpoints for a fixed assignment (one refinement step).
bool refit(const ColorSet& s, const u8* idx, bool four, Ends& e) {
    static const float A4[4] = { 1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 0.0f }, A3[3] = { 1.0f, 0.5f, 0.0f };
    float A = 0, B = 0, C = 0, X[3] = {}, Y[3] = {};
    for (int i = 0; i < s.n; i++) {
        float al = four ? A4[idx[i]] : A3[idx[i]], be = 1 - al, w = s.w[i];
        A += al * al * w;
        B += be * be * w;
        C += al * be * w;
        for (int c = 0; c < 3; c++) { X[c] += al * s.p[i][c] * w; Y[c] += be * s.p[i][c] * w; }
    }
    float det = A * B - C * C;
    if (det < 1e-3f) return false;
    float f = 1.0f / det;
    for (int c = 0; c < 3; c++) {
        e.a[c] = rt_clamp((X[c] * B - Y[c] * C) * f, 0.0f, 255.0f);
        e.b[c] = rt_clamp((Y[c] * A - X[c] * C) * f, 0.0f, 255.0f);
    }
    return true;
}

// Quantizes a fit, assigns colours and refines once; keeps the better result.
float finish_fit(const ColorSet& s, Ends e, bool four, Quant& q, u8* idx) {
    quantize(e.a, q.a);
    quantize(e.b, q.b);
    float err = assign(s, q, four, idx);
    for (int it = 0; it < 2; it++) {
        Ends r;
        if (!refit(s, idx, four, r)) break;
        Quant q2;
        u8 idx2[16];
        quantize(r.a, q2.a);
        quantize(r.b, q2.b);
        float e2 = assign(s, q2, four, idx2);
        if (e2 >= err) break;
        err = e2;
        q = q2;
        memcpy(idx, idx2, s.n);
    }
    return err;
}

void write_color(u8* out, const ColorSet& s, const Quant& q, const u8* idx, bool four) {
    int c0 = pack565(q.a), c1 = pack565(q.b);
    int map[4];
    if (four) {
        if (c0 > c1) { map[0] = 0; map[1] = 2; map[2] = 3; map[3] = 1; }
        else if (c0 < c1) { int t = c0; c0 = c1; c1 = t; map[0] = 1; map[1] = 3; map[2] = 2; map[3] = 0; }
        else { map[0] = map[1] = map[2] = map[3] = 0; }
    } else {
        if (c0 <= c1) { map[0] = 0; map[1] = 2; map[2] = 1; }
        else { int t = c0; c0 = c1; c1 = t; map[0] = 1; map[1] = 2; map[2] = 0; }
        map[3] = 0;
    }
    out[0] = (u8)c0; out[1] = (u8)(c0 >> 8);
    out[2] = (u8)c1; out[3] = (u8)(c1 >> 8);
    u32 bits = 0;
    for (int i = 0; i < 16; i++) if (s.of[i] >= 0) bits |= (u32)map[idx[s.of[i]]] << (2 * i);
    wr32(out + 4, bits);
}
}  // namespace

void dxt_init() {
    if (g_dxtInit) return;
    build_fit(5, g_fit4[0], g_fit3[0]);
    build_fit(6, g_fit4[1], g_fit3[1]);
    g_dxtInit = true;
}

void dxt_color_block(const u32* px, u32 mask, bool dxt1, u8 out[8]) {
    if (!g_dxtInit) dxt_init();
    ColorSet s;
    make_set(px, mask, s);
    if (s.n == 0) { memset(out, 0, 8); return; }
    Quant q;
    u8 idx[16];
    if (s.n == 1) {
        int r = (int)s.p[0][0], g = (int)s.p[0][1], b = (int)s.p[0][2];
        const OneFit &r4 = g_fit4[0][r], &g4 = g_fit4[1][g], &b4 = g_fit4[0][b];
        float e4 = r4.err * r4.err + g4.err * g4.err + b4.err * b4.err;
        bool four = true;
        if (dxt1) {
            const OneFit &r3 = g_fit3[0][r], &g3 = g_fit3[1][g], &b3 = g_fit3[0][b];
            float e3 = r3.err * r3.err + g3.err * g3.err + b3.err * b3.err;
            if (e3 < e4) {
                four = false;
                q.a[0] = r3.e0; q.a[1] = g3.e0; q.a[2] = b3.e0;
                q.b[0] = r3.e1; q.b[1] = g3.e1; q.b[2] = b3.e1;
            }
        }
        if (four) {
            q.a[0] = r4.e0; q.a[1] = g4.e0; q.a[2] = b4.e0;
            q.b[0] = r4.e1; q.b[1] = g4.e1; q.b[2] = b4.e1;
        }
        idx[0] = 1;   // the one-third point or the midpoint
        write_color(out, s, q, idx, four);
        return;
    }
    float ax[3];
    principal_axis(s, ax);
    u8 order[16];
    for (int i = 0; i < 16; i++) order[i] = 0xFF;
    order_by(s, ax, order);
    float bestErr = 3.0e38f;
    bool bestFour = true;
    Quant bq;
    u8 bidx[16];
    for (int mode = 0; mode < (dxt1 ? 2 : 1); mode++) {
        bool four = mode == 0;
        u8 ord[16];
        memcpy(ord, order, 16);
        for (int it = 0; it < 3; it++) {
            Ends e;
            cluster_fit(s, ord, four, e);
            Quant qq;
            float err = finish_fit(s, e, four, qq, idx);
            if (err < bestErr) { bestErr = err; bestFour = four; bq = qq; memcpy(bidx, idx, s.n); }
            float nax[3] = { e.b[0] - e.a[0], e.b[1] - e.a[1], e.b[2] - e.a[2] };
            if (f_abs(nax[0]) + f_abs(nax[1]) + f_abs(nax[2]) < 1e-3f) break;
            if (!order_by(s, nax, ord)) break;   // same order: the fit would not change
        }
    }
    write_color(out, s, bq, bidx, bestFour);
}

// ============================================================ alpha blocks
static float alpha_eval(const int* v, u32 mask, int a0, int a1, u8* idx) {
    int pal[8];
    alpha_palette(a0, a1, pal);
    float err = 0;
    for (int i = 0; i < 16; i++) {
        idx[i] = 0;
        if (!(mask & (1u << i))) continue;
        int bd = 1 << 30, bi = 0;
        for (int k = 0; k < 8; k++) {
            int d = v[i] - pal[k];
            d *= d;
            if (d < bd) { bd = d; bi = k; }
        }
        idx[i] = (u8)bi;
        err += (float)bd;
    }
    return err;
}

void dxt_alpha_block(const u32* px, u32 mask, u8 out[8]) {
    int v[16];
    int mn = 255, mx = 0, mn6 = 255, mx6 = 0;
    bool any = false;
    for (int i = 0; i < 16; i++) {
        v[i] = (int)(px[i] >> 24);
        if (!(mask & (1u << i))) continue;
        any = true;
        mn = rt_min(mn, v[i]);
        mx = rt_max(mx, v[i]);
        if (v[i] != 0 && v[i] != 255) { mn6 = rt_min(mn6, v[i]); mx6 = rt_max(mx6, v[i]); }
    }
    if (!any) { mn = mx = 255; }
    if (mn6 > mx6) { mn6 = mx6 = mn == 0 ? (mx == 255 ? 0 : mx) : mn; }
    u8 idx[16], bidx[16];
    // eight-value mode needs a0 > a1; six-value mode (a0 <= a1) adds exact 0 and 255
    int b0 = mn6, b1 = mx6;
    float best = alpha_eval(v, mask, b0, b1, bidx);
    if (mx > mn) {
        float e = alpha_eval(v, mask, mx, mn, idx);
        if (e < best) { best = e; b0 = mx; b1 = mn; memcpy(bidx, idx, 16); }
    }
    // nudge the endpoints while that helps
    bool eight = b0 > b1;
    for (int it = 0; it < 8 && best > 0; it++) {
        bool better = false;
        static const int D[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int k = 0; k < 4; k++) {
            int c0 = b0 + D[k][0], c1 = b1 + D[k][1];
            if (c0 < 0 || c0 > 255 || c1 < 0 || c1 > 255) continue;
            if (eight ? c0 <= c1 : c0 > c1) continue;
            float e = alpha_eval(v, mask, c0, c1, idx);
            if (e < best) { best = e; b0 = c0; b1 = c1; memcpy(bidx, idx, 16); better = true; }
        }
        if (!better) break;
    }
    out[0] = (u8)b0;
    out[1] = (u8)b1;
    u64 bits = 0;
    for (int i = 0; i < 16; i++) bits |= (u64)bidx[i] << (3 * i);
    for (int i = 0; i < 6; i++) out[2 + i] = (u8)(bits >> (8 * i));
}

// ============================================================ files
u64 dds_bytes(int w, int h, int format) {
    u64 total = 128;
    for (;;) {
        if (format == DDS_RGBA) total += (u64)w * h * 4;
        else total += (u64)rt_max(1, (w + 3) / 4) * rt_max(1, (h + 3) / 4) * (format == DDS_DXT1 ? 8 : 16);
        if (w == 1 && h == 1) return total;
        w = rt_max(1, w / 2);
        h = rt_max(1, h / 2);
    }
}

bool dds_encode(const Vec<Image>& levels, int format, Vec<u8>& out, volatile LONG* cancel) {
    if (!levels.n || !levels[0].ok()) return false;
    if (!g_dxtInit) dxt_init();
    const Image& top = levels[0];
    u64 size = 128;
    for (int i = 0; i < levels.n; i++) {
        const Image& l = levels[i];
        size += format == DDS_RGBA ? (u64)l.w * l.h * 4 : (u64)((l.w + 3) / 4) * ((l.h + 3) / 4) * (format == DDS_DXT1 ? 8 : 16);
    }
    out.resize((int)size);
    u8* h = out.d;
    memset(h, 0, 128);
    memcpy(h, "DDS ", 4);
    wr32(h + 4, 124);
    wr32(h + 12, (u32)top.h);
    wr32(h + 16, (u32)top.w);
    wr32(h + 28, (u32)levels.n);
    wr32(h + 76, 32);
    wr32(h + 108, 0x401008);   // complex, texture, mipmap
    if (format == DDS_RGBA) {
        wr32(h + 8, 0x2100F);  // caps, height, width, pitch, pixel format, mip count
        wr32(h + 20, (u32)top.w * 4);
        wr32(h + 80, DDPF_RGB | DDPF_ALPHAPIXELS);
        wr32(h + 88, 32);
        wr32(h + 92, 0x00FF0000);
        wr32(h + 96, 0x0000FF00);
        wr32(h + 100, 0x000000FF);
        wr32(h + 104, 0xFF000000);
    } else {
        wr32(h + 8, 0xA1007);  // caps, height, width, pixel format, mip count, linear size
        wr32(h + 20, (u32)(((top.w + 3) / 4) * ((top.h + 3) / 4) * (format == DDS_DXT1 ? 8 : 16)));
        wr32(h + 80, format == DDS_DXT1 ? DDPF_FOURCC : DDPF_FOURCC | DDPF_ALPHAPIXELS);
        wr32(h + 84, fourcc(format == DDS_DXT1 ? "DXT1" : format == DDS_RXGB ? "RXGB" : "DXT5"));
    }
    u8* p = out.d + 128;
    for (int li = 0; li < levels.n; li++) {
        const Image& l = levels[li];
        if (format == DDS_RGBA) {
            for (int y = 0; y < l.h; y++) {
                const u32* r = l.row(y);
                for (int x = 0; x < l.w; x++, p += 4) wr32(p, r[x]);   // B, G, R, A in memory
            }
            continue;
        }
        int bw = (l.w + 3) / 4, bh = (l.h + 3) / 4;
        u32 px[16];
        for (int by = 0; by < bh; by++) {
            if (cancel && *cancel) return false;
            for (int bx = 0; bx < bw; bx++) {
                u32 mask = 0;
                for (int y = 0; y < 4; y++) {
                    int sy = by * 4 + y;
                    const u32* r = sy < l.h ? l.row(sy) : 0;
                    for (int x = 0; x < 4; x++) {
                        int sx = bx * 4 + x;
                        if (r && sx < l.w) { px[y * 4 + x] = r[sx]; mask |= 1u << (y * 4 + x); }
                        else px[y * 4 + x] = 0;
                    }
                }
                if (format == DDS_DXT1) {
                    dxt_color_block(px, mask, true, p);
                    p += 8;
                } else {
                    dxt_alpha_block(px, mask, p);
                    dxt_color_block(px, mask, false, p + 8);
                    p += 16;
                }
            }
        }
    }
    return true;
}
