#include "game/q4material.h"

// ============================================================ tokens
// A token points into its text: a word (letters, digits and _ / \ . :), a
// quoted string without its quotes, or any other single character.
struct Tok {
    const char* p;
    int n;
};

static bool word_char(u8 c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '/' ||
           c == '\\' || c == '.' || c == ':';
}

static bool alnum(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

static void tokenize(const char* s, int n, Vec<Tok>& out) {
    out.clear();
    int i = 0;
    while (i < n) {
        u8 c = (u8)s[i];
        // the game's lexer compares signed chars with ' ', so bytes from 0x80 are white
        // space to it too (a UTF-8 byte order mark, say)
        if (c <= ' ' || c >= 0x80) { i++; continue; }
        if (c == '/' && i + 1 < n && s[i + 1] == '/') {
            while (i < n && s[i] != '\n') i++;
            continue;
        }
        if (c == '/' && i + 1 < n && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(s[i] == '*' && s[i + 1] == '/')) i++;
            i += 2;
            continue;
        }
        Tok t;
        if (c == '"') {
            int j = i + 1;
            while (j < n && s[j] != '"') j++;
            t.p = s + i + 1;
            t.n = j - i - 1;
            i = j + 1;
        } else if (word_char(c)) {
            int j = i;
            while (j < n && word_char((u8)s[j])) j++;
            t.p = s + i;
            t.n = j - i;
            i = j;
        } else {
            t.p = s + i;
            t.n = 1;
            i++;
        }
        out.push(t);
    }
}

// Case-insensitive; s is lowercase.
static bool tok_is(const Tok& t, const char* s) {
    int i = 0;
    for (; i < t.n; i++)
        if (!s[i] || to_lower(t.p[i]) != s[i]) return false;
    return s[i] == 0;
}

static bool tok_ch(const Tok& t, char c) { return t.n == 1 && t.p[0] == c; }
static Str tok_str(const Tok& t) { return Str(t.p, t.n); }

// t[i] is '{': the index after its '}'.
static int block_end(const Vec<Tok>& t, int i) {
    int depth = 0;
    while (i < t.n) {
        if (tok_ch(t[i], '{')) depth++;
        else if (tok_ch(t[i], '}')) depth--;
        i++;
        if (depth == 0) break;
    }
    return i;
}

// t[i] is '(': the arguments up to ')', each its tokens joined. Returns the index after ')'.
static int call_args(const Vec<Tok>& t, int i, Vec<Str>& args) {
    args.clear();
    Str cur;
    int j = i + 1;
    for (; j < t.n && !tok_ch(t[j], ')'); j++) {
        if (tok_ch(t[j], ',')) { args.push(cur); cur.clear(); }
        else cur.append(t[j].p, t[j].n);
    }
    args.push(cur);
    return j + 1;
}

// ============================================================ image programs
static const char* const FUNCS[] = { "heightmap", "addnormals", "smoothnormals", "add", "scale", "invertalpha",
                                     "invertcolor", "makeintensity", "makealpha", "downsize" };

static bool is_func(const char* p, int n) {
    for (int i = 0; i < COUNTOF(FUNCS); i++)
        if (str_len(FUNCS[i]) == n && str_nicmp(FUNCS[i], p, n) == 0) return true;
    return false;
}

static bool is_number(const Tok& t) {
    int i = 0, digits = 0;
    for (; i < t.n && is_digit(t.p[i]); i++) digits++;
    if (i < t.n && t.p[i] == '.')
        for (i++; i < t.n && is_digit(t.p[i]); i++) digits++;
    return digits > 0 && i == t.n;
}

struct Prog {
    bool ok = false;
    bool program = false;
    bool normals = false;   // heightmap, addnormals or smoothnormals in it
    Str text;               // as the game writes it
    Vec<Str> images;
};

// The program at t[i], within t[0..end). Nested at most 16 deep: no material
// comes near that, and a file that did would only use up the stack.
static bool prog_r(const Vec<Tok>& t, int end, int& i, Prog& p, int nest) {
    if (i >= end || nest > 16) return false;
    const Tok& k = t[i];
    if (is_func(k.p, k.n) && i + 1 < end && tok_ch(t[i + 1], '(')) {
        p.program = true;
        if (tok_is(k, "heightmap") || tok_is(k, "addnormals") || tok_is(k, "smoothnormals")) p.normals = true;
        p.text.append(k.p, k.n);
        p.text += '(';
        i += 2;
        for (bool first = true; i < end; first = false) {
            if (!first) {
                if (tok_ch(t[i], ')')) { p.text += ')'; i++; return true; }
                if (!tok_ch(t[i], ',')) return false;
                p.text += ',';
                i++;
            }
            p.text += ' ';
            if (i < end && is_number(t[i])) { p.text.append(t[i].p, t[i].n); i++; }
            else if (!prog_r(t, end, i, p, nest + 1)) return false;
        }
        return false;
    }
    if (k.n == 0 || (k.n == 1 && (k.p[0] == '{' || k.p[0] == '}' || k.p[0] == '(' || k.p[0] == ')' || k.p[0] == ','))) return false;
    p.text.append(k.p, k.n);
    p.images.push(tok_str(k));
    i++;
    return true;
}

// R_ParseImageProgram: the program at t[i] (not past end), named the way the
// game names it (a space before each argument: "addnormals( a, heightmap( b,
// 4))"), and the images in it. Returns the index after it.
static int parse_prog(const Vec<Tok>& t, int i, int end, Prog& p) {
    p = Prog();
    p.ok = prog_r(t, end, i, p, 0);
    return i;
}

// The game's image name: ".tga" dropped (any case: the game ships dress2_d.dds
// for the iron maiden's "dress2_d.TGA"), forward slashes; lowercase for lookups.
static Str norm_name(const Str& s) {
    Str out;
    for (int i = 0; i < s.n; i++) {
        if (s.p[i] == '.' && i + 3 < s.n && to_lower(s.p[i + 1]) == 't' && to_lower(s.p[i + 2]) == 'g' && to_lower(s.p[i + 3]) == 'a') {
            i += 3;
            continue;
        }
        out += s.p[i] == '\\' ? '/' : to_lower(s.p[i]);
    }
    return out;
}

static void add_image(MtrScan& ms, const Prog& p, int depth, bool high) {
    if (!p.ok || p.text.empty()) { ms.unparsed++; return; }
    if (p.normals) depth = TD_BUMP;   // these make a normal map whatever loads it (R_ParseImageProgram)
    Str key = norm_name(p.text);
    int k = ms.imageIdx.get(key.c());
    if (k < 0) {
        MtrImage m;
        m.program = key;
        m.plain = !p.program;
        ms.images.push(mv(m));
        k = ms.images.n - 1;
        ms.imageIdx.put(key.c(), k, false);
        if (p.program)
            for (int i = 0; i < p.images.n; i++) ms.inputs.put(norm_name(p.images[i]).c(), 1, false);
    }
    MtrImage& m = ms.images[k];
    if (high) m.high = true;
    else if (depth > m.depth) m.depth = depth;
}

// ============================================================ templates
static Str replace_all(const Str& s, const Str& from, const Str& to) {
    if (from.empty()) return s;
    Str out;
    int i = 0;
    for (int k; out.n < (1 << 20) && (k = s.find(from.c(), i)) >= 0; i = k + from.n) {   // no template's text comes near 1 MB
        out.append(s.c() + i, k - i);
        out += to;
    }
    out.append(s.c() + i, s.n - i);
    return out;
}

// A template's body with its parameters replaced by args. They are replaced
// as text, also inside words ("TextureParm_d"), the longest first so one
// that contains another is replaced whole.
static bool expand(MtrScan& ms, const Tok& name, const Vec<Str>& args, Str& out) {
    int k = ms.guideIdx.get(tok_str(name).lower().c());
    if (k < 0) { ms.missing++; return false; }
    const MtrGuide& g = ms.guides[k];
    Vec<int> order;
    for (int i = 0; i < g.params.n && i < args.n; i++) order.push(i);
    vec_sort(order, [&](int a, int b) { return g.params[a].n > g.params[b].n; });
    out = g.body;
    for (int i = 0; i <= order.n; i++) {
        ms.work += out.n + 256;
        if (ms.work > (1 << 30)) return false;   // a file made to nest templates without end, or nearly
        if (i < order.n) out = replace_all(out, g.params[order[i]], args[order[i]]);
    }
    ms.expanded++;
    return true;
}

void MtrScan::add_guides(const char* text, int len) {
    Vec<Tok> t;
    tokenize(text, len, t);
    for (int i = 0; i + 2 < t.n; i++) {
        if (!(tok_is(t[i], "guide") || tok_is(t[i], "inlineguide")) || !tok_ch(t[i + 2], '(')) continue;
        MtrGuide g;
        Str name = tok_str(t[i + 1]).lower();
        int j = i + 3;
        for (; j < t.n && !tok_ch(t[j], ')'); j++)
            if (!tok_ch(t[j], ',') && g.params.n < 64) g.params.push(tok_str(t[j]));
        j++;
        if (j >= t.n || !tok_ch(t[j], '{')) { i = j - 1; continue; }   // no template: go on after it, not inside it
        int e = block_end(t, j);
        const char* from = t[j].p + 1;
        const char* to = e - 1 > j && tok_ch(t[e - 1], '}') ? t[e - 1].p : text + len;
        g.body = Str(from, (int)(to - from));
        if (guideIdx.get(name.c()) < 0) {   // the first definition counts, as with the game's decls
            guides.push(mv(g));
            guideIdx.put(name.c(), guides.n - 1, false);
        }
        i = e - 1;
    }
}

// ============================================================ materials
static bool frag_opt(const Tok& t) {
    static const char* const OPTS[] = { "cubemap", "cameracubemap", "nearest", "linear", "clamp", "noclamp", "zeroclamp",
                                        "alphazeroclamp", "forcehighquality", "uncompressed", "highquality", "nopicmip",
                                        "mirroredrepeat", "dsdt" };
    for (int i = 0; i < COUNTOF(OPTS); i++) if (tok_is(t, OPTS[i])) return true;
    return false;
}

static bool high_quality(const Tok& t) { return tok_is(t, "highquality") || tok_is(t, "uncompressed") || tok_is(t, "forcehighquality"); }

// idMaterial::ParseStage, for the image a stage loads and its depth.
static void parse_stage(MtrScan& ms, const Vec<Tok>& t, int i, int end) {
    int lighting = -1;
    bool high = false, cube = false, hasMap = false;
    Prog map;
    while (i < end) {
        const Tok& k = t[i];
        if (tok_is(k, "blend") && i + 1 < end) {
            const Tok& b = t[i + 1];
            if (tok_is(b, "diffusemap")) lighting = TD_DIFFUSE;
            else if (tok_is(b, "bumpmap")) lighting = TD_BUMP;
            else if (tok_is(b, "specularmap")) lighting = TD_SPECULAR;
            i += 2;
        } else if (tok_is(k, "map")) {
            i = parse_prog(t, i + 1, end, map);   // the last one counts
            hasMap = true;
        } else if (tok_is(k, "cubemap") || tok_is(k, "cameracubemap")) {
            cube = true;
            i += 2;
        } else if (high_quality(k)) {
            high = true;
            i++;
        } else if (tok_is(k, "fragmentmap")) {
            // unit 1 is a normal map: the game builds it as one (the heat haze programs read
            // its x from alpha). A dsdt map holds offsets for a program, not a picture.
            bool unit1 = i + 1 < end && tok_is(t[i + 1], "1");
            int j = i + 2;   // past the unit
            bool fcube = false, fhigh = false, data = false;
            for (; j < end && frag_opt(t[j]); j++) {
                if (tok_is(t[j], "cubemap") || tok_is(t[j], "cameracubemap")) fcube = true;
                if (tok_is(t[j], "dsdt")) data = true;
                if (high_quality(t[j])) fhigh = true;
            }
            Prog fp;
            i = parse_prog(t, j, end, fp);   // nothing there: not ok, counted as unparsed
            if (!fcube && !data) add_image(ms, fp, unit1 ? TD_BUMP : TD_DEFAULT, fhigh);
        } else if (tok_ch(k, '{')) {
            i = block_end(t, i);
        } else {
            i++;
        }
    }
    // a stage that doesn't ask for a depth gets its lighting's
    if (hasMap && !cube) add_image(ms, map, lighting >= 0 ? lighting : TD_DEFAULT, high);
}

static void parse_text(MtrScan& ms, const Str& text, int nest);

static void parse_body(MtrScan& ms, const Vec<Tok>& t, int i, int end, int nest) {
    while (i < end) {
        const Tok& k = t[i];
        int depth = tok_is(k, "diffusemap") ? TD_DIFFUSE : tok_is(k, "bumpmap") ? TD_BUMP : tok_is(k, "specularmap") ? TD_SPECULAR : -1;
        if (depth >= 0) {   // a stage of its own: "bumpmap x" is "{ blend bumpmap; map x }"
            Prog p;
            i = parse_prog(t, i + 1, end, p);
            add_image(ms, p, depth, false);
        } else if (tok_is(k, "inlineguide") && i + 2 < end && tok_ch(t[i + 2], '(')) {
            Vec<Str> args;
            int j = call_args(t, i + 2, args);
            Str body;
            if (nest < 8 && expand(ms, t[i + 1], args, body)) parse_text(ms, body, nest + 1);
            i = j;
        } else if (tok_ch(k, '{')) {
            int e = block_end(t, i);
            parse_stage(ms, t, i + 1, e - 1);
            i = e;
        } else {
            i++;
        }
    }
}

static void parse_text(MtrScan& ms, const Str& text, int nest) {
    Vec<Tok> t;
    tokenize(text.c(), text.len(), t);
    parse_body(ms, t, 0, t.n, nest);
}

void MtrScan::add_materials(const char* text, int len) {
    Vec<Tok> t;
    tokenize(text, len, t);
    Vec<Str> args;
    int i = 0;
    while (i < t.n) {
        const Tok& k = t[i];
        if (tok_is(k, "table")) {
            while (i < t.n && !tok_ch(t[i], '{')) i++;
            i = block_end(t, i);
        } else if (tok_is(k, "guide") && i + 3 < t.n && tok_ch(t[i + 3], '(')) {   // guide <material> <template>(args)
            const Tok& tmpl = t[i + 2];
            i = call_args(t, i + 3, args);
            Str body;
            if (expand(*this, tmpl, args, body)) {
                materials++;
                parse_text(*this, body, 1);
            }
        } else if (tok_is(k, "material")) {
            i++;
        } else if (i + 1 < t.n && tok_ch(t[i + 1], '{')) {
            int e = block_end(t, i + 1);
            materials++;
            parse_body(*this, t, i + 2, e - 1, 0);
            i = e;
        } else {
            i++;
        }
    }
}

void MtrScan::finish() {
    for (int i = 0; i < images.n; i++)
        if (images[i].plain && inputs.find(images[i].program.c()) >= 0) images[i].input = true;
}

// ============================================================ names
Str mtr_dds_name(const char* program) {
    Str s = norm_name(Str(program));
    if (s.find_char('(') < 0) return s + ".dds";
    Str out = "progimg/";
    int i = 0;
    for (;;) {   // the leading chain of functions becomes folders
        int j = i;
        while (j < s.n && alnum(s.p[j])) j++;
        if (j == i || j >= s.n || s.p[j] != '(' || !is_func(s.p + i, j - i)) break;
        out.append(s.p + i, j - i);
        out += '/';
        i = j + 1;
        if (i < s.n && s.p[i] == ' ') i++;
    }
    int j = i;
    while (j < s.n && s.p[j] != ',' && s.p[j] != ')') j++;
    out.append(s.p + i, j - i);   // the first image keeps its slashes
    for (; j < s.n; j++) {        // the rest lose them; ',' and ')' go
        char c = s.p[j];
        if (c == '/' || c == '(' || c == ' ') out += '_';
        else if (c != ',' && c != ')') out += c;
    }
    return out + ".dds";
}

Str mtr_subject(const char* program) {
    Str s = norm_name(Str(program));
    int i = 0;
    for (;;) {
        int j = i;
        while (j < s.n && alnum(s.p[j])) j++;
        if (j == i || j >= s.n || s.p[j] != '(') break;
        i = j + 1;
        while (i < s.n && s.p[i] == ' ') i++;
    }
    int j = i;
    while (j < s.n && s.p[j] != ',' && s.p[j] != ')' && s.p[j] != ' ') j++;
    return s.sub(i, j - i);
}
