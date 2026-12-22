#include "game/q4cfg.h"
#include "core/fs.h"

// ------------------------------------------------------------ tokenizer
void q4_tokenize(const char* s, Vec<Str>& out) {
    out.clear();
    while (*s) {
        while (*s && (unsigned char)*s <= ' ') s++;
        if (!*s) break;
        char quote = *s == '"' ? *s : 0;
        if (*s == '\'') {                  // the game takes 'single quotes' too, when they are closed
            const char* q = s + 1;
            while (*q && *q != '\'') q++;
            quote = *q;
        }
        if (quote) {
            const char* b = ++s;
            while (*s && *s != quote) s++;
            out.push(Str(b, (int)(s - b)));
            if (*s) s++;
        } else {
            const char* b = s;
            while (*s && (unsigned char)*s > ' ' && *s != '"') s++;
            out.push(Str(b, (int)(s - b)));
        }
    }
}

Str q4_quote(const char* v) {
    Str r("\"");
    for (const char* p = v; *p; p++)
        if (*p != '"') r.append_char((u8)*p < ' ' ? ' ' : *p);   // a quote can't be written, and a CR or LF would end the command
    r += "\"";
    return r;
}

// A number and nothing else: parse_float also takes text that starts with one ("7even").
static bool whole_number(const char* t, float& v) {
    bool ok = false;
    v = parse_float(t, 0, &ok);
    for (; ok && *t; t++) ok = is_digit(*t) || *t == '.' || *t == '-' || *t == '+' || *t == 'e' || *t == 'E';
    return ok;
}

static bool same_number(float x, float y) { return f_abs(x - y) <= 1e-4f * rt_max(1.0f, f_abs(x)); }

bool q4_value_eq(const char* a, const char* b) {
    if (str_eq(a, b)) return true;
    float x, y;
    if (whole_number(a, x) && whole_number(b, y)) return same_number(x, y);   // most values, asked for every row and frame
    // number by number: "1 1 1 1" is "1.0 1.0 1.0 1.0" but not "1 0 0 1"
    Vec<Str> ta, tb;
    q4_tokenize(a, ta); q4_tokenize(b, tb);
    if (!ta.n || ta.n != tb.n) return str_ieq(a, b);
    for (int i = 0; i < ta.n; i++) {
        if (!whole_number(ta[i].c(), x) || !whole_number(tb[i].c(), y)) return str_ieq(a, b);
        if (!same_number(x, y)) return false;
    }
    return true;
}

static int hex_digit(char c) {   // the game knows lower case only
    return c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0);
}

static int key_char(const char* k) {   // -1: a name such as SPACE
    if (k[0] && !k[1]) return (u8)k[0];
    return k[0] == '0' && k[1] == 'x' && str_len(k) == 4 ? hex_digit(k[2]) * 16 + hex_digit(k[3]) : -1;
}

bool q4_key_eq(const char* a, const char* b) {
    int x = key_char(a), y = key_char(b);
    return x >= 0 || y >= 0 ? x == y : str_ieq(a, b);
}

static Str join_from(const Vec<Str>& t, int from) {
    Str r;
    for (int i = from; i < t.n; i++) { if (i > from) r += " "; r += t[i]; }
    return r;
}

static bool is_set_cmd(const char* c) {
    return str_ieq(c, "seta") || str_ieq(c, "set") || str_ieq(c, "sets") ||
           str_ieq(c, "setu") || str_ieq(c, "sett");
}

// "//" starts a comment only where a word ends. In http://host the game reads on (after a number it does end).
static bool word_ends(const char* p, int i) {
    int b = i;
    while (b > 0 && (u8)p[b - 1] > ' ' && p[b - 1] != '"' && p[b - 1] != ';') b--;
    for (; b < i; b++) if (!is_digit(p[b]) && p[b] != '.' && p[b] != '-') return false;
    return true;
}

// Split one line into commands at ';' outside quotes; strip a // comment.
static void split_line(const Str& line, Vec<Str>& cmds, Str& comment) {
    cmds.clear(); comment.clear();
    bool q = false;
    int start = 0;
    const char* p = line.c();
    for (int i = 0; i < line.n; i++) {
        char ch = p[i];
        if (ch == '"') q = !q;
        else if (!q && ch == '/' && i + 1 < line.n && p[i + 1] == '/' && word_ends(p, i)) {
            comment = line.sub(i);
            Str c = line.sub(start, i - start).trim();
            if (!c.empty()) cmds.push(mv(c));
            return;
        } else if (!q && ch == ';') {
            Str c = line.sub(start, i - start).trim();
            if (!c.empty()) cmds.push(mv(c));
            start = i + 1;
        }
    }
    Str c = line.sub(start).trim();
    if (!c.empty()) cmds.push(mv(c));
}

void Q4Cfg::parse(const char* text) {
    e.clear();
    Vec<Str> cmds, tok;
    Str comment;
    const char* s = text;
    while (*s) {
        const char* b = s;
        while (*s && *s != '\n') s++;
        int len = (int)(s - b);
        if (len > 0 && b[len - 1] == '\r') len--;
        if (*s == '\n') s++;
        Str line(b, len);

        split_line(line, cmds, comment);
        if (cmds.empty()) {
            CfgEntry& r = e.push();
            r.kind = CfgEntry::RAW;
            r.raw = line;
            continue;
        }
        for (int c = 0; c < cmds.n; c++) {
            q4_tokenize(cmds[c].c(), tok);
            CfgEntry en;
            if (tok.n >= 2 && is_set_cmd(tok[0].c())) {
                en.kind = CfgEntry::CVAR;
                en.cmd = tok[0].lower();
                en.name = tok[1];
                en.value = join_from(tok, 2);
            } else if (tok.n >= 3 && str_ieq(tok[0].c(), "bind")) {
                en.kind = CfgEntry::BIND;
                en.name = tok[1];
                en.value = join_from(tok, 2);
            } else if (tok.n == 2 && str_ieq(tok[0].c(), "unbind")) {
                en.kind = CfgEntry::UNBIND;
                en.name = tok[1];
            } else if (tok.n == 1 && str_ieq(tok[0].c(), "unbindall")) {
                en.kind = CfgEntry::UNBINDALL;
            } else {
                en.kind = CfgEntry::RAW;
                en.raw = cmds[c];
            }
            e.push(mv(en));
        }
        if (!comment.empty()) {
            CfgEntry& r = e.push();
            r.kind = CfgEntry::RAW;
            r.raw = comment;
        }
    }
}

bool Q4Cfg::load(const char* path) {
    Str t;
    e.clear();
    if (!fs_read_text(path, t)) return false;
    parse(t.c());
    return true;
}

Str Q4Cfg::text() const {
    Str out;
    out.reserve(e.n * 40 + 16);
    for (int i = 0; i < e.n; i++) {
        const CfgEntry& x = e[i];
        switch (x.kind) {
        case CfgEntry::CVAR:
            out += x.cmd.empty() ? "seta" : x.cmd.c(); out += " "; out += x.name; out += " ";
            out += q4_quote(x.value.c());
            break;
        case CfgEntry::BIND:
            out += "bind "; out += q4_quote(x.name.c()); out += " "; out += q4_quote(x.value.c());
            break;
        case CfgEntry::UNBIND:
            out += "unbind "; out += q4_quote(x.name.c());
            break;
        case CfgEntry::UNBINDALL:
            out += "unbindall";
            break;
        default:
            out += x.raw;
            break;
        }
        out += "\r\n";
    }
    // drop trailing blank lines but keep one final newline
    while (out.n >= 4 && out.p[out.n - 1] == '\n' && out.p[out.n - 3] == '\n') out.truncate(out.n - 2);
    return out;
}

bool Q4Cfg::save(const char* path) const { return fs_write_text(path, text()); }

int Q4Cfg::find_cvar(const char* name) const {
    for (int i = e.n - 1; i >= 0; i--)
        if (e[i].kind == CfgEntry::CVAR && e[i].name.ieq(name)) return i;
    return -1;
}

const char* Q4Cfg::cvar(const char* name) const {
    int i = find_cvar(name);
    return i >= 0 ? e[i].value.c() : 0;
}

void Q4Cfg::set_cvar(const char* name, const char* value, const char* cmd) {
    int i = find_cvar(name);
    if (i >= 0) {
        e[i].value = value;
        if (e[i].cmd.ieq("set")) e[i].cmd = cmd;   // promote to archived
        return;
    }
    CfgEntry en;
    en.kind = CfgEntry::CVAR;
    en.cmd = cmd;
    en.name = name;
    en.value = value;
    // keep blank lines and comments at the very end of the file at the end
    int at = e.n;
    while (at > 0 && e[at - 1].kind == CfgEntry::RAW && e[at - 1].raw.trim().empty()) at--;
    e.insert(at, en);
}

void Q4Cfg::remove_cvar(const char* name) {
    for (int i = e.n - 1; i >= 0; i--)
        if (e[i].kind == CfgEntry::CVAR && e[i].name.ieq(name)) e.remove(i);
}

int Q4Cfg::find_bind(const char* key) const {
    for (int i = e.n - 1; i >= 0; i--)
        if ((e[i].kind == CfgEntry::BIND || e[i].kind == CfgEntry::UNBIND) && q4_key_eq(e[i].name.c(), key))
            return e[i].kind == CfgEntry::BIND ? i : -1;
    return -1;
}

const char* Q4Cfg::bind(const char* key) const {
    int i = find_bind(key);
    return i >= 0 ? e[i].value.c() : 0;
}

bool Q4Cfg::has_unbindall() const {
    for (int i = 0; i < e.n; i++) if (e[i].kind == CfgEntry::UNBINDALL) return true;
    return false;
}

void Q4Cfg::binds(Vec<KeyBind>& out) const {
    out.clear();
    for (int i = 0; i < e.n; i++) {
        const CfgEntry& x = e[i];
        if (x.kind == CfgEntry::UNBINDALL) { out.clear(); continue; }
        if (x.kind != CfgEntry::BIND && x.kind != CfgEntry::UNBIND) continue;
        int f = -1;
        for (int j = 0; j < out.n; j++) if (q4_key_eq(out[j].key.c(), x.name.c())) { f = j; break; }
        if (x.kind == CfgEntry::UNBIND) { if (f >= 0) out.remove(f); continue; }
        if (f >= 0) out[f].cmd = x.value;
        else { KeyBind& kb = out.push(); kb.key = x.name; kb.cmd = x.value; }
    }
}

void Q4Cfg::clear_binds() {
    for (int i = e.n - 1; i >= 0; i--)
        if (e[i].kind == CfgEntry::BIND || e[i].kind == CfgEntry::UNBIND || e[i].kind == CfgEntry::UNBINDALL)
            e.remove(i);
}

void Q4Cfg::set_bind(const char* key, const char* cmd) {
    for (int i = e.n - 1; i >= 0; i--)
        if ((e[i].kind == CfgEntry::BIND || e[i].kind == CfgEntry::UNBIND) && q4_key_eq(e[i].name.c(), key)) e.remove(i);
    if (!cmd || !*cmd) return;
    // insert after the last bind (or after unbindall, or at the top)
    int at = 0;
    for (int i = 0; i < e.n; i++)
        if (e[i].kind == CfgEntry::BIND || e[i].kind == CfgEntry::UNBINDALL) at = i + 1;
    CfgEntry en;
    en.kind = CfgEntry::BIND;
    en.name = key;
    en.value = cmd;
    e.insert(at, en);
}

void Q4Cfg::set_binds(const Vec<KeyBind>& table) {
    // position of the bind block: where the first bind-related line was
    int at = -1;
    for (int i = 0; i < e.n; i++)
        if (e[i].kind == CfgEntry::BIND || e[i].kind == CfgEntry::UNBIND || e[i].kind == CfgEntry::UNBINDALL) { at = i; break; }
    clear_binds();
    if (at < 0 || at > e.n) at = 0;
    Vec<CfgEntry> block;
    CfgEntry ua; ua.kind = CfgEntry::UNBINDALL;
    block.push(ua);
    for (int i = 0; i < table.n; i++) {
        if (table[i].cmd.empty()) continue;
        CfgEntry b; b.kind = CfgEntry::BIND; b.name = table[i].key; b.value = table[i].cmd;
        block.push(mv(b));
    }
    for (int i = 0; i < block.n; i++) e.insert(at + i, block[i]);
}
