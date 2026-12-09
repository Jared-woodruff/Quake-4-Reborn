// ini.h - tiny ordered INI store used for launcher settings.
#pragma once
#include "rt/rt.h"

struct Ini {
    struct Kv { Str sec, key, val; };
    Vec<Kv> items;

    bool load(const char* path);
    void parse(const char* text);       // replaces the contents
    bool save(const char* path) const;
    bool has(const char* sec, const char* key) const;
    const char* get(const char* sec, const char* key, const char* def = "") const;
    int   get_int(const char* sec, const char* key, int def = 0) const;
    float get_float(const char* sec, const char* key, float def = 0) const;
    bool  get_bool(const char* sec, const char* key, bool def = false) const;
    void set(const char* sec, const char* key, const char* val);
    void set_int(const char* sec, const char* key, int v);
    void set_float(const char* sec, const char* key, float v);
    void set_bool(const char* sec, const char* key, bool v) { set(sec, key, v ? "1" : "0"); }
    void remove(const char* sec, const char* key);
    void remove_section(const char* sec);
    void keys(const char* sec, Vec<Str>& out) const;
};
