// q4remaster.h - remastering Quake 4's textures inside the launcher.
//
// The game's own images are enlarged with local Lanczos filtering or
// Real-ESRGAN (an optional GPU tool the launcher can download) and
// rebuilt into the textures the game loads, the way the game builds them:
// image programs (addnormals, heightmap, makealpha, downsize), mip maps and
// block compression. That covers the game's .dds files and the images its
// materials load that it builds from .tga files at load time: a .dds for
// those, or a .tga for the high quality ones, which the game builds from the
// .tga unless image_ignoreHighQuality is 1. The result is a pack for the
// launcher's library.
//
// This is the C++ port of tools/remaster (remaster.py, q4assets.py). The
// install is only read. Work happens in <data>\remaster; a run that is
// stopped or interrupted carries on from where it was the next time.
#pragma once
#include "rt/rt.h"
#include "game/q4finish.h"
#include "core/ini.h"

// What the Mods page offers.
enum { RM_WEAPONS, RM_CHARACTERS, RM_LEVELS, RM_MENUS, RM_EFFECTS, RM_REFLECTIONS, RM_EVERYTHING, RM_PRESET_COUNT };
struct RmPreset {
    const char* key;        // launcher.ini and remaster.ini
    const char* label;      // on the Mods page
    const char* packId;     // the pack's file name
    const char* packName;   // its name in the pack list
    const char* what;       // one line about it
    const char* include;    // texture paths, globs separated by ';'
};
const RmPreset& rm_preset(int i);
int rm_preset_find(const char* key);   // -1 when unknown
// The largest side a detail makes: 2048 px at 2x, 4096 at 4x, so a 1024 px
// image still gets the whole enlargement. With NVIDIA's driver, textures live
// in the graphics card's memory, not the 32-bit game's (quake4-notes.md,
// "Memory"); other drivers weren't measured, so the Mods page says to use 2x
// if the game runs out of memory.
int rm_max_size(int scale);

struct RemasterOptions {
    Str gameDir;            // the install (contains q4base); only read
    Str lang;               // the game's language: which zpak_ files load
    Str workDir;            // <data>\remaster
    Str esrganExe;          // realesrgan-ncnn-vulkan.exe; empty: local Lanczos filtering
    int style = RM_CLASSIC;
    Vec<Str> excluded;   // exact archive targets, never interpreted as globs or disk paths
    int preset = RM_WEAPONS;
    Str include;            // replaces the preset's paths when set (tests)
    int scale = 2;          // 2 or 4
    int maxSize = 2048;     // largest side of a remastered texture: rm_max_size(scale) from the Mods page
    int workers = 0;        // 0: one per processor core but one, at most 8
    u64 packLimit = 1900ull << 20;   // the launcher refuses packs of 2 GB and more
    int batchMp = 16;       // megapixels per Real-ESRGAN run
};

enum { RM_STARTING, RM_SCANNING, RM_WORKING, RM_PACKING, RM_DONE, RM_FAILED, RM_STOPPED };

struct RemasterStatus {
    int phase = RM_STARTING;
    int scanned = 0, scanTotal = 0;
    int textures = 0, texturesDone = 0, texturesKept = 0, texturesFailed = 0;
    float aiMp = 0, aiMpDone = 0;   // megapixels for Real-ESRGAN this run
    u64 bytesOut = 0;               // remastered textures written so far
    u64 bytesEstimate = 0;          // all of them, estimated
    float seconds = 0, eta = -1;
    Str error;                      // RM_FAILED
    Vec<Str> packs;                 // RM_DONE: the finished pack files, in order
};

struct Remaster;
Remaster* remaster_start(const RemasterOptions& o);   // runs on its own threads
void remaster_status(Remaster* r, RemasterStatus& out);
void remaster_stop(Remaster* r);       // stops soon; what is done is kept for next time
bool remaster_finished(Remaster* r);   // its threads have ended
void remaster_free(Remaster* r);       // waits for the threads, then frees

// A run that didn't finish, from remaster.ini in the work folder.
struct RemasterSaved {
    int preset = -1;
    int scale = 2, maxSize = 2048;
    int textures = 0, texturesDone = 0;
    int style = RM_CLASSIC;
    bool ai = true;
    Vec<Str> excluded;
    Str game, lang;                 // the install and the game language it was started with
    bool packed = false;            // the run finished: its packs are (or were) in <work>\pack
    Vec<Str> packs;                 // those still there, to go into the library
    Vec<Str> packIds;               // the ids of all of them, added or not
};
bool remaster_saved(const char* workDir, RemasterSaved& out);
struct PackInfo;
// Only the launcher's own single or numbered packs may be retired or replaced automatically.
bool rm_generated_pack(const PackInfo& p, int preset);
void remaster_discard(const char* workDir);           // deletes the work folder

void rm_read_exclusions(const Ini& ini, Vec<Str>& names);
void rm_write_exclusions(Ini& ini, const Vec<Str>& names);

// The browser keeps the read-only scan open. Each preview runs on a worker
// using the actual pack encoder. Poll before requesting a different texture.
struct RmEntry {
    Str path;
    int kind = 0, w = 0, h = 0;
    u64 bytes = 0;
};
struct RmComparison {
    Image original, result;
    u64 memory = 0;   // selected texture and mip levels, without the DDS header
    int index = -1, style = 0;
};
struct RmBrowser;
RmBrowser* rm_browse(const RemasterOptions& options);
bool rm_preview(RmBrowser* b, int index, int style);
bool rm_poll(RmBrowser* b, Vec<RmEntry>& list, RmComparison& sample, Str& error);
void rm_cancel(RmBrowser* b);
void rm_close(RmBrowser* b);

// ---------------------------------------------------------------- Real-ESRGAN
// realesrgan-ncnn-vulkan 0.2.5.0 (BSD-3-Clause), from the project's own release.
extern const char* const ESRGAN_URL;
extern const char* const ESRGAN_PAGE;
extern const u32 ESRGAN_ZIP_SIZE;
extern const char* const ESRGAN_ZIP_SHA256;
const char* esrgan_unsupported();    // why this PC can't run it, or null
// A folder with the program, its OpenMP library and the x4plus model.
bool esrgan_check_dir(const char* dir, Str& exe, Str& err);
// Takes the files it needs out of the release zip into dir.
bool esrgan_install_zip(const char* zipPath, const char* dir, Str& err);

// ---------------------------------------------------------------- self-test
struct RemasterPlanInfo {
    int textures = 0, sources = 0, aiSources = 0, fallback = 0, cubes = 0;
    int built = 0, tgas = 0;        // textures the game builds at load; of those, .tga files
    int guis = 0;                   // of those, images only the GUIs name (menus, loading screens)
    int ops[5] = {};                // by recipe: image, downsize, makealpha, heightmap, addnormals
    float aiMp = 0;
    u64 bytesGame = 0, bytesOut = 0;
};
// dump (may be null) gets a line for every texture and source image.
bool remaster_plan(const RemasterOptions& o, RemasterPlanInfo& out, Str& err, Str* dump = 0);
// Rebuilds a sample of textures at the game's own size from the game's own
// images and compares them with the files the game ships. Returns how many
// differ (1 when none could be compared); report gets a line for each.
int remaster_verify(const RemasterOptions& o, int sample, Str& report);
