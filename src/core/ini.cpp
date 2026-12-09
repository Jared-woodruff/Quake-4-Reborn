#include "core/ini.h"
#include "core/fs.h"

bool Ini::load(const char* path) {
    Str text;
    if (!fs_read_text(path, text)) { items.clear(); return false; }
    parse(text.c());
    return true;
}

void Ini::parse(const char* src) {
    items.clear();
    if ((u8)src[0] == 0xEF && (u8)src[1] == 0xBB && (u8)src[2] == 0xBF) src += 3;   // UTF-8 BOM (Notepad)
    Str text(src);
    Str sec;
    int i = 0;
    while (i < text.len()) {
        int e = text.find_char('\n', i);
        if (e < 0) e = text.len();
        Str line = text.sub(i, e - i).trim();
        i = e + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            int close = line.find_char(']');
            sec = line.sub(1, close < 0 ? -1 : close - 1).trim();
            continue;
        }
        int eq = line.find_char('=');
        if (eq < 0) continue;
        Kv& kv = items.push();
        kv.sec = sec;
        kv.key = line.sub(0, eq).trim();
        kv.val = line.sub(eq + 1).trim();
    }
}

bool Ini::save(const char* path) const {
    Str out;
    out += "; Quake 4 Reborn launcher settings\r\n";
    Vec<Str> written;
    for (int i = 0; i < items.n; i++) {
        bool seen = false;
        for (int k = 0; k < written.n; k++) if (written[k].ieq(items[i].sec.c())) { seen = true; break; }
        if (seen) continue;
        written.push(items[i].sec);
        out += "\r\n[";
        out += items[i].sec;
        out += "]\r\n";
        for (int j = i; j < items.n; j++) {
            if (!items[j].sec.ieq(items[i].sec.c())) continue;
            out += items[j].key;
            out += "=";
            out += items[j].val;
            out += "\r\n";
        }
    }
    return fs_write_text(path, out);
}

bool Ini::has(const char* sec, const char* key) const {
    for (int i = 0; i < items.n; i++)
        if (items[i].sec.ieq(sec) && items[i].key.ieq(key)) return true;
    return false;
}

const char* Ini::get(const char* sec, const char* key, const char* def) const {
    for (int i = 0; i < items.n; i++)
        if (items[i].sec.ieq(sec) && items[i].key.ieq(key)) return items[i].val.c();
    return def;
}

int Ini::get_int(const char* sec, const char* key, int def) const {
    bool ok;
    int v = parse_int(get(sec, key, ""), def, &ok);
    return ok ? v : def;
}

float Ini::get_float(const char* sec, const char* key, float def) const {
    bool ok;
    float v = parse_float(get(sec, key, ""), def, &ok);
    return ok ? v : def;
}

bool Ini::get_bool(const char* sec, const char* key, bool def) const {
    const char* v = get(sec, key, 0);
    if (!v || !*v) return def;
    return str_ieq(v, "1") || str_ieq(v, "true") || str_ieq(v, "yes") || str_ieq(v, "on");
}

void Ini::set(const char* sec, const char* key, const char* val) {
    for (int i = 0; i < items.n; i++)
        if (items[i].sec.ieq(sec) && items[i].key.ieq(key)) { items[i].val = val; return; }
    // Insert after the last key of the same section to keep sections grouped.
    int at = -1;
    for (int i = 0; i < items.n; i++) if (items[i].sec.ieq(sec)) at = i + 1;
    Kv kv;
    kv.sec = sec;
    kv.key = key;
    kv.val = val;
    if (at < 0) items.push(mv(kv));
    else items.insert(at, kv);
}

void Ini::set_int(const char* sec, const char* key, int v) { set(sec, key, str_from_int(v).c()); }
void Ini::set_float(const char* sec, const char* key, float v) { set(sec, key, str_from_float(v).c()); }

void Ini::remove(const char* sec, const char* key) {
    for (int i = 0; i < items.n; i++)
        if (items[i].sec.ieq(sec) && items[i].key.ieq(key)) { items.remove(i); return; }
}

void Ini::remove_section(const char* sec) {
    for (int i = items.n - 1; i >= 0; i--)
        if (items[i].sec.ieq(sec)) items.remove(i);
}

void Ini::keys(const char* sec, Vec<Str>& out) const {
    out.clear();
    for (int i = 0; i < items.n; i++)
        if (items[i].sec.ieq(sec)) out.push(items[i].key);
}
