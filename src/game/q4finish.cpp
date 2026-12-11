#include "game/q4finish.h"
#include "core/resample.h"

const char* rm_style(int style) {
    static const char* const names[] = { "Classic", "Refined", "Strong" };
    return names[rt_clamp(style, 0, (int)RM_STRONG)];
}

const char* rm_kind(int kind) {
    static const char* const names[] = { "Colour", "Normal", "Specular", "Effect", "Reflection", "Interface", "Mask" };
    return names[rt_clamp(kind, 0, (int)MAT_MASK)];
}

// Increase slope, with less gain on already steep surfaces. Leave the game's
// null normals and flat areas alone. The mip chain starts from unit vectors.
void rm_relief(float* v, int count, int style) {
    if (!style) return;
    float amount = style == RM_REFINED ? 0.18f : 0.38f;
    for (int i = 0; i < count; ++i, v += 3) {
        if (v[2] <= 0) continue;
        float k = 1 + amount * v[2];
        float x = v[0] * k, y = v[1] * k, z = v[2];
        float inv = 1 / f_sqrt(x*x + y*y + z*z);
        v[0] = x * inv;
        v[1] = y * inv;
        v[2] = z * inv;
    }
}

static int luminance(u32 p) {
    return (54 * ((p >> 16) & 255) + 183 * ((p >> 8) & 255) + 19 * (p & 255) + 128) >> 8;
}

// A bounded local contrast adjustment in luma. Avoid halos on silhouettes,
// changes to packed channels and seams along the borders of cube faces.
void rm_detail(Image& img, int kind, int style, int scale, bool tiled) {
    if (!style || kind == MAT_GUI || kind == MAT_MASK || kind == MAT_NORMAL) return;
    int radius = rt_min(rt_min(img.w, img.h) / 2, rt_clamp(scale, 1, 4));
    if (!radius) return;
    int gain = style == RM_REFINED ? 36 : 68;
    if (kind == MAT_REFLECTION || kind == MAT_EFFECT) gain /= 2;
    Vec<u8> y;
    y.resize(img.px.n);
    for (int i = 0; i < img.px.n; i++) y[i] = (u8)luminance(img.px[i]);
    int w = img.w, h = img.h;
    for (int j = 0; j < h; j++) {
        int up = j - radius, down = j + radius;
        if (up < 0) up = tiled ? up + h : 0;
        if (down >= h) down = tiled ? down - h : h - 1;
        for (int i = 0; i < w; i++) {
            int idx = j*w + i;
            u32 p = img.px[idx];
            if (!(p >> 24)) continue;
            int left = i - radius, right = i + radius;
            if (left < 0) left = tiled ? left + w : 0;
            if (right >= w) right = tiled ? right - w : w - 1;
            int a = y[idx];
            int mean = (y[j*w + left] + y[j*w + right] + y[up*w + i] + y[down*w + i] + 2) >> 2;
            int d = a - mean;
            int edge = rt_min(64, d < 0 ? -d : d);
            int delta = d * gain * (64 - edge) / 6400;
            // Separate dull and polished areas without lifting black or clipping white.
            if (kind == MAT_SPECULAR) delta += (a - 96) * rt_min(a, 255 - a) * gain / 65536;
            if (!delta) continue;
            int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            delta = rt_clamp(delta, -rt_min(r, rt_min(g,b)), 255 - rt_max(r, rt_max(g,b)));
            img.px[idx] = (p & 0xFF000000) | ((r + delta) << 16) | ((g + delta) << 8) | (b + delta);
        }
    }
}

// Straight-alpha sprites need a coverage-weighted colour average at a distance.
// Preserve ordinary RGB for fully transparent blocks (additive effects).
void rm_effect_half(const Image& src, Image& dst) {
    downsample_half(src, dst);
    if ((src.w & 1) || (src.h & 1)) return;
    for (int j = 0; j < dst.h; j++) {
        for (int i = 0; i < dst.w; i++) {
            u32& p = dst.row(j)[i];
            if (!(p >> 24) || (p >> 24) == 255) continue;
            int a = 0, r = 0, g = 0, b = 0;
            for (int k = 0; k < 4; ++k) {
                u32 s = src.row(j*2 + (k >> 1))[i*2 + (k & 1)];
                int w = s >> 24;
                a += w;
                r += w * ((s >> 16) & 255);
                g += w * ((s >> 8) & 255);
                b += w * (s & 255);
            }
            if (a) p = (p & 0xFF000000) | (((r + a/2) / a) << 16) | (((g + a/2) / a) << 8) | ((b + a/2) / a);
        }
    }
}
