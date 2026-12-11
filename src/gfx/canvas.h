// canvas.h - software 2D renderer for the launcher UI.
//
// Draws into a 32-bit top-down pixel buffer (a DIB section). Everything is
// anti-aliased: rectangles take fractional coverage at their edges, rounded
// and chamfered shapes use the signed-area accumulation rasterizer (the
// technique of font-rs), circles use distance coverage. Colours are
// 0xAARRGGBB, straight (not premultiplied) alpha; the target is opaque.
#pragma once
#include "rt/rt.h"
#include "core/image.h"

struct V2 { float x, y; };

struct RectF {
    float x = 0, y = 0, w = 0, h = 0;
    RectF() {}
    RectF(float X, float Y, float W, float H) : x(X), y(Y), w(W), h(H) {}
    float r() const { return x + w; }
    float b() const { return y + h; }
    float cx() const { return x + w * 0.5f; }
    float cy() const { return y + h * 0.5f; }
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    RectF inset(float d) const { return RectF(x + d, y + d, w - 2 * d, h - 2 * d); }
    RectF inset(float dx, float dy) const { return RectF(x + dx, y + dy, w - 2 * dx, h - 2 * dy); }
    RectF offset(float dx, float dy) const { return RectF(x + dx, y + dy, w, h); }
    RectF cut_left(float a) { RectF o(x, y, a, h); x += a; w -= a; return o; }
    RectF cut_right(float a) { RectF o(r() - a, y, a, h); w -= a; return o; }
    RectF cut_top(float a) { RectF o(x, y, w, a); y += a; h -= a; return o; }
    RectF cut_bottom(float a) { RectF o(x, b() - a, w, a); h -= a; return o; }
};
RectF rect_intersect(const RectF& a, const RectF& b);

// ---------------------------------------------------------------- colours
inline u32 rgba(int r, int g, int b, int a = 255) {
    return ((u32)(a & 255) << 24) | ((u32)(r & 255) << 16) | ((u32)(g & 255) << 8) | (u32)(b & 255);
}
inline int col_a(u32 c) { return (int)(c >> 24); }
inline int col_r(u32 c) { return (int)((c >> 16) & 255); }
inline int col_g(u32 c) { return (int)((c >> 8) & 255); }
inline int col_b(u32 c) { return (int)(c & 255); }
u32 col_alpha(u32 c, float mul);            // scale alpha
u32 col_with_alpha(u32 c, int a);           // replace alpha
u32 col_lerp(u32 a, u32 b, float t);        // all four channels
u32 col_mul(u32 c, float k);                // scale rgb (brightness)
u32 col_hex(const char* hex);               // "#RRGGBB" / "#RRGGBBAA"

// ---------------------------------------------------------------- canvas
struct Canvas {
    u32* px = 0;
    int w = 0, h = 0;
    int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;   // clip rectangle (pixels)
    Vec<RectF> clipStack;
    Vec<float> acc;                           // rasterizer accumulation buffer

    void bind(u32* p, int W, int H);
    void bind(Image& img) { bind(img.px.d, img.w, img.h); }
    void push_clip(const RectF& r);           // intersects with the current clip
    void pop_clip();
    RectF clip_rect() const { return RectF((float)cx0, (float)cy0, (float)(cx1 - cx0), (float)(cy1 - cy0)); }

    void clear(u32 c);
    void fill_rect(const RectF& r, u32 c);
    void fill_rect_add(const RectF& r, u32 c);                 // additive
    void fill_grad_v(const RectF& r, u32 top, u32 bottom);
    void fill_grad_h(const RectF& r, u32 left, u32 right);
    void stroke_rect(const RectF& r, float th, u32 c);

    // polygons (any orientation, nonzero-ish; best for simple shapes)
    void fill_poly(const V2* p, int n, u32 c, bool additive = false);
    void fill_poly_grad_v(const V2* p, int n, u32 top, u32 bottom, float y0, float y1);
    void stroke_poly(const V2* p, int n, float th, u32 c, bool closed = true);
    void line(float x0, float y0, float x1, float y1, float th, u32 c);
    // several contours as one shape: p holds them one after another, counts[i] points each.
    // Contours wound the same way merge where they overlap; one wound the other way cuts a hole.
    void fill_path(const V2* p, const int* counts, int ncont, u32 c);
    void fill_path_grad_v(const V2* p, const int* counts, int ncont, u32 top, u32 bottom, float y0, float y1);

    void fill_rrect(const RectF& r, float rad, u32 c);
    void fill_rrect_grad_v(const RectF& r, float rad, u32 top, u32 bottom);
    void stroke_rrect(const RectF& r, float rad, float th, u32 c);
    void fill_circle(float x, float y, float rad, u32 c, bool additive = false);
    void stroke_circle(float x, float y, float rad, float th, u32 c);
    void arc(float x, float y, float rad, float th, float a0, float a1, u32 c);

    // chamfered "sci-fi" panel: corners cut at 45 degrees. cuts = TL, TR, BR, BL
    void fill_chamfer(const RectF& r, float cut, u32 c, int corners = 0x5);
    void fill_chamfer_grad_v(const RectF& r, float cut, u32 top, u32 bottom, int corners = 0x5);
    void stroke_chamfer(const RectF& r, float cut, float th, u32 c, int corners = 0x5);

    // soft shadows / glows (analytic gaussian-ish falloff)
    void shadow_rect(const RectF& r, float rad, float blur, u32 c);
    void glow_rect(const RectF& r, float blur, u32 c);         // additive

    // images
    void blit(const Image& img, int x, int y, int alpha = 256);
    void blit_scaled(const Image& img, const RectF& dst, int alpha = 256, bool additive = false);
    void blit_rect(const Image& img, int sx, int sy, int sw, int sh, int dx, int dy);   // opaque copy
    void mask(const u8* m, int mw, int mh, int pitch, int x, int y, u32 c, bool additive = false);  // 0..255 coverage

    void darken(const RectF& r, float amount);                 // multiply rgb by (1-amount)
};

// ---------------------------------------------------------------- image ops
void img_box_blur(Image& img, int radius, int passes = 2);
void img_scale(const Image& src, Image& dst, int W, int H);                    // bilinear, fixed point
void img_scale_cover(const Image& src, Image& dst, int W, int H, float srcAspect,
                     float anchorX = 0.5f, float anchorY = 0.5f);  // crop to fill, preserving a focal point
void mask_box_blur(Vec<u8>& m, int w, int h, int radius, int passes = 2);
