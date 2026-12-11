// The launcher, README and Windows icon share the artwork in tools/logo.py.
#include "app/app.h"
#include "core/log.h"
#include "core/resample.h"
#include "resource.h"

namespace {
// Decode on demand so badge generation also works without a window.
// Filter premultiplied colours to avoid dark fringes on the bright edges.
struct Artwork {
    Image source;
    bool tried = false;

    void resize(int id, int w, int h, Image& out) {
        if (!tried) {
            tried = true;
            HMODULE module = GetModuleHandleW(0);
            HRSRC res = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
            HGLOBAL data = res ? LoadResource(module, res) : 0;
            const u8* bytes = data ? (const u8*)LockResource(data) : 0;
            if (!bytes || !png_decode(bytes, SizeofResource(module, res), source)) {
                log_write("Could not load logo resource %d", id);
                return;
            }
            for (int i = 0; i < source.px.n; i++) {
                u32 p = source.px[i];
                int a = col_a(p);
                source.px[i] = rgba((col_r(p) * a + 127) / 255, (col_g(p) * a + 127) / 255,
                                    (col_b(p) * a + 127) / 255, a);
            }
        }
        if (!source.ok()) return;
        resample(source, w, h, RS_LANCZOS, out);
        for (int i = 0; i < out.px.n; i++) {
            u32 p = out.px[i];
            int a = col_a(p);
            if (!a) { out.px[i] = 0; continue; }
            auto straight = [a](int v) { return rt_min(255, (v * 255 + a / 2) / a); };
            out.px[i] = rgba(straight(col_r(p)), straight(col_g(p)), straight(col_b(p)), a);
        }
    }
};
Artwork monogram, title;
}

void emblem_image(Image& out, int size) {
    monogram.resize(IDR_EMBLEM, size, size, out);
}

void draw_emblem(Canvas& c, float x, float y, float size) {
    // The title bar and About can be visible at the same time.
    static Image small, large;
    Image& icon = size < 44 * app.s ? small : large;
    int width = rt_max(1, f_iround(size));
    if (icon.w != width) emblem_image(icon, width);
    c.blit(icon, f_iround(x), f_iround(y));
}

RectF draw_wordmark(Canvas& c, float cx, float top, float scale) {
    static Image mark;
    int w = rt_max(1, f_iround(468 * app.s * scale));
    int h = rt_max(1, f_iround(w * (290.0f / 900)));
    if (mark.w != w) title.resize(IDR_WORDMARK, w, h, mark);
    int x = f_iround(cx - w * 0.5f), y = f_iround(top);
    c.blit(mark, x, y);
    if (mark.ok() && app.animations && !app.bgStill) {
        // Pulse the inset in the Q, in the original 900 x 290 design space.
        float k = w / 900.0f;
        float light = 0.36f + 0.24f * f_sin(ui.time * 1.7f);
        c.glow_rect(RectF(x + 101 * k, y + 106 * k, 12 * k, 30 * k), 16 * k, col_alpha(th::accent, light));
    }
    return RectF((float)x, (float)y, (float)w, (float)h);
}
