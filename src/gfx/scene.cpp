// scene.cpp - see scene.h.
//
// One ray per pixel against a few dozen boxes, cylinders and capsules, then
// per-pixel lighting with a normal map, a gloss map and shadow rays. Space is
// in metres: x to the right, y up, z into the bay, towards the blast door.
#include "gfx/scene.h"
#include "gfx/canvas.h"
#include "core/dds.h"
#include "core/resample.h"

namespace {

// ============================================================ vectors
struct V3 { float x, y, z; };
inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
inline V3 operator+(const V3& a, const V3& b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline V3 operator-(const V3& a, const V3& b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline V3 operator*(const V3& a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
inline V3 operator*(const V3& a, const V3& b) { return v3(a.x * b.x, a.y * b.y, a.z * b.z); }
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline V3 norm(const V3& a) { float l = dot(a, a); return l > 1e-12f ? a * (1 / f_sqrt(l)) : a; }

// The bay's inside.
const float HALF_W = 4.2f, CEIL = 4.6f, BACK = -6.0f, FRONT = 15.0f;
const float DOOR_HW = 2.6f, DOOR_H = 3.8f;

// ============================================================ textures
// Drawn as two pictures at once, colour and height; the normal map, the worn
// edges and the dirt in the corners all follow from the height.
struct Tex {
    Vec<Image> color;    // alpha: gloss
    Vec<Image> normal;   // x right, y down, z out
};
enum { TX_DECK, TX_WALL, TX_DOOR, TX_PANEL, TX_CRATE, TX_HAZARD, TX_BEAM, TX_COUNT };
Tex g_tex[TX_COUNT];
Tex g_packed;            // the panel after a trip through the game's compressed formats
Vec<u8> g_noise;         // 256 x 256, tiles
bool g_ready = false;

void make_noise() {
    g_noise.resize(256 * 256);
    Vec<float> sum;
    sum.resize(256 * 256);
    float amp = 0.5f;
    u32 seed = 977;
    for (int cells = 8; cells <= 128; cells *= 2, amp *= 0.55f) {
        Vec<float> grid;
        grid.resize(cells * cells);
        for (int i = 0; i < grid.n; i++) {
            seed = seed * 1664525u + 1013904223u;
            grid[i] = (float)(int)(seed >> 20) / 4095.0f;
        }
        int step = 256 / cells;
        for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
            int gx = x / step, gy = y / step, gx1 = (gx + 1) % cells, gy1 = (gy + 1) % cells;
            float fx = f_smooth((float)(x % step) / step), fy = f_smooth((float)(y % step) / step);
            sum[y * 256 + x] += amp * f_lerp(f_lerp(grid[gy * cells + gx], grid[gy * cells + gx1], fx),
                                             f_lerp(grid[gy1 * cells + gx], grid[gy1 * cells + gx1], fx), fy);
        }
    }
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < sum.n; i++) { lo = rt_min(lo, sum[i]); hi = rt_max(hi, sum[i]); }
    for (int i = 0; i < sum.n; i++) g_noise[i] = (u8)f_iround((sum[i] - lo) / (hi - lo) * 255);
}
inline float noise(int x, int y) { return g_noise[((y & 255) << 8) | (x & 255)] * (1 / 255.0f); }

struct Paint {
    Image col, hgt;
    Canvas c, h;
    static u32 grey(int v) { return rgba(v, v, v); }
    void begin(int w, int hh, u32 base, int level) {
        col.alloc(w, hh);
        hgt.alloc(w, hh);
        c.bind(col);
        h.bind(hgt);
        c.clear(base);
        h.clear(grey(level));
    }
    void plate(const RectF& r, float cut, u32 color, int level) {
        c.fill_chamfer(r, cut, color, 15);
        h.fill_chamfer(r, cut, grey(level), 15);
    }
    void rect(const RectF& r, u32 color, int level) {
        c.fill_rect(r, color);
        h.fill_rect(r, grey(level));
    }
    void poly(const V2* p, int n, u32 color, int level) {
        c.fill_poly(p, n, color);
        h.fill_poly(p, n, grey(level));
    }
    void disc(float x, float y, float rad, u32 color, int level) {
        c.fill_circle(x, y, rad, color);
        h.fill_circle(x, y, rad, grey(level));
    }
    void bolt(float x, float y, float rad) {
        disc(x, y, rad * 1.5f, rgba(26, 28, 27), 70);
        disc(x, y, rad, rgba(128, 131, 124), 215);
    }
    // diagonal paint, inside r only
    void stripes(const RectF& r, float w, u32 a, u32 b) {
        c.fill_rect(r, b);
        c.push_clip(r);
        for (float x = r.x - r.h; x < r.r() + r.h; x += w * 2) {
            V2 p[] = { { x, r.b() }, { x + r.h, r.y }, { x + r.h + w, r.y }, { x + w, r.b() } };
            c.fill_poly(p, 4, a);
        }
        c.pop_clip();
    }
};

const u32 AMBER = 0xFFC8923A, SOOT = 0xFF171917;

void mip_chain(Vec<Image>& m) {
    while (m.back().w > 1 || m.back().h > 1) {
        Image half;
        downsample_half(m.back(), half);
        m.push(mv(half));
    }
}

// gloss 0..1; relief: how far the height map leans the normals; grime 0..1.
void finish(Paint& p, float gloss, float relief, float grime, int seed, Tex& out) {
    int w = p.col.w, h = p.col.h;
    Image wide = p.hgt;
    img_box_blur(wide, rt_max(2, w / 80), 2);
    img_box_blur(p.hgt, 1, 1);
    Vec<float> H;
    H.resize(w * h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        H[y * w + x] = col_g(p.hgt.px[y * w + x]) + 5.0f * noise(x * 5 + seed, y * 5) + 9.0f * noise(x + seed * 3, y);
    out.color.clear();
    out.normal.clear();
    Image& col = out.color.push();
    Image& nrm = out.normal.push();
    col.alloc(w, h);
    nrm.alloc(w, h);
    for (int y = 0; y < h; y++) {
        const float* up = &H[((y + h - 1) % h) * w];
        const float* at = &H[y * w];
        const float* dn = &H[((y + 1) % h) * w];
        for (int x = 0; x < w; x++) {
            int i = y * w + x;
            float cav = (col_g(p.hgt.px[i]) - col_g(wide.px[i])) * (1 / 255.0f);
            float n1 = noise(x + seed, y + seed * 7), n2 = noise(x * 3 + seed * 5, y * 3);
            float n3 = noise(x * 7, y * 7 + seed);
            float k = 0.84f + 0.30f * n1 + 0.16f * (n3 - 0.5f);
            if (cav < 0) k *= rt_max(0.35f, 1 + cav * 1.5f);
            float wear = cav > 0 ? cav * 110 * (0.35f + 0.9f * n2) : 0;
            float rust = f_clamp01((n1 - 0.56f) * 5) * f_clamp01(0.35f + n2) * grime;
            u32 c = p.col.px[i];
            float r = col_r(c) * k + wear, g = col_g(c) * k + wear, b = col_b(c) * k + wear * 0.94f;
            r = f_lerp(r, 88 * k, rust * 0.55f);
            g = f_lerp(g, 58 * k, rust * 0.55f);
            b = f_lerp(b, 38 * k, rust * 0.55f);
            float s = gloss * (0.55f + 0.75f * n2 + (cav > 0 ? cav * 1.6f : cav)) * (1 - 0.8f * rust);
            col.px[i] = rgba(rt_clamp(f_iround(r), 0, 255), rt_clamp(f_iround(g), 0, 255), rt_clamp(f_iround(b), 0, 255),
                             rt_clamp(f_iround(s * 255), 0, 255));
            float dx = (at[x ? x - 1 : w - 1] - at[x + 1 < w ? x + 1 : 0]) * relief;
            float dy = (up[x] - dn[x]) * relief;
            float l = 1 / f_sqrt(dx * dx + dy * dy + 1);
            nrm.px[i] = rgba(rt_clamp(f_iround(127.5f + 127.5f * dx * l), 0, 255), rt_clamp(f_iround(127.5f + 127.5f * dy * l), 0, 255),
                             rt_clamp(f_iround(127.5f + 127.5f * l), 0, 255));
        }
    }
    mip_chain(out.color);
    mip_chain(out.normal);
}

// Tread plate with a painted lane and a drain. Covers half the bay's width
// (the other half mirrors it) and 2.1 m of its length.
void tex_deck() {
    Paint p;
    p.begin(1024, 512, rgba(16, 18, 18), 50);
    for (int j = 0; j < 2; j++) for (int i = 0; i < 4; i++) {
        int shade = (i * 5 + j * 3) % 4 * 4;
        p.plate(RectF(256.0f * i + 3, 256.0f * j + 3, 250, 250), 14, rgba(66 + shade, 71 + shade, 69 + shade), 150);
    }
    for (int j = 0; j < 16; j++) for (int i = 0; i < 32; i++) {
        float x = 16.0f + 32 * i, y = 16.0f + 32 * j;
        if (x > 575 && x < 690) continue;
        if (x > 880) continue;
        float s = ((i + j) & 1) ? 1.0f : -1.0f;
        V2 q[] = { { x - 9, y - 9 * s }, { x - 5, y - 11 * s }, { x + 9, y + 9 * s }, { x + 5, y + 11 * s } };
        p.poly(q, 4, rgba(104, 110, 105), 222);
    }
    for (int j = 0; j < 2; j++) for (int i = 0; i < 4; i++)
        for (int k = 0; k < 4; k++) p.bolt(256.0f * i + ((k & 1) ? 236 : 20), 256.0f * j + ((k & 2) ? 236 : 20), 5);
    p.h.fill_rect(RectF(590, 0, 84, 512), Paint::grey(165));
    p.stripes(RectF(596, 0, 72, 512), 45.2f, AMBER, SOOT);
    p.rect(RectF(892, 0, 120, 512), rgba(48, 52, 51), 170);
    p.rect(RectF(904, 0, 96, 512), rgba(9, 10, 10), 20);
    for (int k = 0; k < 16; k++) p.rect(RectF(904, 32.0f * k + 4, 96, 13), rgba(82, 87, 83), 160);
    finish(p, 0.50f, 0.034f, 0.75f, 11, g_tex[TX_DECK]);
}

void tex_wall() {
    Paint p;
    p.begin(512, 512, rgba(17, 19, 19), 45);
    p.plate(RectF(5, 5, 502, 502), 26, rgba(66, 74, 69), 170);
    p.plate(RectF(28, 28, 456, 292), 34, rgba(36, 41, 39), 95);
    for (int i = 0; i < 6; i++) p.plate(RectF(46, 48.0f + i * 43, 420, 34), 9, rgba(72, 80, 75), 150);
    p.plate(RectF(196, 64, 120, 190), 18, rgba(46, 52, 49), 185);
    p.plate(RectF(212, 82, 88, 154), 12, rgba(20, 23, 22), 105);
    for (int i = 0; i < 7; i++) p.rect(RectF(220, 92.0f + i * 20, 72, 9), rgba(98, 104, 97), 178);
    p.plate(RectF(28, 338, 456, 146), 20, rgba(78, 86, 78), 188);
    p.stripes(RectF(48, 452, 190, 16), 14, AMBER, SOOT);
    for (int i = 0; i < 4; i++) p.plate(RectF(268, 356.0f + i * 28, 196, 16), 5, rgba(22, 25, 24), 80);
    p.c.fill_rect(RectF(52, 362, 118, 8), rgba(172, 176, 158));
    p.c.fill_rect(RectF(52, 378, 84, 5), rgba(150, 154, 138));
    p.c.fill_rect(RectF(52, 390, 100, 5), rgba(150, 154, 138));
    for (int i = 0; i < 2; i++) for (int j = 0; j < 5; j++) p.bolt(i ? 495.0f : 17.0f, 44.0f + j * 106, 6);
    finish(p, 0.42f, 0.040f, 1.0f, 29, g_tex[TX_WALL]);
}

// One leaf of the blast door; the other is its mirror image. u = 0 is the seam.
void tex_door() {
    Paint p;
    p.begin(512, 512, rgba(20, 22, 22), 50);
    p.plate(RectF(4, 4, 504, 504), 10, rgba(62, 69, 65), 140);
    for (int i = 0; i < 5; i++) {
        float y = 18.0f + i * 97;
        p.plate(RectF(62, y, 432, 84), 24, rgba(80, 88, 82), 200);
        p.plate(RectF(84, y + 16, 388, 52), 15, rgba(54, 61, 57), 150);
        for (int k = 0; k < 9; k++) p.rect(RectF(268.0f + k * 21, y + 24, 9, 36), rgba(24, 27, 26), 80);
        p.bolt(76, y + 42, 6);
        p.bolt(482, y + 42, 6);
    }
    p.h.fill_rect(RectF(6, 0, 40, 512), Paint::grey(185));
    p.stripes(RectF(8, 0, 36, 512), 34, AMBER, SOOT);
    finish(p, 0.46f, 0.040f, 0.9f, 53, g_tex[TX_DOOR]);
}

// The access plate in the middle of the door: big shapes, a stencil, and
// print fine enough for a smaller or compressed texture to lose.
void tex_panel() {
    Paint p;
    p.begin(512, 512, rgba(22, 25, 24), 60);
    p.plate(RectF(5, 5, 502, 502), 60, rgba(92, 101, 94), 205);
    p.plate(RectF(27, 27, 458, 458), 50, rgba(42, 48, 45), 120);
    p.plate(RectF(39, 39, 434, 434), 44, rgba(80, 90, 82), 165);
    // stencil: bay 04
    u32 ink = rgba(214, 211, 188);
    p.c.fill_chamfer(RectF(96, 92, 136, 190), 30, ink, 15);
    p.c.fill_chamfer(RectF(130, 126, 68, 122), 15, rgba(80, 90, 82), 15);
    p.c.line(136, 238, 192, 136, 15, ink);
    V2 four[] = { { 330, 92 }, { 372, 92 }, { 318, 206 }, { 356, 206 }, { 356, 160 }, { 392, 160 }, { 392, 206 },
                  { 418, 206 }, { 418, 238 }, { 392, 238 }, { 392, 282 }, { 356, 282 }, { 356, 238 }, { 274, 238 }, { 274, 208 } };
    p.c.fill_poly(four, 15, ink);
    p.c.fill_rect(RectF(90, 172, 340, 5), rgba(80, 90, 82));   // the stencil's bridges
    p.stripes(RectF(72, 306, 368, 20), 16, AMBER, SOOT);
    // a vent and a keypad
    p.plate(RectF(70, 344, 176, 104), 14, rgba(26, 30, 28), 85);
    for (int i = 0; i < 6; i++) p.plate(RectF(80, 353.0f + i * 15, 156, 9), 3, rgba(112, 119, 109), 190);
    p.plate(RectF(266, 344, 76, 104), 10, rgba(28, 32, 30), 105);
    for (int j = 0; j < 4; j++) for (int i = 0; i < 3; i++)
        p.plate(RectF(275.0f + i * 21, 353.0f + j * 22, 16, 16), 3, rgba(124, 130, 118), 185);
    // small print: words of a few pixels each
    u32 seed = 40;
    for (int l = 0; l < 9; l++) {
        float x = 360, y = 346.0f + l * 11;
        while (x < 438) {
            seed = seed * 1664525u + 1013904223u;
            float w = 5.0f + (float)(int)(seed >> 28);
            if (x + w > 440) break;
            for (float q = x; q < x + w; q += 3) p.c.fill_rect(RectF(q, y + ((int)q % 2 ? 0 : 1), 2, 5), l < 2 ? rgba(208, 160, 74) : ink);
            x += w + 4;
        }
    }
    for (int i = 0; i < 26; i++) {   // bar code
        seed = seed * 1664525u + 1013904223u;
        p.c.fill_rect(RectF(96.0f + i * 5, 60, 1.0f + (float)(int)((seed >> 27) % 3), 18), ink);
    }
    for (int i = 0; i < 12; i++) p.c.fill_rect(RectF(336.0f + i * 8, i % 4 ? 68.0f : 62.0f, 2, i % 4 ? 8.0f : 14.0f), ink);
    p.bolt(60, 60, 9); p.bolt(452, 60, 9); p.bolt(60, 452, 9); p.bolt(452, 452, 9);
    finish(p, 0.55f, 0.042f, 0.55f, 71, g_tex[TX_PANEL]);
}

void tex_crate() {
    Paint p;
    p.begin(256, 256, rgba(20, 22, 20), 50);
    p.plate(RectF(3, 3, 250, 250), 12, rgba(88, 95, 72), 190);
    p.plate(RectF(24, 24, 208, 208), 16, rgba(58, 64, 50), 110);
    p.plate(RectF(34, 34, 188, 86), 10, rgba(80, 87, 66), 160);
    p.plate(RectF(34, 136, 188, 86), 10, rgba(80, 87, 66), 160);
    p.c.fill_rect(RectF(50, 54, 74, 9), rgba(196, 190, 158));
    p.c.fill_rect(RectF(50, 70, 52, 5), rgba(176, 170, 142));
    p.c.fill_rect(RectF(50, 81, 62, 5), rgba(176, 170, 142));
    V2 up[] = { { 184, 50 }, { 206, 74 }, { 193, 74 }, { 193, 100 }, { 175, 100 }, { 175, 74 }, { 162, 74 } };
    p.c.fill_poly(up, 7, rgba(196, 190, 158));
    p.stripes(RectF(48, 198, 160, 11), 10, AMBER, SOOT);
    p.bolt(13, 13, 5); p.bolt(243, 13, 5); p.bolt(13, 243, 5); p.bolt(243, 243, 5);
    finish(p, 0.32f, 0.040f, 0.8f, 97, g_tex[TX_CRATE]);
}

void tex_hazard() {
    Paint p;
    p.begin(256, 64, rgba(40, 44, 42), 100);
    p.h.fill_rect(RectF(0, 6, 256, 52), Paint::grey(170));
    p.stripes(RectF(0, 6, 256, 52), 32, AMBER, SOOT);
    finish(p, 0.30f, 0.030f, 0.9f, 131, g_tex[TX_HAZARD]);
}

void tex_beam() {
    Paint p;
    p.begin(256, 256, rgba(64, 71, 68), 140);
    p.rect(RectF(0, 0, 256, 34), rgba(78, 85, 81), 185);
    p.rect(RectF(0, 128, 256, 34), rgba(78, 85, 81), 185);
    p.rect(RectF(0, 34, 256, 5), rgba(20, 23, 22), 70);
    p.rect(RectF(0, 162, 256, 5), rgba(20, 23, 22), 70);
    for (int i = 0; i < 4; i++) { p.bolt(32.0f + 64 * i, 17, 7); p.bolt(32.0f + 64 * i, 145, 7); }
    for (int i = 0; i < 4; i++) for (int j = 0; j < 2; j++) p.plate(RectF(14.0f + 64 * i, 62.0f + 128 * j, 36, 42), 8, rgba(40, 45, 43), 90);
    finish(p, 0.45f, 0.034f, 0.9f, 151, g_tex[TX_BEAM]);
}

// The panel as the game keeps it with compression on: DXT1 colour, RXGB normals.
void pack_blocks(const Vec<Image>& src, bool normals, Vec<Image>& out) {
    out.clear();
    for (int m = 0; m < src.n; m++) {
        const Image& s = src[m];
        Image& d = out.push();
        d.alloc(s.w, s.h);
        for (int by = 0; by < s.h; by += 4) for (int bx = 0; bx < s.w; bx += 4) {
            u32 px[16], back[16];
            u8 block[16];
            for (int i = 0; i < 16; i++) {
                u32 c = s.row(rt_min(by + (i >> 2), s.h - 1))[rt_min(bx + (i & 3), s.w - 1)];
                px[i] = normals ? rgba(0, col_g(c), col_b(c), col_r(c)) : c | 0xFF000000u;
            }
            if (normals) { dxt_alpha_block(px, 0xFFFF, block); dxt_color_block(px, 0xFFFF, false, block + 8); }
            else dxt_color_block(px, 0xFFFF, true, block);
            dxt_decode_block(block, normals ? DDS_RXGB : DDS_DXT1, back);
            for (int i = 0; i < 16; i++) {
                int x = bx + (i & 3), y = by + (i >> 2);
                if (x >= s.w || y >= s.h) continue;
                d.row(y)[x] = normals ? rgba(col_a(back[i]), col_g(back[i]), col_b(back[i]))
                                      : (back[i] & 0xFFFFFF) | (s.row(y)[x] & 0xFF000000u);
            }
        }
    }
}

// ============================================================ the bay
enum { M_DECK, M_WALL, M_CEIL, M_DOOR, M_PANEL, M_CRATE, M_HAZARD, M_BEAM, M_PIPE, M_CABLE, M_BARREL, M_BRASS,
       M_LAMP, M_GREEN, M_BEACON, M_MESH, M_BOLT, M_COUNT };
enum { MAP_WORLD, MAP_FIT, MAP_TRIM, MAP_NONE };
struct Mat { int tex, map; float tile; V3 tint; float gloss; };   // tex < 0: plain; map NONE and gloss < 0: glows
const Mat MATS[M_COUNT] = {
    { TX_DECK, MAP_WORLD, 2.1f, { 1, 1, 1 }, 1 },
    { TX_WALL, MAP_WORLD, 2.3f, { 1, 1, 1 }, 1 },
    { TX_BEAM, MAP_WORLD, 2.4f, { 0.62f, 0.64f, 0.64f }, 0.6f },
    { TX_DOOR, MAP_FIT, 1, { 1, 1, 1 }, 1 },
    { TX_PANEL, MAP_FIT, 1, { 1, 1, 1 }, 1 },
    { TX_CRATE, MAP_FIT, 1, { 1.05f, 1.02f, 0.95f }, 1 },
    { TX_HAZARD, MAP_TRIM, 1, { 1, 1, 1 }, 1 },
    { TX_BEAM, MAP_WORLD, 1.2f, { 1, 1, 1 }, 1 },
    { -1, MAP_NONE, 1, { 0.26f, 0.29f, 0.28f }, 0.55f },
    { -1, MAP_NONE, 1, { 0.085f, 0.09f, 0.09f }, 0.5f },
    { -1, MAP_NONE, 1, { 0.44f, 0.27f, 0.12f }, 0.5f },
    { -1, MAP_NONE, 1, { 0.74f, 0.55f, 0.21f }, 1.0f },
    { -1, MAP_NONE, 1, { 1.0f, 0.96f, 0.84f }, -1 },
    { -1, MAP_NONE, 1, { 0.70f, 1.0f, 0.42f }, -1 },
    { -1, MAP_NONE, 1, { 1.0f, 0.62f, 0.20f }, -1 },
    { -1, MAP_NONE, 1, { 0.30f, 0.33f, 0.32f }, 0.6f },
    { -1, MAP_NONE, 1, { 1.0f, 0.80f, 0.46f }, -1 },
};

enum { P_BOX, P_CYL, P_CAPS };
struct Prim {
    int kind, mat;
    V3 a, b;            // box: centre and half size; cylinder: base centre, (radius, height, -); capsule: its ends
    float r, s, c;      // capsule radius; box yaw as sine and cosine
    bool flip;          // mirror the texture (the door's right leaf)
};
enum { G_STRUCTURE, G_BEAMS, G_PIPES, G_CABLES, G_CRATES, G_BARRIER, G_DOOR, G_MESH, G_LAMPS, G_BRASS, G_PLAYER, G_BOLT, G_COUNT };
struct Group { V3 lo, hi; int first, n; };
Vec<Prim> g_prims;
Group g_groups[G_COUNT];

// A cut-out grille hangs in front of the left wall: a frame with a texture
// that is part solid and part hole, which is what alpha to coverage is about.
const float MESH_Z = 5.6f, MESH_X0 = -3.45f, MESH_X1 = -1.05f, MESH_Y0 = 2.35f, MESH_Y1 = 3.95f;
const float MESH_CELL = 0.17f, MESH_WIRE = 0.17f;   // wire: fraction of a cell
bool mesh_solid(float x, float y) {
    float u = (x + y) * (0.70710678f / MESH_CELL), v = (x - y) * (0.70710678f / MESH_CELL);
    return u - f_floor(u) < MESH_WIRE || v - f_floor(v) < MESH_WIRE;
}

Prim& add_box(int mat, float x, float y, float z, float w, float h, float d, float yaw = 0) {
    Prim& p = g_prims.push();
    p.kind = P_BOX;
    p.mat = mat;
    p.a = v3(x, y + h * 0.5f, z);
    p.b = v3(w * 0.5f, h * 0.5f, d * 0.5f);
    p.s = f_sin(yaw);
    p.c = f_cos(yaw);
    p.r = 0;
    p.flip = false;
    return p;
}
void add_cyl(int mat, float x, float y, float z, float rad, float h) {
    Prim& p = g_prims.push();
    p.kind = P_CYL;
    p.mat = mat;
    p.a = v3(x, y, z);
    p.b = v3(rad, h, 0);
    p.r = rad; p.s = 0; p.c = 1; p.flip = false;
}
void add_caps(int mat, const V3& a, const V3& b, float rad) {
    Prim& p = g_prims.push();
    p.kind = P_CAPS;
    p.mat = mat;
    p.a = a;
    p.b = b;
    p.r = rad; p.s = 0; p.c = 1; p.flip = false;
}
void add_cable(const V3& a, const V3& b, float sag, float rad) {
    const int N = 7;
    V3 last = a;
    for (int i = 1; i <= N; i++) {
        float t = (float)i / N;
        V3 p = a + (b - a) * t;
        p.y -= sag * 4 * t * (1 - t);
        add_caps(M_CABLE, last, p, rad);
        last = p;
    }
}

void prim_bounds(const Prim& p, V3& lo, V3& hi) {
    if (p.kind == P_BOX) {
        float ex = f_abs(p.c) * p.b.x + f_abs(p.s) * p.b.z, ez = f_abs(p.s) * p.b.x + f_abs(p.c) * p.b.z;
        lo = v3(p.a.x - ex, p.a.y - p.b.y, p.a.z - ez);
        hi = v3(p.a.x + ex, p.a.y + p.b.y, p.a.z + ez);
    } else if (p.kind == P_CYL) {
        lo = v3(p.a.x - p.r, p.a.y, p.a.z - p.r);
        hi = v3(p.a.x + p.r, p.a.y + p.b.y, p.a.z + p.r);
    } else {
        lo = v3(rt_min(p.a.x, p.b.x) - p.r, rt_min(p.a.y, p.b.y) - p.r, rt_min(p.a.z, p.b.z) - p.r);
        hi = v3(rt_max(p.a.x, p.b.x) + p.r, rt_max(p.a.y, p.b.y) + p.r, rt_max(p.a.z, p.b.z) + p.r);
    }
}
void close_group(int g, int first) {
    Group& o = g_groups[g];
    o.first = first;
    o.n = g_prims.n - first;
    o.lo = v3(1e9f, 1e9f, 1e9f);
    o.hi = v3(-1e9f, -1e9f, -1e9f);
    for (int i = first; i < g_prims.n; i++) {
        V3 lo, hi;
        prim_bounds(g_prims[i], lo, hi);
        o.lo = v3(rt_min(o.lo.x, lo.x), rt_min(o.lo.y, lo.y), rt_min(o.lo.z, lo.z));
        o.hi = v3(rt_max(o.hi.x, hi.x), rt_max(o.hi.y, hi.y), rt_max(o.hi.z, hi.z));
    }
}

void build_bay() {
    int f = g_prims.n;
    for (int s = -1; s <= 1; s += 2) {
        for (int i = 0; i < 4; i++) {
            float z = 1.2f + i * 3.6f;
            add_box(M_BEAM, s * 3.86f, 0, z, 0.68f, CEIL, 0.62f);
        }
        add_box(M_HAZARD, s * 3.98f, 0, 5.0f, 0.44f, 0.42f, 19.0f);
    }
    // the door's frame
    add_box(M_BEAM, -3.02f, 0, 14.7f, 0.84f, CEIL, 0.9f);
    add_box(M_BEAM, 3.02f, 0, 14.7f, 0.84f, CEIL, 0.9f);
    add_box(M_BEAM, 0, DOOR_H, 14.7f, 5.2f, CEIL - DOOR_H, 0.9f);
    close_group(G_STRUCTURE, f);

    f = g_prims.n;
    for (int i = 0; i < 4; i++) add_box(M_BEAM, 0, 4.16f, 1.2f + i * 3.6f, 8.4f, 0.44f, 0.5f);
    add_box(M_BEAM, -1.9f, 4.24f, 5.0f, 0.34f, 0.3f, 20.0f);
    add_box(M_BEAM, 1.9f, 4.24f, 5.0f, 0.34f, 0.3f, 20.0f);
    close_group(G_BEAMS, f);

    f = g_prims.n;
    add_caps(M_PIPE, v3(-3.72f, 3.72f, -6), v3(-3.72f, 3.72f, 15), 0.15f);
    add_caps(M_PIPE, v3(-3.50f, 3.42f, -6), v3(-3.50f, 3.42f, 15), 0.075f);
    add_caps(M_PIPE, v3(3.72f, 3.72f, -6), v3(3.72f, 3.72f, 15), 0.15f);
    add_caps(M_PIPE, v3(3.50f, 3.40f, 5.05f), v3(3.50f, 3.40f, 15), 0.075f);
    add_caps(M_PIPE, v3(3.50f, 3.40f, -6), v3(3.50f, 3.40f, 4.45f), 0.075f);
    close_group(G_PIPES, f);

    f = g_prims.n;
    add_cable(v3(-3.4f, 4.3f, 4.9f), v3(3.1f, 4.35f, 8.4f), 1.15f, 0.045f);
    add_cable(v3(-3.4f, 4.2f, 5.0f), v3(2.7f, 4.4f, 8.2f), 1.45f, 0.028f);
    add_cable(v3(-2.2f, 4.4f, 4.6f), v3(3.4f, 4.0f, 6.2f), 0.80f, 0.022f);
    add_cable(v3(-1.2f, 4.5f, 8.6f), v3(3.5f, 4.1f, 4.9f), 0.95f, 0.034f);
    close_group(G_CABLES, f);

    f = g_prims.n;
    add_box(M_CRATE, -1.95f, 0, 6.9f, 1.45f, 1.45f, 1.45f, 0.16f);
    add_box(M_CRATE, -1.80f, 1.45f, 6.95f, 0.92f, 0.92f, 0.92f, -0.42f);
    add_box(M_CRATE, -2.75f, 0, 8.9f, 1.25f, 1.25f, 1.25f, -0.10f);
    add_box(M_CRATE, 2.35f, 0, 9.6f, 1.35f, 1.35f, 1.35f, 0.38f);
    add_cyl(M_BARREL, 1.25f, 0, 11.2f, 0.36f, 1.05f);
    add_cyl(M_BARREL, 0.45f, 0, 11.9f, 0.36f, 1.05f);
    close_group(G_CRATES, f);

    f = g_prims.n;
    add_box(M_WALL, 1.95f, 0.10f, 4.55f, 1.9f, 1.05f, 0.24f, -0.14f);
    add_box(M_HAZARD, 1.95f, 1.15f, 4.55f, 1.96f, 0.13f, 0.30f, -0.14f);
    add_box(M_BEAM, 1.15f, 0, 4.66f, 0.20f, 0.16f, 0.7f, -0.14f);
    add_box(M_BEAM, 2.75f, 0, 4.44f, 0.20f, 0.16f, 0.7f, -0.14f);
    close_group(G_BARRIER, f);

    f = g_prims.n;
    add_box(M_DOOR, -DOOR_HW / 2, 0, 14.93f, DOOR_HW, DOOR_H, 0.18f).flip = true;
    add_box(M_DOOR, DOOR_HW / 2, 0, 14.93f, DOOR_HW, DOOR_H, 0.18f);
    add_box(M_PANEL, 0, 0.95f, 14.80f, 1.9f, 1.9f, 0.16f);
    close_group(G_DOOR, f);

    f = g_prims.n;
    float mw = MESH_X1 - MESH_X0, mh = MESH_Y1 - MESH_Y0, mx = (MESH_X0 + MESH_X1) / 2;
    add_box(M_PIPE, mx, MESH_Y0 - 0.05f, MESH_Z, mw + 0.1f, 0.05f, 0.05f);
    add_box(M_PIPE, mx, MESH_Y1, MESH_Z, mw + 0.1f, 0.05f, 0.05f);
    add_box(M_PIPE, MESH_X0 - 0.025f, MESH_Y0, MESH_Z, 0.05f, mh, 0.05f);
    add_box(M_PIPE, MESH_X1 + 0.025f, MESH_Y0, MESH_Z, 0.05f, mh, 0.05f);
    add_box(M_PIPE, MESH_X1 - 0.2f, MESH_Y1, MESH_Z, 0.03f, 0.7f, 0.03f);
    add_box(M_PIPE, MESH_X0 + 0.2f, MESH_Y1, MESH_Z, 0.03f, 0.7f, 0.03f);
    close_group(G_MESH, f);

    f = g_prims.n;
    add_box(M_LAMP, 0, 4.13f, 6.6f, 1.7f, 0.07f, 0.34f);
    add_box(M_LAMP, 0, 4.13f, 10.2f, 1.7f, 0.07f, 0.34f);
    add_box(M_GREEN, -2.45f, 0.7f, 14.22f, 0.07f, 2.5f, 0.06f);
    add_box(M_GREEN, 2.45f, 0.7f, 14.22f, 0.07f, 2.5f, 0.06f);
    add_cyl(M_BEACON, 3.36f, 2.45f, 4.8f, 0.11f, 0.22f);
    close_group(G_LAMPS, f);

    f = g_prims.n;   // shell casings, where a machine gun would throw them
    static const float SHELL[][3] = {
        { 0.86f, 2.95f, 0.3f }, { 1.22f, 3.32f, 1.9f }, { 0.52f, 3.24f, 2.7f }, { 1.62f, 2.86f, 0.9f }, { 0.98f, 3.78f, 1.3f },
        { 0.30f, 2.80f, 2.2f }, { 1.40f, 3.62f, 0.1f }, { 0.66f, 3.70f, 0.7f }, { 1.10f, 2.70f, 2.9f }, { 1.86f, 3.34f, 1.6f },
        { 0.18f, 3.44f, 1.1f }, { 0.74f, 4.18f, 2.4f } };
    for (int i = 0; i < COUNTOF(SHELL); i++) {
        V3 c = v3(SHELL[i][0], 0.030f, SHELL[i][1]), d = v3(f_cos(SHELL[i][2]) * 0.075f, 0, f_sin(SHELL[i][2]) * 0.075f);
        add_caps(M_BRASS, c - d, c + d, 0.028f);
    }
    close_group(G_BRASS, f);

    f = g_prims.n;   // whoever is holding the camera: only their shadow is ever drawn
    add_caps(M_PIPE, v3(-0.02f, 0.05f, 0.02f), v3(0.02f, 0.95f, -0.05f), 0.11f);
    add_caps(M_PIPE, v3(0.40f, 0.05f, -0.10f), v3(0.28f, 0.95f, -0.05f), 0.11f);
    add_caps(M_PIPE, v3(0.15f, 0.95f, -0.05f), v3(0.15f, 1.42f, -0.05f), 0.21f);
    add_caps(M_PIPE, v3(-0.13f, 1.50f, -0.05f), v3(0.43f, 1.50f, -0.05f), 0.13f);
    add_caps(M_PIPE, v3(0.43f, 1.48f, -0.05f), v3(0.52f, 1.12f, 0.25f), 0.075f);
    add_caps(M_PIPE, v3(-0.13f, 1.48f, -0.05f), v3(0.20f, 1.12f, 0.35f), 0.075f);
    add_caps(M_PIPE, v3(0.42f, 1.20f, 0.10f), v3(0.42f, 1.25f, 0.85f), 0.06f);
    add_caps(M_PIPE, v3(0.15f, 1.74f, -0.05f), v3(0.15f, 1.80f, -0.03f), 0.13f);
    close_group(G_PLAYER, f);

    f = g_prims.n;
    add_caps(M_BOLT, v3(-0.42f, 1.50f, 4.6f), v3(-0.44f, 1.50f, 5.5f), 0.035f);
    close_group(G_BOLT, f);
}

void prepare() {
    if (g_ready) return;
    make_noise();
    tex_deck();
    tex_wall();
    tex_door();
    tex_panel();
    tex_crate();
    tex_hazard();
    tex_beam();
    build_bay();
    g_ready = true;
}

// ============================================================ rays
struct Ray { V3 o, d, inv; };
inline float recip(float v) { return 1 / (f_abs(v) < 1e-7f ? (v < 0 ? -1e-7f : 1e-7f) : v); }
inline Ray make_ray(const V3& o, const V3& d) {
    Ray r;
    r.o = o;
    r.d = d;
    r.inv = v3(recip(d.x), recip(d.y), recip(d.z));
    return r;
}

enum { ID_NONE = -1, ID_ROOM = 10000, ID_MESH = 10010, ID_SKY = 10011 };
struct Hit { float t; int id, face; };   // face of a box or the room: axis * 2 + (1 when it looks towards +axis)

inline bool slab(const V3& lo, const V3& hi, const Ray& r, float tmax) {
    float ax = (lo.x - r.o.x) * r.inv.x, bx = (hi.x - r.o.x) * r.inv.x;
    float ay = (lo.y - r.o.y) * r.inv.y, by = (hi.y - r.o.y) * r.inv.y;
    float az = (lo.z - r.o.z) * r.inv.z, bz = (hi.z - r.o.z) * r.inv.z;
    float t0 = rt_max(rt_max(rt_min(ax, bx), rt_min(ay, by)), rt_max(rt_min(az, bz), 0.0f));
    float t1 = rt_min(rt_min(rt_max(ax, bx), rt_max(ay, by)), rt_min(rt_max(az, bz), tmax));
    return t0 <= t1;
}

// Distance to the primitive, or a huge number.
float hit_prim(const Prim& p, const Ray& r, int& face) {
    const float MISS = 1e9f;
    if (p.kind == P_BOX) {
        V3 o = r.o - p.a, d = r.d, inv = r.inv;
        if (p.s != 0) {
            o = v3(o.x * p.c - o.z * p.s, o.y, o.x * p.s + o.z * p.c);
            d = v3(d.x * p.c - d.z * p.s, d.y, d.x * p.s + d.z * p.c);
            inv.x = recip(d.x);
            inv.z = recip(d.z);
        }
        float cx = -o.x * inv.x, cy = -o.y * inv.y, cz = -o.z * inv.z;
        float hx = p.b.x * f_abs(inv.x), hy = p.b.y * f_abs(inv.y), hz = p.b.z * f_abs(inv.z);
        float nx = cx - hx, ny = cy - hy, nz = cz - hz;
        float t0 = rt_max(nx, rt_max(ny, nz)), t1 = rt_min(cx + hx, rt_min(cy + hy, cz + hz));
        if (t0 > t1 || t0 <= 1e-4f) return MISS;
        face = t0 == nx ? (d.x < 0 ? 1 : 0) : t0 == ny ? 2 + (d.y < 0 ? 1 : 0) : 4 + (d.z < 0 ? 1 : 0);
        return t0;
    }
    if (p.kind == P_CYL) {
        float ox = r.o.x - p.a.x, oz = r.o.z - p.a.z;
        float a = r.d.x * r.d.x + r.d.z * r.d.z, b = ox * r.d.x + oz * r.d.z, c = ox * ox + oz * oz - p.r * p.r;
        float h = b * b - a * c;
        if (h < 0) return MISS;
        float t = (-b - f_sqrt(h)) / rt_max(a, 1e-9f), y = r.o.y + r.d.y * t - p.a.y;
        if (t > 1e-4f && y >= 0 && y <= p.b.y) { face = 7; return t; }
        float cap = ((r.d.y < 0 ? p.a.y + p.b.y : p.a.y) - r.o.y) * r.inv.y;
        float px = ox + r.d.x * cap, pz = oz + r.d.z * cap;
        if (cap > 1e-4f && px * px + pz * pz <= p.r * p.r) { face = r.d.y < 0 ? 3 : 2; return cap; }
        return MISS;
    }
    V3 ba = p.b - p.a, oa = r.o - p.a;
    float baba = dot(ba, ba), bard = dot(ba, r.d), baoa = dot(ba, oa), rdoa = dot(r.d, oa), oaoa = dot(oa, oa);
    float a = baba - bard * bard, b = baba * rdoa - baoa * bard, c = baba * oaoa - baoa * baoa - p.r * p.r * baba;
    float h = b * b - a * c;
    if (h < 0) return MISS;
    float t = (-b - f_sqrt(h)) / rt_max(a, 1e-9f), y = baoa + t * bard;
    if (y <= 0 || y >= baba) {
        V3 oc = y <= 0 ? oa : r.o - p.b;
        b = dot(r.d, oc);
        h = b * b - (dot(oc, oc) - p.r * p.r);
        if (h <= 0) return MISS;
        t = -b - f_sqrt(h);
    }
    face = 6;
    return t > 1e-4f ? t : MISS;
}

struct Light {
    V3 pos, col;
    float radius, air;    // air: how much of it hangs in the haze
    bool down;            // a lamp in a housing, open below
    bool player;          // the player stands in its way
};
struct Camera { V3 eye, fwd, right, up; };
struct Frame {
    const SceneLook* look;
    int w, h;
    Camera cam[2];        // above and below the tear
    int tearRow;
    float tx, ty;
    Light light[8];
    int lights;
    u32 on;               // groups, by bit
    int shells;
    Vec<float> rgb, depth;
    const Vec<Image>*color, *normal;   // the panel's textures, as stored
    int drop, bumpDrop, glossDrop;     // mip levels the panel's maps give up to a size limit
    volatile LONG row;
    volatile LONG* cancel;
};

int group_count(const Frame& f, int g) { return g == G_BRASS ? f.shells : g_groups[g].n; }

// mesh: 0 looks at the grille's holes at this very point, 1 takes it as solid, 2 as open.
// crossed: the ray went through the grille's frame, and what was there.
void trace(const Frame& f, const Ray& r, int mesh, Hit& h, int* crossed = 0) {
    // the room itself, seen from inside
    float tx = ((r.d.x > 0 ? HALF_W : -HALF_W) - r.o.x) * r.inv.x;
    float ty = ((r.d.y > 0 ? CEIL : 0) - r.o.y) * r.inv.y;
    float tz = ((r.d.z > 0 ? FRONT : BACK) - r.o.z) * r.inv.z;
    h.t = rt_min(tx, rt_min(ty, tz));
    h.face = h.t == tx ? (r.d.x > 0 ? 0 : 1) : h.t == ty ? (r.d.y > 0 ? 2 : 3) : (r.d.z > 0 ? 4 : 5);
    h.id = ID_ROOM + h.face;
    if (h.face == 4 && f.look->sky) {
        float x = r.o.x + r.d.x * h.t, y = r.o.y + r.d.y * h.t;
        if (f_abs(x) < DOOR_HW && y < DOOR_H) { h.id = ID_SKY; h.t = 200; }
    }
    for (int g = 0; g < G_COUNT; g++) {
        if (!(f.on & (1u << g)) || g == G_PLAYER) continue;
        const Group& gr = g_groups[g];
        if (!slab(gr.lo, gr.hi, r, h.t)) continue;
        for (int i = 0, n = group_count(f, g); i < n; i++) {
            int face = 0;
            float t = hit_prim(g_prims[gr.first + i], r, face);
            if (t < h.t) { h.t = t; h.id = gr.first + i; h.face = face; }
        }
    }
    float tm = (MESH_Z - r.o.z) * r.inv.z;
    if (tm > 0 && tm < h.t) {
        float x = r.o.x + r.d.x * tm, y = r.o.y + r.d.y * tm;
        if (x > MESH_X0 && x < MESH_X1 && y > MESH_Y0 && y < MESH_Y1) {
            bool solid = mesh ? mesh == 1 : mesh_solid(x, y);
            if (crossed) *crossed = solid ? 1 : 2;
            if (solid) { h.t = tm; h.id = ID_MESH; h.face = 4; }
        }
    }
}

bool blocked(const Frame& f, const Ray& r, float tmax, bool player) {
    for (int g = 0; g < G_COUNT; g++) {
        if (!(f.on & (1u << g)) || g == G_LAMPS || g == G_BOLT || (g == G_PLAYER && !player)) continue;
        const Group& gr = g_groups[g];
        if (!slab(gr.lo, gr.hi, r, tmax)) continue;
        for (int i = 0, n = group_count(f, g); i < n; i++) {
            int face;
            if (hit_prim(g_prims[gr.first + i], r, face) < tmax) return true;
        }
    }
    return false;
}

// ============================================================ texture filtering
// Bilinear, wrapped; colours stay 8 bits, as the hardware of the day returned them.
inline u32 bilinear(const Image& im, float u, float v) {
    int x = f_ifloor(u * im.w * 256.0f) - 128, y = f_ifloor(v * im.h * 256.0f) - 128;
    u32 fx = (u32)(x & 255), fy = (u32)(y & 255);
    x >>= 8;
    y >>= 8;
    int mx = im.w - 1, my = im.h - 1;
    const u32 *r0 = im.px.d + (y & my) * im.w, *r1 = im.px.d + ((y + 1) & my) * im.w;
    u32 a = r0[x & mx], b = r0[(x + 1) & mx], c = r1[x & mx], d = r1[(x + 1) & mx];
    auto mix = [](u32 p, u32 q, u32 t) {
        u32 rb = p & 0xFF00FF, ag = (p >> 8) & 0xFF00FF;
        rb = (rb + ((((q & 0xFF00FF) - rb) * t) >> 8)) & 0xFF00FF;
        ag = (ag + ((((q >> 8 & 0xFF00FF) - ag) * t) >> 8)) & 0xFF00FF;
        return rb | (ag << 8);
    };
    return mix(mix(a, b, fx), mix(c, d, fx), fy);
}

struct Texel { float r, g, b, a; };
struct Footprint { float u, v, dux, dvx, duy, dvy; };   // where, and how far it moves per pixel

// Trilinear along up to aniso probes on the footprint's long axis.
Texel sample(const Vec<Image>& mips, const Footprint& p, int aniso, float bias, int minLevel) {
    const Image& top = mips[0];
    float w = (float)top.w, h = (float)top.h;
    float lx = f_sqrt(p.dux * p.dux * w * w + p.dvx * p.dvx * h * h), ly = f_sqrt(p.duy * p.duy * w * w + p.dvy * p.dvy * h * h);
    float major = rt_max(lx, ly), minor = rt_max(rt_min(lx, ly), 1e-4f);
    int probes = 1;
    if (aniso > 1) probes = rt_clamp(f_iceil(rt_min(major / minor, 64.0f)), 1, aniso);
    if (major <= 1) probes = 1;
    float lod = f_log2(rt_max(major / probes, 1e-4f)) + bias;
    lod = rt_clamp(lod, (float)minLevel, (float)(mips.n - 1));
    int l0 = f_itrunc(lod), l1 = rt_min(l0 + 1, mips.n - 1);
    float t = lod - l0;
    float su = lx >= ly ? p.dux : p.duy, sv = lx >= ly ? p.dvx : p.dvy;
    int s0[4] = { 0, 0, 0, 0 }, s1[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < probes; i++) {
        float o = probes > 1 ? (i + 0.5f) / probes - 0.5f : 0;
        float u = p.u + su * o, v = p.v + sv * o;
        u32 a = bilinear(mips[l0], u, v);
        s0[0] += col_r(a); s0[1] += col_g(a); s0[2] += col_b(a); s0[3] += col_a(a);
        if (t > 0.01f && l1 != l0) {
            u32 b = bilinear(mips[l1], u, v);
            s1[0] += col_r(b); s1[1] += col_g(b); s1[2] += col_b(b); s1[3] += col_a(b);
        }
    }
    float k = 1 / (255.0f * probes);
    if (t <= 0.01f || l1 == l0) return { s0[0] * k, s0[1] * k, s0[2] * k, s0[3] * k };
    return { (s0[0] + (s1[0] - s0[0]) * t) * k, (s0[1] + (s1[1] - s0[1]) * t) * k,
             (s0[2] + (s1[2] - s0[2]) * t) * k, (s0[3] + (s1[3] - s0[3]) * t) * k };
}

// ============================================================ shading
struct Surface { V3 n, u, v; float ou, ov, su, sv; };   // plane frame: u and v grow right and down

// Texture frame of a box face, in the box's own space.
void face_frame(int face, Surface& s) {
    static const V3 N[6] = { { -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 } };
    static const V3 U[6] = { { 0, 0, -1 }, { 0, 0, 1 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { -1, 0, 0 } };
    static const V3 V[6] = { { 0, -1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0, -1, 0 }, { 0, -1, 0 } };
    s.n = N[face];
    s.u = U[face];
    s.v = V[face];
}
V3 unyaw(const Prim& p, const V3& v) { return p.s == 0 ? v : v3(v.x * p.c + v.z * p.s, v.y, -v.x * p.s + v.z * p.c); }

float airlight(const V3& o, const V3& d, float tmax, const V3& l) {
    V3 q = o - l;
    float b = dot(d, q), s = 1 / f_sqrt(rt_max(0.0f, dot(q, q) - b * b) + 0.03f);
    return s * (f_atan2((tmax + b) * s, 1) - f_atan2(b * s, 1));
}

// The noise tile with interpolation, for shapes bigger than its grain.
float smooth_noise(float x, float y) {
    int ix = f_ifloor(x), iy = f_ifloor(y);
    float fx = x - ix, fy = y - iy;
    return f_lerp(f_lerp(noise(ix, iy), noise(ix + 1, iy), fx), f_lerp(noise(ix, iy + 1), noise(ix + 1, iy + 1), fx), fy);
}
V3 sky(const V3& d, bool black) {
    if (black) return v3(0, 0, 0);
    // a burning horizon, drifting smoke, the towers of another installation
    float el = d.y / rt_max(0.2f, d.z), az = d.x / rt_max(0.2f, d.z);
    float t = f_clamp01(el * 1.7f + 0.06f);
    V3 c = v3(1.60f, 0.80f, 0.24f) * ((1 - t) * (1 - t)) + v3(0.30f, 0.24f, 0.19f) * t;
    float drift = smooth_noise(az * 90 + 40, el * 210 + 90) * 0.65f + smooth_noise(az * 260, el * 520) * 0.35f;
    c = c * (0.30f + 1.25f * drift * drift + 0.25f * drift);
    for (int layer = 0; layer < 2; layer++) {
        float col = az * (layer ? 5.2f : 8.5f) + 40 + layer * 9;
        int i = f_ifloor(col);
        float at = 0.32f + 0.36f * noise(i * 71, i * 5 + 9), wide = 0.10f + 0.18f * noise(i * 13 + 5, i * 31);
        float in = f_abs(col - i - at) / wide, tall = noise(i * 37 + layer * 50, i * 11);
        float top = (layer ? 0.06f : 0.12f) + (layer ? 0.40f : 0.34f) * tall * tall;
        top -= in > 0.62f ? 0.10f * tall : 0;                 // shoulders
        top += in < 0.09f ? 0.10f * tall : 0;                 // a mast
        float ground = (layer ? 0.035f : 0.06f) + 0.05f * smooth_noise(az * 60 + layer * 30, 3);
        if (el > ground && (in > 1 || el > top)) continue;
        c = layer ? v3(0.034f, 0.030f, 0.028f) : v3(0.24f, 0.125f, 0.055f);
        int wx = f_ifloor(az * 130), wy = f_ifloor(el * 120);
        if (layer && in < 0.8f && el > ground && noise(wx * 29, wy * 53) > 0.72f) c = v3(1.0f, 0.62f, 0.22f);
    }
    return c;
}

// Scuffs and bullet holes: the grouping of a shotgun blast on the barrier.
const float PELLET[10][2] = { { -0.12f, 0.62f }, { 0.10f, 0.74f }, { 0.31f, 0.58f }, { -0.34f, 0.50f }, { 0.02f, 0.42f },
                              { 0.22f, 0.30f }, { -0.20f, 0.84f }, { -0.46f, 0.72f }, { 0.44f, 0.80f }, { -0.10f, 0.24f } };
int g_barrier = 0;   // its first primitive
V3 pellet_pos(int i) {
    const Prim& p = g_prims[g_barrier];
    V3 l = v3(PELLET[i][0], PELLET[i][1] - 0.52f, -p.b.z);
    return p.a + unyaw(p, l);
}

V3 shade(const Frame& f, const Camera& cam, const V3& d, const V3& raw, const Hit& h) {
    const SceneLook& k = *f.look;
    if (h.id == ID_SKY) return sky(d, k.blackSky);
    V3 P = cam.eye + d * h.t, N, albedo;
    float gloss = 0.4f;
    int mi;
    Surface s;
    bool flat = true;                    // has a texture frame
    const Prim* p = 0;
    if (h.id == ID_MESH) {
        mi = M_MESH;
        N = v3(0, 0, -1);
        flat = false;
    } else if (h.id >= ID_ROOM) {
        // seen from inside: each face looks back into the bay
        static const int BACKFACE[6] = { 0, 1, 2, 3, 4, 5 };
        face_frame(BACKFACE[h.face], s);
        N = s.n;
        mi = h.face == 3 ? M_DECK : h.face == 2 ? M_CEIL : M_WALL;
        float tile = 1 / MATS[mi].tile;
        s.su = s.sv = tile;
        s.ou = s.ov = 0;
        if (h.face == 3) {               // the deck mirrors about the middle of the bay
            float side = P.x < 0 ? -1.0f : 1.0f;
            s.u = v3(side, 0, 0);
            s.su = 1 / HALF_W;
        } else if (h.face != 2) s.ov = CEIL * tile;
    } else {
        p = &g_prims[h.id];
        mi = p->mat;
        const Mat& m = MATS[mi];
        if (p->kind == P_BOX || h.face == 2 || h.face == 3) {
            face_frame(h.face, s);
            float hu = f_abs(s.u.x) * p->b.x + f_abs(s.u.y) * p->b.y + f_abs(s.u.z) * p->b.z;
            float hv = f_abs(s.v.x) * p->b.x + f_abs(s.v.y) * p->b.y + f_abs(s.v.z) * p->b.z;
            if (m.map == MAP_FIT) { s.su = 0.5f / hu; s.sv = 0.5f / hv; s.ou = s.ov = 0.5f; }
            else if (m.map == MAP_TRIM && hu >= hv) { s.sv = 0.5f / hv; s.su = 0.125f / hv; s.ou = 0; s.ov = 0.5f; }
            else if (m.map == MAP_TRIM) { rt_swap(s.u, s.v); s.sv = 0.5f / hu; s.su = 0.125f / hu; s.ou = 0; s.ov = 0.5f; }
            else { s.su = s.sv = 1 / m.tile; s.ou = hu / m.tile; s.ov = hv / m.tile; }
            if (p->flip) s.su = -s.su;
            s.n = unyaw(*p, s.n);
            s.u = unyaw(*p, s.u);
            s.v = unyaw(*p, s.v);
            N = s.n;
            flat = p->kind == P_BOX;
        } else {
            flat = false;
            V3 axis = p->a;
            if (h.face == 7) axis.y = P.y;
            else {
                V3 ba = p->b - p->a;
                axis = p->a + ba * f_clamp01(dot(P - p->a, ba) / dot(ba, ba));
            }
            N = norm(P - axis);
        }
    }
    const Mat& m = MATS[mi];
    if (m.gloss < 0) return m.tint * 1.25f;   // it is a lamp
    V3 geo = N;
    if (flat && m.tex >= 0) {
        V3 c = p ? p->a : v3(0, 0, 0);
        // where this pixel and its right and lower neighbours meet the plane
        float side = dot(P - cam.eye, s.n);
        V3 rx = raw + cam.right * (2 * f.tx / f.w), ry = raw - cam.up * (2 * f.ty / f.h);
        float ex = dot(rx, s.n), ey = dot(ry, s.n);
        V3 px = cam.eye + rx * (side / (f_abs(ex) > 1e-6f ? ex : 1e-6f)) - P, py = cam.eye + ry * (side / (f_abs(ey) > 1e-6f ? ey : 1e-6f)) - P;
        Footprint fp;
        fp.u = dot(P - c, s.u) * s.su + s.ou;
        fp.v = dot(P - c, s.v) * s.sv + s.ov;
        fp.dux = dot(px, s.u) * s.su; fp.dvx = dot(px, s.v) * s.sv;
        fp.duy = dot(py, s.u) * s.su; fp.dvy = dot(py, s.v) * s.sv;
        bool panel = m.tex == TX_PANEL;
        const Vec<Image>& cm = panel ? *f.color : g_tex[m.tex].color;
        const Vec<Image>& nm = panel ? *f.normal : g_tex[m.tex].normal;
        Texel t = sample(cm, fp, k.aniso, k.lodBias, panel ? f.drop : 0);
        albedo = v3(t.r, t.g, t.b) * m.tint;
        if (panel && f.glossDrop != f.drop) t.a = sample(cm, fp, k.aniso, k.lodBias, f.glossDrop).a;
        gloss = t.a * m.gloss;
        if (k.bump) {
            Texel n = sample(nm, fp, k.aniso, k.lodBias, panel ? f.bumpDrop : 0);
            float su = p && p->flip ? -1.0f : 1.0f;
            N = norm(s.u * ((n.r * 2 - 1) * su) + s.v * (n.g * 2 - 1) + s.n * rt_max(0.05f, n.b * 2 - 1));
        }
    } else {
        albedo = m.tint;
        gloss = m.gloss;
        if (mi == M_BARREL) {
            float band = P.y;
            if ((band > 0.32f && band < 0.37f) || (band > 0.68f && band < 0.73f)) albedo = albedo * 0.45f;
            if (band > 0.44f && band < 0.62f) albedo = v3(0.16f, 0.17f, 0.15f);
        }
    }
    if (h.id == g_barrier && h.face == 4 && (k.decals || k.impacts)) {
        for (int i = 0; i < 10; i++) {
            V3 q = P - pellet_pos(i);
            float r2 = dot(q, q);
            if (r2 > 0.0081f) continue;
            float r = f_sqrt(r2);
            if (!k.decals) continue;
            float hole = f_clamp01((r - 0.022f) / 0.010f), soot = f_clamp01(r / 0.09f);
            albedo = albedo * (hole * (0.30f + 0.70f * soot));
            float rim = 1 - f_abs(r - 0.036f) / 0.010f;     // bare metal round the hole
            if (rim > 0) albedo = albedo + v3(0.42f, 0.41f, 0.37f) * rim;
            gloss *= hole;
        }
    }

    // a little light everywhere, or the corners would be holes
    V3 sum = albedo * v3(0.050f, 0.058f, 0.056f);
    if (k.ambient) {
        float up = N.y * 0.5f + 0.5f, back = f_clamp01(-N.z * 0.5f + 0.5f);
        V3 amb = v3(0.050f, 0.046f, 0.036f) * (1 - up) + v3(0.105f, 0.130f, 0.125f) * up + v3(0.050f, 0.060f, 0.050f) * back;
        sum = sum + albedo * amb;
    }
    if (k.flatLight > 0) sum = sum + albedo * (k.flatLight * 0.9f);

    for (int i = 0; i < f.lights; i++) {
        const Light& l = f.light[i];
        V3 to = l.pos - P;
        float d2 = dot(to, to);
        if (d2 >= l.radius * l.radius) continue;
        float dist = f_sqrt(d2), inv = 1 / rt_max(dist, 1e-3f);
        V3 L = to * inv;
        if (dot(L, geo) <= 0) continue;
        float ndl = dot(L, N);
        float fall = 1 - d2 / (l.radius * l.radius);
        fall = fall * fall;
        if (l.down) fall *= f_smooth((L.y - 0.22f) / 0.42f);
        if (fall <= 0.002f) continue;
        V3 H = norm(L - d);
        float sp = 0;
        if (k.specular) {
            float a = rt_max(0.0f, dot(N, H));
            a *= a; a *= a; a *= a; a *= a;            // ^16
            sp = (a * 0.55f + a * a * a * 0.9f) * gloss;
        }
        if (ndl <= 0 && sp <= 0.004f) continue;
        if (k.shadows) {
            Ray r = make_ray(P + geo * 0.004f, L);
            if (blocked(f, r, dist - 0.02f, l.player)) continue;
        }
        V3 c = l.col * fall;
        sum = sum + c * (albedo * rt_max(0.0f, ndl) + v3(sp, sp, sp));
    }
    return sum;
}

// Haze and the light hanging in it, for the whole distance the eye looks through.
V3 haze(const Frame& f, const V3& eye, const V3& d, float t, const V3& c) {
    if (f.look->blackSky && t > 100) return c;
    t = rt_min(t, 60.0f);
    float k = 1 - f_exp(-t * 0.016f);
    V3 o = c * (1 - k) + v3(0.045f, 0.058f, 0.046f) * k;
    for (int i = 0; i < f.lights; i++) {
        const Light& l = f.light[i];
        if (l.air > 0) o = o + l.col * (l.air * airlight(eye, d, t, l.pos));
    }
    return o;
}

inline float shoulder(float x) {
    if (x < 0.72f) return x;
    float y = (x - 0.72f) / 0.28f;
    return 0.72f + 0.28f * y / (1 + y);
}

// Direct3D's sample positions, in sixteenths of a pixel.
const i8 SPOT2[] = { 4, 4, -4, -4 };
const i8 SPOT4[] = { -2, -6, 6, -2, -6, 2, 2, 6 };
const i8 SPOT8[] = { 1, -3, -1, 3, 5, 1, -3, -5, -5, 5, -7, -1, 3, 7, 7, -7 };
const i8 SPOT16[] = { 1, 1, -1, -3, -3, 2, 4, -1, -5, -2, 2, 5, 5, 3, 3, -5, -2, 6, 0, -7, -4, -6, -6, 4, -8, 0, 7, -4, 6, 7, -7, -8 };

void render_row(Frame& f, int y) {
    const SceneLook& k = *f.look;
    const Camera& cam = f.cam[y >= f.tearRow ? 1 : 0];
    int ns = k.samples >= 16 ? 16 : k.samples >= 8 ? 8 : k.samples >= 4 ? 4 : k.samples >= 2 ? 2 : 1;
    const i8* spot = ns == 16 ? SPOT16 : ns == 8 ? SPOT8 : ns == 4 ? SPOT4 : SPOT2;
    float* out = &f.rgb[y * f.w * 3];
    float* zout = &f.depth[y * f.w];
    auto dir = [&](float x, float yy) {
        return cam.fwd + cam.right * ((x / f.w * 2 - 1) * f.tx) + cam.up * ((1 - yy / f.h * 2) * f.ty);
    };
    auto finish_pixel = [&](const V3& d, const V3& raw, const Hit& h) {
        V3 c = haze(f, cam.eye, d, h.t, shade(f, cam, d, raw, h));
        return v3(shoulder(c.x), shoulder(c.y), shoulder(c.z));
    };
    for (int x = 0; x < f.w; x++, out += 3) {
        V3 raw = dir(x + 0.5f, y + 0.5f), d = norm(raw);
        Hit h;
        int crossed = 0;
        trace(f, make_ray(cam.eye, d), 0, h, &crossed);
        zout[x] = h.t * dot(d, cam.fwd);
        V3 c;
        if (ns == 1) c = finish_pixel(d, raw, h);
        else {
            // coverage at every sample, colour once per surface
            struct Part { Hit h; V3 raw; int n; } part[16];
            int parts = 0;
            int mode = k.alphaToCoverage || !crossed ? 0 : crossed;
            for (int i = 0; i < ns; i++) {
                V3 sr = dir(x + 0.5f + spot[i * 2] / 16.0f, y + 0.5f + spot[i * 2 + 1] / 16.0f);
                Hit sh;
                trace(f, make_ray(cam.eye, norm(sr)), mode, sh);
                int j = 0;
                while (j < parts && !(part[j].h.id == sh.id && part[j].h.face == sh.face)) j++;
                if (j == parts) {
                    parts++;
                    part[j].n = 0;
                    bool centre = sh.id == h.id && sh.face == h.face;
                    part[j].h = centre ? h : sh;
                    part[j].raw = centre ? raw : sr;
                }
                part[j].n++;
            }
            c = v3(0, 0, 0);
            for (int j = 0; j < parts; j++) c = c + finish_pixel(norm(part[j].raw), part[j].raw, part[j].h) * ((float)part[j].n / ns);
        }
        out[0] = c.x;
        out[1] = c.y;
        out[2] = c.z;
    }
}

DWORD WINAPI row_thread(LPVOID p) {
    Frame& f = *(Frame*)p;
    for (;;) {
        int y = (int)InterlockedIncrement(&f.row) - 1;
        if (y >= f.h || (f.cancel && *f.cancel)) return 0;
        render_row(f, y);
    }
}

// ============================================================ sprites
bool project(const Frame& f, const V3& p, float& x, float& y, float& z) {
    V3 q = p - f.cam[0].eye;
    z = dot(q, f.cam[0].fwd);
    if (z < 0.05f) return false;
    x = (dot(q, f.cam[0].right) / (z * f.tx) + 1) * 0.5f * f.w;
    y = (1 - dot(q, f.cam[0].up) / (z * f.ty)) * 0.5f * f.h;
    return true;
}
void add_light(Frame& f, int x, int y, float z, const V3& c, float k) {
    if (x < 0 || y < 0 || x >= f.w || y >= f.h || f.depth[y * f.w + x] < z) return;
    float* p = &f.rgb[(y * f.w + x) * 3];
    p[0] += c.x * k;
    p[1] += c.y * k;
    p[2] += c.z * k;
}
void glow(Frame& f, const V3& at, float radius, const V3& c, float power = 2) {
    float x, y, z;
    if (!project(f, at, x, y, z)) return;
    float r = radius * f.w * 0.5f / (z * f.tx);
    if (r < 0.7f) r = 0.7f;
    int x0 = rt_max(0, f_ifloor(x - r)), x1 = rt_min(f.w - 1, f_iceil(x + r));
    int y0 = rt_max(0, f_ifloor(y - r)), y1 = rt_min(f.h - 1, f_iceil(y + r));
    for (int j = y0; j <= y1; j++) for (int i = x0; i <= x1; i++) {
        float dx = (i + 0.5f - x) / r, dy = (j + 0.5f - y) / r, q = 1 - dx * dx - dy * dy;
        if (q <= 0) continue;
        q *= q;
        if (power > 2) q *= q * q;
        add_light(f, i, j, z - 0.12f, c, q);
    }
}
void streak(Frame& f, const V3& a, const V3& b, const V3& c, float width) {
    float x0, y0, z0, x1, y1, z1;
    if (!project(f, a, x0, y0, z0) || !project(f, b, x1, y1, z1)) return;
    float dx = x1 - x0, dy = y1 - y0, len = f_sqrt(dx * dx + dy * dy);
    int n = rt_clamp(f_iceil(len * 1.6f), 1, 200);
    float px = rt_max(1.0f, width * f.w * 0.5f / (z0 * f.tx));      // thinner than a pixel: dimmer
    float k = rt_min(1.0f, width * f.w * 0.5f / (z0 * f.tx) + 0.35f);
    for (int i = 0; i <= n; i++) {
        float t = (float)i / n, x = x0 + dx * t - 0.5f, y = y0 + dy * t - 0.5f, z = f_lerp(z0, z1, t);
        int ix = f_ifloor(x), iy = f_ifloor(y);
        float fx = x - ix, fy = y - iy, w = k * (1 - 0.75f * t) * rt_min(1.5f, px) * rt_max(0.4f, 1.0f / rt_max(1.0f, n / rt_max(len, 1.0f)));
        add_light(f, ix, iy, z, c, w * (1 - fx) * (1 - fy));
        add_light(f, ix + 1, iy, z, c, w * fx * (1 - fy));
        add_light(f, ix, iy + 1, z, c, w * (1 - fx) * fy);
        add_light(f, ix + 1, iy + 1, z, c, w * fx * fy);
    }
}

struct Dice {
    u32 s;
    float next() { s = s * 1664525u + 1013904223u; return (float)(int)(s >> 12) * (1 / 1048576.0f); }
    float between(float a, float b) { return a + (b - a) * next(); }
};

const V3 BREAK = { 3.46f, 3.36f, 4.76f };   // where the small pipe on the right has burst

void effects(Frame& f) {
    const SceneLook& k = *f.look;
    if (k.sparks > 0) {
        Dice r = { 4711 };
        int n = f_iround(130 * k.sparks);
        for (int i = 0; i < n; i++) {
            float age = r.next() * 0.72f, sp = r.between(1.4f, 4.4f), a = r.between(2.3f, 4.0f), e = r.between(-0.75f, 0.75f);
            V3 v = v3(f_cos(a) * sp, r.between(-0.4f, 2.0f), f_sin(a) * sp * 0.8f + e);
            V3 p = BREAK + v * age;
            p.y -= 4.9f * age * age;
            V3 vel = v3(v.x, v.y - 9.8f * age, v.z);
            if (p.y < 0.03f) { p.y = 0.03f + (0.03f - p.y) * 0.3f; vel.y = -vel.y * 0.3f; }
            float hot = 1 - age / 0.72f;
            streak(f, p, p - vel * 0.035f, v3(1.5f, 0.75f + 0.55f * hot, 0.25f + 0.55f * hot) * (0.45f + 0.9f * hot), 0.016f);
        }
        glow(f, BREAK, 0.55f, v3(0.8f, 0.62f, 0.38f), 3);
        glow(f, BREAK, 0.16f, v3(1.4f, 1.2f, 0.9f));
    }
    for (int i = 0; i < k.impacts && i < 10; i++) {
        Dice r = { 100u + (u32)i * 77 };
        V3 p = pellet_pos(i);
        p.z -= 0.03f;
        glow(f, p, 0.17f, v3(0.75f, 0.50f, 0.24f), 3);
        glow(f, p, 0.06f, v3(1.2f, 1.0f, 0.75f));
        for (int j = 0; j < 7; j++) {
            V3 v = v3(r.between(-1, 1), r.between(-0.5f, 1), r.between(-1.2f, -0.3f));
            streak(f, p + v * 0.22f, p + v * 0.08f, v3(1.3f, 0.85f, 0.4f), 0.010f);
        }
    }
    if (k.bolt) {
        for (int i = 0; i < 4; i++) glow(f, v3(-0.425f, 1.50f, 4.65f + i * 0.26f), 0.26f, v3(0.42f, 0.22f, 0.07f), 3);
        glow(f, v3(-0.42f, 1.50f, 4.7f), 0.5f, v3(0.30f, 0.15f, 0.04f));
    }
    if (k.flash) {
        float x = SCENE_MUZZLE_X * f.w, y = SCENE_MUZZLE_Y * f.h, r = f.h * 0.30f;
        for (int j = 0; j < f.h; j++) for (int i = 0; i < f.w; i++) {
            float dx = i + 0.5f - x, dy = j + 0.5f - y, d = f_sqrt(dx * dx + dy * dy) / r;
            if (d >= 1) continue;
            float a = f_atan2(dy, dx), ray = 0.55f + 0.45f * f_cos(a * 5 + 0.6f), core = f_clamp01(1 - d * 3.2f);
            float q = (1 - d) * (1 - d) * (0.35f + ray * f_clamp01(1 - d * (1.9f - ray * 1.1f)) * 2.2f) + core * 1.4f;
            float* p = &f.rgb[(j * f.w + i) * 3];
            p[0] += 1.25f * q;
            p[1] += 0.92f * q;
            p[2] += 0.50f * q;
        }
    }
    for (int i = 0; i < f.lights; i++) {
        const Light& l = f.light[i];
        if (l.air > 0.02f && !l.player) glow(f, l.pos, 0.9f, l.col * (l.air * 2.2f), 3);
    }
}

// Bright spots bleed a little, as they do in an eye.
void bloom(Frame& f) {
    int w = rt_max(1, f.w / 4), h = rt_max(1, f.h / 4);
    Vec<float> a, b;
    a.resize(w * h * 3);
    b.resize(w * h * 3);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) {
        float s = 0;
        for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++)
            s += rt_max(0.0f, f.rgb[(rt_min(f.h - 1, y * 4 + j) * f.w + rt_min(f.w - 1, x * 4 + i)) * 3 + c] - 0.62f);
        a[(y * w + x) * 3 + c] = s * (1 / 16.0f);
    }
    int rad = rt_max(1, w / 26);
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) {
            float s = 0;
            for (int i = -rad; i <= rad; i++) s += a[(y * w + rt_clamp(x + i, 0, w - 1)) * 3 + c];
            b[(y * w + x) * 3 + c] = s / (2 * rad + 1);
        }
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) {
            float s = 0;
            for (int i = -rad; i <= rad; i++) s += b[(rt_clamp(y + i, 0, h - 1) * w + x) * 3 + c];
            a[(y * w + x) * 3 + c] = s / (2 * rad + 1);
        }
    }
    for (int y = 0; y < f.h; y++) for (int x = 0; x < f.w; x++) {
        float u = rt_clamp((x + 0.5f) / 4 - 0.5f, 0.0f, w - 1.0f), v = rt_clamp((y + 0.5f) / 4 - 0.5f, 0.0f, h - 1.0f);
        int x0 = f_itrunc(u), y0 = f_itrunc(v), x1 = rt_min(x0 + 1, w - 1), y1 = rt_min(y0 + 1, h - 1);
        float fx = u - x0, fy = v - y0;
        float* p = &f.rgb[(y * f.w + x) * 3];
        for (int c = 0; c < 3; c++)
            p[c] += 0.9f * f_lerp(f_lerp(a[(y0 * w + x0) * 3 + c], a[(y0 * w + x1) * 3 + c], fx),
                                  f_lerp(a[(y1 * w + x0) * 3 + c], a[(y1 * w + x1) * 3 + c], fx), fy);
    }
}

Camera look_at(const V3& eye, const V3& at, float yaw = 0) {
    Camera c;
    c.eye = eye;
    V3 d = norm(at - eye);
    if (yaw != 0) { float s = f_sin(yaw), k = f_cos(yaw); d = v3(d.x * k + d.z * s, d.y, d.z * k - d.x * s); }
    c.fwd = d;
    c.right = norm(cross(v3(0, 1, 0), d));
    c.up = cross(c.fwd, c.right);
    return c;
}

void setup(Frame& f, const SceneLook& k) {
    V3 eye, at;
    switch (k.shot) {
    case SHOT_FLOOR: eye = v3(-0.55f, 0.58f, 0.9f); at = v3(0.55f, -0.05f, 9.0f); break;
    case SHOT_PANEL: eye = v3(0.58f, 2.16f, 13.45f); at = v3(0.02f, 1.80f, 14.72f); break;
    case SHOT_CABLES: eye = v3(0.75f, 1.9f, 1.9f); at = v3(-0.62f, 3.60f, 6.0f); break;
    case SHOT_BARRIER: eye = v3(1.05f, 1.16f, 2.75f); at = v3(1.80f, 0.70f, 4.5f); break;
    case SHOT_DOOR: eye = v3(-1.15f, 1.50f, 9.9f); at = v3(0.18f, 2.12f, 15.0f); break;
    default: eye = v3(0.30f, 1.66f, 0.1f); at = v3(0.02f, 1.36f, 9.0f); break;
    }
    f.cam[0] = look_at(eye, at);
    f.cam[1] = look_at(eye, at, k.tear ? 0.13f : 0);
    f.tearRow = k.tear ? f_iround(f.h * 0.56f) : f.h;
    // g_fov is the width of a 4:3 picture; a wider one sees more at its sides
    f.ty = f_sin(k.fov * PI_F / 360) / f_cos(k.fov * PI_F / 360) * 0.75f;
    f.tx = f.ty * f.w / f.h;
    f.lights = 0;
    auto add = [&](const V3& p, const V3& c, float radius, float air, bool down = false, bool player = false) {
        Light& l = f.light[f.lights++];
        l.pos = p; l.col = c; l.radius = radius; l.air = air; l.down = down; l.player = player;
    };
    if (k.player) {
        // everything else goes dim, so the shadow has the floor to itself
        add(v3(1.25f, 3.0f, -3.4f), v3(1.0f, 0.93f, 0.80f) * 2.6f, 13, 0, false, k.player == 2);
        add(v3(0, 4.02f, 10.2f), v3(1.0f, 0.92f, 0.74f) * 0.9f, 7, 0.045f, true);
        add(v3(0, 3.0f, 13.6f), v3(0.50f, 1.0f, 0.34f) * 0.8f, 6, 0.03f);
    } else {
        add(v3(0, 4.02f, 6.6f), v3(1.0f, 0.92f, 0.74f) * 2.15f, 8.2f, 0.055f, true);
        add(v3(0, 4.02f, 10.2f), v3(1.0f, 0.92f, 0.74f) * 1.7f, 7.4f, 0.045f, true);
        if (k.shot == SHOT_PANEL) {          // close up, a work lamp rakes across the plate instead
            add(v3(-1.5f, 3.25f, 13.9f), v3(1.0f, 0.93f, 0.78f) * 1.25f, 5.4f, 0);
            add(v3(1.9f, 0.9f, 13.6f), v3(0.50f, 1.0f, 0.34f) * 0.42f, 4.0f, 0);
        } else add(v3(0, 2.9f, 13.3f), v3(0.50f, 1.0f, 0.34f) * 0.85f, 6.0f, 0.030f);
        if (k.shot == SHOT_BARRIER) add(v3(0.35f, 2.55f, 2.3f), v3(1.0f, 0.94f, 0.82f) * 1.75f, 5.2f, 0);
        else add(v3(-1.5f, 3.4f, 1.2f), v3(0.74f, 0.80f, 0.78f) * 1.45f, 7.6f, 0);
    }
    add(v3(3.14f, 2.56f, 4.8f), v3(1.0f, 0.50f, 0.12f) * 1.3f, 4.4f, 0.03f);
    if (k.sparks > 0) add(BREAK - v3(0.25f, 0.1f, 0), v3(1.0f, 0.78f, 0.50f) * 1.5f, 4.0f, 0);
    if (k.bolt == 2 && f.lights < 8) add(v3(-0.42f, 1.50f, 4.9f), v3(1.0f, 0.52f, 0.14f) * 2.6f, 5.0f, 0.02f);
    if (k.flash == 2 && f.lights < 8) {
        const Camera& c = f.cam[0];
        V3 p = c.eye + c.fwd * 1.1f + c.right * (1.1f * f.tx * (SCENE_MUZZLE_X * 2 - 1)) + c.up * (1.1f * f.ty * (1 - SCENE_MUZZLE_Y * 2));
        add(p, v3(1.0f, 0.80f, 0.44f) * 2.4f, 9.5f, 0);
    }
    f.on = (1u << G_COUNT) - 1;
    if (k.sky) f.on &= ~(1u << G_DOOR);
    if (k.player != 2) f.on &= ~(1u << G_PLAYER);
    if (!k.bolt) f.on &= ~(1u << G_BOLT);
    if (k.brass <= 0) f.on &= ~(1u << G_BRASS);
    f.shells = rt_min(k.brass, g_groups[G_BRASS].n);
    g_barrier = g_groups[G_BARRIER].first;
    f.color = &g_tex[TX_PANEL].color;
    f.normal = &g_tex[TX_PANEL].normal;
    if (k.shot == SHOT_PANEL && k.compressed) {
        if (!g_packed.color.n) pack_blocks(g_tex[TX_PANEL].color, false, g_packed.color);
        f.color = &g_packed.color;
    }
    if (k.shot == SHOT_PANEL && k.packedNormals) {
        if (!g_packed.normal.n) pack_blocks(g_tex[TX_PANEL].normal, true, g_packed.normal);
        f.normal = &g_packed.normal;
    }
    auto drop = [](int texels) { int n = 0; for (int s = 512; s > rt_max(8, texels); s /= 2) n++; return n; };
    f.drop = drop(k.texels);
    f.bumpDrop = drop(k.bumpTexels);
    f.glossDrop = drop(k.glossTexels);
}

}  // namespace

bool scene_render(const SceneLook& look, int w, int h, Image& out, volatile LONG* cancel) {
    prepare();
    if (cancel && *cancel) return false;
    int rw = w, rh = h;
    if (look.sharpness < 0.999f) {
        rw = rt_max(16, f_iround(w * look.sharpness));
        rh = rt_max(9, f_iround(h * look.sharpness));
    }
    Frame f;
    f.look = &look;
    f.w = rw;
    f.h = rh;
    f.row = 0;
    f.cancel = cancel;
    f.rgb.resize(rw * rh * 3);
    f.depth.resize(rw * rh);
    setup(f, look);

    SYSTEM_INFO si;
    GetSystemInfo(&si);
    HANDLE help[7];
    int helpers = 0, want = rt_clamp((int)si.dwNumberOfProcessors - 1, 0, 7);
    for (int i = 0; i < want; i++) {
        DWORD tid;
        HANDLE t = CreateThread(0, 0, row_thread, &f, 0, &tid);
        if (!t) break;
        SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL);   // the launcher keeps drawing meanwhile
        help[helpers++] = t;
    }
    row_thread(&f);
    if (helpers) WaitForMultipleObjects(helpers, help, TRUE, INFINITE);
    for (int i = 0; i < helpers; i++) CloseHandle(help[i]);
    if (cancel && *cancel) return false;

    effects(f);
    bloom(f);

    // r_brightness and r_gamma, applied the way the engine fills its gamma ramp
    u8 ramp[1025];
    for (int i = 0; i <= 1024; i++) {
        float v = f_clamp01(i / 1024.0f * look.brightness);
        if (look.gamma != 1) v = f_pow(v, 1 / rt_max(0.1f, look.gamma));
        ramp[i] = (u8)rt_clamp(f_iround(v * 255), 0, 255);
    }
    static const u8 BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    Image img;
    img.alloc(rw, rh);
    for (int y = 0; y < rh; y++) {
        float vy = (y + 0.5f) / rh * 2 - 1;
        for (int x = 0; x < rw; x++) {
            float vx = (x + 0.5f) / rw * 2 - 1, dark = 1 - 0.20f * (vx * vx * 0.7f + vy * vy * 0.5f);
            const float* p = &f.rgb[(y * rw + x) * 3];
            float dith = (BAYER[(y & 3) * 4 + (x & 3)] - 7.5f) * (4.0f / 16);
            int c[3];
            for (int i = 0; i < 3; i++) c[i] = ramp[rt_clamp(f_iround(shoulder(p[i]) * dark * 1024 + dith), 0, 1024)];
            img.px[y * rw + x] = rgba(c[0], c[1], c[2]);
        }
    }
    if (look.doubleVision) {
        Image a = img;
        int dx = rt_max(1, rw / 28), dy = rt_max(1, rh / 60);
        for (int y = 0; y < rh; y++) for (int x = 0; x < rw; x++) {
            u32 p = a.row(rt_max(0, y - dy))[rt_max(0, x - dx)], q = a.row(rt_min(rh - 1, y + dy))[rt_min(rw - 1, x + dx)];
            img.row(y)[x] = 0xFF000000u | (((p & 0xFEFEFE) >> 1) + ((q & 0xFEFEFE) >> 1));
        }
    }
    if (rw != w || rh != h) img_scale(img, out, w, h);
    else out = mv(img);
    return true;
}
