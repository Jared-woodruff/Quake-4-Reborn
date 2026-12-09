// backdrop.cpp - original background art, drawn in code.
//
// Shown when no Quake 4 loading screens are available (the game was not found,
// or its paks hold none) and by --docs, so README pictures contain no game
// art. A dusk skyline of an alien industrial city: a banded sky with a low,
// swollen sun, three layers of towers fading into haze, smoke and work lights.
// The launcher then treats it like a loading screen (blur, grade, vignette,
// slow pan). Deterministic: the same picture on every run and machine.
#include "app/app.h"

namespace {

struct Rng {
    u32 s;
    float f() { s = s * 1664525u + 1013904223u; return (float)((s >> 8) & 0xFFFFFF) / 16777215.0f; }
    float r(float a, float b) { return a + (b - a) * f(); }
};

float hash2(int x, int y) {
    u32 h = (u32)x * 374761393u + (u32)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

float vnoise(float x, float y) {
    int xi = f_ifloor(x), yi = f_ifloor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = hash2(xi, yi), b = hash2(xi + 1, yi), c = hash2(xi, yi + 1), d = hash2(xi + 1, yi + 1);
    return f_lerp(f_lerp(a, b, fx), f_lerp(c, d, fx), fy);
}

float fbm(float x, float y) {
    float s = 0, a = 0.5f;
    for (int i = 0; i < 4; i++) { s += a * vnoise(x, y); x = x * 2.03f + 17.1f; y = y * 2.03f + 5.3f; a *= 0.5f; }
    return s / 0.9375f;
}

struct C3 { float r, g, b; };
C3 mix(C3 a, C3 b, float t) { return { f_lerp(a.r, b.r, t), f_lerp(a.g, b.g, t), f_lerp(a.b, b.b, t) }; }
u32 to_u32(C3 c, int a = 255) {
    return rgba(rt_clamp(f_iround(c.r), 0, 255), rt_clamp(f_iround(c.g), 0, 255), rt_clamp(f_iround(c.b), 0, 255), a);
}

const int W = 1024, H = 768;
const float HORIZON = 0.70f * H;
const float SUN_X = 0.66f * W, SUN_Y = 0.635f * H;

// One skyline layer: towers along a base line, in one colour, with details.
void skyline(Canvas& c, Rng& rng, float base, float minH, float maxH, float minW, float maxW, u32 col,
             float lightChance, u32 lightCol, bool smoke, Vec<V2>* stacks, u32 colTop = 0, float rim = 0) {
    float x = -rng.r(0, maxW);
    while (x < W) {
        float w = rng.r(minW, maxW), h = rng.r(minH, maxH);
        // skyline is taller in the middle distance, lower under the sun
        float sunGap = 1.0f - 0.55f * f_exp(-((x + w * 0.5f - SUN_X) * (x + w * 0.5f - SUN_X)) / (2 * 90.0f * 90.0f));
        h *= sunGap;
        float top = base - h;
        int kind = (int)(rng.f() * 5);
        V2 p[8];
        int n = 0;
        if (kind == 0) {            // slanted roof
            p[n++] = { x, base }; p[n++] = { x, top + h * 0.12f }; p[n++] = { x + w, top }; p[n++] = { x + w, base };
        } else if (kind == 1) {     // stepped tower
            float s = w * 0.22f;
            p[n++] = { x, base }; p[n++] = { x, top + h * 0.3f }; p[n++] = { x + s, top + h * 0.3f }; p[n++] = { x + s, top };
            p[n++] = { x + w - s, top }; p[n++] = { x + w - s, top + h * 0.18f }; p[n++] = { x + w, top + h * 0.18f }; p[n++] = { x + w, base };
        } else if (kind == 2) {     // chamfered block
            float k = rt_min(w, h) * 0.3f;
            p[n++] = { x, base }; p[n++] = { x, top + k }; p[n++] = { x + k, top }; p[n++] = { x + w - k, top }; p[n++] = { x + w, top + k }; p[n++] = { x + w, base };
        } else {                    // plain block
            p[n++] = { x, base }; p[n++] = { x, top }; p[n++] = { x + w, top }; p[n++] = { x + w, base };
        }
        if (colTop) c.fill_poly_grad_v(p, n, colTop, col, top, base);
        else c.fill_poly(p, n, col);
        if (rim > 0) {   // the edge facing the sun catches its light
            float cx = x + w * 0.5f;
            float k = rim * f_exp(-f_abs(cx - SUN_X) / 260.0f);
            float ex = cx < SUN_X ? x + w - 0.8f : x + 0.8f;
            float ey = kind == 0 ? (cx < SUN_X ? top : top + h * 0.12f) : (kind == 1 ? top + h * 0.18f : top + 2);
            if (k > 0.03f) c.line(ex, ey, ex, base, 1.4f, rgba(255, 150, 80, (int)(255 * f_clamp01(k))));
        }
        // spire or antenna
        // the roof line at a given x, so spires and stacks stand on it
        auto roof = [&](float px) {
            float u = (px - x) / w;
            if (kind == 0) return f_lerp(top + h * 0.12f, top, u);
            if (kind == 1) return u < 0.22f ? top + h * 0.3f : (u > 0.78f ? top + h * 0.18f : top);
            if (kind == 2) { float k = rt_min(w, h) * 0.3f, e = rt_min(px - x, x + w - px); return e < k ? top + k - e : top; }
            return top;
        };
        if (rng.f() < 0.45f) {
            float ax = x + w * rng.r(0.25f, 0.75f), ah = h * rng.r(0.15f, 0.5f), ry = roof(ax);
            c.fill_rect(RectF(ax - 1.0f, ry - ah, 2.0f, ah + 2), col);
            if (rng.f() < 0.6f) c.fill_circle(ax, ry - ah, 1.6f, rgba(255, 60, 40, 230));
        }
        // smoke stack
        if (smoke && stacks && rng.f() < 0.22f) {
            float sx = x + w * rng.r(0.2f, 0.8f), sw = rng.r(5, 9), sh = h * rng.r(0.25f, 0.45f), ry = roof(sx);
            c.fill_rect(RectF(sx - sw * 0.5f, ry - sh, sw, sh + 2), col);
            stacks->push({ sx, ry - sh });
        }
        // windows and work lights
        if (lightChance > 0) {
            int rows = (int)(h / 9), cols = (int)(w / 7);
            for (int r = 1; r < rows; r++)
                for (int k = 0; k < cols; k++) {
                    if (rng.f() > lightChance) continue;
                    float lx = x + 3 + k * 7, ly = top + 6 + r * 9;
                    if (ly > base - 4) continue;
                    c.fill_rect(RectF(lx, ly, rng.f() < 0.3f ? 4.0f : 2.0f, 1.6f), col_alpha(lightCol, rng.r(0.4f, 1.0f)));
                }
        }
        x += w + rng.r(-minW * 0.4f, maxW * 0.35f);
    }
}

}  // namespace

void make_backdrop(Image& out) {
    out.alloc(W, H);
    Rng rng{ 0x51A7E5u };

    // ---- sky, sun and clouds, per pixel
    const C3 top = { 10, 14, 24 }, high = { 30, 30, 46 }, low = { 112, 52, 36 }, hor = { 214, 112, 50 };
    for (int y = 0; y < H; y++) {
        u32* row = out.row(y);
        float t = f_clamp01((float)y / HORIZON);
        C3 base = t < 0.55f ? mix(top, high, f_smooth(t / 0.55f))
                : t < 0.85f ? mix(high, low, f_smooth((t - 0.55f) / 0.30f))
                            : mix(low, hor, f_smooth((t - 0.85f) / 0.15f));
        if (y > HORIZON) base = mix(hor, C3{ 40, 22, 18 }, f_clamp01((y - HORIZON) / (H - HORIZON) * 1.4f));
        float dy = (y - SUN_Y) / (float)W;
        for (int x = 0; x < W; x++) {
            float dx = (x - SUN_X) / (float)W;
            float d = f_sqrt(dx * dx + dy * dy * 1.3f);
            float glow = 0.85f * f_exp(-d / 0.16f) + 0.55f * f_exp(-d / 0.045f);
            float disk = f_clamp01((0.052f - d) / 0.004f);
            // clouds: long horizontal streaks, densest in the middle of the sky
            float band = f_exp(-((t - 0.60f) * (t - 0.60f)) / (2 * 0.17f * 0.17f));
            float n = fbm(x * 0.0030f, y * 0.024f);
            float cloud = f_smooth((n - 0.46f) / 0.20f) * band;
            float streak = f_smooth((fbm(x * 0.0016f + 40, y * 0.09f) - 0.55f) / 0.12f) * f_exp(-f_abs(t - 0.86f) / 0.05f);
            cloud = f_clamp01(cloud + streak * 0.85f);
            C3 col = base;
            col.r += 255 * glow * 0.95f; col.g += 120 * glow; col.b += 40 * glow * 0.8f;
            C3 sun = mix(C3{ 255, 244, 214 }, C3{ 255, 170, 96 }, f_clamp01(d / 0.052f) * f_clamp01(d / 0.052f));
            col = mix(col, sun, disk);
            // dark cloud bodies, lit from below near the sun
            float lit = f_clamp01(glow * 1.6f);
            C3 cc = mix(C3{ 24, 20, 28 }, C3{ 230, 120, 60 }, lit * 0.75f);
            col = mix(col, cc, cloud * (0.80f - 0.25f * disk));
            // faint stars high up
            if (t < 0.35f && hash2(x, y) > 0.9993f) { float s = (0.35f - t) * 400; col.r += s; col.g += s; col.b += s * 1.1f; }
            row[x] = to_u32(col);
        }
    }

    Canvas c;
    c.bind(out);

    // ---- light shafts from the sun
    for (int i = 0; i < 10; i++) {
        float a0 = rng.r(-2.7f, -0.45f), spread = rng.r(0.05f, 0.13f), len = rng.r(450, 800);
        V2 p[3] = { { SUN_X, SUN_Y }, { SUN_X + f_cos(a0) * len, SUN_Y + f_sin(a0) * len },
                    { SUN_X + f_cos(a0 + spread) * len, SUN_Y + f_sin(a0 + spread) * len } };
        c.fill_poly(p, 3, rgba(255, 150, 80, 6), true);
    }

    // ---- three skyline layers, far to near, each darker and less hazy
    Vec<V2> stacks;
    skyline(c, rng, HORIZON + 6, 20, 100, 8, 28, rgba(132, 64, 44), 0.0f, 0, false, 0, rgba(150, 76, 52), 0.35f);
    c.fill_grad_v(RectF(0, HORIZON - 90, (float)W, 100), rgba(220, 110, 50, 0), rgba(220, 110, 50, 70));
    skyline(c, rng, H * 0.80f, 60, 250, 22, 70, rgba(40, 22, 22), 0.045f, rgba(255, 170, 90), true, &stacks, rgba(74, 40, 34), 0.9f);
    c.fill_grad_v(RectF(0, H * 0.62f, (float)W, H * 0.2f), rgba(150, 70, 40, 0), rgba(150, 70, 40, 60));

    // smoke rising from the stacks, drifting right
    for (int s = 0; s < stacks.n; s++) {
        float x = stacks[s].x, y = stacks[s].y;
        for (int k = 0; k < 26; k++) {
            float t = k / 26.0f;
            float px = x + t * 120 + f_sin(t * 6 + s) * 6, py = y - t * 150;
            c.fill_circle(px, py, 4 + t * 26, rgba(70, 52, 50, (int)(60 * (1 - t))));
        }
    }

    // near layer: big silhouettes framing the view
    skyline(c, rng, H * 0.94f, 70, 230, 50, 120, rgba(12, 10, 12), 0.02f, rgba(255, 140, 60), false, 0, rgba(24, 18, 19), 0.5f);
    {   // a massive slanted pylon on the left and a gantry on the right
        u32 k = rgba(9, 8, 10);
        V2 pylon[5] = { { 0, (float)H }, { 0, H * 0.18f }, { 70, H * 0.12f }, { 150, H * 0.55f }, { 190, (float)H } };
        c.fill_poly(pylon, 5, k);
        c.line(70, H * 0.12f, 150, H * 0.55f, 2.0f, rgba(255, 120, 50, 70));
        float gx = W * 0.84f, gy = H * 0.30f;
        for (int post = 0; post < 2; post++) {   // lattice towers: two rails and X bracing
            float px = post ? gx + 104 : gx - 4, py = post ? gy + 40 : gy, pw = post ? 20.0f : 24.0f;
            c.fill_rect(RectF(px, py, 3.5f, H - py), k);
            c.fill_rect(RectF(px + pw - 3.5f, py, 3.5f, H - py), k);
            for (float yy = py; yy < H; yy += pw) {
                c.line(px, yy, px + pw, yy + pw, 1.6f, k);
                c.line(px + pw, yy, px, yy + pw, 1.6f, k);
                c.fill_rect(RectF(px, yy, pw, 1.6f), k);
            }
        }
        c.fill_rect(RectF(gx - 140, gy - 8, 300, 12), k);
        for (int i = 0; i < 12; i++) {   // lattice
            float x0 = gx - 140 + i * 25;
            c.line(x0, gy + 4, x0 + 25, gy - 8, 2.0f, k);
        }
        c.line(gx - 120, gy + 4, gx - 120, gy + 120, 1.5f, k);   // hook cable
        c.fill_rect(RectF(gx - 130, gy + 120, 20, 14), k);
        c.fill_circle(gx + 8, gy - 12, 2.2f, rgba(255, 70, 40, 255));
    }
    // foreground walkway with a railing
    c.fill_grad_v(RectF(0, H * 0.90f, (float)W, H * 0.10f), rgba(12, 10, 11), rgba(4, 4, 5));
    c.fill_rect(RectF(0, H * 0.865f, (float)W, 3), rgba(8, 7, 8));
    for (int i = 0; i * 46 < W; i++) c.fill_rect(RectF(i * 46.0f, H * 0.865f, 3, H * 0.04f), rgba(8, 7, 8));
    c.fill_rect(RectF(0, H * 0.90f, (float)W, 1.5f), rgba(255, 140, 70, 40));

    // ---- haze and grain
    c.fill_grad_v(RectF(0, H * 0.55f, (float)W, H * 0.25f), rgba(255, 130, 60, 0), rgba(255, 130, 60, 22));
    u32 seed = 0xBADC0DEu;
    for (int y = 0; y < H; y++) {
        u32* row = out.row(y);
        for (int x = 0; x < W; x++) {
            seed = seed * 1664525u + 1013904223u;
            int g = (int)((seed >> 24) & 7) - 3;
            u32 v = row[x];
            int r = rt_clamp((int)((v >> 16) & 255) + g, 0, 255), gg = rt_clamp((int)((v >> 8) & 255) + g, 0, 255), b = rt_clamp((int)(v & 255) + g, 0, 255);
            row[x] = 0xFF000000u | ((u32)r << 16) | ((u32)gg << 8) | (u32)b;
        }
    }
}
