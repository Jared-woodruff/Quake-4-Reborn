// prof.cpp - see prof.h
#include "core/prof.h"
#include "core/sys.h"

bool g_profOn = false;

struct ProfEntry { const char* name; double total; int calls; };
static ProfEntry g_entries[64];
static int g_count;

double prof_now() { return sys_time(); }

void prof_add(const char* name, double seconds) {
    for (int i = 0; i < g_count; i++)
        if (g_entries[i].name == name || str_eq(g_entries[i].name, name)) {
            g_entries[i].total += seconds;
            g_entries[i].calls++;
            return;
        }
    if (g_count < COUNTOF(g_entries)) g_entries[g_count++] = { name, seconds, 1 };
}

void prof_reset() { g_count = 0; }

void prof_report(Str& out, int frames) {
    if (frames < 1) frames = 1;
    int order[64];
    for (int i = 0; i < g_count; i++) order[i] = i;
    for (int i = 0; i < g_count; i++)   // selection sort, slowest first
        for (int j = i + 1; j < g_count; j++)
            if (g_entries[order[j]].total > g_entries[order[i]].total) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    for (int i = 0; i < g_count; i++) {
        const ProfEntry& e = g_entries[order[i]];
        out += Str::fmt("  %-22s %7.2f ms/frame  (%d calls)\n", e.name, e.total * 1000.0 / frames, e.calls);
    }
}
