// q4cfg.h - reader/writer for Quake 4 console scripts (Quake4Config.cfg).
//
// The game writes its config as "unbindall", one 'bind "KEY" "command"' line
// per bound key and one 'seta name "value"' line per archived cvar, with CRLF
// line endings. Hand-edited files can also contain comments, other commands
// and several commands per line separated by ';'. Everything the launcher does
// not understand is kept verbatim, so a round trip never loses anything.
#pragma once
#include "rt/rt.h"

struct CfgEntry {
    enum { RAW, CVAR, BIND, UNBIND, UNBINDALL };
    int kind = RAW;
    Str cmd;      // CVAR: "seta" / "set" / "sets" / "setu" / "sett"
    Str name;     // CVAR: cvar name; BIND/UNBIND: key name
    Str value;    // CVAR: value; BIND: bound command
    Str raw;      // RAW: the original text (comment, unknown command, blank line)
};

struct KeyBind { Str key, cmd; };

struct Q4Cfg {
    Vec<CfgEntry> e;

    void parse(const char* text);
    bool load(const char* path);
    Str  text() const;                           // CRLF, like the game
    bool save(const char* path) const;

    int  find_cvar(const char* name) const;      // last definition wins
    const char* cvar(const char* name) const;    // 0 when not present
    void set_cvar(const char* name, const char* value, const char* cmd = "seta");
    void remove_cvar(const char* name);

    int  find_bind(const char* key) const;
    const char* bind(const char* key) const;     // 0 when unbound
    void set_bind(const char* key, const char* cmd);   // empty cmd removes the bind
    void clear_binds();                          // removes every bind line
    void binds(Vec<KeyBind>& out) const;         // resolved table (unbindall/unbind applied)
    void set_binds(const Vec<KeyBind>& table);   // replace the whole bind table
    bool has_unbindall() const;
};

// Tokenize one console command ("bind \"a\" \"_attack\"" -> bind, a, _attack).
// Quake 4 strings have no escape characters, so a quote always ends a string.
void q4_tokenize(const char* cmd, Vec<Str>& out);
// Quote a value for writing: the game always writes "value".
Str q4_quote(const char* v);
// Whether two bind names mean the same key. Case matters for a single character
// ("F" is not the F key), and a character can also be written as a number (0xd6).
bool q4_key_eq(const char* a, const char* b);
// Normalise a cvar value for comparison ("1.000" == "1", "0.50" == "0.5").
bool q4_value_eq(const char* a, const char* b);
