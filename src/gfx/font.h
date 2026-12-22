// font.h - text rendering with GDI-rasterized, cached glyphs (8-bit coverage).
// The four OFL fonts are embedded as resources and registered privately with
// AddFontMemResourceEx (Windows 2000+), so nothing is installed system-wide.
#pragma once
#include "rt/rt.h"
#include "gfx/canvas.h"

enum FontFace {
    FACE_DISPLAY,   // Orbitron: headings, wordmark
    FACE_BOLD,      // Rajdhani Bold: labels, buttons
    FACE_BODY,      // Rajdhani Medium: body text
    FACE_MONO,      // Share Tech Mono: values, paths, cvar names
    FACE_COUNT
};

struct Glyph {
    int w = 0, h = 0;       // bitmap size
    int ox = 0, oy = 0;     // offset from pen position (x) and from baseline (y, down)
    int adv = 0;            // advance
    int off = -1;           // offset into Font::bits
};

struct Font {
    int face = 0, size = 0, weight = 0;
    HFONT hf = 0;
    int ascent = 0, descent = 0, height = 0, capHeight = 0;
    Vec<Glyph> glyphs;      // index = slot
    Vec<u32> keys;          // hash table: codepoint + 1 (0 = empty)
    Vec<int> slots;
    Vec<u8> bits;

    const Glyph& glyph(u32 cp);
};

bool  fonts_init();                                   // register embedded fonts
void  fonts_reset();                                  // drop all cached sizes (DPI change)
Font* font_get(int face, int px, int weight = 0);     // weight 0 = face default

enum { ALIGN_LEFT = 0, ALIGN_CENTER = 1, ALIGN_RIGHT = 2 };

float text_width(Font* f, const char* s, float tracking = 0);
// Draw with the top of the line box at y. Returns the advance.
float draw_text(Canvas& c, Font* f, float x, float y, const char* s, u32 col, float tracking = 0);
// Vertically centred on the cap height inside r, horizontally aligned.
void  draw_text_in(Canvas& c, Font* f, const RectF& r, const char* s, u32 col, int align = ALIGN_LEFT, float tracking = 0);
// Soft additive glow behind the text, then the text itself.
void  draw_text_glow(Canvas& c, Font* f, float x, float y, const char* s, u32 col, u32 glow, int radius, float tracking = 0);
// Quake colour codes (^1 red ... ^7 white, ^cRGB) as used in player names.
float draw_text_q4(Canvas& c, Font* f, float x, float y, const char* s, u32 defCol);
Str   q4_strip_colors(const char* s);

Str   text_ellipsize(Font* f, const char* s, float maxw, float tracking = 0);
void  text_wrap(Font* f, const char* s, float maxw, Vec<Str>& lines);
