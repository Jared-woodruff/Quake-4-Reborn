// Reversible installs, saves and captures. No shell execution of mod content.
#pragma once
#include "game/openq4.h"
#include "core/image.h"
namespace library {
bool component(const Str& s);
bool slot(const Str& s);
bool modId(const Str& s);
bool plain(const Str& path);
Str join(const Str& a, const Str& b);
bool validPath(const Str& name);
bool picture(const Str& path, Image& im);
struct Bundle {
    Str source, folder, prefix, title, version, reason;
    bool full = false, update = false;
    int packs = 0;
    u64 size = 0;
};
Bundle inspect(const Q4Install& game, const Str& zip);
bool install(const Q4Install& game, const Bundle& plan, Str& err);
struct Archived {
    Str folder, path;
    u64 time = 0;
};
void archives(const Q4Install& game, Vec<Archived>& out);
bool restore(const Q4Install& game, const Archived& row, Str& err);
bool retire(const Q4Install& game, const Str& folder, Str& where);
bool clientZip(const Str& zip, const Str& target, Str& err, volatile LONG* stop);
struct Conflict {
    int count = 0;
    bool partial = false;
    Str path, winner;
};
Conflict conflicts(const Q4Install& game, const Str& mod, const PackLibrary& lib);
struct Entry {
    Str folder, id, image, path, name;
    u64 time = 0;
};
void scan(const Q4Install& game, const Str& data, bool oq, const Str& mod, bool shots, Vec<Entry>& out);
bool copySave(const Entry& src, const Str& folder, const Str& id, Str& error, bool named = false);
Str scope(const Q4Install& game, bool oq, const Str& mod);
struct Release {
    Str tag, hash, url;
};
bool newer(const Str& tag, const Str& current);
void releases(const Str& json, Vec<Release>& items);
struct Sample {
    int frames = 0, fps = 0, average10 = 0, slow10 = 0;
};
Sample timings(const Str& log);
} // namespace library
