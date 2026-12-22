// q4mods.h - asset packs: .pk4 files the launcher keeps in its own data
// folder and hands to Quake 4 at launch with fs_devpath.
//
// Nothing in the install changes, so packs only apply when the game is
// started from the launcher. Layout inside the data folder:
//
//   mods\q4base\NNN_<id>.pk4     packs that are on (mods\ is fs_devpath)
//   mods\q4base\zzz_q4reborn.pk4 the in-game badge (q4badge.h), not a pack
//   mods\disabled\NNN_<id>.pk4   packs that are off
//   mods\incoming\               copies in progress
//   ...pk4.replacing             a pack in the moment its new copy moves in
//   ...pk4.old, .old2, ...       replaced packs that couldn't go to the Recycle Bin
//
// NNN is the load order, shared by both folders so a pack keeps its place
// when it is switched off and on. Quake 4 sorts the pk4 names of a folder and
// a later file wins, so a higher number beats a lower one, and the badge
// beats them all; fs_devpath itself is searched before everything in the
// install. See docs/quake4-notes.md.
#pragma once
#include "rt/rt.h"
#include "game/q4profile.h"

static const int PACK_MAX_ORDER = 999;
#define PACK_BADGE_FILE "zzz_q4reborn.pk4"
#define PACK_REPLACING ".replacing"

struct PackInfo {
    Str path;            // full path of the .pk4
    Str file;            // its file name
    Str id;              // file name without the order prefix and extension; unique in the library
    Str name, version, author, description;   // q4reborn/pack.ini; name falls back to id
    u64 size = 0;
    int order = 0;       // load order, 0..999; higher wins
    bool hasOrder = false;
    bool enabled = false;
    bool addon = false;  // has addon.conf: Quake 4 loads it only for the maps it adds
    bool dds = false;    // has .dds images: the game must use precompressed textures
    bool normals = false;   // has .dds normal maps (_local, heightmap programs): and normal compression 2
    bool readable = false;
    bool badName = false;   // Quake 4 lists pk4 names through the ANSI code page and can't open this one
    int files = 0;
    int textures = 0, sounds = 0, models = 0, materials = 0, guis = 0, maps = 0, gameplay = 0;
    int ddsFiles = 0, tgaFiles = 0, programFiles = 0;   // image-only archive inspection
    bool irregularPath = false;
    Str problem;         // why Quake 4 must not load it; empty when it is fine
};

struct PackLibrary {
    Str root;            // <data>\mods: fs_devpath
    Str onDir, offDir, incomingDir;
    Vec<PackInfo> packs; // highest priority first, on and off together
    int looseItems = 0;  // other files and folders in onDir: Quake 4 loads them ahead of every pack
    Vec<Str> switchedOff;   // packs the last scan switched off because they would break the game
    bool scanned = false;
    bool recycle = true;    // removed and replaced packs go to the Recycle Bin (the self-test deletes them)
};

void pack_library_init(PackLibrary& lib, const char* dataDir);

// Reads both folders. With fix (only when nothing else may be using the
// files): gives packs whose names Quake 4 can't open a plain name, switches
// off packs that would break the game, makes ids unique, numbers packs that
// have no order prefix (as the top ones), removes unfinished copies and puts
// back a pack whose replacement was cut off.
void pack_scan(PackLibrary& lib, bool fix);

// Reads a pack's table of contents and manifest. False when it can't be
// read; out.problem is set whenever Quake 4 must not load it.
bool pack_inspect(const char* path, PackInfo& out);

// The id a pack added from this file gets: ASCII letters, digits, '-', '_'
// and '.' only (Quake 4 lists pk4 names through the ANSI code page).
Str pack_make_id(const char* fileName);

int  pack_find_id(const PackLibrary& lib, const char* id);   // index or -1
int  pack_enabled_count(const PackLibrary& lib);
bool pack_any_dds(const PackLibrary& lib);                   // an enabled pack has .dds images
bool pack_any_normals(const PackLibrary& lib);               // an enabled pack has .dds normal maps

// Library changes. Each returns false with err set (and changes nothing) when
// it can't be done. Callers must not run them while Quake 4 is running.
bool pack_set_enabled(PackLibrary& lib, int idx, bool on, Str& err);
bool pack_move(PackLibrary& lib, int idx, int delta, Str& err);   // delta -1: one place higher priority
bool pack_remove(PackLibrary& lib, int idx, HWND owner, Str& err); // Recycle Bin when the drive has one

// Adding: check the file, copy it to pack_incoming_path() (a worker thread
// may do that), then pack_finish_add() moves it into place.
// *replace: index of the pack with the same id, or -1.
bool pack_check_new(const PackLibrary& lib, const char* src, PackInfo& info, int* replace, Str& err);
bool pack_check_space(const PackLibrary& lib, u64 bytes, Str& err);
Str  pack_incoming_path(const PackLibrary& lib, const char* id);
// A new pack goes on top, switched on. With replace, the pack with the same
// id (if it is still there) is swapped out: the new file takes its place and
// on/off state, and the old one goes to the Recycle Bin once the new one is
// in place. If the new one can't be put in place, the old one stays, and
// tempPath is deleted unless keepOnFail (a pack the launcher made itself).
bool pack_finish_add(PackLibrary& lib, const char* tempPath, const PackInfo& info, bool replace, HWND owner, Str& err,
                     bool keepOnFail = false);

// What Quake 4 needs to load the packs that are on; nothing when none is and
// there is no badge. args gets " +set fs_devpath ..." (and the texture cvars
// when a pack has .dds images); forced gets the cvars the packs override.
// False (and nothing added) when the packs can't be loaded safely; err says
// why. game: the mod folder being started, if any. Quake 4 then also searches
// <fs_devpath>\<game>, so packs stay out when the library has a folder of
// that name (switched-off packs, unfinished copies). badge: the badge pack is
// in place, so the folder is needed even when no pack is on.
bool pack_launch_args(const PackLibrary& lib, Str& args, Vec<Fix>& forced, Str& err, const char* game = 0, bool badge = false);

// The packs folder as Quake 4 can open it (ANSI program), and whether it can.
Str  pack_root_for_game(const PackLibrary& lib, bool* ok);

Str pack_size_text(u64 bytes);          // "340 MB", "1.4 GB"
Str pack_contents_text(const PackInfo& p);   // "1,204 textures · 312 materials"

// ---------------------------------------------------------------- mod folders
// Full mods: folders next to q4base in the install, started with
// "+set fs_game <folder>". Quake 4 then searches every folder of the mod (its
// save folder, <fs_devpath>\<mod>, the install's) ahead of all of q4base's,
// asset packs included, and keeps the mod's own Quake4Config.cfg and
// config.spec in the mod's save folder (docs/quake4-notes.md, "Mods (fs_game)").
struct ModFolder {
    Str folder;          // the folder name: the fs_game value
    Str title;           // first line of description.txt, else the folder name
    Str description;     // description.txt as text, "" when there is none
    int paks = 0;
    Str problem;         // why the launcher can't start it; empty when it can
};

// Reads one folder next to q4base. False when it isn't a mod (no .pk4 files
// and no description.txt, or q4base / q4mp, the game's own) or is gone.
bool mod_folder_read(const Q4Install& in, const char* folder, ModFolder& out);
// Every mod folder in the install, by title.
void mod_folders_scan(const Q4Install& in, Vec<ModFolder>& out);
// " +set fs_game <folder>", quoted unless the name is only letters, digits and "_".
Str mod_launch_args(const char* folder);
