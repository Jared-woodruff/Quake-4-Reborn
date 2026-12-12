#pragma once
#include "app/tools.h"
#include "game/library.h"

void hub_open(int tab = 0);
void draw_hub(const RectF& r);
void hub_home(const RectF& r);
void hub_tick();
void hub_shutdown();
void hub_finished(double elapsed);
void hub_started(bool oq, const Str& mod);
void hub_installed();
bool hub_offer(const Str& zip);
bool hub_busy();
Str hub_mod();
Str hub_args(const char* save);

namespace hub {
using namespace library;
enum Tab { WIZARD, MODS, PACKS, PROFILES, SAVES, SHOTS, BENCH, LEVELS, ENGINES, HELP, COUNT };
enum Job { NONE, RELEASES, DOWNLOAD, INSTALL, CHECK, OVERLAPS };
struct Work {
    Job job = NONE;
    HANDLE thread = 0;
    volatile LONG progress = 0, cancel = 0;
    Str error, root, target, newTag, mod;
    Release release;
    Vec<Release> feed;
    Q4Install game;
    Bundle bundle;
    Conflict overlap;
    PackLibrary packs;
};
struct Group {
    int preset = -1;
    Str title;
    Vec<Str> ids;
};
struct State {
    int tab = 0, edition = -1, selected = 0, compare = 0, release = 0, map = 0, lighting = 0, source = 0;
    bool autoChecked = false, confirm = false, volumes = false, pending = false, building = false, playing = false;
    float split = 50, scroll = 0;
    Str status, name, search, mod, key, lastScope, newTag, task, activeMap;
    u32 color = 0;
    Vec<ModFolder> mods;
    Vec<Archived> archive;
    int archived = 0;
    bool wizardDownload = false, buildVolumes = false;
    Str wizardDir, cover, version, loadedMod;
    u64 available = 0;
    Vec<Group> groups;
    Vec<Entry> saves, shots, backups;
    Vec<Str> profiles;
    Vec<Release> feed;
    Bundle offer;
    OqInstall engine;
    OqTest test;
    OqSettings compareDraft;
    Sample samples[2], pendingSample;
    Str pendingCapture;
    Str captures[2], images[2];
    Image textures[2];
    int pass = 0;
    double nextScan = 0;
    Vec<u8> wave;
};
extern State h;
extern Work work;
extern const char* const maps[];
extern const char* const levels[];
extern const int levelCount;
Str data();
Str location(const char* sub);
Str scopeKey();
Str folderKey();
Str saveDir(bool backup, const Str& id = Str());
Str playtime();
Str progress();
int mission(const Str& id);
void notify(const Str& message, bool error = false);
bool ready();
void scanSaves();
void refresh();
void choose(int tab);
void setMod(const Str& mod);
int recommended();
bool supported();
bool complete(const Group& group, int scale = 0);
void wizard();
void groupSwitch(const Group& group, bool enable);
void start(Job job);
void benchmark();
void restoreBenchmark();
void selectMap();
void audio();
void profileSave(bool exportCopy);
void profileLoad();
void profileImport();
void profileWrite(Ini& ini, const Str& name, const Str& mod);
bool profileRead(const Ini& ini, SavedPreset& p, Str& mod, OqSettings& engine, Vec<Str>& order, Str& err);
} // namespace hub
