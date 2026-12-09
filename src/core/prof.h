// prof.h - tiny section profiler used by --bench (off and nearly free otherwise).
#pragma once
#include "rt/rt.h"

extern bool g_profOn;
double prof_now();
void prof_add(const char* name, double seconds);
void prof_reset();
void prof_report(Str& out, int frames);   // one line per section, slowest first

struct ProfScope {
    const char* name;
    double t0;
    explicit ProfScope(const char* n) : name(n), t0(g_profOn ? prof_now() : 0) {}
    ~ProfScope() { if (g_profOn) prof_add(name, prof_now() - t0); }
};

#define PROF_CAT2(a, b) a##b
#define PROF_CAT(a, b) PROF_CAT2(a, b)
#define PROF(name) ProfScope PROF_CAT(prof_scope_, __LINE__)(name)
