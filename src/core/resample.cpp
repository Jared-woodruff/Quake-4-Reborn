#include "core/resample.h"

namespace {
const float PI = 3.14159265358979f;

float sinc(float x) {
    if (x == 0.0f) return 1.0f;
    x *= PI;
    return f_sin(x) / x;
}

float kernel(int filter, float x) {
    if (filter == RS_LANCZOS) return (x >= -3.0f && x < 3.0f) ? sinc(x) * sinc(x * (1.0f / 3.0f)) : 0.0f;
    return (x > -0.5f && x <= 0.5f) ? 1.0f : 0.0f;
}

// Pillow's precompute_coeffs: for each output sample, the first input sample
// and the normalized weights of the ones it reads.
struct Taps {
    int n = 0;
    Vec<int> first, count;
    Vec<float> w;
};

void make_taps(int in, int out, int filter, Taps& t) {
    float scale = (float)in / (float)out;
    float fs = scale < 1.0f ? 1.0f : scale;
    float support = (filter == RS_LANCZOS ? 3.0f : 0.5f) * fs;
    t.n = (int)f_ceil(support) * 2 + 1;
    t.first.resize(out);
    t.count.resize(out);
    t.w.resize(out * t.n);
    float ss = 1.0f / fs;
    for (int x = 0; x < out; x++) {
        float center = (x + 0.5f) * scale;
        int xmin = f_itrunc(center - support + 0.5f);
        if (xmin < 0) xmin = 0;
        int xmax = f_itrunc(center + support + 0.5f);
        if (xmax > in) xmax = in;
        int cnt = rt_clamp(xmax - xmin, 0, t.n);
        float* w = t.w.d + x * t.n;
        float sum = 0;
        for (int i = 0; i < cnt; i++) {
            w[i] = kernel(filter, (i + xmin - center + 0.5f) * ss);
            sum += w[i];
        }
        if (sum != 0.0f) for (int i = 0; i < cnt; i++) w[i] /= sum;
        for (int i = cnt; i < t.n; i++) w[i] = 0;
        t.first[x] = xmin;
        t.count[x] = cnt;
    }
}

inline u32 to8(float v) {
    int i = f_iround(v);
    return (u32)(i < 0 ? 0 : (i > 255 ? 255 : i));
}

void pass_h(const Image& src, int w, const Taps& t, Image& out) {
    out.alloc(w, src.h);
    for (int y = 0; y < src.h; y++) {
        const u32* s = src.row(y);
        u32* o = out.row(y);
        for (int x = 0; x < w; x++) {
            const float* k = t.w.d + x * t.n;
            const u32* p = s + t.first[x];
            int c = t.count[x];
            float a = 0, r = 0, g = 0, b = 0;
            for (int i = 0; i < c; i++) {
                u32 v = p[i];
                float f = k[i];
                a += (float)(int)(v >> 24) * f;
                r += (float)(int)((v >> 16) & 255) * f;
                g += (float)(int)((v >> 8) & 255) * f;
                b += (float)(int)(v & 255) * f;
            }
            o[x] = (to8(a) << 24) | (to8(r) << 16) | (to8(g) << 8) | to8(b);
        }
    }
}

void pass_v(const Image& src, int h, const Taps& t, Image& out) {
    int w = src.w;
    out.alloc(w, h);
    Vec<float> acc;
    acc.resize(w * 4);
    for (int y = 0; y < h; y++) {
        float* A = acc.d;
        memset(A, 0, sizeof(float) * w * 4);
        const float* k = t.w.d + y * t.n;
        for (int i = 0; i < t.count[y]; i++) {
            const u32* s = src.row(t.first[y] + i);
            float f = k[i];
            for (int x = 0; x < w; x++) {
                u32 v = s[x];
                float* q = A + x * 4;
                q[0] += (float)(int)(v >> 24) * f;
                q[1] += (float)(int)((v >> 16) & 255) * f;
                q[2] += (float)(int)((v >> 8) & 255) * f;
                q[3] += (float)(int)(v & 255) * f;
            }
        }
        u32* o = out.row(y);
        for (int x = 0; x < w; x++) {
            const float* q = A + x * 4;
            o[x] = (to8(q[0]) << 24) | (to8(q[1]) << 16) | (to8(q[2]) << 8) | to8(q[3]);
        }
    }
}
}  // namespace

void resample(const Image& src, int w, int h, int filter, Image& out) {
    if (src.w == w && src.h == h) { out = src; return; }
    if (src.w != w && src.h != h) {
        Taps th, tv;
        make_taps(src.w, w, filter, th);
        make_taps(src.h, h, filter, tv);
        Image mid;
        pass_h(src, w, th, mid);
        pass_v(mid, h, tv, out);
    } else if (src.w != w) {
        Taps th;
        make_taps(src.w, w, filter, th);
        pass_h(src, w, th, out);
    } else {
        Taps tv;
        make_taps(src.h, h, filter, tv);
        pass_v(src, h, tv, out);
    }
}

void resample_f(const float* src, int sw, int sh, int ch, int w, int h, int filter, Vec<float>& out) {
    Vec<float> mid;
    const float* cur = src;
    int cw = sw;
    if (sw != w) {
        Taps t;
        make_taps(sw, w, filter, t);
        mid.resize(w * sh * ch);
        for (int y = 0; y < sh; y++) {
            const float* s = src + (size_t)y * sw * ch;
            float* o = mid.d + (size_t)y * w * ch;
            for (int x = 0; x < w; x++) {
                const float* k = t.w.d + x * t.n;
                const float* p = s + t.first[x] * ch;
                for (int c = 0; c < ch; c++) {
                    float a = 0;
                    for (int i = 0; i < t.count[x]; i++) a += p[i * ch + c] * k[i];
                    o[x * ch + c] = a;
                }
            }
        }
        cur = mid.d;
        cw = w;
    }
    if (sh == h) {
        out.resize(w * h * ch);
        memcpy(out.d, cur, sizeof(float) * w * h * ch);
        return;
    }
    Taps t;
    make_taps(sh, h, filter, t);
    out.resize(w * h * ch);
    int rowN = cw * ch;
    for (int y = 0; y < h; y++) {
        float* o = out.d + (size_t)y * rowN;
        memset(o, 0, sizeof(float) * rowN);
        const float* k = t.w.d + y * t.n;
        for (int i = 0; i < t.count[y]; i++) {
            const float* s = cur + (size_t)(t.first[y] + i) * rowN;
            float f = k[i];
            for (int j = 0; j < rowN; j++) o[j] += s[j] * f;
        }
    }
}

void downsample_half(const Image& src, Image& out) {
    int w = rt_max(1, src.w / 2), h = rt_max(1, src.h / 2);
    bool evenW = src.w == 1 || (src.w & 1) == 0, evenH = src.h == 1 || (src.h & 1) == 0;
    if (!evenW || !evenH) { resample(src, w, h, RS_BOX, out); return; }
    out.alloc(w, h);
    int sx = src.w > 1 ? 2 : 1, sy = src.h > 1 ? 2 : 1;
    for (int y = 0; y < h; y++) {
        const u32* r0 = src.row(y * sy);
        const u32* r1 = src.row(y * sy + sy - 1);
        u32* o = out.row(y);
        for (int x = 0; x < w; x++) {
            u32 p[4] = { r0[x * sx], r0[x * sx + sx - 1], r1[x * sx], r1[x * sx + sx - 1] };
            u32 v = 0;
            for (int c = 0; c < 32; c += 8) {
                u32 s = ((p[0] >> c) & 255) + ((p[1] >> c) & 255) + ((p[2] >> c) & 255) + ((p[3] >> c) & 255);
                v |= ((s + 2) >> 2) << c;
            }
            o[x] = v;
        }
    }
}
