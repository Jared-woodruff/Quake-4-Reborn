#include "game/q4remaster.h"
#include "game/q4install.h"
#include "game/q4mods.h"
#include "game/q4material.h"
#include "core/fs.h"
#include "core/log.h"
#include "core/pk4.h"
#include "core/image.h"
#include "core/dds.h"
#include "core/resample.h"
#include "core/sys.h"
#include "core/ini.h"
#include <shlobj.h>

// ============================================================ presets
static const RmPreset PRESETS[RM_PRESET_COUNT] = {
    { "weapons", "Weapons", "weapons_hd", "Weapons HD", "Guns, grenades and projectiles",
      "models/weapons/*" },
    { "characters", "Characters", "characters_hd", "Characters HD", "Marines, Strogg and vehicles",
      "models/characters/*;models/monsters/*;models/vehicles/*" },
    { "levels", "Levels", "levels_hd", "Levels HD", "Walls, floors and machines",
      "textures/*;models/mapobjects/*" },
    // what the menus' GUIs draw (guis/mainmenu.gui, mpmain.gui, the settings and loading screens):
    // their own folders, the level pictures the loading screen shows, the 4 pictures they take
    // from gfx/guis/common (whose other 256 are the levels' screens), the mouse pointer and the
    // scroll bars' arrows (EXCLUDE keeps the bars and thumbs the GUI code sizes by their pixels)
    { "menus", "Menus", "menus_hd", "Menus HD", "Menus and loading screens",
      "gfx/guis/mainmenu/*;gfx/guis/loadscreens/*;gfx/guis/common/32_sqsolid;gfx/guis/common/arrow6;"
      "gfx/guis/common/gradient3;gfx/guis/common/static1;gfx/guis/guicursor_*;gfx/guis/scrollbar*;gfx/mp/awards/*" },
    { "effects", "Effects", "effects_hd", "Effects HD", "Smoke, sparks, fire and decals",
      "gfx/effects/*;gfx/decals/*;textures/decals/*" },
    { "reflections", "Reflections", "reflections_hd", "Reflections HD", "Environment and reflection maps", "gfx/env/*" },
    { "everything", "Everything", "quake4_hd", "Quake 4 HD", "Every texture in the game",
      "*" },
};
// gfx/lights/: the game keeps light images uncompressed and builds the first ones from
// the .tga whatever a pack holds (quake4-notes.md); soft light shapes gain little.
// fonts/: glyph pages pair with metrics files; leave them alone.
// The GUI code sizes a few images by their pixels: a list's or edit box's
// scroll bar is as wide as scrollbarv (as tall as scrollbarh), and its thumb
// and every slider's thumbShader (slider_bar, in all the menus' sliders) as
// big as the image (InitScroller and idSliderWindow in the Doom 3 source; the
// same in Quake4.exe). Enlarged, they would draw 2x or 4x as big. The code
// only loads the arrows (scrollbar_up and the rest), so those can be.
static const char* const EXCLUDE = "gfx/lights/*;fonts/*;gfx/guis/scrollbarv;gfx/guis/scrollbarh;"
                                   "gfx/guis/scrollbar_thumb;gfx/guis/mainmenu/slider_bar";
// Where the GUIs' own images are: they name them by path, without a material.
static const char* const GUI_IMAGES = "gfx/guis/*;gfx/mp/*";
// A Classic run from 1.2 can resume. Older versions must not resume new finishes.
static int pipeline(int style) { return style == RM_CLASSIC ? 1 : 2; }

const RmPreset& rm_preset(int i) { return PRESETS[rt_clamp(i, 0, RM_PRESET_COUNT - 1)]; }

int rm_max_size(int scale) { return scale >= 4 ? 4096 : 2048; }

int rm_preset_find(const char* key) {
    for (int i = 0; i < RM_PRESET_COUNT; i++) if (str_ieq(PRESETS[i].key, key)) return i;
    return -1;
}

// ============================================================ small helpers
static bool glob_match(const char* p, const char* s) {
    const char* star = 0;
    const char* ss = 0;
    while (*s) {
        if (*p == '?' || *p == *s) { p++; s++; continue; }
        if (*p == '*') { star = p++; ss = s; continue; }
        if (star) { p = star + 1; s = ++ss; continue; }
        return false;
    }
    while (*p == '*') p++;
    return !*p;
}

static bool glob_any(const char* list, const char* a, const char* b) {
    Str pat;
    for (const char* p = list;; p++) {
        if (*p == ';' || !*p) {
            Str t = pat.trim();
            if (!t.empty() && (glob_match(t.c(), a) || glob_match(t.c(), b))) return true;
            pat.clear();
            if (!*p) return false;
        } else {
            pat += *p;
        }
    }
}

// Stable merge sort of indices.
template <class F>
static void sort_idx(Vec<int>& v, F less) {
    Vec<int> tmp;
    tmp.resize(v.n);
    for (int w = 1; w < v.n; w *= 2) {
        for (int i = 0; i < v.n; i += 2 * w) {
            int a = i, am = rt_min(i + w, v.n), b = am, bm = rt_min(i + 2 * w, v.n), k = i;
            while (a < am && b < bm) tmp[k++] = less(v[b], v[a]) ? v[b++] : v[a++];
            while (a < am) tmp[k++] = v[a++];
            while (b < bm) tmp[k++] = v[b++];
        }
        rt_swap(v, tmp);
    }
}

static Str hashed(const char* key, const char* ext) {
    u32 h1 = 2166136261u, h2 = 0x811C9DC5u ^ 0x5bd1e995u;
    for (const char* p = key; *p; p++) {
        h1 = (h1 ^ (u8)*p) * 16777619u;
        h2 = (h2 ^ (u8)*p) * 0x01000193u + 0x9E3779B9u;
    }
    return Str::fmt("%08x%08x%s", h1, h2, ext);
}

static void wipe_dir(const char* dir) {
    // Never follow a redirected scratch folder into another directory.
    DWORD attrs = GetFileAttributesW(WBuf(dir));
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return;
    Vec<Str> names;
    if (fs_list(dir, names, false))
        for (int i = 0; i < names.n; i++) fs_delete(path_join(dir, names[i].c()).c());
    Vec<Str> dirs;
    if (fs_list(dir, dirs, true))
        for (int i = 0; i < dirs.n; i++) {
            if (dirs[i] == "." || dirs[i] == "..") continue;
            Str sub = path_join(dir, dirs[i].c());
            DWORD a = GetFileAttributesW(WBuf(sub));
            if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            wipe_dir(sub.c());
            RemoveDirectoryW(WBuf(sub));
        }
}

static float mp_of(int w, int h) { return (float)w * (float)h * 1e-6f; }

// ============================================================ pixels
enum { ROLE_COLOR, ROLE_NORMAL, ROLE_HEIGHT };

static bool has_alpha(const Image& im) {
    const u32* p = im.px.d;
    for (int i = 0; i < im.px.n; i++) if ((p[i] >> 24) < 250) return true;
    return false;
}

static inline u32 grey_of(u32 v) { return (((v >> 16) & 255) + ((v >> 8) & 255) + (v & 255)) / 3; }

static void to_grey(Image& im) {
    u32* p = im.px.d;
    for (int i = 0; i < im.px.n; i++) { u32 g = grey_of(p[i]); p[i] = 0xFF000000u | (g << 16) | (g << 8) | g; }
}

static void make_alpha(Image& im) {
    u32* p = im.px.d;
    for (int i = 0; i < im.px.n; i++) p[i] = (grey_of(p[i]) << 24) | 0xFFFFFFu;
}

static void opaque(Image& im) {
    u32* p = im.px.d;
    for (int i = 0; i < im.px.n; i++) p[i] |= 0xFF000000u;
}

// The eight ways a cube face can be stored (numpy rot90 / flips / transpose).
static void orient_image(const Image& a, int k, Image& out) {
    int W = a.w, H = a.h;
    bool swap = k == 1 || k == 3 || k == 6 || k == 7;
    out.alloc(swap ? H : W, swap ? W : H);
    for (int y = 0; y < out.h; y++) {
        u32* o = out.row(y);
        for (int x = 0; x < out.w; x++) {
            int sx, sy;
            switch (k) {
            case 1: sy = x; sx = W - 1 - y; break;
            case 2: sy = H - 1 - y; sx = W - 1 - x; break;
            case 3: sy = H - 1 - x; sx = y; break;
            case 4: sy = y; sx = W - 1 - x; break;
            case 5: sy = H - 1 - y; sx = x; break;
            case 6: sy = x; sx = y; break;
            case 7: sy = H - 1 - x; sx = W - 1 - y; break;
            default: sy = y; sx = x; break;
            }
            o[x] = a.row(sy)[sx];
        }
    }
}

// numpy.pad: "wrap" for tiling world textures, "reflect" (edge not repeated) otherwise.
static int pad_index(int i, int n, bool wrap) {
    if (wrap) return ((i % n) + n) % n;
    if (n == 1) return 0;
    while (i < 0 || i >= n) i = i < 0 ? -i : 2 * (n - 1) - i;
    return i;
}

static void pad_image(const Image& a, int pad, bool wrap, Image& out) {
    out.alloc(a.w + 2 * pad, a.h + 2 * pad);
    for (int y = 0; y < out.h; y++) {
        const u32* s = a.row(pad_index(y - pad, a.h, wrap));
        u32* o = out.row(y);
        for (int x = 0; x < out.w; x++) o[x] = s[pad_index(x - pad, a.w, wrap)];
    }
}

static bool crop(const Image& a, int x0, int y0, int w, int h, Image& out) {
    if (x0 < 0 || y0 < 0 || x0 + w > a.w || y0 + h > a.h) return false;
    out.alloc(w, h);
    for (int y = 0; y < h; y++) memcpy(out.row(y), a.row(y0 + y) + x0, sizeof(u32) * w);
    return true;
}

// ---- normal vectors: x, y, z floats per pixel
struct Normals {
    int w = 0, h = 0;
    Vec<float> v;
    void alloc(int W, int H) { w = W; h = H; v.resize(W * H * 3); }
};

static inline void norm3(float* n) {
    float l = f_sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    float d = 1.0f / (l > 1e-8f ? l : 1e-8f);
    n[0] *= d; n[1] *= d; n[2] *= d;
}

static void to_vectors(const Image& im, Normals& n) {
    n.alloc(im.w, im.h);
    const u32* p = im.px.d;
    float* v = n.v.d;
    for (int i = 0; i < im.px.n; i++, v += 3) {
        v[0] = ((float)(int)((p[i] >> 16) & 255) - 128.0f) * (1.0f / 127.0f);
        v[1] = ((float)(int)((p[i] >> 8) & 255) - 128.0f) * (1.0f / 127.0f);
        v[2] = ((float)(int)(p[i] & 255) - 128.0f) * (1.0f / 127.0f);
    }
}

static inline u32 to_byte(float v) {   // (byte)(v * 127 + 128), clipped
    float t = v * 127.0f + 128.0f;
    if (t <= 0) return 0;
    if (t >= 255.0f) return 255;
    return (u32)f_itrunc(t);
}

static void unit_or_null(Normals& n) {
    float* v = n.v.d;
    for (int i = 0; i < n.w * n.h; i++, v += 3) {
        if (v[2] < 0) v[2] = 0;
        float l = f_sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (l >= 0.5f) { v[0] /= l; v[1] /= l; v[2] /= l; }
        else v[0] = v[1] = v[2] = 0;
    }
}

static void normalize_all(Normals& n) {
    float* v = n.v.d;
    for (int i = 0; i < n.w * n.h; i++, v += 3) norm3(v);
}

// R_HeightmapToNormalMap: grey = (r + g + b) / 3, two three-point gradients, wrapping.
static void heightmap_normals(const float* d, int W, int H, float scale, Normals& out) {
    float s = scale / 256.0f;
    out.alloc(W, H);
    float* o = out.v.d;
    for (int y = 0; y < H; y++) {
        int y1 = (y + 1) % H;
        for (int x = 0; x < W; x++, o += 3) {
            int x1 = (x + 1) % W;
            float d0 = d[y * W + x], d2 = d[y * W + x1], d3 = d[y1 * W + x], d4 = d[y1 * W + x1];
            float n1[3] = { -(d2 - d0) * s, -(d3 - d0) * s, 1.0f };
            float n2[3] = { -(d4 - d3) * s, (d0 - d3) * s, 1.0f };
            norm3(n1);
            norm3(n2);
            o[0] = n1[0] + n2[0]; o[1] = n1[1] + n2[1]; o[2] = n1[2] + n2[2];
            norm3(o);
        }
    }
}

// R_AddNormalMaps: bend base by the x and y of add (stored as bytes first, as the engine does).
static void add_normals(Normals& base, const Normals& add) {
    float* n = base.v.d;
    const float* a = add.v.d;
    for (int i = 0; i < base.w * base.h; i++, n += 3, a += 3) {
        if (n[0] * n[0] + n[1] * n[1] + n[2] * n[2] < 1.0f) {
            float z = 1.0f - n[0] * n[0] - n[1] * n[1];
            n[2] = z > 0 ? f_sqrt(z) : 0;
        }
        n[0] += ((float)(int)to_byte(a[0]) - 128.0f) * (1.0f / 127.0f);
        n[1] += ((float)(int)to_byte(a[1]) - 128.0f) * (1.0f / 127.0f);
        norm3(n);
    }
}

static void resize_normals(Normals& n, int w, int h, bool exact) {
    if (n.w == w && n.h == h) return;
    Normals out;
    out.alloc(w, h);
    if (exact) {   // R_Dropsample: nearest pixel with the engine's integer steps
        for (int y = 0; y < h; y++) {
            int sy = y * n.h / h;   // sides are at most 16384, so this fits in 32 bits
            for (int x = 0; x < w; x++) {
                int sx = x * n.w / w;
                memcpy(out.v.d + (y * w + x) * 3, n.v.d + (sy * n.w + sx) * 3, sizeof(float) * 3);
            }
        }
    } else {
        resample_f(n.v.d, n.w, n.h, 3, w, h, RS_LANCZOS, out.v);
        normalize_all(out);
    }
    n = mv(out);
}

// Next level of a normal-map mip chain: pairs averaged (an odd last row or
// column is dropped, as numpy slicing does), then renormalized.
static void normal_half(const Normals& n, Normals& out) {
    int w = n.w > 1 ? n.w / 2 : 1, h = n.h > 1 ? n.h / 2 : 1;
    int sx = n.w > 1 ? 2 : 1, sy = n.h > 1 ? 2 : 1;
    out.alloc(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float* o = out.v.d + (y * w + x) * 3;
            float acc[3] = { 0, 0, 0 };
            for (int dy = 0; dy < sy; dy++)
                for (int dx = 0; dx < sx; dx++) {
                    const float* p = n.v.d + ((y * sy + dy) * n.w + x * sx + dx) * 3;
                    acc[0] += p[0]; acc[1] += p[1]; acc[2] += p[2];
                }
            float k = 1.0f / (float)(sx * sy);
            o[0] = acc[0] * k; o[1] = acc[1] * k; o[2] = acc[2] * k;
            norm3(o);
        }
}

static void rxgb_image(const Normals& n, Image& out) {   // (0, y, z, x)
    out.alloc(n.w, n.h);
    const float* v = n.v.d;
    for (int i = 0; i < n.w * n.h; i++, v += 3) out.px.d[i] = (to_byte(v[0]) << 24) | (to_byte(v[1]) << 8) | to_byte(v[2]);
}

static void normals_image(const Normals& n, Image& out) {
    out.alloc(n.w, n.h);
    const float* v = n.v.d;
    for (int i = 0; i < n.w * n.h; i++, v += 3)
        out.px.d[i] = 0xFF000000u | (to_byte(v[0]) << 16) | (to_byte(v[1]) << 8) | to_byte(v[2]);
}

// ---- intermediate images: "Q4RH", width, height, then the pixels
static bool raw_write(const char* path, const Image& im) {
    Str part = Str(path) + ".part";
    HANDLE f = CreateFileW(WBuf(part), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    u32 hdr[3] = { 0x48523451u, (u32)im.w, (u32)im.h };
    DWORD w1 = 0, w2 = 0, n = (DWORD)im.px.n * 4;
    bool ok = WriteFile(f, hdr, sizeof(hdr), &w1, 0) && w1 == sizeof(hdr) && WriteFile(f, im.px.d, n, &w2, 0) && w2 == n &&
              FlushFileBuffers(f);   // a power cut mustn't leave an empty image that counts as made
    CloseHandle(f);
    if (ok) ok = MoveFileExW(WBuf(part), WBuf(path), MOVEFILE_REPLACE_EXISTING) != 0;
    if (!ok) fs_delete(part.c());
    return ok;
}

static bool raw_read(const char* path, Image& im) {
    HANDLE f = CreateFileW(WBuf(path), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    u32 hdr[3];
    DWORD got = 0;
    bool ok = ReadFile(f, hdr, sizeof(hdr), &got, 0) && got == sizeof(hdr) && hdr[0] == 0x48523451u &&
              hdr[1] > 0 && hdr[2] > 0 && hdr[1] <= 16384 && hdr[2] <= 16384;
    if (ok) {
        im.alloc((int)hdr[1], (int)hdr[2]);
        DWORD n = (DWORD)im.px.n * 4;
        ok = ReadFile(f, im.px.d, n, &got, 0) && got == n;
    }
    CloseHandle(f);
    return ok;
}

// ============================================================ the game's files
static const char* const SOURCE_EXTS[] = { ".tga", ".png", ".jpg" };

struct Game {
    Vec<Pk4*> paks;
    StrMap files;         // lowercase name -> (pak << 20) | entry
    StrMap flat;          // stem with '/' -> '_' -> index into stems
    Vec<Str> stems;
    bool flatDone = false;
    StrMap dimsCache;     // name -> w << 16 | h
    CRITICAL_SECTION cs;  // the dims cache

    Game() { if (!InitializeCriticalSectionAndSpinCount(&cs, 0)) rt_fatal("Not enough memory to open the texture cache."); }
    ~Game() {
        for (int i = 0; i < paks.n; i++) delete paks[i];
        DeleteCriticalSection(&cs);
    }

    // q4base's paks as the game searches them: add-on paks (they load only for
    // their own maps) lose to every regular pak, and a later name wins.
    bool open(const char* gameDir, const char* lang, Str& err) {
        Q4Install in;
        in.dir = gameDir;
        Vec<Str> list;
        q4_paks(in, lang, list);   // first wins
        if (!list.n) { err = "The game's pak files weren't found in its q4base folder."; return false; }
        Vec<Pk4*> addons, regular;
        for (int i = list.n - 1; i >= 0; i--) {
            Pk4* p = new Pk4();
            if (!p->open(list[i].c())) {
                DWORD e = GetLastError();
                delete p;
                log_write("remaster: %s couldn't be read", list[i].c());
                if (e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION || e == ERROR_ACCESS_DENIED) {
                    err = Str::fmt("%s couldn't be read: ", path_file(list[i].c()).c()) + sys_error_text(e);
                    return false;
                }
                continue;   // damaged: the game skips it too
            }
            (p->find("addon.conf") >= 0 ? addons : regular).push(p);
        }
        for (int i = 0; i < addons.n; i++) paks.push(addons[i]);
        for (int i = 0; i < regular.n; i++) paks.push(regular[i]);
        int total = 0;
        for (int i = 0; i < paks.n; i++) total += paks[i]->entries.n;
        int cap = 1024;
        while (cap < total * 2) cap *= 2;
        files.rehash(cap);
        for (int p = 0; p < paks.n; p++) {
            const Vec<Pk4::Entry>& e = paks[p]->entries;
            for (int k = 0; k < e.n; k++) {
                const Str& n = e[k].name;
                if (!n.len() || n[n.len() - 1] == '/') continue;
                Str l = n.lower();
                for (int c = 0; c < l.n; c++) if (l.p[c] == '\\') l.p[c] = '/';
                files.put(l.c(), (p << 20) | k, true);
            }
        }
        if (!files.keys.n) { err = "The game's pak files couldn't be read."; return false; }
        return true;
    }

    int find(const char* name) const { return files.get(name); }
    bool read(int f, Vec<u8>& out) { return f >= 0 && paks[f >> 20]->read(f & 0xFFFFF, out); }
    bool head(int f, int n, Vec<u8>& out) { return f >= 0 && paks[f >> 20]->read_head(f & 0xFFFFF, n, out); }
    bool has(const Str& name) const { return files.find(name.c()) >= 0; }

    // The file the game builds an image path from: an uncompressed one first.
    Str source(const Str& stem) const {
        for (int i = 0; i < 2; i++) {   // .tga, .png (there's no JPEG decoder; Quake 4 ships none)
            Str n = stem + SOURCE_EXTS[i];
            if (has(n)) return n;
        }
        Str d = stem + ".dds";
        return has(d) ? d : Str();
    }

    // The image path whose '/' -> '_' form is flatName (names inside program images lose their slashes).
    Str unflatten(const char* flatName) {
        if (!flatDone) {
            EnterCriticalSection(&cs);
            if (!flatDone) {
                for (int p = 0; p < paks.n; p++) {
                    const Vec<Pk4::Entry>& e = paks[p]->entries;
                    for (int k = 0; k < e.n; k++) {
                        Str l = e[k].name.lower();
                        for (int c = 0; c < l.n; c++) if (l.p[c] == '\\') l.p[c] = '/';
                        int dot = l.rfind_char('.');
                        if (dot < 0) continue;
                        Str ext = l.sub(dot);
                        if (!(ext == ".tga" || ext == ".png" || ext == ".jpg" || ext == ".dds")) continue;
                        Str stem = l.sub(0, dot);
                        Str fl = stem;
                        for (int c = 0; c < fl.n; c++) if (fl.p[c] == '/') fl.p[c] = '_';
                        if (flat.find(fl.c()) >= 0) continue;
                        flat.put(fl.c(), stems.n, false);
                        stems.push(stem);
                    }
                }
                flatDone = true;
            }
            LeaveCriticalSection(&cs);
        }
        int i = flat.get(flatName);
        return i < 0 ? Str() : stems[i];
    }

    bool dims(const Str& name, int& w, int& h) {
        EnterCriticalSection(&cs);
        int c = dimsCache.get(name.c());
        LeaveCriticalSection(&cs);
        if (c >= 0) { w = c >> 16; h = c & 0xFFFF; return true; }
        int f = find(name.c());
        Vec<u8> d;
        w = h = 0;
        if (name.ends_with(".tga")) {
            if (!head(f, 18, d) || d.n < 18) return false;
            w = d[12] | (d[13] << 8);
            h = d[14] | (d[15] << 8);
        } else if (name.ends_with(".dds")) {
            DdsInfo di;
            if (!head(f, 128, d) || !dds_info(d.d, d.n, di)) return false;
            w = di.w;
            h = di.h;
        } else if (name.ends_with(".png")) {
            if (!head(f, 24, d) || d.n < 24) return false;
            w = (d[16] << 24) | (d[17] << 16) | (d[18] << 8) | d[19];
            h = (d[20] << 24) | (d[21] << 16) | (d[22] << 8) | d[23];
        }
        if (w <= 0 || h <= 0 || w > 16384 || h > 16384) return false;
        EnterCriticalSection(&cs);
        dimsCache.put(name.c(), (w << 16) | h, true);
        LeaveCriticalSection(&cs);
        return true;
    }

    bool image(const Str& name, Image& out) {
        Vec<u8> d;
        if (!read(find(name.c()), d)) return false;
        if (name.ends_with(".tga")) return tga_decode(d.d, d.n, out);
        if (name.ends_with(".png")) return png_decode(d.d, d.n, out);
        if (name.ends_with(".dds")) return dds_decode(d.d, d.n, out);
        return false;
    }
};

// ============================================================ recipes
enum { OP_IMAGE, OP_DOWNSIZE, OP_MAKEALPHA, OP_HEIGHTMAP, OP_ADDNORMALS };
static const char* const PROGRAMS[] = { "downsize", "addnormals", "heightmap", "makealpha" };
static const char* const CUBE_FACES[] = { "forward", "back", "left", "right", "up", "down" };

struct Node {
    int op = OP_IMAGE;
    int a = -1, b = -1;   // inputs
    int n = 0;            // downsize divisor, heightmap scale
    Str file;             // OP_IMAGE: the source file
    int w = 0, h = 0;     // OP_IMAGE: its size
    int orient = 0;       // OP_IMAGE: how a cube face is stored
    bool cube = false;
    bool alpha = false;   // OP_IMAGE: a 32-bit .tga, which can have alpha
    int src = -1;         // OP_IMAGE: index into the plan's sources
};

struct Source {
    Str file;
    int role = ROLE_COLOR;
    int w = 0, h = 0, hw = 0, hh = 0;   // size, size remastered
    bool ai = false;                     // enlarged by Real-ESRGAN (else resized as it is used)
    Str hdPath;
    Vec<int> jobs;
    volatile LONG ready = 0;
    volatile LONG refs = 0;              // jobs still to build that use it
    bool scheduled = false;
};

struct Job {
    Str target, subject;
    int kind = MAT_COLOUR, style = RM_CLASSIC, scale = 1;
    u64 bytes = 0;
    int fmt = DDS_DXT1;                  // output format
    bool tga = false;                    // a .tga (fmt DDS_RGBA): the game builds it at load
    bool opaque = false;                 // alpha dropped (specular maps)
    bool normal = false;                 // a normal map
    int gameFmt = DDS_DXT1;              // DDS_UNKNOWN: the game ships no .dds and builds it at load
    int gw = 0, gh = 0;                  // the game's file, or the size it builds
    int w = 0, h = 0;                    // remastered
    int root = -1;
    Vec<int> srcs;
    volatile LONG missing = 0;           // Real-ESRGAN sources not ready yet
    volatile LONG state = 0;             // 0 waiting, 1 queued, 2 built, 3 failed
    Str outPath;
};

struct Plan {
    Vec<Node> nodes;
    Vec<Source> sources;
    Vec<Job> jobs;
    StrMap srcMap;                       // "role|file" -> source
    int fallback = 0, cubes = 0;
    int built = 0, tgas = 0;             // textures the game builds at load; of those, .tga files
    int guis = 0;                        // of those, images only the GUIs name
};

static int add_node(Plan& p, const Node& n) { p.nodes.push(n); return p.nodes.n - 1; }

static int image_node(Game& g, Plan& p, const Str& stem, bool needSource = false) {
    Str src = g.source(stem);
    if (src.empty() || (needSource && src.ends_with(".dds"))) return -1;
    Node n;
    n.file = src;
    if (!g.dims(src, n.w, n.h)) return -1;
    Vec<u8> head;
    n.alpha = src.ends_with(".tga") && g.head(g.find(src.c()), 18, head) && head.n == 18 && head[16] == 32;
    return add_node(p, n);
}

static bool strip_num(const Str& s, Str& stem, int& num) {
    int u = s.rfind_char('_');
    if (u <= 0 || u == s.len() - 1) return false;
    for (int i = u + 1; i < s.len(); i++) if (!is_digit(s[i])) return false;
    stem = s.sub(0, u);
    num = parse_int(s.c() + u + 1);
    return true;
}

static int program(Game& g, Plan& p, const Vec<Str>& chain, int ci, const Str& rest);

static int inner(Game& g, Plan& p, const Vec<Str>& chain, int ci, const Str& rest) {
    return ci + 1 < chain.n ? program(g, p, chain, ci + 1, rest) : image_node(g, p, rest);
}

static int program(Game& g, Plan& p, const Vec<Str>& chain, int ci, const Str& rest) {
    const Str& f = chain[ci];
    if (f == "downsize" || f == "heightmap") {
        Str stem;
        int n;
        if (!strip_num(rest, stem, n)) return -1;
        int sub = inner(g, p, chain, ci, stem);
        if (sub < 0 || (f == "heightmap" && p.nodes[sub].op != OP_IMAGE)) return -1;   // a height map is an image file
        Node node;
        node.op = f == "downsize" ? OP_DOWNSIZE : OP_HEIGHTMAP;
        node.n = n;
        node.a = sub;
        return add_node(p, node);
    }
    if (f == "makealpha") {
        int sub = inner(g, p, chain, ci, rest);
        if (sub < 0) return -1;
        Node node;
        node.op = OP_MAKEALPHA;
        node.a = sub;
        return add_node(p, node);
    }
    if (f == "addnormals") {
        int sep = rest.find("_heightmap__");
        if (sep < 0) return -1;
        Str bflat;
        int n;
        if (!strip_num(rest.sub(sep + 12), bflat, n)) return -1;
        Str stem = g.unflatten(bflat.c());
        if (stem.empty()) return -1;
        int first = inner(g, p, chain, ci, rest.sub(0, sep));
        int height = image_node(g, p, stem);
        if (first < 0 || height < 0) return -1;
        Node hm;
        hm.op = OP_HEIGHTMAP;
        hm.n = n;
        hm.a = height;
        int hmi = add_node(p, hm);
        Node an;
        an.op = OP_ADDNORMALS;
        an.a = first;
        an.b = hmi;
        return add_node(p, an);
    }
    return -1;
}

static bool is_program(const Str& s) {
    for (int i = 0; i < COUNTOF(PROGRAMS); i++) if (s == PROGRAMS[i]) return true;
    return false;
}

// How the game builds a precompressed file it ships, from the file's name.
// progimg/<program>/.../<args>.dds come from a material's image program, e.g.
// downsize(addnormals(a_local, heightmap(a_h, 2)), 1) ->
// progimg/downsize/addnormals/a_local_heightmap__a_h_2_1.dds (inner paths
// lose their '/'). Other .dds files are the image of the same path.
static int recipe(Game& g, Plan& p, const Str& target) {
    Str stem = target.sub(0, target.len() - 4);
    if (!stem.starts_with("progimg/")) return image_node(g, p, stem);
    Str rest = stem.sub(8);
    Vec<Str> chain;
    for (;;) {
        int s = rest.find_char('/');
        if (s < 0) break;
        Str head = rest.sub(0, s), tail = rest.sub(s + 1);
        if (!is_program(head) || tail.empty()) break;
        if (chain.n >= 16) return -1;   // as deep as the material reader goes
        chain.push(head);
        rest = tail;
    }
    if (!chain.n) {   // a cube map face: progimg/<path>_<face>
        int u = rest.rfind_char('_');
        Str face = u >= 0 ? rest.sub(u + 1) : Str();
        bool isFace = false;
        for (int i = 0; i < COUNTOF(CUBE_FACES); i++) if (face == CUBE_FACES[i]) isFace = true;
        int node = isFace ? image_node(g, p, rest) : -1;
        if (node >= 0) p.nodes[node].cube = true;
        return node;
    }
    return program(g, p, chain, 0, rest);
}

static Str subject_of(const Str& target) {
    Str stem = target.sub(0, target.len() - 4);
    if (!stem.starts_with("progimg/")) return stem;
    stem = stem.sub(8);
    for (;;) {
        int s = stem.find_char('/');
        if (s < 0) break;
        Str head = stem.sub(0, s), tail = stem.sub(s + 1);
        if (!is_program(head) || tail.empty()) break;
        stem = tail;
    }
    return stem;
}

// The recipe of an image program as the materials write it ("addnormals(
// a_local, heightmap( a_h, 4))"), for images the game builds at load time.
// -1 when it needs a function the remaster doesn't build or a missing image.
static int prog_recipe(Game& g, Plan& p, const char*& s, int nest = 0) {
    if (nest > 16) return -1;   // as deep as the material reader goes
    while (*s == ' ') s++;
    const char* w = s;
    while (*s && *s != '(' && *s != ')' && *s != ',' && *s != ' ') s++;
    Str word(w, (int)(s - w));
    if (word.empty()) return -1;
    if (*s != '(') return image_node(g, p, word, true);   // the game builds from the .tga, not a .dds
    s++;
    int a = -1, b = -1, num = -1;
    for (;;) {
        while (*s == ' ') s++;
        if (is_digit(*s)) {
            if (num >= 0) return -1;
            for (num = 0; is_digit(*s); s++)
                if ((num = num * 10 + (*s - '0')) > 1000) return -1;   // the game's are single digits
            if (*s == '.') return -1;   // whole numbers only
        } else {
            int sub = prog_recipe(g, p, s, nest + 1);
            if (sub < 0) return -1;
            if (a < 0) a = sub;
            else if (b < 0) b = sub;
            else return -1;
        }
        while (*s == ' ') s++;
        if (*s == ',') { s++; continue; }
        if (*s != ')') return -1;
        s++;
        break;
    }
    Node node;
    node.a = a;
    if ((word == "downsize" || word == "heightmap") && a >= 0 && b < 0 && num >= 0) {
        node.op = word == "downsize" ? OP_DOWNSIZE : OP_HEIGHTMAP;
        node.n = num;
        if (node.op == OP_HEIGHTMAP && p.nodes[a].op != OP_IMAGE) return -1;   // a height map is an image file
    } else if (word == "makealpha" && a >= 0 && b < 0 && num < 0) {
        node.op = OP_MAKEALPHA;
    } else if (word == "addnormals" && a >= 0 && b >= 0 && num < 0) {
        node.op = OP_ADDNORMALS;
        node.b = b;
    } else {
        return -1;
    }
    return add_node(p, node);
}

static void natural_size(const Plan& p, int node, int& w, int& h) {
    const Node& n = p.nodes[node];
    if (n.op == OP_IMAGE) {
        bool swap = n.orient == 1 || n.orient == 3 || n.orient == 6 || n.orient == 7;
        w = swap ? n.h : n.w;
        h = swap ? n.w : n.h;
    } else {
        natural_size(p, n.a, w, h);   // addnormals: its first input
    }
}

// The largest power of two not above v (1 for v < 2).
static int pot_floor(int v) {
    int p = 1;
    while (p <= v / 2) p *= 2;
    return p;
}

// The size the game builds an image program at from .tga files: each image
// rounded down to a power of two (quake4-notes.md), downsize halving it.
static void built_size(const Plan& p, int node, int& w, int& h) {
    const Node& n = p.nodes[node];
    if (n.op == OP_IMAGE) {
        natural_size(p, node, w, h);
        w = pot_floor(w);
        h = pot_floor(h);
        return;
    }
    built_size(p, n.a, w, h);
    if (n.op == OP_DOWNSIZE)
        for (int i = 0; i < n.n && (w > 1 || h > 1); i++) { w = rt_max(1, w / 2); h = rt_max(1, h / 2); }
}

// (image node, role) pairs of a recipe.
static void walk_images(const Plan& p, int node, int role, Vec<int>& nodes, Vec<int>& roles) {
    const Node& n = p.nodes[node];
    if (n.op == OP_IMAGE) { nodes.push(node); roles.push(role); }
    else if (n.op == OP_ADDNORMALS) { walk_images(p, n.a, ROLE_NORMAL, nodes, roles); walk_images(p, n.b, role, nodes, roles); }
    else if (n.op == OP_HEIGHTMAP) walk_images(p, n.a, ROLE_HEIGHT, nodes, roles);
    else walk_images(p, n.a, role, nodes, roles);
}

// Power-of-two upscale factor, at most scale, keeping the larger side within cap.
static int factor(int w, int h, int scale, int cap) {
    int f = 1;
    while (f * 2 <= scale && rt_max(w, h) * f * 2 <= cap) f *= 2;
    return f;
}

// Cube faces are stored rotated or flipped: find how by comparing the source with the game's file.
static int find_orient(Game& g, const Node& node, const Str& target, float* errOut) {
    Vec<u8> d;
    Image ref, src, sized, o;
    *errOut = 1e9f;
    if (!g.read(g.find(target.c()), d) || !dds_decode(d.d, d.n, ref) || !g.image(node.file, src)) return 0;
    resample(src, ref.w, ref.h, RS_LANCZOS, sized);
    int best = 0;
    for (int k = 0; k < 8; k++) {
        orient_image(sized, k, o);
        if (o.w != ref.w || o.h != ref.h) continue;
        i64 sum = 0;
        for (int i = 0; i < o.px.n; i++) {
            u32 a = o.px.d[i], b = ref.px.d[i];
            for (int c = 0; c < 24; c += 8) {
                int x = (int)((a >> c) & 255) - (int)((b >> c) & 255);
                sum += x < 0 ? -x : x;
            }
        }
        float err = (float)(int)(sum >> 4) * 16.0f / (float)(o.px.n * 3);
        if (err < *errOut) { *errOut = err; best = k; }
    }
    return best;
}

static int out_format(int gameFmt) {
    if (gameFmt == DDS_RXGB) return DDS_RXGB;
    if (gameFmt == DDS_RGBA || gameFmt == DDS_RGB) return DDS_RGBA;
    if (gameFmt == DDS_DXT3 || gameFmt == DDS_DXT5) return DDS_DXT5;
    return DDS_DXT1;
}

struct ScanStats { int ops[5] = {}; u64 bytesGame = 0, bytesOut = 0; };

// Adds a texture: a source for each image file and role it uses, its size, and the estimates.
static void add_job(Plan& p, const RemasterOptions& o, ScanStats& st, Job& job) {
    job.style = o.style;
    const Str& subject = job.subject;
    if (job.normal) job.kind = MAT_NORMAL;
    else if (p.nodes[job.root].op == OP_MAKEALPHA || subject.ends_with("_mask")) job.kind = MAT_MASK;
    else if (job.opaque || subject.ends_with("_s") || subject.ends_with("_spec") || subject.ends_with("_specular")) job.kind = MAT_SPECULAR;
    else if (subject.starts_with("gfx/env/") || p.nodes[job.root].cube) job.kind = MAT_REFLECTION;
    else if (subject.starts_with("gfx/effects/") || subject.starts_with("gfx/decals/") || subject.starts_with("textures/decals/")) job.kind = MAT_EFFECT;
    else if (subject.starts_with("gfx/")) job.kind = MAT_GUI;
    Vec<int> imgs, roles;
    walk_images(p, job.root, ROLE_COLOR, imgs, roles);
    for (int k = 0; k < imgs.n; k++) {
        Node& img = p.nodes[imgs[k]];
        int role = (roles[k] == ROLE_COLOR && job.normal) ? ROLE_NORMAL : roles[k];
        Str key = Str::fmt("%d|%s", role, img.file.c());
        int s = p.srcMap.get(key.c());
        if (s < 0) {
            Source src;
            src.file = img.file;
            src.role = role;
            src.w = img.w;
            src.h = img.h;
            int f = factor(img.w, img.h, o.scale, o.maxSize);
            src.hw = img.w * f;
            src.hh = img.h * f;
            src.ai = !o.esrganExe.empty() && f > 1 && rt_min(img.w, img.h) >= 16;
            p.sources.push(src);
            s = p.sources.n - 1;
            p.srcMap.put(key.c(), s, true);
        }
        img.src = s;
        bool seen = false;
        for (int q = 0; q < job.srcs.n; q++) if (job.srcs[q] == s) seen = true;
        if (!seen) job.srcs.push(s);
    }
    int nw, nh;
    natural_size(p, job.root, nw, nh);
    if (job.gameFmt == DDS_UNKNOWN) { nw = pot_floor(nw); nh = pot_floor(nh); }   // as the game builds it
    int f = factor(nw, nh, o.scale, o.maxSize);
    job.scale = f;
    job.w = nw * f;
    job.h = nh * f;
    st.ops[p.nodes[job.root].op]++;
    st.bytesGame += dds_bytes(job.gw, job.gh, job.fmt);   // a .tga the game keeps uncompressed: DDS_RGBA
    int fmt = job.fmt;   // build_dds makes a load-time image with alpha DXT5
    if (fmt == DDS_DXT1 && job.gameFmt == DDS_UNKNOWN && !job.opaque)
        for (int k = 0; k < imgs.n; k++)
            if (p.nodes[imgs[k]].alpha || p.nodes[job.root].op == OP_MAKEALPHA) fmt = DDS_DXT5;
    job.bytes = job.tga ? (u64)job.w * job.h * 4 + 18 : dds_bytes(job.w, job.h, fmt);
    st.bytesOut += job.bytes;
    p.jobs.push(job);
    int ji = p.jobs.n - 1;
    for (int q = 0; q < p.jobs[ji].srcs.n; q++) p.sources[p.jobs[ji].srcs[q]].jobs.push(ji);
}

// The material files and their templates in the paks the game reads, by name.
// The developers' test and shader demo materials: the game reads them like the others,
// but no map, model, entity, effect or GUI names one, so the images only they ask for
// never load.
static bool unused_materials(const Str& name) {
    return name == "materials/test.mtr" || name == "materials/shaderdemo.mtr";
}

static void material_files(const Game& g, Vec<int>& files, int& guides) {
    const Vec<Str>& keys = g.files.keys;
    Vec<int> mtrs;
    files.clear();
    for (int i = 0; i < keys.n; i++) {
        if (keys[i].starts_with("guides/") && keys[i].ends_with(".guide")) files.push(i);
        else if (keys[i].starts_with("materials/") && keys[i].ends_with(".mtr") && !unused_materials(keys[i])) mtrs.push(i);
    }
    auto byName = [&](int a, int b) { return str_cmp(keys[a].c(), keys[b].c()) < 0; };
    sort_idx(files, byName);
    sort_idx(mtrs, byName);
    guides = files.n;   // the templates first
    for (int i = 0; i < mtrs.n; i++) files.push(mtrs[i]);
}

// Reads them, counting each in done from base. false when stopped.
static bool read_materials(Game& g, const Vec<int>& files, int guides, MtrScan& ms, volatile LONG* done, int base,
                           volatile LONG* stop) {
    Vec<u8> d;
    for (int i = 0; i < files.n; i++) {
        if (stop && *stop) return false;
        if (done) InterlockedExchange(done, base + i);
        if (!g.read(g.files.vals[files[i]], d)) continue;
        if (i < guides) ms.add_guides((const char*)d.d, d.n);
        else ms.add_materials((const char*)d.d, d.n);
    }
    ms.finish();
    return true;
}

// Everything to rebuild for the include patterns. progress (may be null) gets
// how many of the game's .dds files and material files have been looked at,
// and of how many.
static bool scan(Game& g, const RemasterOptions& o, const char* include, Plan& p, ScanStats& st,
                 volatile LONG* done, volatile LONG* total, volatile LONG* stop, Str& err) {
    Vec<int> targets;
    for (int i = 0; i < g.files.keys.n; i++) if (g.files.keys[i].ends_with(".dds")) targets.push(i);
    const Vec<Str>& keys = g.files.keys;
    sort_idx(targets, [&](int a, int b) { return str_cmp(keys[a].c(), keys[b].c()) < 0; });
    Vec<int> mtrFiles;
    int guideFiles = 0;
    material_files(g, mtrFiles, guideFiles);
    if (total) InterlockedExchange(total, targets.n + mtrFiles.n);
    StrMap skipped;
    for (int i = 0; i < o.excluded.n; i++) skipped.put(o.excluded[i].c(), 1, false);
    Str inc = Str(include).lower();
    p.srcMap.rehash(4096);
    for (int ti = 0; ti < targets.n; ti++) {
        if (stop && *stop) return false;
        if (done) InterlockedExchange(done, ti);
        const Str& target = keys[targets[ti]];
        Str subj = subject_of(target);
        if (skipped.find(target.c()) >= 0 || !glob_any(inc.c(), subj.c(), target.c()) || glob_any(EXCLUDE, subj.c(), target.c())) continue;
        Vec<u8> head;
        DdsInfo di;
        if (!g.head(g.find(target.c()), 128, head) || !dds_info(head.d, head.n, di)) continue;
        int root = recipe(g, p, target);
        if (root >= 0 && p.nodes[root].cube) {
            float orientationError;
            int k = find_orient(g, p.nodes[root], target, &orientationError);
            if (orientationError > 12.0f) root = -1;
            else { p.nodes[root].orient = k; p.cubes++; }
        }
        if (root < 0) {   // rebuilt from the game's own compressed file
            Node n;
            n.file = target;
            n.w = di.w;
            n.h = di.h;
            root = add_node(p, n);
            p.fallback++;
        }
        Job job;
        job.target = target;
        job.subject = subj;
        job.gameFmt = di.format;
        job.gw = di.w;
        job.gh = di.h;
        job.fmt = out_format(di.format);
        job.normal = job.fmt == DDS_RXGB;
        job.root = root;
        add_job(p, o, st, job);
    }
    // Images the game builds from .tga files at load time (quake4-notes.md,
    // "Precompressed textures"). One it ships no .dds for gets one; a high
    // quality one gets a .tga in place of the game's, which it builds from
    // the .tga unless image_ignoreHighQuality is 1 (Low and Medium; then the
    // .dds counts). Not a .tga that an image program also reads: the game would
    // build that program from it too (and a height map would come out flatter).
    MtrScan ms;
    if (!read_materials(g, mtrFiles, guideFiles, ms, done, targets.n, stop)) return false;
    StrMap seen;
    for (int i = 0; i < ms.images.n; i++) {
        if (stop && *stop) return false;
        const MtrImage& m = ms.images[i];
        bool tga = m.high && m.plain && !m.input;
        Str dds = mtr_dds_name(m.program.c());
        if (!tga && (m.depth < 0 || g.has(dds))) continue;
        Str target = tga ? m.program + ".tga" : dds;
        Str subj = mtr_subject(m.program.c());
        if (skipped.find(target.c()) >= 0 || !glob_any(inc.c(), subj.c(), target.c()) || glob_any(EXCLUDE, subj.c(), target.c()) || seen.find(target.c()) >= 0) continue;
        const char* text = m.program.c();
        int root = prog_recipe(g, p, text);
        if (root < 0 || *text) continue;
        if (tga) {   // as big as the game's already: it would only be a copy
            int nw, nh;
            natural_size(p, root, nw, nh);
            if (factor(pot_floor(nw), pot_floor(nh), o.scale, o.maxSize) < 2) continue;
        }
        seen.put(target.c(), 1, false);
        Job job;
        job.target = target;
        job.subject = subj;
        job.gameFmt = DDS_UNKNOWN;
        built_size(p, root, job.gw, job.gh);
        job.tga = tga;
        // the formats the game picks for these: RXGB for bump maps, DXT1 (DXT5 with alpha) for
        // the rest, specular maps without alpha; high quality ones it keeps uncompressed
        job.fmt = tga ? DDS_RGBA : m.depth == TD_BUMP ? DDS_RXGB : DDS_DXT1;
        job.normal = m.depth == TD_BUMP;
        job.opaque = !tga && m.depth == TD_SPECULAR;
        job.root = root;
        add_job(p, o, st, job);
        p.built++;
        if (tga) p.tgas++;
    }
    // Images only the GUIs name (the multiplayer and add-on maps' loading screens and menu
    // pictures): a GUI names an image by its path, and the game makes a plain material for it,
    // so it builds the image from the .tga as it does a material's and uses a pack's .dds in its
    // place (quake4-notes.md, "Menus and loading screens"). Those it ships as .dds are covered
    // above, with the rest.
    for (int i = 0; i < keys.n; i++) {
        if (stop && *stop) return false;
        const Str& name = keys[i];
        if (!name.ends_with(".tga") || !glob_any(GUI_IMAGES, name.c(), name.c())) continue;
        Str stem = name.sub(0, name.len() - 4);
        Str target = stem + ".dds";
        if (g.has(target) || seen.find(target.c()) >= 0 || seen.find(name.c()) >= 0) continue;
        // an image program's input (the HUD's makealpha masks): the game builds the
        // program from it, and none of its GUIs draws the plain image
        if (ms.inputs.find(stem.c()) >= 0) continue;
        if (skipped.find(target.c()) >= 0 || !glob_any(inc.c(), stem.c(), target.c()) || glob_any(EXCLUDE, stem.c(), target.c())) continue;
        int root = image_node(g, p, stem, true);
        if (root < 0) continue;
        seen.put(target.c(), 1, false);
        Job job;
        job.target = target;
        job.subject = stem;
        job.gameFmt = DDS_UNKNOWN;
        built_size(p, root, job.gw, job.gh);
        job.fmt = DDS_DXT1;   // DXT5 when it has alpha, as the game picks
        job.root = root;
        add_job(p, o, st, job);
        p.built++;
        p.guis++;
    }
    if (done) InterlockedExchange(done, targets.n + mtrFiles.n);
    if (!p.jobs.n) { err = "None of the game's textures matched."; return false; }
    return true;
}

// ============================================================ building a texture
struct Result {
    bool normal = false;
    Image img;
    Normals n;
};

// Pixels for an image node: the remastered image, or for checks the game's own.
struct Loader {
    Game* g = 0;
    const Plan* p = 0;
    bool raw = false;   // the game's own image, untouched (remaster_verify)
    bool load(const Node& node, Image& out) const;
};

// A source as Real-ESRGAN gets it: grey for height maps, alpha only for colour.
static bool load_prepared(Game& g, const Source& s, Image& out, bool* alpha) {
    if (!g.image(s.file, out)) return false;
    *alpha = false;
    if (s.role == ROLE_HEIGHT) to_grey(out);
    else if (s.role == ROLE_COLOR && has_alpha(out)) *alpha = true;
    else opaque(out);
    return true;
}

bool Loader::load(const Node& node, Image& out) const {
    if (raw) return g->image(node.file, out);
    const Source& s = p->sources[node.src];
    if (s.ai) return raw_read(s.hdPath.c(), out);
    Image im;
    bool alpha;
    if (!load_prepared(*g, s, im, &alpha)) return false;
    resample(im, s.hw, s.hh, RS_LANCZOS, out);
    return true;
}

// A height map as floats. One the launcher enlarges itself never goes back to 8 bits: between
// two levels of a gentle slope that would make steps, and the normal map would show ridges.
static bool load_heights(const Loader& L, const Node& node, Vec<float>& d, int& w, int& h) {
    const Source& s = L.p->sources[node.src];
    bool enlarge = !L.raw && !s.ai, alpha;
    Image im;
    if (enlarge ? !load_prepared(*L.g, s, im, &alpha) : !L.load(node, im)) return false;
    w = im.w; h = im.h;
    d.resize(w * h);
    for (int i = 0; i < w * h; i++) d[i] = (float)(int)grey_of(im.px.d[i]);
    if (enlarge && (s.hw != w || s.hh != h)) {
        Vec<float> big;
        resample_f(d.d, w, h, 1, s.hw, s.hh, RS_LANCZOS, big);
        d = mv(big); w = s.hw; h = s.hh;
    }
    return true;
}

static bool evaluate(const Loader& L, int node, int w, int h, bool exact, Result& r) {
    const Node& n = L.p->nodes[node];
    switch (n.op) {
    case OP_IMAGE: {
        Image im;
        if (!L.load(n, im)) return false;
        if (n.orient) { Image o; orient_image(im, n.orient, o); im = mv(o); }
        r.normal = false;
        if (im.w != w || im.h != h) resample(im, w, h, RS_LANCZOS, r.img);
        else r.img = mv(im);
        return true;
    }
    case OP_DOWNSIZE:
        return evaluate(L, n.a, w, h, exact, r);
    case OP_MAKEALPHA:
        if (!evaluate(L, n.a, w, h, exact, r)) return false;
        if (r.normal) { normals_image(r.n, r.img); r.normal = false; }
        make_alpha(r.img);
        return true;
    case OP_HEIGHTMAP: {
        const Node& src = L.p->nodes[n.a];
        Vec<float> hm;
        int hw, hh;
        if (!load_heights(L, src, hm, hw, hh)) return false;
        float scale = (float)n.n * (float)hw / (float)src.w;   // the same slope at any resolution
        heightmap_normals(hm.d, hw, hh, scale, r.n);
        resize_normals(r.n, w, h, exact);
        r.normal = true;
        return true;
    }
    case OP_ADDNORMALS: {
        Result a, b;
        if (!evaluate(L, n.a, w, h, exact, a) || !evaluate(L, n.b, w, h, exact, b)) return false;
        if (a.normal) normals_image(a.n, a.img);
        if (!b.normal) to_vectors(b.img, b.n);
        to_vectors(a.img, r.n);
        a.img = Image();
        add_normals(r.n, b.n);
        r.normal = true;
        return true;
    }
    }
    return false;
}

// The finished .dds of a job.
static bool build_dds(const Loader& L, const Job& j, Vec<u8>& out, volatile LONG* stop, int* fmtOut) {
    Result r;
    if (!evaluate(L, j.root, j.w, j.h, false, r)) return false;
    int fmt = j.fmt;
    Vec<Image> levels;
    if (fmt == DDS_RXGB) {
        Normals n;
        if (r.normal) n = mv(r.n);
        else { to_vectors(r.img, n); r.img = Image(); unit_or_null(n); }
        rm_relief(n.v.d, n.w * n.h, j.style);
        for (;;) {
            Image& lv = levels.push();
            rxgb_image(n, lv);
            if (n.w == 1 && n.h == 1) break;
            Normals next;
            normal_half(n, next);
            n = mv(next);
        }
    } else {
        Image img;
        if (r.normal) normals_image(r.n, img);
        else img = mv(r.img);
        if (j.opaque) opaque(img);
        rm_detail(img, j.kind, j.style, j.scale, j.subject.starts_with("textures/"));
        if (fmt == DDS_DXT1 && has_alpha(img)) fmt = DDS_DXT5;
        levels.push(mv(img));
        while (levels.back().w > 1 || levels.back().h > 1) {
            Image next;
            if (j.style && j.kind == MAT_EFFECT) rm_effect_half(levels.back(), next);
            else downsample_half(levels.back(), next);
            levels.push(mv(next));
        }
    }
    if (fmtOut) *fmtOut = fmt;
    return dds_encode(levels, fmt, out, stop);
}

// The finished .tga of a job: the full size only; the game makes the mip maps.
static bool build_tga(const Loader& L, const Job& j, Vec<u8>& out) {
    Result r;
    if (!evaluate(L, j.root, j.w, j.h, false, r)) return false;
    if (j.normal && !r.normal) { to_vectors(r.img, r.n); r.img = Image(); unit_or_null(r.n); r.normal = true; }
    Image img;
    if (r.normal) { rm_relief(r.n.v.d, r.n.w * r.n.h, j.style); normals_image(r.n, img); }
    else img = mv(r.img);
    rm_detail(img, j.kind, j.style, j.scale, j.subject.starts_with("textures/"));
    tga_encode(img, has_alpha(img), out);
    return true;
}

// ============================================================ the run
enum { TASK_FINISH, TASK_BUILD };
struct Task { int kind, index, slot, k; };

struct BatchItem { int src; int pad; bool alpha; };
struct Batch { Vec<BatchItem> items; float mp = 0; int slot = 0; int files = 0; };

struct Remaster {
    RemasterOptions o;
    Str include;
    HANDLE thread = 0;
    CRITICAL_SECTION cs;
    RemasterStatus st;                 // guarded by cs
    volatile LONG stop = 0;
    volatile LONG scanned = 0, scanTotal = 0;
    volatile LONG finished = 0;
    double t0 = 0, tWork = 0;

    Game game;
    Plan plan;
    Loader loader;

    // workers
    Vec<HANDLE> workers;
    HANDLE work = 0;                   // set while the queue has tasks (manual reset)
    Vec<Task> queue;                   // guarded by cs
    int queueHead = 0;
    volatile LONG quit = 0;
    volatile LONG jobsLeft = 0;
    volatile LONG slotBusy[3] = {};
    volatile LONG budget = 0;          // MB free for tasks
    volatile LONG running = 0;         // tasks holding budget
    int budgetTotal = 1400;
    volatile LONG fatal = 0;
    Str fatalText;                     // guarded by cs

    // counters (guarded by cs)
    int built = 0, kept = 0, failed = 0;
    float mpDone = 0, mpTotal = 0;
    u64 bytesOut = 0, bytesEstimate = 0;
    HANDLE jobObject = 0;
    HANDLE proc = 0;                   // Real-ESRGAN while it runs
    Str workHd, workOut, workTmp, workPack;
    double lastIni = 0;
};

static void set_phase(Remaster* r, int phase) {
    EnterCriticalSection(&r->cs);
    r->st.phase = phase;
    LeaveCriticalSection(&r->cs);
}

static void fail(Remaster* r, const char* text) {
    EnterCriticalSection(&r->cs);
    if (!r->fatal) { r->fatalText = text; r->fatal = 1; }
    LeaveCriticalSection(&r->cs);
    log_write("remaster: %s", text);
    InterlockedExchange(&r->stop, 1);
}

static void push_task(Remaster* r, const Task& t) {
    EnterCriticalSection(&r->cs);
    r->queue.push(t);
    SetEvent(r->work);
    LeaveCriticalSection(&r->cs);
}

static bool pop_task(Remaster* r, Task& t) {
    bool ok = false;
    EnterCriticalSection(&r->cs);
    if (r->queueHead < r->queue.n) {
        t = r->queue[r->queueHead++];
        ok = true;
    }
    if (r->queueHead == r->queue.n) {
        r->queue.clear();
        r->queueHead = 0;
        ResetEvent(r->work);
    }
    LeaveCriticalSection(&r->cs);
    return ok;
}

// Memory for big tasks: a task waits until enough of the budget is free (or
// nothing else runs), so a few big textures at once can't run the 32-bit
// launcher out of address space.
static bool budget_take(Remaster* r, int mb) {
    mb = rt_clamp(mb, 1, r->budgetTotal);
    for (;;) {
        EnterCriticalSection(&r->cs);
        bool ok = r->budget >= mb || r->running == 0;
        if (ok) { r->budget -= mb; r->running++; }
        LeaveCriticalSection(&r->cs);
        if (ok) return true;
        if (r->stop) return false;
        Sleep(15);
    }
}

static void budget_give(Remaster* r, int mb) {
    mb = rt_clamp(mb, 1, r->budgetTotal);
    EnterCriticalSection(&r->cs);
    r->budget += mb;
    r->running--;
    LeaveCriticalSection(&r->cs);
}

static void job_settled(Remaster* r, int j) {
    Job& job = r->plan.jobs[j];
    for (int k = 0; k < job.srcs.n; k++) {
        Source& s = r->plan.sources[job.srcs[k]];
        if (InterlockedDecrement(&s.refs) == 0 && s.ai) fs_delete(s.hdPath.c());   // nothing needs it any more
    }
    InterlockedDecrement(&r->jobsLeft);
}

static void job_failed(Remaster* r, int j, const char* why) {
    Job& job = r->plan.jobs[j];
    LONG prev = InterlockedExchange(&job.state, 3);
    if (prev >= 2) { InterlockedExchange(&job.state, prev); return; }
    log_write("remaster: %s failed: %s", job.target.c(), why);
    EnterCriticalSection(&r->cs);
    r->failed++;
    LeaveCriticalSection(&r->cs);
    job_settled(r, j);
}

static void source_ready(Remaster* r, int s) {
    Source& src = r->plan.sources[s];
    InterlockedExchange(&src.ready, 1);
    for (int k = 0; k < src.jobs.n; k++) {
        int j = src.jobs[k];
        Job& job = r->plan.jobs[j];
        if (InterlockedDecrement(&job.missing) == 0 && InterlockedCompareExchange(&job.state, 1, 0) == 0) {
            Task t = { TASK_BUILD, j, 0, 0 };
            push_task(r, t);
        }
    }
}

static void source_failed(Remaster* r, int s, const char* why) {
    Source& src = r->plan.sources[s];
    log_write("remaster: %s couldn't be upscaled: %s", src.file.c(), why);
    for (int k = 0; k < src.jobs.n; k++) job_failed(r, src.jobs[k], "a source image is missing");
}

static Str slot_dir(Remaster* r, int slot, const char* sub) {
    return path_join(path_join(r->workTmp.c(), str_from_int(slot).c()).c(), sub);
}

static void run_build(Remaster* r, int j) {
    Job& job = r->plan.jobs[j];
    if (job.state == 3) return;
    i64 px = (i64)job.w * job.h, need = px * (job.fmt == DDS_RXGB ? 56 : 24);
    for (int k = 0; k < job.srcs.n; k++) {   // a height map can be bigger than the normal map it goes into
        const Source& s = r->plan.sources[job.srcs[k]];
        if (s.role == ROLE_HEIGHT) need = rt_max(need, (i64)s.hw * s.hh * 28 + px * 16);
    }
    int mb = (int)(need >> 20) + 2;
    if (!budget_take(r, mb)) return;
    Vec<u8> dds;
    int fmt = job.fmt;
    bool ok = job.tga ? build_tga(r->loader, job, dds) : build_dds(r->loader, job, dds, &r->stop, &fmt);
    budget_give(r, mb);
    if (r->stop) return;
    if (!ok) { job_failed(r, j, "the texture couldn't be rebuilt"); return; }
    if (!fs_write(job.outPath.c(), dds.d, dds.n)) { fail(r, ("A remastered texture couldn't be saved: " + sys_error_text(GetLastError())).c()); return; }
    InterlockedExchange(&job.state, 2);
    EnterCriticalSection(&r->cs);
    r->built++;
    r->bytesOut += (u64)dds.n;
    LeaveCriticalSection(&r->cs);
    job_settled(r, j);
}

static bool read_esrgan_png(const char* path, int pad, int w, int h, Image& out) {
    Vec<u8> d;
    Image full;
    if (!fs_read(path, d) || !png_decode(d.d, d.n, full)) return false;
    d = Vec<u8>();
    return crop(full, 4 * pad, 4 * pad, 4 * w, 4 * h, out);
}

static bool finish_source(Remaster* r, int s, int slot, int k, int pad, bool alpha) {
    Source& src = r->plan.sources[s];
    Str out = slot_dir(r, slot, "out");
    Image rgb, sized;
    bool ok = read_esrgan_png(path_join(out.c(), Str::fmt("%d_c.png", k).c()).c(), pad, src.w, src.h, rgb);
    if (ok) {
        if (rgb.w != src.hw || rgb.h != src.hh) { resample(rgb, src.hw, src.hh, RS_LANCZOS, sized); rgb = mv(sized); }
        opaque(rgb);
        if (alpha) {
            Image a;
            ok = read_esrgan_png(path_join(out.c(), Str::fmt("%d_a.png", k).c()).c(), pad, src.w, src.h, a);
            if (ok && (a.w != src.hw || a.h != src.hh)) { resample(a, src.hw, src.hh, RS_LANCZOS, sized); a = mv(sized); }
            if (ok) for (int i = 0; i < rgb.px.n; i++) rgb.px.d[i] = (rgb.px.d[i] & 0xFFFFFF) | (((a.px.d[i] >> 16) & 255) << 24);
        }
    }
    if (ok && !raw_write(src.hdPath.c(), rgb)) {
        fail(r, "An enlarged image couldn't be saved. Is the drive full?");
        return false;
    }
    return ok;
}

static void run_finish(Remaster* r, int s, int slot, int k, int pad, bool alpha) {
    Source& src = r->plan.sources[s];
    i64 pw = 4 * (src.w + 2 * pad), ph = 4 * (src.h + 2 * pad);
    int mb = (int)((pw * ph * 12 + (i64)src.hw * src.hh * 8) >> 20) + 2;
    if (!budget_take(r, mb)) return;
    bool ok = finish_source(r, s, slot, k, pad, alpha);
    budget_give(r, mb);
    if (ok) source_ready(r, s);
    else if (!r->stop) fail(r, "An image Real-ESRGAN made couldn't be read. Is the drive full?");
}

static DWORD WINAPI worker_main(LPVOID arg) {
    Remaster* r = (Remaster*)arg;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        WaitForSingleObject(r->work, 200);
        Task t;
        if (!pop_task(r, t)) {
            if (r->quit) break;
            continue;
        }
        if (t.kind == TASK_BUILD) {
            if (!r->stop) run_build(r, t.index);
        } else {
            int pad = t.k >> 16, k = t.k & 0xFFFF;
            bool alpha = (t.index & 0x40000000) != 0;
            int s = t.index & 0x3FFFFFFF;
            if (!r->stop) run_finish(r, s, t.slot, k, pad, alpha);
            InterlockedDecrement(&r->slotBusy[t.slot]);
        }
    }
    return 0;
}

// ---- Real-ESRGAN
static Str esrgan_log_tail(const char* path) {
    Str text;
    if (!fs_read_text(path, text)) return Str();
    Vec<Str> lines;
    Str cur;
    for (int i = 0; i < text.len(); i++) {
        char c = text[i];
        if (c == '\r' || c == '\n') { Str t = cur.trim(); if (!t.empty() && t.find("%") < 0) lines.push(t); cur.clear(); }
        else cur += c;
    }
    Str t = cur.trim();
    if (!t.empty() && t.find("%") < 0) lines.push(t);
    Str out;
    for (int i = rt_max(0, lines.n - 2); i < lines.n; i++) { if (!out.empty()) out += " "; out += lines[i]; }
    if (out.len() > 300) out = out.sub(out.len() - 300);
    return out;
}

// ncnn only prints a failed Vulkan call and carries on: the images come out black or as
// noise, and Real-ESRGAN still ends with 0.
static bool esrgan_gpu_error(const char* path) {
    static const char* const CALLS[] = { "vkQueueSubmit failed", "vkWaitForFences failed", "vkAllocateMemory failed" };
    Str text;
    if (!fs_read_text(path, text)) return false;
    for (int i = 0; i < COUNTOF(CALLS); i++) if (text.find(CALLS[i]) >= 0) return true;
    return false;
}

static bool prepare_batch(Remaster* r, Batch& b) {
    Str in = slot_dir(r, b.slot, "in"), out = slot_dir(r, b.slot, "out");
    wipe_dir(slot_dir(r, b.slot, "").c());
    if (!fs_mkdirs(in.c()) || !fs_mkdirs(out.c())) { fail(r, "The remaster's work folder couldn't be made."); return false; }
    b.files = 0;
    for (int k = 0; k < b.items.n; k++) {
        if (r->stop) return false;
        BatchItem& it = b.items[k];
        const Source& s = r->plan.sources[it.src];
        Image im, padded;
        bool alpha;
        if (!load_prepared(r->game, s, im, &alpha)) { it.pad = -1; continue; }
        it.alpha = alpha;
        it.pad = rt_min(16, rt_max(1, rt_min(im.w, im.h) / 2));
        bool wrap = s.file.starts_with("textures/");
        pad_image(im, it.pad, wrap, padded);
        if (!png_write(path_join(in.c(), Str::fmt("%d_c.png", k).c()).c(), padded)) { fail(r, "The remaster's work folder couldn't be written to."); return false; }
        b.files++;
        if (alpha) {
            for (int i = 0; i < padded.px.n; i++) { u32 a = padded.px.d[i] >> 24; padded.px.d[i] = 0xFF000000u | (a << 16) | (a << 8) | a; }
            if (!png_write(path_join(in.c(), Str::fmt("%d_a.png", k).c()).c(), padded)) { fail(r, "The remaster's work folder couldn't be written to."); return false; }
            b.files++;
        }
    }
    return true;
}

// Ends the processes in it when the launcher ends, however it ends.
static HANDLE kill_on_close_job() {
    HANDLE job = CreateJobObjectW(0, 0);
    if (!job) return 0;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
    memset(&li, 0, sizeof(li));
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof(li));
    return job;
}

static bool start_esrgan(Remaster* r, const Batch& b) {
    Str in = slot_dir(r, b.slot, "in"), out = slot_dir(r, b.slot, "out");
    Str exeDir = path_dir(r->o.esrganExe.c());
    Str models = path_join(exeDir.c(), "models");
    Str cmd = Str::fmt("\"%s\" -i \"%s\" -o \"%s\" -n realesrgan-x4plus -s 4 -m \"%s\" -f png",
                       r->o.esrganExe.c(), in.c(), out.c(), models.c());
    Str logPath = slot_dir(r, b.slot, "esrgan.log");
    SECURITY_ATTRIBUTES sa = { sizeof(sa), 0, TRUE };
    HANDLE logf = CreateFileW(WBuf(logPath), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    STARTUPINFOW si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (logf != INVALID_HANDLE_VALUE) {
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = logf;
        si.hStdError = logf;
    }
    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));
    WBuf wcmd(cmd);
    BOOL ok = CreateProcessW(WBuf(r->o.esrganExe), wcmd.w, 0, 0, logf != INVALID_HANDLE_VALUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS,
                             0, WBuf(exeDir), &si, &pi);
    DWORD e = GetLastError();
    if (logf != INVALID_HANDLE_VALUE) CloseHandle(logf);
    if (!ok) { fail(r, ("Real-ESRGAN couldn't be started: " + sys_error_text(e)).c()); return false; }
    if (r->jobObject) AssignProcessToJobObject(r->jobObject, pi.hProcess);   // may fail inside another job: then stop kills it by hand
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    r->proc = pi.hProcess;
    log_write("remaster: Real-ESRGAN batch of %d images (%.1f MP) started", b.items.n, (double)b.mp);
    return true;
}

static bool wait_esrgan(Remaster* r, const Batch& b, float mpBefore) {
    Str out = slot_dir(r, b.slot, "out");
    double started = sys_time(), lastPoll = 0;
    for (;;) {
        DWORD w = WaitForSingleObject(r->proc, 250);
        if (r->stop) {
            TerminateProcess(r->proc, 1);
            WaitForSingleObject(r->proc, 5000);
            CloseHandle(r->proc);
            r->proc = 0;
            return false;
        }
        double now = sys_time();
        if (w == WAIT_OBJECT_0 || now - lastPoll > 0.75) {
            lastPoll = now;
            Vec<Str> names;
            fs_list(out.c(), names, false);
            float mp = 0;
            for (int i = 0; i < names.n; i++) {
                int k = parse_int(names[i].c(), -1);
                if (k < 0 || k >= b.items.n || !names[i].ends_with("_c.png")) continue;
                const Source& s = r->plan.sources[b.items[k].src];
                mp += mp_of(s.w, s.h);
            }
            EnterCriticalSection(&r->cs);
            r->mpDone = mpBefore + rt_min(mp, b.mp);
            LeaveCriticalSection(&r->cs);
        }
        if (w == WAIT_OBJECT_0) break;
    }
    DWORD code = 1;
    GetExitCodeProcess(r->proc, &code);
    CloseHandle(r->proc);
    r->proc = 0;
    log_write("remaster: Real-ESRGAN batch finished in %.0fs (exit %d)", sys_time() - started, (int)code);
    // every result must be there: Real-ESRGAN carries on past images it can't read
    int missing = 0;
    for (int k = 0; k < b.items.n; k++) {
        if (b.items[k].pad < 0) continue;
        if (!fs_exists(path_join(out.c(), Str::fmt("%d_c.png", k).c()).c())) missing++;
        else if (b.items[k].alpha && !fs_exists(path_join(out.c(), Str::fmt("%d_a.png", k).c()).c())) missing++;
    }
    if (code != 0 || missing) {
        Str tail = esrgan_log_tail(slot_dir(r, b.slot, "esrgan.log").c());
        Str msg = code != 0 ? Str::fmt("Real-ESRGAN stopped with an error (code %d).", (int)code)
                            : Str::fmt("Real-ESRGAN left out %d image%s.", missing, missing == 1 ? "" : "s");
        if (!tail.empty()) msg += " It said: " + tail;
        fail(r, msg.c());
        return false;
    }
    Str logPath = slot_dir(r, b.slot, "esrgan.log");
    if (esrgan_gpu_error(logPath.c())) {
        fail(r, ("The graphics driver failed while Real-ESRGAN worked, so its images can't be used. It said: " + esrgan_log_tail(logPath.c())).c());
        return false;
    }
    return true;
}

static bool write_ini(Remaster* r, bool packed, const Vec<Str>* packs) {
    Ini ini;
    ini.set("run", "preset", rm_preset(r->o.preset).key);
    ini.set_int("run", "scale", r->o.scale);
    ini.set_int("run", "max", r->o.maxSize);
    ini.set_int("run", "pipeline", pipeline(r->o.style));
    ini.set_int("run", "style", r->o.style);
    rm_write_exclusions(ini, r->o.excluded);
    ini.set_bool("run", "ai", !r->o.esrganExe.empty());
    ini.set("run", "game", r->o.gameDir.c());
    ini.set("run", "lang", r->o.lang.c());
    ini.set("run", "include", r->include.c());
    EnterCriticalSection(&r->cs);
    int done = r->built + r->kept;
    LeaveCriticalSection(&r->cs);
    ini.set_int("run", "textures", r->plan.jobs.n);
    ini.set_int("run", "done", done);
    ini.set_bool("run", "packed", packed);
    if (packs) for (int i = 0; i < packs->n; i++) ini.set("packs", str_from_int(i).c(), path_file((*packs)[i].c()).c());
    return ini.save(path_join(r->o.workDir.c(), "remaster.ini").c());
}

// Zips the built textures into packs of at most packLimit bytes each.
static bool make_packs(Remaster* r, Vec<Str>& packs) {
    const RmPreset& pr = rm_preset(r->o.preset);
    Vec<int> files;
    Vec<u32> sizes;
    u64 total = 0;
    // .tga files first: each part is dated when it's written, and the game ignores a .dds
    // older than its .tga, so a .tga mustn't go in a later part than its image's .dds
    for (int pass = 0; pass < 2; pass++)
        for (int j = 0; j < r->plan.jobs.n; j++) {
            if (r->plan.jobs[j].state != 2 || r->plan.jobs[j].tga != (pass == 0)) continue;
            u64 sz = 0;
            if (!fs_file_size(r->plan.jobs[j].outPath.c(), &sz)) {
                fail(r, "A finished texture has gone from the work folder. Carry on makes it again.");
                return false;
            }
            files.push(j);
            sizes.push((u32)sz);
            total += sz;
        }
    if (!files.n) { fail(r, "No texture could be rebuilt."); return false; }
    u64 avail = 0;
    if (fs_free_space(r->o.workDir.c(), &avail) && avail < total + (256ull << 20)) {
        fail(r, Str::fmt("There isn't enough free space for the pack: it needs %u MB.", (unsigned)(u32)(total >> 20) + 256).c());
        return false;
    }
    Vec<int> starts;   // first file of each part
    u64 cur = 0;
    for (int i = 0; i < files.n; i++) {
        u64 add = (u64)sizes[i] + 200;
        if (!starts.n || (cur + add > r->o.packLimit && cur > 0)) { starts.push(i); cur = 0; }
        cur += add;
    }
    fs_mkdirs(r->workPack.c());
    wipe_dir(r->workPack.c());
    int parts = starts.n;
    for (int k = 0; k < parts; k++) {
        if (r->stop) return false;
        Str id = parts == 1 ? Str(pr.packId) : Str::fmt("%s_%d", pr.packId, k + 1);
        Str name = parts == 1 ? Str(pr.packName) : Str::fmt("%s (%d of %d)", pr.packName, k + 1, parts);
        Str path = path_join(r->workPack.c(), (id + ".pk4").c());
        Str part = path + ".part";
        Pk4Writer w;
        if (!w.open(part.c())) { fail(r, ("The pack couldn't be written: " + sys_error_text(GetLastError())).c()); return false; }
        int end = k + 1 < parts ? starts[k + 1] : files.n;
        for (int i = starts[k]; i < end; i++) {
            if (r->stop) { w.abort(); fs_delete(part.c()); return false; }
            const Job& j = r->plan.jobs[files[i]];
            Vec<u8> d;
            if (!fs_read(j.outPath.c(), d) || !w.add(j.target.c(), d.d, (u32)d.n)) {
                w.abort();
                fs_delete(part.c());
                fail(r, "The pack couldn't be written. Is the drive full?");
                return false;
            }
        }
        Str ini = Str::fmt("[pack]\nname=%s\nversion=%dx\nauthor=Quake 4 Reborn\ndescription=%s, rebuilt at %dx %s on this PC. Finish: %s.\n",
                           name.c(), r->o.scale, pr.what, r->o.scale,
                           r->o.esrganExe.empty() ? "with Lanczos" : "with Real-ESRGAN", rm_style(r->o.style));
        if (!w.add("q4reborn/pack.ini", ini.c(), (u32)ini.len()) || !w.finish() ||
            !MoveFileExW(WBuf(part), WBuf(path), MOVEFILE_REPLACE_EXISTING)) {
            fs_delete(part.c());
            fail(r, "The pack couldn't be written. Is the drive full?");
            return false;
        }
        packs.push(path);
        log_write("remaster: wrote %s", path.c());
    }
    return true;
}

static void update_status(Remaster* r) {
    EnterCriticalSection(&r->cs);
    RemasterStatus& s = r->st;
    s.scanned = r->scanned;
    s.scanTotal = r->scanTotal;
    s.textures = r->plan.jobs.n;
    s.texturesDone = r->built + r->kept;
    s.texturesKept = r->kept;
    s.texturesFailed = r->failed;
    s.aiMp = r->mpTotal;
    s.aiMpDone = r->mpDone;
    s.bytesOut = r->bytesOut;
    s.bytesEstimate = r->bytesEstimate;
    s.seconds = (float)(sys_time() - r->t0);
    float frac = 0;
    int todo = s.textures - r->kept;
    float jf = todo > 0 ? (float)(r->built + r->failed) / (float)todo : 1.0f;
    if (r->mpTotal > 0.01f) frac = 0.85f * (r->mpDone / r->mpTotal) + 0.15f * jf;
    else frac = jf;
    s.eta = (s.phase == RM_WORKING && frac > 0.02f) ? (float)(sys_time() - r->tWork) * (1.0f - frac) / frac : -1.0f;
    LeaveCriticalSection(&r->cs);
}

static void wait_jobs(Remaster* r) {
    while (r->jobsLeft > 0 && !r->stop) {
        Sleep(100);
        update_status(r);
        if (sys_time() - r->lastIni > 20) { r->lastIni = sys_time(); write_ini(r, false, 0); }
    }
}

static DWORD WINAPI remaster_main(LPVOID arg) {
    Remaster* r = (Remaster*)arg;
    RemasterOptions& o = r->o;
    log_write("remaster: %s at %dx (max %d), %s", rm_preset(o.preset).key, o.scale, o.maxSize,
              o.esrganExe.empty() ? "without Real-ESRGAN" : o.esrganExe.c());
    Str err;
    // an earlier run with other settings can't be reused
    bool packed = false;
    {
        Ini ini;
        Str iniPath = path_join(o.workDir.c(), "remaster.ini");
        bool had = ini.load(iniPath.c());
        bool same = had && ini.get_int("run", "scale") == o.scale && ini.get_int("run", "max") == o.maxSize &&
                    ini.get_int("run", "pipeline") == pipeline(o.style) && path_ieq(ini.get("run", "game"), o.gameDir.c()) &&
                    ini.get_int("run", "style") == o.style && ini.get_bool("run", "ai") == !o.esrganExe.empty();
        packed = same && ini.get_bool("run", "packed");
        if (!same && fs_dir_exists(o.workDir.c())) {
            if (had)
                log_write("remaster: starting over: the work folder held a run at %dx (max %d)%s", ini.get_int("run", "scale"),
                          ini.get_int("run", "max"), ini.get_bool("run", "ai") == !o.esrganExe.empty() ? "" : " with another upscaler");
            wipe_dir(o.workDir.c());
            Vec<Str> left;   // the folder leads to another one, or a program has a file open
            if (fs_list(path_join(o.workDir.c(), "out").c(), left, false) && left.n)
                fail(r, "Files of an earlier remaster couldn't be deleted. Delete the remaster folder in the launcher's data folder, then try again.");
        }
    }
    r->workHd = path_join(o.workDir.c(), "hd");
    r->workOut = path_join(o.workDir.c(), "out");
    r->workTmp = path_join(o.workDir.c(), "tmp");
    r->workPack = path_join(o.workDir.c(), "pack");
    if (!fs_mkdirs(r->workHd.c()) || !fs_mkdirs(r->workOut.c()) || !fs_mkdirs(r->workTmp.c())) {
        fail(r, "The remaster's work folder couldn't be made.");
    }
    if (!packed) wipe_dir(r->workPack.c());   // parts of a pack that was never finished: made again
    set_phase(r, RM_SCANNING);
    if (!r->stop && !r->game.open(o.gameDir.c(), o.lang.c(), err)) fail(r, err.c());
    ScanStats st;
    if (!r->stop && !scan(r->game, o, r->include.c(), r->plan, st, &r->scanned, &r->scanTotal, &r->stop, err) && !r->stop) fail(r, err.c());
    r->loader.g = &r->game;
    r->loader.p = &r->plan;
    if (!r->stop) {
        Plan& p = r->plan;
        log_write("remaster: %d textures (%d the game builds at load, %d of them .tga files and %d named only by GUIs), "
                  "%d source images (%d from the game's own .dds)",
                  p.jobs.n, p.built, p.tgas, p.guis, p.sources.n, p.fallback);
        // what an earlier run already made
        for (int i = 0; i < p.sources.n; i++) {
            Source& s = p.sources[i];
            s.hdPath = path_join(r->workHd.c(), hashed(Str::fmt("%d|%s|%dx%d", s.role, s.file.c(), s.hw, s.hh).c(), ".raw").c());
            if (s.ai && fs_exists(s.hdPath.c())) s.ready = 1;
            if (!s.ai) s.ready = 1;
        }
        r->bytesEstimate = st.bytesOut;
        int left = 0;
        for (int j = 0; j < p.jobs.n; j++) {
            Job& job = p.jobs[j];
            job.outPath = path_join(r->workOut.c(), hashed(Str::fmt("%s|%dx%d", job.target.c(), job.w, job.h).c(), job.tga ? ".tga" : ".dds").c());
            u64 sz = 0;
            if (fs_file_size(job.outPath.c(), &sz) && sz > 128) {
                job.state = 2;
                r->kept++;
                r->bytesOut += sz;
                continue;
            }
            left++;
            for (int k = 0; k < job.srcs.n; k++) {
                Source& s = p.sources[job.srcs[k]];
                s.refs++;
                if (!s.ready) job.missing++;
            }
        }
        r->jobsLeft = left;
        // sources nobody needs any more
        for (int i = 0; i < p.sources.n; i++)
            if (p.sources[i].ai && p.sources[i].refs == 0 && p.sources[i].ready) fs_delete(p.sources[i].hdPath.c());
        // Real-ESRGAN batches, in the order of the textures that need them
        Vec<int> order;
        for (int j = 0; j < p.jobs.n; j++) order.push(j);
        sort_idx(order, [&](int a, int b) { return str_cmp(p.jobs[a].subject.c(), p.jobs[b].subject.c()) < 0; });
        Vec<Batch> batches;
        Batch cur;
        for (int oi = 0; oi < order.n; oi++) {
            Job& job = p.jobs[order[oi]];
            if (job.state == 2) continue;
            for (int k = 0; k < job.srcs.n; k++) {
                Source& s = p.sources[job.srcs[k]];
                if (!s.ai || s.ready || s.scheduled) continue;
                s.scheduled = true;
                BatchItem it = { job.srcs[k], 0, false };
                cur.items.push(it);
                cur.mp += mp_of(s.w, s.h);
                r->mpTotal += mp_of(s.w, s.h);
            }
            if (cur.mp >= (float)o.batchMp) { batches.push(mv(cur)); cur = Batch(); }
        }
        if (cur.items.n) batches.push(mv(cur));
        for (int i = 0; i < batches.n; i++) batches[i].slot = i % 3;
        log_write("remaster: %d to build (%d kept from before), %d Real-ESRGAN batches (%.0f MP)", left, r->kept, batches.n, (double)r->mpTotal);
        // room for the textures, the pack made from them and Real-ESRGAN's work files
        // (the textures kept from before are on the drive already: they only need room in the pack)
        u64 need = 2 * r->bytesEstimate;
        need = need > r->bytesOut ? need - r->bytesOut : 0;
        u64 needMb = (need >> 20) + (u64)(u32)f_iround(rt_min((float)o.batchMp, r->mpTotal) * 100.0f) + 512;
        u64 avail = 0;
        if (fs_free_space(o.workDir.c(), &avail) && (avail >> 20) < needMb) {
            fail(r, Str::fmt("There isn't enough free space: this remaster needs about %u MB on the drive with the launcher's data, "
                             "and %u MB are free.", (unsigned)(u32)needMb, (unsigned)(u32)(avail >> 20)).c());
            batches.clear();
        }
        write_ini(r, false, 0);
        // workers, and the textures that need nothing from Real-ESRGAN
        r->work = CreateEventW(0, TRUE, FALSE, 0);
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        int nw = o.workers > 0 ? o.workers : rt_clamp((int)si.dwNumberOfProcessors - 1, 1, 8);
        r->budget = r->budgetTotal;
        for (int i = 0; i < nw; i++) {
            DWORD tid;
            HANDLE h = CreateThread(0, 0, worker_main, r, 0, &tid);
            if (h) r->workers.push(h);
        }
        if (!r->work || !r->workers.n) fail(r, "Could not start the texture workers.");
        r->tWork = sys_time();
        set_phase(r, RM_WORKING);
        for (int j = 0; j < p.jobs.n; j++) {
            Job& job = p.jobs[j];
            if (job.state == 0 && job.missing == 0 && InterlockedCompareExchange(&job.state, 1, 0) == 0) {
                Task t = { TASK_BUILD, j, 0, 0 };
                push_task(r, t);
            }
        }
        // Real-ESRGAN on the graphics card while the workers build what is ready
        if (batches.n && !r->stop) {
            r->jobObject = kill_on_close_job();
            float mpBefore = 0;
            bool okRun = prepare_batch(r, batches[0]) && start_esrgan(r, batches[0]);
            for (int b = 0; okRun && b < batches.n && !r->stop; b++) {
                if (b + 1 < batches.n) {
                    int slot = batches[b + 1].slot;
                    while (r->slotBusy[slot] > 0 && !r->stop) { Sleep(50); update_status(r); }
                    if (!r->stop && !prepare_batch(r, batches[b + 1])) break;
                }
                if (!wait_esrgan(r, batches[b], mpBefore)) break;
                mpBefore += batches[b].mp;
                Batch& bt = batches[b];
                for (int k = 0; k < bt.items.n; k++) {
                    if (bt.items[k].pad < 0) { source_failed(r, bt.items[k].src, "it couldn't be read from the game's files"); continue; }
                    InterlockedIncrement(&r->slotBusy[bt.slot]);
                    Task t = { TASK_FINISH, bt.items[k].src | (bt.items[k].alpha ? 0x40000000 : 0), bt.slot, (bt.items[k].pad << 16) | k };
                    push_task(r, t);
                }
                if (b + 1 < batches.n && !r->stop && !start_esrgan(r, batches[b + 1])) break;
                update_status(r);
                write_ini(r, false, 0);
            }
            if (r->proc) {   // left while a batch still ran: stopped, or the next one couldn't be prepared
                TerminateProcess(r->proc, 1);
                WaitForSingleObject(r->proc, 5000);
                CloseHandle(r->proc);
                r->proc = 0;
            }
        }
        wait_jobs(r);
        InterlockedExchange(&r->quit, 1);
        SetEvent(r->work);
        for (int i = 0; i < r->workers.n; i++) { WaitForSingleObject(r->workers[i], INFINITE); CloseHandle(r->workers[i]); }
        r->workers.clear();
        if (r->jobObject) { CloseHandle(r->jobObject); r->jobObject = 0; }
        CloseHandle(r->work);
        r->work = 0;
        wipe_dir(r->workTmp.c());
        update_status(r);
        write_ini(r, false, 0);
    }
    if (!r->stop) {
        set_phase(r, RM_PACKING);
        Vec<Str> packs;
        if (make_packs(r, packs)) {
            if (write_ini(r, true, &packs)) {   // else a later Carry on still needs them
                wipe_dir(r->workOut.c());
                wipe_dir(r->workHd.c());
            }
            EnterCriticalSection(&r->cs);
            r->st.packs = packs;
            LeaveCriticalSection(&r->cs);
            update_status(r);
            set_phase(r, RM_DONE);
            log_write("remaster: done in %.0fs: %d built, %d kept, %d failed", sys_time() - r->t0, r->built, r->kept, r->failed);
        }
    }
    update_status(r);
    EnterCriticalSection(&r->cs);
    if (r->fatal) { r->st.phase = RM_FAILED; r->st.error = r->fatalText; }
    else if (r->st.phase != RM_DONE) r->st.phase = RM_STOPPED;
    LeaveCriticalSection(&r->cs);
    if (r->st.phase == RM_STOPPED) log_write("remaster: stopped (%d of %d textures done)", r->built + r->kept, r->plan.jobs.n);
    InterlockedExchange(&r->finished, 1);
    return 0;
}

Remaster* remaster_start(const RemasterOptions& o) {
    dxt_init();
    zlib_init();
    Remaster* r = new Remaster();
    if (!InitializeCriticalSectionAndSpinCount(&r->cs, 0)) rt_fatal("Not enough memory to start a remaster.");
    r->o = o;
    r->include = o.include.empty() ? Str(rm_preset(o.preset).include) : o.include;
    r->t0 = sys_time();
    r->lastIni = r->t0;
    DWORD tid;
    r->thread = CreateThread(0, 0, remaster_main, r, 0, &tid);
    if (!r->thread) {
        r->st.phase = RM_FAILED;
        r->st.error = "The remaster couldn't be started.";
        r->finished = 1;
    }
    return r;
}

void remaster_status(Remaster* r, RemasterStatus& out) {
    if (!r->finished) update_status(r);
    EnterCriticalSection(&r->cs);
    out = r->st;
    LeaveCriticalSection(&r->cs);
}

void remaster_stop(Remaster* r) { InterlockedExchange(&r->stop, 1); }
bool remaster_finished(Remaster* r) { return r->finished != 0; }

void remaster_free(Remaster* r) {
    if (!r) return;
    InterlockedExchange(&r->stop, 1);
    if (r->thread) { WaitForSingleObject(r->thread, INFINITE); CloseHandle(r->thread); }
    DeleteCriticalSection(&r->cs);
    delete r;
}

bool rm_generated_pack(const PackInfo& p, int preset) {
    if (preset < 0 || preset >= RM_PRESET_COUNT || !p.readable || !p.problem.empty() || p.irregularPath ||
        p.author != "Quake 4 Reborn" || !p.files || p.files != p.ddsFiles + p.tgaFiles) return false;
    const RmPreset& pr = rm_preset(preset);
    // Match the manifest written by both 1.2 and 1.3. A filename prefix
    // alone can equally well refer to a player's imported texture pack.
    if (p.version.empty() || !p.description.starts_with((Str(pr.what) + ", rebuilt at " + p.version + " ").c())) return false;
    if (p.id.ieq(pr.packId)) return p.name == pr.packName;
    Str prefix = Str(pr.packId) + "_";
    if (!p.id.istarts_with(prefix.c())) return false;
    Str number = p.id.sub(prefix.len());
    if (number.empty() || number.len() > 6 || number[0] == '0') return false;
    for (int i = 0; i < number.len(); ++i) if (!is_digit(number[i])) return false;
    Str label = Str(pr.packName) + " (" + number + " of ";
    if (!p.name.starts_with(label.c()) || !p.name.ends_with(")")) return false;
    int count = p.name.sub(label.len(),p.name.len()-label.len()-1).to_int();
    return count >= number.to_int() && count > 1 && p.name == label + str_from_int(count) + ")";
}

bool remaster_saved(const char* workDir, RemasterSaved& out) {
    out = RemasterSaved();
    Ini ini;
    if (!ini.load(path_join(workDir, "remaster.ini").c())) return false;
    out.preset = rm_preset_find(ini.get("run", "preset"));
    if (out.preset < 0) return false;
    out.style = rt_clamp(ini.get_int("run", "style"), 0, (int)RM_STRONG);
    out.ai = ini.get_bool("run", "ai", true);
    out.game = ini.get("run", "game");
    out.lang = ini.get("run", "lang");
    rm_read_exclusions(ini, out.excluded);
    out.scale = ini.get_int("run", "scale", 2);
    out.maxSize = ini.get_int("run", "max", 2048);
    out.textures = ini.get_int("run", "textures");
    out.texturesDone = ini.get_int("run", "done");
    out.packed = ini.get_bool("run", "packed");
    if (out.packed) {
        // Reconstruct the only valid names from the preset. A broken
        // checkpoint must never move an arbitrary file into the library.
        Vec<Str> keys;
        ini.keys("packs",keys);
        if (!keys.n) return false;
        Str folder = path_join(workDir,"pack");
        const char* base = rm_preset(out.preset).packId;
        for (int i = 0; i < keys.n; ++i) {
            Str id = keys.n == 1 ? Str(base) : Str::fmt("%s_%d",base,i+1);
            Str file = id + ".pk4";
            if (!file.ieq(ini.get("packs",str_from_int(i).c()))) return false;
            Str p = path_join(folder.c(),file.c());
            out.packIds.push(id);
            if (fs_exists(p.c())) out.packs.push(p);
        }
    }
    // finished packs are kept whatever made them; an unfinished run only carries on
    // with textures made the way this version makes them
    return out.packed || ini.get_int("run", "pipeline") == pipeline(out.style);
}

void remaster_discard(const char* workDir) {
    if (!fs_dir_exists(workDir)) return;
    wipe_dir(workDir);
    RemoveDirectoryW(WBuf(workDir));
}

// ============================================================ Real-ESRGAN
const char* const ESRGAN_URL = "https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-windows.zip";
const char* const ESRGAN_PAGE = "https://github.com/xinntao/Real-ESRGAN/releases/tag/v0.2.5.0";
const u32 ESRGAN_ZIP_SIZE = 45474481;
// GitHub lists no checksum for this 2022 asset. This is the zip the launcher downloaded on
// 2026-12-09; the four files it installs from it are byte-identical to a copy downloaded on
// its own two months earlier.
const char* const ESRGAN_ZIP_SHA256 = "abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d";

static const char* const ESRGAN_FILES[] = {
    "realesrgan-ncnn-vulkan.exe", "vcomp140.dll", "models/realesrgan-x4plus.param", "models/realesrgan-x4plus.bin",
};

const char* esrgan_unsupported() {
    const OsInfo& os = sys_os();
    if (!os.is64) return "Real-ESRGAN needs 64-bit Windows.";
    if (!sys_os_at_least(6, 1)) return "Real-ESRGAN needs Windows 7 or later.";
    Str dir = fs_known_folder(CSIDL_WINDOWS);
    if (!dir.empty()) {
        // a 32-bit program sees the 64-bit System32 as Sysnative
        if (!fs_exists(path_join(dir.c(), "Sysnative\\vulkan-1.dll").c()) && !fs_exists(path_join(dir.c(), "System32\\vulkan-1.dll").c()))
            return "Real-ESRGAN needs Vulkan, and this PC's graphics driver has none (vulkan-1.dll is missing). "
                   "A current driver from NVIDIA, AMD or Intel adds it.";
    }
    return 0;
}

bool esrgan_check_dir(const char* dir, Str& exe, Str& err) {
    for (int i = 0; i < COUNTOF(ESRGAN_FILES); i++) {
        Str rel = ESRGAN_FILES[i];
        for (int c = 0; c < rel.n; c++) if (rel.p[c] == '/') rel.p[c] = '\\';
        if (!fs_exists(path_join(dir, rel.c()).c())) {
            err = Str::fmt("%s is missing from that folder. It needs realesrgan-ncnn-vulkan.exe, vcomp140.dll and the "
                           "realesrgan-x4plus model in a models folder, as the release zip has them.", rel.c());
            return false;
        }
    }
    exe = path_join(dir, ESRGAN_FILES[0]);
    return true;
}

bool esrgan_install_zip(const char* zipPath, const char* dir, Str& err) {
    Pk4 z;
    if (!z.open(zipPath)) { err = "The downloaded file isn't a zip file."; return false; }
    for (int i = 0; i < COUNTOF(ESRGAN_FILES); i++) {
        int idx = -1;
        for (int k = 0; k < z.entries.n && idx < 0; k++) {
            Str n = z.entries[k].name.lower();
            for (int c = 0; c < n.n; c++) if (n.p[c] == '\\') n.p[c] = '/';
            if (n == ESRGAN_FILES[i] || n.ends_with((Str("/") + ESRGAN_FILES[i]).c())) idx = k;
        }
        Vec<u8> d;
        if (idx < 0 || !z.read(idx, d)) { err = Str::fmt("The zip has no %s.", ESRGAN_FILES[i]); return false; }
        Str rel = ESRGAN_FILES[i];
        for (int c = 0; c < rel.n; c++) if (rel.p[c] == '/') rel.p[c] = '\\';
        Str dst = path_join(dir, rel.c());
        if (!fs_mkdirs(path_dir(dst.c()).c()) || !fs_write(dst.c(), d.d, d.n)) {
            err = "Real-ESRGAN couldn't be saved: " + sys_error_text(GetLastError());
            return false;
        }
    }
    return true;
}

// ============================================================ self-test
static const char* const ROLE_NAMES[] = { "color", "normal", "height" };

static void recipe_text(const Plan& p, int node, Str& out) {
    const Node& n = p.nodes[node];
    switch (n.op) {
    case OP_IMAGE:
        out += Str::fmt("image(%s,%s,%dx%d", n.file.c(), ROLE_NAMES[p.sources[n.src].role], n.w, n.h);
        if (n.orient) out += Str::fmt(",o%d", n.orient);
        out += ")";
        break;
    case OP_DOWNSIZE: out += Str::fmt("downsize(%d,", n.n); recipe_text(p, n.a, out); out += ")"; break;
    case OP_MAKEALPHA: out += "makealpha("; recipe_text(p, n.a, out); out += ")"; break;
    case OP_HEIGHTMAP: out += Str::fmt("heightmap(%d,", n.n); recipe_text(p, n.a, out); out += ")"; break;
    case OP_ADDNORMALS: out += "addnormals("; recipe_text(p, n.a, out); out += ","; recipe_text(p, n.b, out); out += ")"; break;
    }
}

bool remaster_plan(const RemasterOptions& o, RemasterPlanInfo& out, Str& err, Str* dump) {
    out = RemasterPlanInfo();
    zlib_init();
    Game g;
    if (!g.open(o.gameDir.c(), o.lang.c(), err)) return false;
    Plan p;
    ScanStats st;
    Str inc = o.include.empty() ? Str(rm_preset(o.preset).include) : o.include;
    if (!scan(g, o, inc.c(), p, st, 0, 0, 0, err)) return false;
    out.textures = p.jobs.n;
    out.sources = p.sources.n;
    out.fallback = p.fallback;
    out.cubes = p.cubes;
    out.built = p.built;
    out.tgas = p.tgas;
    out.guis = p.guis;
    for (int i = 0; i < 5; i++) out.ops[i] = st.ops[i];
    for (int i = 0; i < p.sources.n; i++)
        if (p.sources[i].ai) { out.aiSources++; out.aiMp += mp_of(p.sources[i].w, p.sources[i].h); }
    out.bytesGame = st.bytesGame;
    out.bytesOut = st.bytesOut;
    if (dump) {
        for (int j = 0; j < p.jobs.n; j++) {
            const Job& jb = p.jobs[j];
            // the game's format: "-" for an image it builds at load
            *dump += Str::fmt("job %s %s %s %dx%d %dx%d ", jb.target.c(), jb.tga ? "TGA" : dds_format_name(jb.fmt),
                              jb.gameFmt == DDS_UNKNOWN ? "-" : dds_format_name(jb.gameFmt), jb.gw, jb.gh, jb.w, jb.h);
            recipe_text(p, jb.root, *dump);
            *dump += "\n";
        }
        for (int i = 0; i < p.sources.n; i++) {
            const Source& sc = p.sources[i];
            *dump += Str::fmt("src %s|%s %dx%d %dx%d\n", ROLE_NAMES[sc.role], sc.file.c(), sc.w, sc.h, sc.hw, sc.hh);
        }
    }
    return true;
}

int remaster_verify(const RemasterOptions& o, int sample, Str& report) {
    zlib_init();
    Game g;
    Str err;
    if (!g.open(o.gameDir.c(), o.lang.c(), err)) { report = err; return 1; }
    Plan p;
    ScanStats st;
    Str inc = o.include.empty() ? Str(rm_preset(o.preset).include) : o.include;
    if (!scan(g, o, inc.c(), p, st, 0, 0, 0, err)) { report = err; return 1; }
    Loader L;
    L.g = &g;
    L.p = &p;
    L.raw = true;
    Vec<int> pick;
    for (int j = 0; j < p.jobs.n && pick.n < sample; j++) {
        const Node& root = p.nodes[p.jobs[j].root];
        if (p.jobs[j].gameFmt != DDS_UNKNOWN && (root.op != OP_IMAGE || root.orient)) pick.push(j);
    }
    if (!pick.n) {   // a check of nothing isn't a pass
        report = "Nothing to compare: none of the textures matched is a .dds the game ships made by an image program or a cube face.\r\n";
        return 1;
    }
    int bad = 0;
    for (int i = 0; i < pick.n; i++) {
        const Job& j = p.jobs[pick[i]];
        int nw, nh;
        natural_size(p, j.root, nw, nh);
        Result r;
        Vec<u8> d;
        Image ref;
        if (!evaluate(L, j.root, nw, nh, true, r) || !g.read(g.find(j.target.c()), d) || !dds_decode(d.d, d.n, ref)) {
            report += Str::fmt("CHECK %s: couldn't be rebuilt\r\n", j.target.c());
            bad++;
            continue;
        }
        bool ok;
        Str score;
        if (j.fmt == DDS_RXGB) {
            Normals mine;
            if (r.normal) mine = mv(r.n);
            else { to_vectors(r.img, mine); unit_or_null(mine); }
            while (mine.w > j.gw) { Normals nx; normal_half(mine, nx); mine = mv(nx); }
            Normals theirs;
            to_vectors(ref, theirs);
            unit_or_null(theirs);
            float sum = 0;
            int used = 0;
            for (int k = 0; k < mine.w * mine.h && k < theirs.w * theirs.h; k++) {
                const float* a = mine.v.d + k * 3;
                const float* b = theirs.v.d + k * 3;
                if (a[0] * a[0] + a[1] * a[1] + a[2] * a[2] <= 0.25f || b[0] * b[0] + b[1] * b[1] + b[2] * b[2] <= 0.25f) continue;
                float dot = rt_clamp(a[0] * b[0] + a[1] * b[1] + a[2] * b[2], -1.0f, 1.0f);
                // angle in degrees from the dot product: acos(x) = atan2(sqrt(1 - x^2), x)
                sum += f_atan2(f_sqrt(1.0f - dot * dot), dot) * (180.0f / 3.14159265f);
                used++;
            }
            float mean = used ? sum / used : 0;
            ok = mean < 8.0f;
            score = Str::fmt("normals off by %.2f degrees on average", (double)mean);
        } else {
            Image mine;
            if (r.normal) normals_image(r.n, mine);
            else mine = mv(r.img);
            if (mine.w != ref.w || mine.h != ref.h) { Image s; resample(mine, ref.w, ref.h, RS_BOX, s); mine = mv(s); }
            i64 sum = 0;
            for (int k = 0; k < mine.px.n; k++)
                for (int c = 0; c < 24; c += 8) {
                    int x = (int)((mine.px.d[k] >> c) & 255) - (int)((ref.px.d[k] >> c) & 255);
                    sum += x < 0 ? -x : x;
                }
            float mean = (float)(int)(sum >> 4) * 16.0f / (float)(mine.px.n * 3);
            ok = mean < 6.0f;
            score = Str::fmt("colour off by %.2f of 255", (double)mean);
        }
        if (!ok) bad++;
        report += Str::fmt("%s %s: %s\r\n", ok ? "ok   " : "CHECK", j.target.c(), score.c());
    }
    return bad;
}

// ============================================================ Material Studio
// Use exact output names. An exclusion applies across overlapping categories,
// and a resumed run uses its own frozen copy from remaster.ini.
void rm_read_exclusions(const Ini& ini, Vec<Str>& names) {
    names.clear();
    for (int i = 0; i < ini.items.n; ++i) {
        const Ini::Kv& kv = ini.items[i];
        if (kv.sec == "remaster_skip" && !kv.val.empty()) names.push(kv.val);
    }
}

void rm_write_exclusions(Ini& ini, const Vec<Str>& names) {
    ini.remove_section("remaster_skip");
    for (int i = 0; i < names.n; i++) {
        if (names[i].find_char('\r') >= 0 || names[i].find_char('\n') >= 0) continue;
        Ini::Kv& kv = ini.items.push();
        kv.sec = "remaster_skip";
        kv.key = str_from_int(i);
        kv.val = names[i];
    }
}

// One scan per visit, one worker at a time. No pack, resume state or game
// files are written. Only the external upscaler needs scratch space.
struct RmBrowser {
    Remaster r;
    RmComparison image;
    int selected = -1;
    Str error;
    bool open = false;
};

static bool browse_ai(RmBrowser* b, const Job& job) {
    Remaster* r = &b->r;
    Batch batch;
    for (int i = 0; i < job.srcs.n; i++) {
        int s = job.srcs[i];
        Source& src = r->plan.sources[s];
        if (!src.ai) continue;
        batch.items.push({s, 0, false});
        batch.mp += mp_of(src.w, src.h);
    }
    if (!batch.items.n) return true;
    if (!r->jobObject) r->jobObject = kill_on_close_job();
    Vec<Str> old;   // folders of a launcher that ended during a preview
    Str mine = Str::fmt("preview-%u-", GetCurrentProcessId());
    if (fs_list(r->o.workDir.c(), old, true))
        for (int i = 0; i < old.n; i++) {
            if (!old[i].starts_with("preview-") || old[i].starts_with(mine.c())) continue;
            Str dir = path_join(r->o.workDir.c(), old[i].c());
            wipe_dir(dir.c());
            RemoveDirectoryW(WBuf(dir));
        }
    static volatile LONG serial = 0;
    Str temp = path_join(r->o.workDir.c(), Str::fmt("preview-%u-%u", GetCurrentProcessId(),
                         (unsigned)InterlockedIncrement(&serial)).c());
    if (!fs_mkdirs(r->o.workDir.c()) || !CreateDirectoryW(WBuf(temp), 0)) {
        b->error = "Could not create the preview folder.";
        return false;
    }
    r->workTmp = temp;
    for (int i = 0; i < batch.items.n; i++) {
        Source& src = r->plan.sources[batch.items[i].src];
        src.hdPath = path_join(temp.c(), Str::fmt("%d.raw", i).c());
    }
    bool ok = prepare_batch(r, batch) && batch.files && !r->stop && start_esrgan(r, batch) && wait_esrgan(r, batch, 0);
    for (int i = 0; ok && i < batch.items.n; i++) {
        const BatchItem& it = batch.items[i];
        ok = !r->stop && it.pad >= 0 && finish_source(r, it.src, batch.slot, i, it.pad, it.alpha);
    }
    if (!ok) b->error = r->fatal ? r->fatalText : Str("Real-ESRGAN could not prepare this preview.");
    return ok;
}

static DWORD WINAPI browser_worker(LPVOID data) {
    RmBrowser* b = (RmBrowser*)data;
    Remaster& r = b->r;
    if (b->selected < 0) {
        ScanStats st;
        const RemasterOptions& o = r.o;
        const char* inc = o.include.empty() ? rm_preset(o.preset).include : o.include.c();
        b->open = r.game.open(o.gameDir.c(), o.lang.c(), b->error) &&
                  scan(r.game, o, inc, r.plan, st, 0, 0, &r.stop, b->error);
        return 0;
    }
    const Job& j = r.plan.jobs[b->selected];
    RmComparison& sample = b->image;
    sample.index = b->selected;
    sample.style = j.style;
    Loader raw = { &r.game, &r.plan, true };
    if (j.gameFmt != DDS_UNKNOWN) {
        r.game.image(j.target, sample.original);
    } else {
        Result orig;
        if (evaluate(raw, j.root, j.gw, j.gh, true, orig)) {
            if (orig.normal) normals_image(orig.n, sample.original);
            else sample.original = mv(orig.img);
        }
    }
    if (!sample.original.ok()) { b->error = "The original texture couldn't be read."; return 0; }
    if (r.stop) return 0;
    Loader loader = { &r.game, &r.plan, false };
    if (browse_ai(b, j) && !r.stop) {
        Vec<u8> bytes;
        int format = j.fmt;
        bool ok = j.tga ? build_tga(loader, j, bytes) && tga_decode(bytes.d, bytes.n, sample.result)
                        : build_dds(loader, j, bytes, &r.stop, &format) && dds_decode(bytes.d, bytes.n, sample.result);
        if (ok) sample.memory = dds_bytes(j.w, j.h, format) - 128;
        if (!ok) b->error = "The remastered texture couldn't be previewed.";
    }
    if (!r.workTmp.empty()) {
        wipe_dir(r.workTmp.c());
        RemoveDirectoryW(WBuf(r.workTmp));
        r.workTmp.clear();
    }
    return 0;
}

RmBrowser* rm_browse(const RemasterOptions& options) {
    dxt_init();
    zlib_init();
    RmBrowser* b = new RmBrowser();
    Remaster& r = b->r;
    if (!InitializeCriticalSectionAndSpinCount(&r.cs, 0)) { delete b; return 0; }
    r.o = options;
    r.o.excluded.clear();   // skipped items have to be visible to be restored
    r.thread = CreateThread(0, 0, browser_worker, b, 0, 0);
    if (!r.thread) { rm_close(b); return 0; }
    return b;
}

bool rm_preview(RmBrowser* b, int index, int style) {
    if (!b || b->r.thread || !b->open || index < 0 || index >= b->r.plan.jobs.n) return false;
    Remaster& r = b->r;
    r.stop = r.fatal = 0;
    b->error.clear();
    b->selected = index;
    r.plan.jobs[index].style = style;
    r.thread = CreateThread(0, 0, browser_worker, b, 0, 0);
    return r.thread != 0;
}

bool rm_poll(RmBrowser* b, Vec<RmEntry>& list, RmComparison& sample, Str& error) {
    if (!b || !b->r.thread || WaitForSingleObject(b->r.thread, 0) != WAIT_OBJECT_0) return false;
    CloseHandle(b->r.thread);
    b->r.thread = 0;
    error = b->error;
    if (b->selected < 0) {
        list.clear();
        if (b->open) {
            const Vec<Job>& jobs = b->r.plan.jobs;
            list.reserve(jobs.n);
            for (int i = 0; i < jobs.n; i++) {
                const Job& j = jobs[i];
                list.push({j.target, j.kind, j.w, j.h, j.bytes});
            }
        }
    } else {
        sample = mv(b->image);
        b->image = RmComparison();
    }
    return true;
}

void rm_cancel(RmBrowser* b) {
    if (b) remaster_stop(&b->r);
}

void rm_close(RmBrowser* b) {
    if (!b) return;
    rm_cancel(b);
    if (b->r.thread) {
        WaitForSingleObject(b->r.thread, INFINITE);
        CloseHandle(b->r.thread);
    }
    if (b->r.jobObject) CloseHandle(b->r.jobObject);
    DeleteCriticalSection(&b->r.cs);
    delete b;
}
