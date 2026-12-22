#include "game/q4badge.h"
#include "game/q4mods.h"
#include "core/fs.h"
#include "core/pk4.h"
#include "core/log.h"

// The game draws its GUIs in a 640x480 space stretched to the window, in
// Latin-1. Positions below are in that space (docs/quake4-notes.md, "The
// in-game badge").
static const char* const PHOSPHOR = "0.7,0.91,0.27,1";
static const float PHOSPHOR_V[4] = { 0.7f, 0.91f, 0.27f, 1 };
static const char* const SEP = "  \xB7  ";   // middle dot
// One character of the status line (fonts/marine at textscale 0.16), measured
// in the game: lines are cut to the room they have.
static const float STATUS_CHAR_W = 5.75f;
// The stock main menu's title (q4text in p_main) and R E B O R N under its 4.
// On a menu that moves or resizes the title, R E B O R N moves with it.
static const float STOCK_TITLE[4] = { 6, 119, 376, 92 };
static const float STOCK_REBORN[4] = { 196, 186, 156, 18 };

// ---------------------------------------------------------------- text
Str badge_status_text(const BadgeInfo& b, int maxChars) {
    // in the order they show; rank 0 is dropped last
    struct Item { Str text; int rank; };
    Item it[4];
    int n = 0;
    if (b.packs > 0) { it[n].text = b.hdTextures ? "HD TEXTURES" : (b.packs == 1 ? "ASSET PACK" : "ASSET PACKS"); it[n++].rank = 0; }
    if (b.width > 0 && b.height > 0) { it[n].text = Str::fmt("%d\xD7%d", b.width, b.height); it[n++].rank = 2; }
    if (b.hz > 0) { it[n].text = Str::fmt("%d HZ", b.hz); it[n++].rank = 3; }
    if (b.msaa > 1) { it[n].text = Str::fmt("%dX AA", b.msaa); it[n++].rank = 1; }
    bool keep[4] = { true, true, true, true };
    Str s;
    for (int drop = 4; drop >= 0; drop--) {
        for (int i = 0; i < n; i++) if (it[i].rank >= drop) keep[i] = false;
        s = "ENHANCED";
        for (int i = 0; i < n; i++) if (keep[i]) { s += SEP; s += it[i].text; }
        if (maxChars <= 0 || s.len() <= maxChars) break;
    }
    return s;
}

Str badge_utf8(const Str& latin1) {
    Str o;
    for (int i = 0; i < latin1.len(); i++) {
        unsigned char ch = (unsigned char)latin1.c()[i];
        if (ch < 0x80) { o += (char)ch; continue; }
        o += (char)(0xC0 | (ch >> 6));   // Latin-1 is the first 256 code points
        o += (char)(0x80 | (ch & 0x3F));
    }
    return o;
}

// ---------------------------------------------------------------- GUI files
static bool is_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

// Skips a comment or a string starting at i the way the game's lexer reads
// them; returns where it ends, or i when there is none.
static int skip_noise(const char* t, int n, int i) {
    if (t[i] == '/' && i + 1 < n && t[i + 1] == '/') {
        while (i < n && t[i] != '\n') i++;
        return i;
    }
    if (t[i] == '/' && i + 1 < n && t[i + 1] == '*') {
        i += 2;
        while (i < n && !(t[i] == '*' && i + 1 < n && t[i + 1] == '/')) i++;
        return rt_min(i + 2, n);
    }
    if (t[i] == '"') {
        i++;
        while (i < n && t[i] != '"') i += t[i] == '\\' ? 2 : 1;
        return rt_min(i + 1, n);
    }
    return i;
}

// Finds the block of "windowDef <name>": the offsets of the braces that open
// and close it, and the window it is in ("" at the top). False when there is
// none.
static bool find_window(const Str& s, const char* name, int* open, int* close, Str* parent) {
    const char* t = s.c();
    int n = s.len();
    Str prev[2];          // the last two words before a brace
    const int MAXD = 64;
    Str win[MAXD];        // the window each open brace starts ("" for event blocks)
    int depth = 0, want = -1;
    for (int i = 0; i < n;) {
        int j = skip_noise(t, n, i);
        if (j != i) { i = j; continue; }
        char c = t[i];
        if (c == '}') {
            if (depth == want) {
                if (close) *close = i;
                return true;
            }
            if (depth > 0) depth--;
            prev[0].clear();
            prev[1].clear();
            i++;
        } else if (c == '{') {
            bool isWin = prev[0].ieq("windowDef");
            if (depth < MAXD) win[depth] = isWin ? prev[1] : Str();
            depth++;
            if (want < 0 && isWin && prev[1].ieq(name)) {
                want = depth;
                if (open) *open = i;
                if (parent) {
                    parent->clear();
                    for (int d = rt_min(depth - 2, MAXD - 1); d >= 0; d--)
                        if (!win[d].empty()) { *parent = win[d]; break; }
                }
            }
            prev[0].clear();
            prev[1].clear();
            i++;
        } else if (is_word(c)) {
            for (j = i; j < n && is_word(t[j]); j++) {}
            prev[0] = prev[1];
            prev[1] = Str(t + i, j - i);
            i = j;
        } else {
            i++;
        }
    }
    return false;
}

// The offset of the brace that closes the block of "windowDef <name>", or -1.
static int block_end(const Str& s, const char* name) {
    int close = -1;
    return find_window(s, name, 0, &close, 0) ? close : -1;
}

static Str num(float v) { return str_from_float(v, 2); }

static void add_text(Str& o, const char* nl, const char* name, float x, float y, float w, float h, const char* color,
                     const Str& text, float scale, bool right = false) {
    o += Str::fmt("%s\twindowDef %s%s\t{%s", nl, name, nl, nl);
    o += Str::fmt("\t\trect\t%s,%s,%s,%s%s", num(x).c(), num(y).c(), num(w).c(), num(h).c(), nl);
    o += Str::fmt("\t\tvisible\t1%s\t\tnoevents\t1%s", nl, nl);
    o += Str::fmt("\t\tforecolor\t%s%s", color, nl);
    o += Str::fmt("\t\ttext\t\"%s\"%s", text.c(), nl);
    o += Str::fmt("\t\ttextscale\t%s%s\t\tfont\t\"fonts/marine\"%s", num(scale).c(), nl, nl);
    if (right) o += Str::fmt("\t\ttextalign\t2%s", nl);
    o += Str::fmt("\t}%s", nl);
}

static void add_emblem(Str& o, const char* nl, float x, float y, float w, float h) {
    Str img(BADGE_EMBLEM);
    img.truncate(img.len() - 4);   // the game adds the extension
    o += Str::fmt("%s\twindowDef q4r_emblem%s\t{%s", nl, nl, nl);
    o += Str::fmt("\t\trect\t%s,%s,%s,%s%s", num(x).c(), num(y).c(), num(w).c(), num(h).c(), nl);
    o += Str::fmt("\t\tvisible\t1%s\t\tnoevents\t1%s", nl, nl);
    o += Str::fmt("\t\tbackground\t\"%s\"%s\t\tmatcolor\t1,1,1,1%s", img.c(), nl, nl);
    o += Str::fmt("\t}%s", nl);
}

// Width in the 640x480 space of something h high that looks square on screen.
static float square_w(const BadgeInfo& b, float h) {
    if (b.width <= 0 || b.height <= 0) return h;
    return h * (4.0f / 3.0f) * (float)b.height / (float)b.width;
}

static bool insert_into(Str& gui, const char* window, const Str& add) {
    int at = block_end(gui, window);
    if (at < 0) return false;
    Str out = gui.sub(0, at);
    out += add;
    out += gui.c() + at;
    gui = mv(out);
    return true;
}

static const char* newline_of(const Str& s) { return s.find("\r\n") >= 0 ? "\r\n" : "\n"; }

// "1,0.4,0.4,1" or "$desktop::white" (a definevec4 of the file) as numbers.
static bool parse_vec(const Str& gui, const Str& v, float out[4], int depth = 0) {
    Str s = v.trim();
    if (s.istarts_with("$desktop::")) {
        Str want = Str("\"") + s.sub(10) + "\"";
        for (int at = gui.find("definevec4"); at >= 0; at = gui.find("definevec4", at + 10)) {
            int q = at + 10;
            while (q < gui.len() && (gui[q] == ' ' || gui[q] == '\t')) q++;
            if (str_nicmp(gui.c() + q, want.c(), want.len()) != 0) continue;
            q += want.len();
            int e = q;
            while (e < gui.len() && gui[e] != '\n' && gui[e] != '\r' && gui[e] != '/') e++;
            return depth < 8 && parse_vec(gui, gui.sub(q, e - q), out, depth + 1);   // a pack's file may refer to itself
        }
        return false;
    }
    int k = 0;
    for (int i = 0; k < 4; k++) {
        int c = s.find_char(',', i);
        Str part = c < 0 ? s.sub(i) : s.sub(i, c - i);
        bool ok = false;
        out[k] = parse_float(part.trim().c(), 0, &ok);
        if (!ok) return false;
        if (c < 0) { k++; break; }
        i = c + 1;
    }
    return k == 4;
}

// The rect of the front page's title: windowDef q4text, a child of p_main
// (so in the same space as the badge), with a rect of four numbers.
static bool title_rect(const Str& gui, float out[4]) {
    int open = 0, close = 0;
    Str parent;
    if (!find_window(gui, "q4text", &open, &close, &parent) || !parent.ieq("p_main")) return false;
    const char* t = gui.c();
    int depth = 0;   // the title's own properties, not those of windows in it
    for (int i = open + 1; i < close;) {
        int j = skip_noise(t, close, i);
        if (j != i) { i = j; continue; }
        char c = t[i];
        if (c == '{' || c == '}') {
            depth += c == '{' ? 1 : -1;
            i++;
        } else if (is_word(c)) {
            for (j = i; j < close && is_word(t[j]); j++) {}
            if (depth == 0 && j - i == 4 && str_nicmp(t + i, "rect", 4) == 0) {
                int e = j;
                while (e < close && t[e] != '\n' && t[e] != '\r' && t[e] != '/') e++;
                return parse_vec(gui, gui.sub(j, e - j), out) && out[2] > 0 && out[3] > 0;
            }
            i = j;
        } else {
            i++;
        }
    }
    return false;
}

// Reads the next "quoted" argument from i; false when there is none.
static bool next_arg(const Str& s, int& i, Str& out) {
    while (i < s.len() && is_space(s[i])) i++;
    if (i >= s.len() || s[i] != '"') return false;
    int e = skip_noise(s.c(), s.len(), i);
    out = s.sub(i + 1, e - i - 2);
    i = e;
    return true;
}

// The front page's title image (q4text) fades in and out, and dims behind
// pop-ups, through transitions of its matcolor. Each one gets the same
// transitions for the badge's windows, as alpha (R E B O R N's only when it
// is there: a transition to a window that doesn't exist is an error).
// Returns how many.
static int mirror_title_fades(Str& gui, bool reborn) {
    struct Target { const char* var; float c[4]; };
    static const Target T[] = {
        { "q4r_reborn::forecolor", { PHOSPHOR_V[0], PHOSPHOR_V[1], PHOSPHOR_V[2], 1 } },
        { "q4r_title::forecolor", { 1, 1, 1, 0.85f } },
        { "q4r_status::forecolor", { PHOSPHOR_V[0], PHOSPHOR_V[1], PHOSPHOR_V[2], 1 } },
        { "q4r_emblem::matcolor", { 1, 1, 1, 1 } },
    };
    const char* KEY = "\"q4text::matcolor\"";
    int klen = str_len(KEY);
    Str out;
    int from = 0, count = 0;
    for (int at = 0; (at = gui.find(KEY, at)) >= 0; at += klen) {
        // the word before must be "transition"
        int w = at;
        while (w > 0 && is_space(gui[w - 1])) w--;
        if (w < 10 || str_nicmp(gui.c() + w - 10, "transition", 10) != 0) continue;
        int i = at + klen;
        Str a, b, ms;
        float va[4], vb[4];
        if (!next_arg(gui, i, a) || !next_arg(gui, i, b) || !next_arg(gui, i, ms)) continue;
        while (i < gui.len() && is_space(gui[i])) i++;
        if (i >= gui.len() || gui[i] != ';' || !parse_vec(gui, a, va) || !parse_vec(gui, b, vb)) continue;
        i++;
        float ka = rt_clamp((va[0] + va[1] + va[2]) / 3, 0.0f, 1.0f) * va[3];
        float kb = rt_clamp((vb[0] + vb[1] + vb[2]) / 3, 0.0f, 1.0f) * vb[3];
        out += gui.sub(from, i - from);
        for (int k = reborn ? 0 : 1; k < COUNTOF(T); k++) {   // T[0] is R E B O R N
            const float* c = T[k].c;
            Str rgb = num(c[0]) + "," + num(c[1]) + "," + num(c[2]) + ",";
            out += Str::fmt(" transition \"%s\" \"%s%s\" \"%s%s\" \"%s\" ;", T[k].var, rgb.c(), str_from_float(c[3] * ka, 3).c(),
                            rgb.c(), str_from_float(c[3] * kb, 3).c(), ms.c());
        }
        from = i;
        count++;
    }
    if (count) {
        out += gui.c() + from;
        gui = mv(out);
    }
    return count;
}

bool badge_patch_menu(Str& gui, const BadgeInfo& b) {
    if (block_end(gui, "p_main") < 0) return false;
    const char* nl = newline_of(gui);
    Str add = Str::fmt("%s\t// Quake 4 Reborn", nl);
    // R E B O R N under the title, ending under the 4, wherever the title is
    // (a pack's menu may move or resize it); none when the front page has no
    // title, or one shaped unlike the game's (other art)
    float q[4];
    bool reborn = title_rect(gui, q);
    float sx = reborn ? q[2] / STOCK_TITLE[2] : 0, sy = reborn ? q[3] / STOCK_TITLE[3] : 0;
    if (reborn && (sx < 0.8f * sy || sx > 1.25f * sy)) reborn = false;
    if (reborn) {
        add_text(add, nl, "q4r_reborn", q[0] + (STOCK_REBORN[0] - STOCK_TITLE[0]) * sx, q[1] + (STOCK_REBORN[1] - STOCK_TITLE[1]) * sy,
                 STOCK_REBORN[2] * sx, STOCK_REBORN[3] * sy, PHOSPHOR, "R E B O R N", 0.3f * sy, true);
    }
    // the strip under the front page: emblem, name and version, what is enhanced
    float ew = square_w(b, 22), tx = 44 + ew + 6;
    add_emblem(add, nl, 44, 449, ew, 22);
    add_text(add, nl, "q4r_title", tx, 447, 636 - tx, 14, "1,1,1,0.85", Str("QUAKE 4 REBORN ") + b.version, 0.2f);
    add_text(add, nl, "q4r_status", tx, 458, 636 - tx, 12, PHOSPHOR, badge_status_text(b, (int)((636 - tx) / STATUS_CHAR_W)), 0.16f);
    mirror_title_fades(gui, reborn);
    return insert_into(gui, "p_main", add);
}

bool badge_patch_loading(Str& gui, const BadgeInfo& b) {
    if (block_end(gui, "Desktop") < 0) return false;
    const char* nl = newline_of(gui);
    Str add = Str::fmt("%s\t// Quake 4 Reborn", nl);
    // bottom left, beside the load bar (which starts at x 235)
    float ew = square_w(b, 28), tx = 8 + ew + 6;
    add_emblem(add, nl, 8, 436, ew, 28);
    add_text(add, nl, "q4r_title", tx, 434, 232 - tx, 16, "1,1,1,0.9", "QUAKE 4 REBORN", 0.25f);
    add_text(add, nl, "q4r_status", tx, 452, 232 - tx, 14, PHOSPHOR, badge_status_text(b, (int)((232 - tx) / STATUS_CHAR_W)), 0.16f);
    return insert_into(gui, "Desktop", add);
}

// ---------------------------------------------------------------- the pack
bool badge_write(const char* path, const Vec<Str>& sources, const BadgeInfo& b, const Image& emblem, Str& err, int* patched) {
    if (patched) *patched = 0;
    const int N = 1 + COUNTOF(BADGE_LOADING_GUIS);
    const char* names[N];
    names[0] = BADGE_MENU_GUI;
    for (int k = 1; k < N; k++) names[k] = BADGE_LOADING_GUIS[k - 1];
    Str text[N];
    bool have[N] = {};
    int left = N;
    for (int p = 0; p < sources.n && left; p++) {
        if (fs_dir_exists(sources[p].c())) {   // loose files
            for (int k = 0; k < N; k++) {
                Str rel;
                for (const char* ch = names[k]; *ch; ch++) rel += *ch == '/' ? '\\' : *ch;
                if (have[k] || !fs_read_text(path_join(sources[p].c(), rel.c()).c(), text[k])) continue;
                have[k] = true;
                left--;
            }
            continue;
        }
        Pk4 pk;
        if (!pk.open(sources[p].c())) continue;
        if (pk.find("addon.conf") >= 0) continue;   // add-on paks load only with their own maps
        for (int k = 0; k < N; k++) {
            int idx = have[k] ? -1 : pk.find(names[k]);
            Vec<u8> d;
            if (idx < 0 || !pk.read(idx, d)) continue;
            text[k] = Str((const char*)d.d, d.n);
            have[k] = true;
            left--;
        }
    }
    Vec<Pk4File> files;
    for (int k = 0; k < N; k++) {
        if (!have[k]) { log_write("badge: %s not found", names[k]); continue; }
        if (!(k == 0 ? badge_patch_menu(text[k], b) : badge_patch_loading(text[k], b))) {
            log_write("badge: %s has no place for the badge", names[k]);
            continue;
        }
        Pk4File& f = files.push();
        f.name = names[k];
        f.data.resize(text[k].len());
        memcpy(f.data.d, text[k].c(), (size_t)text[k].len());
    }
    if (!files.n) {
        err = "the game's menu files weren't found, or have no place for the badge";
        return false;
    }
    int guis = files.n;
    Pk4File& e = files.push();
    e.name = BADGE_EMBLEM;
    tga_encode(emblem, true, e.data);

    // a whole file or none: written beside it, then swapped in
    Str tmp = Str(path) + ".part";
    fs_delete(tmp.c());
    Pk4Writer w;
    bool ok = w.open(tmp.c());
    for (int k = 0; ok && k < files.n; k++) ok = w.add(files[k].name.c(), files[k].data.d, (u32)files[k].data.n);
    if (ok) ok = w.finish();
    else w.abort();
    if (ok && fs_exists(path) && !fs_delete(path)) ok = false;
    if (ok) ok = fs_move(tmp.c(), path);
    if (!ok) {
        unsigned code = (unsigned)GetLastError();
        fs_delete(tmp.c());
        err = Str::fmt("can't write %s (error %u)", path, code);
        return false;
    }
    if (patched) *patched = guis;
    return true;
}

// ---------------------------------------------------------------- sources
void badge_sources(const PackLibrary& lib, const Q4Install& in, const char* lang, Vec<Str>& sources) {
    sources.clear();
    for (int i = 0; i < lib.packs.n; i++)   // highest priority first
        if (lib.packs[i].enabled && !lib.packs[i].addon) sources.push(lib.packs[i].path);
    // the game reads the install's loose files after the packs (fs_devpath)
    // and before its paks, a VirtualStore copy of a file first
    Str real = path_dir(q4_real_file(in, "guis").c());
    Str user = path_dir(q4_user_file(in, "guis").c());
    if (!user.ieq(real.c())) sources.push(user);
    sources.push(real);
    Vec<Str> game;
    q4_paks(in, lang, game);   // first wins
    for (int i = 0; i < game.n; i++) sources.push(game[i]);
}

void badge_info_for(const Profile& p, bool borderless, const PackLibrary& lib, const char* version, BadgeInfo& b) {
    DisplaySel d;
    q4_display_get(p, borderless, d);
    b.version = version;
    b.packs = 0;
    b.hdTextures = false;
    for (int i = 0; i < lib.packs.n; i++) {
        const PackInfo& k = lib.packs[i];
        if (!k.enabled || k.addon) continue;   // add-on packs load only with their own maps
        b.packs++;
        if (k.dds) b.hdTextures = true;
    }
    b.width = d.w;
    b.height = d.h;
    b.hz = d.mode == DM_FULLSCREEN ? d.hz : 0;
    b.msaa = p.ivalue("r_multiSamples");
}
