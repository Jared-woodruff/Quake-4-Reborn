#include "gfx/font.h"
#include "resource.h"

static HDC g_dc = 0;
static bool g_registered[FACE_COUNT];
static Vec<Font*> g_fonts;

static const int FACE_RES[FACE_COUNT] = { IDR_FONT_ORBITRON, IDR_FONT_RAJDHANI_BOLD, IDR_FONT_RAJDHANI_MED, IDR_FONT_MONO };
static const wchar_t* const FACE_NAME[FACE_COUNT] = { L"Orbitron", L"Rajdhani", L"Rajdhani Medium", L"Share Tech Mono" };
static const int FACE_WEIGHT[FACE_COUNT] = { FW_NORMAL, FW_BOLD, FW_NORMAL, FW_NORMAL };

bool fonts_init() {
    if (!g_dc) g_dc = CreateCompatibleDC(0);
    HMODULE mod = GetModuleHandleW(0);
    bool all = true;
    for (int i = 0; i < FACE_COUNT; i++) {
        HRSRC r = FindResourceW(mod, MAKEINTRESOURCEW(FACE_RES[i]), (LPCWSTR)RT_RCDATA);
        HGLOBAL g = r ? LoadResource(mod, r) : 0;
        void* data = g ? LockResource(g) : 0;
        DWORD size = r ? SizeofResource(mod, r) : 0;
        DWORD count = 0;
        g_registered[i] = data && size && AddFontMemResourceEx(data, size, 0, &count) && count > 0;
        all = all && g_registered[i];
    }
    return all;
}

static void glow_cache_clear();

void fonts_reset() {
    glow_cache_clear();
    // Release the selected font before deleting it on a scale change.
    if (g_dc) { DeleteDC(g_dc); g_dc = 0; }
    for (int i = 0; i < g_fonts.n; i++) {
        if (g_fonts[i]->hf) DeleteObject(g_fonts[i]->hf);
        delete g_fonts[i];
    }
    g_fonts.clear();
}

Font* font_get(int face, int px, int weight) {
    if (px < 4) px = 4;
    if (!weight) weight = FACE_WEIGHT[face];
    for (int i = 0; i < g_fonts.n; i++) {
        Font* f = g_fonts[i];
        if (f->face == face && f->size == px && f->weight == weight) return f;
    }
    if (!g_dc) g_dc = CreateCompatibleDC(0);
    Font* f = new Font();
    f->face = face;
    f->size = px;
    f->weight = weight;
    const wchar_t* name = g_registered[face] ? FACE_NAME[face] : (face == FACE_MONO ? L"Courier New" : L"Tahoma");
    // negative height = character height (em size) in pixels
    f->hf = CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                        CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, name);
    SelectObject(g_dc, f->hf);
    TEXTMETRICW tm = {};
    GetTextMetricsW(g_dc, &tm);
    f->ascent = tm.tmAscent;
    f->descent = tm.tmDescent;
    f->height = tm.tmHeight;
    f->keys.resize(256);
    f->slots.resize(256);
    for (int i = 0; i < 256; i++) f->keys[i] = 0;
    const Glyph& H = f->glyph('H');
    f->capHeight = H.h > 0 ? H.h : (f->ascent * 7) / 10;
    g_fonts.push(f);
    return f;
}

static int glyph_slot_find(Font* f, u32 cp, bool& found) {
    int cap = f->keys.n;
    u32 hsh = (cp * 2654435761u) & (u32)(cap - 1);
    for (int i = 0; i < cap; i++) {
        int s = (int)((hsh + (u32)i) & (u32)(cap - 1));
        if (f->keys[s] == cp + 1) { found = true; return s; }
        if (f->keys[s] == 0) { found = false; return s; }
    }
    found = false;
    return -1;
}

// The embedded fonts have the Latin alphabet only. A character one of them
// lacks (Cyrillic paths, Chinese mod names, translated Windows messages)
// comes from the first of these that has it.
static HFONT fallback_font(const Font& f, wchar_t wc) {
    static const wchar_t* const NAMES[] = { L"Segoe UI", L"Tahoma", L"Microsoft YaHei UI", L"Meiryo UI", L"Malgun Gothic",
                                            L"MS UI Gothic", L"SimSun", L"Gulim", L"Segoe UI Symbol" };
    WORD gi = 0xFFFF;
    if (GetGlyphIndicesW(g_dc, &wc, 1, &gi, GGI_MARK_NONEXISTING_GLYPHS) == GDI_ERROR || gi != 0xFFFF) return 0;
    for (int i = 0; i < COUNTOF(NAMES); i++) {
        HFONT h = CreateFontW(-f.size, 0, 0, 0, f.weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                              CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, NAMES[i]);
        SelectObject(g_dc, h);
        if (GetGlyphIndicesW(g_dc, &wc, 1, &gi, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR && gi != 0xFFFF) return h;
        SelectObject(g_dc, f.hf);
        DeleteObject(h);
    }
    return 0;
}

const Glyph& Font::glyph(u32 cp) {
    bool found;
    int s = glyph_slot_find(this, cp, found);
    if (found) return glyphs[slots[s]];
    if (glyphs.n * 2 >= keys.n) {   // grow the table
        Vec<u32> ok = keys;
        Vec<int> os = slots;
        keys.resize(keys.n * 2);
        slots.resize(keys.n);
        for (int i = 0; i < keys.n; i++) keys[i] = 0;
        for (int i = 0; i < ok.n; i++) {
            if (!ok[i]) continue;
            bool f2;
            int ns = glyph_slot_find(this, ok[i] - 1, f2);
            keys[ns] = ok[i];
            slots[ns] = os[i];
        }
        s = glyph_slot_find(this, cp, found);
    }
    Glyph g;
    SelectObject(g_dc, hf);
    wchar_t wc = cp > 0xFFFF ? 0xFFFD : (wchar_t)cp;   // GDI takes 16-bit characters
    HFONT other = fallback_font(*this, wc);
    GLYPHMETRICS gm;
    MAT2 m = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
    DWORD need = GetGlyphOutlineW(g_dc, wc, GGO_GRAY8_BITMAP, &gm, 0, 0, &m);
    if (need != GDI_ERROR) {
        g.adv = gm.gmCellIncX;
        g.ox = gm.gmptGlyphOrigin.x;
        g.oy = -gm.gmptGlyphOrigin.y;
        if (need > 0) {
            Vec<u8> buf;
            buf.resize((int)need);
            if (GetGlyphOutlineW(g_dc, wc, GGO_GRAY8_BITMAP, &gm, need, buf.d, &m) != GDI_ERROR) {
                g.w = gm.gmBlackBoxX;
                g.h = gm.gmBlackBoxY;
                int pitch = (g.w + 3) & ~3;
                g.off = bits.n;
                bits.resize(bits.n + g.w * g.h);
                for (int y = 0; y < g.h; y++)
                    for (int x = 0; x < g.w; x++) {
                        int v = buf[y * pitch + x];   // 0..64
                        bits[g.off + y * g.w + x] = (u8)(v >= 64 ? 255 : v * 4);
                    }
            }
        }
    } else {
        SIZE sz = {};
        GetTextExtentPoint32W(g_dc, &wc, 1, &sz);
        g.adv = sz.cx;
    }
    if (other) { SelectObject(g_dc, hf); DeleteObject(other); }
    slots[s] = glyphs.n;
    keys[s] = cp + 1;
    glyphs.push(g);
    return glyphs.back();
}

// ------------------------------------------------------------ drawing
// Glyphs sit on whole pixels, so the pen and the tracking have to as well:
// rounding them one by one makes uneven gaps ("8x M SAA").
static inline float whole(float v) { return f_floor(v + 0.5f); }

float text_width(Font* f, const char* s, float tracking) {
    tracking = whole(tracking);
    float w = 0;
    int n = 0;
    while (*s) {
        u32 cp = utf8_decode(s);
        w += f->glyph(cp).adv + tracking;
        n++;
    }
    return n ? w - tracking : 0;
}

float draw_text(Canvas& c, Font* f, float x, float y, const char* s, u32 col, float tracking) {
    tracking = whole(tracking);
    const float start = whole(x);
    float pen = start;
    int base = f_iround(y) + f->ascent;
    while (*s) {
        u32 cp = utf8_decode(s);
        const Glyph& g = f->glyph(cp);
        if (g.off >= 0 && g.w > 0)
            c.mask(f->bits.d + g.off, g.w, g.h, g.w, (int)pen + g.ox, base + g.oy, col);
        pen += g.adv + tracking;
    }
    return pen - start;
}

void draw_text_in(Canvas& c, Font* f, const RectF& r, const char* s, u32 col, int align, float tracking) {
    float tw = text_width(f, s, tracking);
    float x = r.x;
    if (align == ALIGN_CENTER) x = r.x + (r.w - tw) * 0.5f;
    else if (align == ALIGN_RIGHT) x = r.r() - tw;
    // centre the cap height: baseline at cy + cap/2
    float baseline = r.cy() + f->capHeight * 0.5f;
    draw_text(c, f, x, f_floor(baseline + 0.5f) - f->ascent, s, col, tracking);
}

// Blurred text masks for draw_text_glow. Blurring is far too slow to redo every
// frame, and glowing text (titles, the wordmark) rarely changes, so the last
// few masks are kept. Cleared by fonts_reset (fonts are recreated on DPI change).
struct GlowMask {
    Font* f = 0;
    Str text;
    int radius = 0;
    float tracking = 0;
    int mw = 0, mh = 0, pad = 0;
    Vec<u8> m;
    u32 used = 0;
};
static GlowMask g_glows[16];
static u32 g_glowTick;

static void glow_cache_clear() {
    for (int i = 0; i < COUNTOF(g_glows); i++) { g_glows[i].f = 0; g_glows[i].m.clear(); g_glows[i].used = 0; }
}

static const GlowMask& glow_mask(Font* f, const char* s, int radius, float tracking) {
    tracking = whole(tracking);
    g_glowTick++;
    GlowMask* slot = &g_glows[0];
    for (int i = 0; i < COUNTOF(g_glows); i++) {
        GlowMask& g = g_glows[i];
        if (g.f == f && g.radius == radius && g.tracking == tracking && g.text.eq(s)) { g.used = g_glowTick; return g; }
        if (g.used < slot->used) slot = &g;   // least recently used
    }
    GlowMask& g = *slot;
    g.f = f;
    g.text = s;
    g.radius = radius;
    g.tracking = tracking;
    g.used = g_glowTick;
    float tw = text_width(f, s, tracking);
    g.pad = radius * 2 + 2;
    g.mw = (int)tw + g.pad * 2 + 4;
    g.mh = f->height + g.pad * 2;
    g.m.resize(g.mw * g.mh);
    memset(g.m.d, 0, g.m.n);
    float pen = (float)g.pad;
    int base = g.pad + f->ascent;
    const char* p = s;
    while (*p) {
        u32 cp = utf8_decode(p);
        const Glyph& gl = f->glyph(cp);
        int gx = f_iround(pen) + gl.ox, gy = base + gl.oy;
        for (int j = 0; j < gl.h; j++) {
            int yy = gy + j;
            if (yy < 0 || yy >= g.mh) continue;
            for (int i = 0; i < gl.w; i++) {
                int xx = gx + i;
                if (xx < 0 || xx >= g.mw) continue;
                u8 v = f->bits[gl.off + j * gl.w + i];
                if (v > g.m[yy * g.mw + xx]) g.m[yy * g.mw + xx] = v;
            }
        }
        pen += gl.adv + tracking;
    }
    mask_box_blur(g.m, g.mw, g.mh, radius, 3);
    return g;
}

void draw_text_glow(Canvas& c, Font* f, float x, float y, const char* s, u32 col, u32 glow, int radius, float tracking) {
    const GlowMask& g = glow_mask(f, s, radius, tracking);
    c.mask(g.m.d, g.mw, g.mh, g.mw, (int)whole(x) - g.pad, f_iround(y) - g.pad, glow, true);
    draw_text(c, f, x, y, s, col, tracking);
}

static u32 q4_color(char d) {
    switch (d) {
    case '0': return rgba(40, 40, 40);
    case '1': return rgba(255, 70, 60);
    case '2': return rgba(80, 230, 90);
    case '3': return rgba(255, 225, 60);
    case '4': return rgba(70, 110, 255);
    case '5': return rgba(60, 220, 240);
    case '6': return rgba(240, 80, 230);
    case '7': return rgba(255, 255, 255);
    case '8': return rgba(140, 140, 140);
    case '9': return rgba(255, 150, 40);
    }
    return 0;
}

float draw_text_q4(Canvas& c, Font* f, float x, float y, const char* s, u32 defCol) {
    u32 col = defCol;
    float pen = x;
    while (*s) {
        if (s[0] == '^' && s[1]) {
            if ((s[1] == 'c' || s[1] == 'C') && is_digit(s[2]) && is_digit(s[3]) && is_digit(s[4])) {
                col = rgba((s[2] - '0') * 255 / 9, (s[3] - '0') * 255 / 9, (s[4] - '0') * 255 / 9);
                s += 5;
                continue;
            }
            u32 qc = q4_color(s[1]);
            if (qc) { col = qc; s += 2; continue; }
        }
        char buf[8];
        const char* start = s;
        utf8_decode(s);
        int n = (int)(s - start);
        memcpy(buf, start, n);
        buf[n] = 0;
        pen += draw_text(c, f, pen, y, buf, col);
    }
    return pen - x;
}

Str q4_strip_colors(const char* s) {
    Str r;
    while (*s) {
        if (s[0] == '^' && s[1]) {
            if ((s[1] == 'c' || s[1] == 'C') && is_digit(s[2]) && is_digit(s[3]) && is_digit(s[4])) { s += 5; continue; }
            if (is_digit(s[1])) { s += 2; continue; }
        }
        r.append_char(*s++);
    }
    return r;
}

Str text_ellipsize(Font* f, const char* s, float maxw, float tracking) {
    if (text_width(f, s, tracking) <= maxw) return Str(s);
    tracking = whole(tracking);
    float ell = text_width(f, "\xE2\x80\xA6");
    Str r;
    float w = 0;
    const char* p = s;
    while (*p) {
        const char* start = p;
        u32 cp = utf8_decode(p);
        float a = (float)f->glyph(cp).adv + tracking;
        if (w + a + ell > maxw) break;
        r.append(start, (int)(p - start));
        w += a;
    }
    r += "\xE2\x80\xA6";
    return r;
}

void text_wrap(Font* f, const char* s, float maxw, Vec<Str>& lines) {
    lines.clear();
    Str cur;
    const char* p = s;
    while (*p) {
        if (*p == '\n') { lines.push(cur); cur.clear(); p++; continue; }
        const char* ws = p;
        while (*p && *p != ' ' && *p != '\n') p++;
        Str word(ws, (int)(p - ws));
        Str trial = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && text_width(f, trial.c()) > maxw) {
            lines.push(cur);
            cur = word;
        } else {
            cur = trial;
        }
        // a word wider than the line, such as a path: carried on in the next one
        while (text_width(f, cur.c()) > maxw) {
            const char* q = cur.c();
            float w = 0;
            int keep = 0;
            while (*q) {
                w += f->glyph(utf8_decode(q)).adv;
                if (keep && w > maxw) break;
                keep = (int)(q - cur.c());
            }
            if (keep >= cur.len()) break;
            // rather after a separator, so that names stay whole
            for (int i = keep; i > keep / 2; i--)
                if (cur[i - 1] == '\\' || cur[i - 1] == '/' || cur[i - 1] == '_' || cur[i - 1] == '-') { keep = i; break; }
            lines.push(cur.sub(0, keep));
            cur = cur.sub(keep, cur.len() - keep);
        }
        while (*p == ' ') p++;
    }
    if (!cur.empty()) lines.push(cur);
}
