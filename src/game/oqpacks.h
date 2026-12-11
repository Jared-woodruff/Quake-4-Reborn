// Per-engine selection. The values are library IDs, never file paths.
// A suspended selection keeps its order but does not change the launch.
#pragma once
#include "game/q4mods.h"
#include "core/ini.h"

struct OqPacks {
    Vec<Str> ids;                 // first wins
    bool enabled = false;
    bool active() const { return enabled && ids.n > 0; }
    int index(const char* id) const;
    void read(const Ini& ini);
    void write(Ini& ini) const;
};

const char* oq_pack_problem(const PackInfo& p);
Str oq_cache(const char* dataDir);
Str oq_check_selection(const OqPacks& selection, const PackLibrary& lib);
struct OqOverlap {
    struct Row { int overridden = 0, winner = -1; Str path; };
    Vec<Row> rows;
    int shared = 0;
    bool partial = false;
};
void oq_pack_conflicts(const OqPacks& selection, const PackLibrary& lib, OqOverlap& out);

// Check again on Play. Only the private cache sees these temporary PK4 names.
bool oq_mount(const OqPacks& selection, const char* dataDir, bool& dds, Str& err,
              const char* libraryDir = 0, Vec<Str>* paths = 0);
bool oq_unmount(const char* dataDir);
