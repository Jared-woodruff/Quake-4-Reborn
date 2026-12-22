// app.h - Quake 4 Reborn application state and the functions that draw it.
#pragma once
#include "rt/rt.h"
#include "core/ini.h"
#include "core/sys.h"
#include "core/image.h"
#include "gfx/canvas.h"
#include "gfx/font.h"
#include "ui/ui.h"
#include "game/q4data.h"
#include "game/q4cfg.h"
#include "game/q4install.h"
#include "game/q4profile.h"
#include "game/q4launch.h"
#include "game/openq4.h"
#include "game/q4mods.h"
#include "game/q4remaster.h"

static const int BASE_W = 1240, BASE_H = 760;     // the window at first start, in 96-DPI units
static const int MIN_W = 1040, MIN_H = 640;
static const float TITLE_H = 44, FOOTER_H = 68;
enum Page { P_HOME, P_HUB, P_OPTIMIZE, P_DISPLAY, P_GRAPHICS, P_AUDIO, P_CONTROLS, P_GAMEPLAY, P_MODS, P_SETTINGS, P_COUNT };
enum Policy { POLICY_ASK, POLICY_RESTORE, POLICY_KEEP };
enum AfterLaunch { AFTER_MINIMIZE, AFTER_KEEP, AFTER_CLOSE };
enum Modal { MODAL_NONE, MODAL_WELCOME, MODAL_NOTFOUND, MODAL_REPORT, MODAL_CONFIRM, MODAL_SHORTCUTS, MODAL_HARDWARE, MODAL_FIND, MODAL_PRESETS, MODAL_STUDIO, MODAL_ATMOSPHERE, MODAL_ENGINE };

struct Toast { Str text; u32 col; float t; int undo; bool closing = false; };   // undo: the history_mark it can take back
// Work in the background, as the launch bar shows it.
struct TaskInfo {
    Str title, detail;
    float part = -1;                  // 0..1, or -1 when there is no telling
    void (*cancel)() = 0;
    const char* cancelLabel = "Cancel";
    int page = -1, tab = -1;          // where to see more of it
};

// A pack being copied into the library on a worker thread.
struct PackCopy {
    HANDLE thread = 0;                // nonzero while copying
    volatile LONG permille = 0, cancel = 0, done = 0, ok = 0;
    DWORD error = 0;
    Str src, temp;
    PackInfo info;
    int replace = -1;                 // library index of the pack it replaces
};
// Real-ESRGAN being downloaded on a worker thread.
struct EsrganDownload {
    HANDLE thread = 0;                // nonzero while downloading
    volatile LONG permille = 0, cancel = 0, done = 0, ok = 0;
    Str error;                        // written by the thread before done
};
struct Particle { float x, y, vx, vy, life, max, size, flick; };

struct BgSlot {
    Image img;          // processed, window size + pan margin
    int index = -1;     // which source image
    int w = 0, h = 0;   // window size it was made for
};

struct App {
    // ---- window / backbuffer
    HWND hwnd = 0;
    HDC memdc = 0;
    HBITMAP dib = 0, oldbmp = 0;
    u32* bits = 0;
    int bw = 0, bh = 0;
    Canvas canvas;
    UINT dpi = 96;
    float s = 1;
    bool running = true, minimized = false, focused = true;
    double lastTime = 0;

    // ---- launcher state
    int page = P_HOME;
    Ini ini;
    Profile profile;
    Q4Install inst;
    Vec<Q4Install> found;
    SysInfo sys;
    bool gpuProbing = false;
    double gpuProbeStart = 0;
    GameSession session;
    OqSettings oq;
    bool oqNeedsSetup = false;   // cached status for Home, checked again on Play
    Vec<Issue> issues;
    bool issuesDirty = true;
    Vec<KeyBind> defaultBinds;        // from the game's default.cfg
    Str gameLang;                     // sys_lang from the game config (picks the zpak_ language pack)

    // options (launcher.ini)
    int policy = POLICY_ASK, afterLaunch = AFTER_MINIMIZE;
    bool guardHook = true, dpiFix = true, animations = true, showAdvanced = false, borderless = false;
    bool badge = true;                // the Reborn badge on the game's menus (q4badge.h)
    bool badgeBuilt = true;           // the last Play could write it (assumed until a Play tries)
    Str extraArgs;

    // dirty / autosave
    bool profileDirty = false;
    float saveTimer = 0;
    bool profileSaveFailed = false, optionsSaveFailed = false;
    bool applyFailed = false, applyAfterPlay = false;
    bool externalPlay = false;
    double nextGameCheck = 0;
    float savedUntil = 0;

    // modal dialogs
    int modal = MODAL_NONE;
    float modalT = 0;
    Vec<Change> changes;
    Str changesGame;                  // the mod folder whose config they came from; "" = q4base
    Vec<bool> keep;
    Str reportNote;                   // "Played for 42 minutes", crash note ...
    bool reportCrash = false;
    Str confirmTitle, confirmText, confirmOk;
    int confirmAction = 0;
    int welcomeCvars = 0, welcomeBinds = 0;

    // max out and hardware changes
    MaxPlan maxPlan;                  // everything this PC could raise (refreshed with the issues)
    bool hwCheckDue = false;          // compare display and graphics card with the last run, once the GPU is known
    bool hwPending = false;           // MODAL_HARDWARE waits until no other dialog is open
    bool hwDisplay = false, hwGpu = false;   // what changed
    Str hwOldDisplay, hwOldGpu;       // launcher.ini [hardware] values from the last run

    // intel side panel
    const Setting* intel = 0;
    Str intelTitle, intelText;       // custom intel (non-setting rows)
    Str intelView;                   // and its preview (preview.h)

    // background art
    Image marine, cover;               // embedded illustration and the Play page's fitted copy
    Vec<Image> art;                   // decoded source images
    volatile LONG artReady = 0;
    HANDLE artThread = 0;
    volatile bool artIsBackdrop = false;   // art is the code-drawn backdrop, not the game's loading screens
    BgSlot bgCur, bgNext;
    volatile LONG bgJobBusy = 0;
    int bgJobIndex = -1, bgJobW = 0, bgJobH = 0;
    float bgJobScale = 1;
    BgSlot bgJobOut;
    HANDLE bgJobThread = 0, bgJobEvent = 0;
    int artIndex = 0;
    float artTime = 0, artFade = 0;   // seconds on current, crossfade 0..1
    bool fading = false;
    Particle particles[90];
    bool particlesInit = false;

    // Find can reveal an advanced row for just this visit to the page.
    u32 findRow = 0;
    bool findPending = false, findAdvanced = false;
    float findUntil = 0;

    // misc
    Vec<Toast> toasts;
    float scroll[P_COUNT] = {};
    float pageT = 1;                  // page transition 0..1
    double sessionStart = 0;
    Str sessionGame, sessionTitle;    // the mod folder (fs_game) of the last launch and its title; "" = Quake 4

    // screenshot / test mode
    bool headless = false;
    bool docs = false;                // --docs: made-up PC and install for README pictures (docs.cpp)
    bool bgStill = false;             // recordings: hold the background and embers still (motion bloats GIFs)
    int shotFrames = 0;
    Str shotPath;
    Str confirmArg;                   // argument for the confirm action (backup name)
    Vec<Str> backups;                 // launcher settings page: backup list
    bool backupsLoaded = false, allBackups = false;

    // asset packs (Mods page; q4mods.h)
    PackLibrary packs;
    PackCopy copy;
    Vec<Str> packQueue;               // files waiting to be added
    bool packAsk = false;             // "replace?" is open for copy.src
    Str packNotice;                   // last problem, shown on the Mods page until closed
    u32 packNoticeCol = 0;
    int intelPack = -1;               // the intel panel describes this pack
    bool gameRunning = false;         // either game started externally, refreshed every few seconds
    double gameRunningAt = -100;

    // texture remaster (Mods page; q4remaster.h, remaster.cpp)
    Str esrganDir, esrganExe;         // Real-ESRGAN's folder and program; empty = not installed
    bool esrganOwn = false;           // the copy the launcher downloaded (in <data>\tools)
    const char* esrganWhyNot = 0;     // why this PC can't run it, or null
    EsrganDownload esrganDl;
    Remaster* remaster = 0;           // the run in progress
    int rmPreset = RM_WEAPONS, rmScale = 2;   // the choices on the page (launcher.ini)
    int rmStyle = RM_CLASSIC;
    bool rmAI = false;
    Vec<Str> rmExcluded;
    int rmRunPreset = RM_WEAPONS;     // what the run in progress makes
    RemasterSaved rmSaved;            // a run that didn't finish (<data>\remaster)
    bool rmHasSaved = false;
    Vec<Str> rmPendingPacks;          // finished packs waiting to go into the library (while Quake 4 runs)
    Vec<Str> rmPendingIds;            // the ids of every pack that run made
    int rmPendingPreset = -1;
    bool rmAddFailed = false;         // adding them failed: wait for Try again
    Str rmNotice;                     // last problem, shown in the section until closed
    u32 rmNoticeCol = 0;
    double rmDocsStart = -1;          // --docs: a made-up run started at this time
};
extern App app;

// app.cpp
void app_init_state();
void app_update(float dt);                 // session / probe / autosave (also while minimized)
void app_frame(float dt);                  // draw one frame
void app_go_to(int page);
void app_shutdown();
void app_resize(int w, int h);
void app_set_dpi(UINT dpi);
void app_mark_dirty(const char* description, u32 edit = 0);
bool app_save_now();
bool app_set_guard(bool enabled);
void app_refresh_issues();
void app_launch(const char* game = 0, const char* save = 0);     // game: a mod folder to start with fs_game; never in headless runs
// What a Play now would leave out of the extra arguments (q4_launch_args): the
// game keeps 64 words of its command line and stops at a quote that isn't
// closed. Refreshed at most twice a second, or at once with argsChanged.
struct ArgsFit {
    int lost = 0;                          // words a Play leaves out
    int lostMod = 0;                       // the same for a mod's Play (3 more words: +set fs_game <folder>)
    bool open = false;                     // a quote isn't closed
};
const ArgsFit& app_extra_args_fit(bool argsChanged = false);
bool app_set_install(const Q4Install& in, bool import);
void app_select_folder();
void save_shortcut();                      // Ctrl+S: at once, and says so
bool app_import_from_game();
void app_open_confirm(const char* title, const char* text, const char* ok, int action);
bool app_save_options();
bool app_apply_engine(const OqSettings& draft);
void app_report_apply(int mode);           // 0 = per-row choices, 1 = restore all, 2 = keep all
void app_start_art_sync();                 // headless: decode the art on this thread
void app_demo_report();                    // --demo-report: sample session report
void app_demo_hardware(bool display, bool gpu);   // --modal newdisplay / newgpu: sample hardware change
void app_max_out(int parts);               // raise every setting this PC can (MAX_* parts)
Str  app_max_summary(const MaxPlan& m);    // "1920 x 1080 at 120 Hz, 8x AA, 16x AF, Ultra textures"
bool app_writes_allowed();                 // false in headless (screenshot / test) runs
void docs_setup();                         // --docs: fill in the made-up PC, install and profile
const OsInfo& app_os();                    // Windows version (the made-up one under --docs)
const CpuRamInfo& app_cpu_ram();           // processor and memory (likewise)
void make_backdrop(Image& out);            // original background art drawn in code (backdrop.cpp)
void app_packs_refresh();                  // rescan the pack library (and tidy it when nothing can be using it)
void app_packs_add(const Vec<Str>& files); // queue files to add (file dialog, drag and drop)
const char* app_packs_blocked(bool fresh = false);           // why packs can't be changed now, or null
void app_pack_toggle(int idx);
void app_pack_move(int idx, int delta);
void app_pack_remove(int idx);             // asks first
void docs_packs(PackLibrary& lib);         // --docs: made-up packs
// remaster.cpp
void app_remaster_init();                  // Real-ESRGAN's folder, the page's choices, an unfinished run
void app_remaster_update();                // download and run results, finished packs into the library
void app_remaster_shutdown();              // stops a run (it can carry on next time) and a download
RemasterOptions app_remaster_options(bool carryOn);
const char* app_remaster_blocked(bool carryOn = false);        // why a remaster can't start now, or null
void app_remaster_start(bool carryOn);     // carryOn: the unfinished run's choices
void app_remaster_stop();
void app_remaster_discard();               // asks first
void app_remaster_discard_now();
void app_remaster_start_over();            // Start, confirmed: the unfinished run goes first
void app_remaster_retry_add();             // after adding the finished pack failed
bool app_remaster_status(RemasterStatus& st);   // the run in progress (made up under --docs); false when none
void app_esrgan_download();
void app_esrgan_cancel();
void app_esrgan_choose();
void docs_mod_folders(Vec<ModFolder>& out);   // --docs: made-up mod folders
OqInstall docs_engine();                      // and an openQ4 to go with them

// confirm actions
enum { CONFIRM_REIMPORT = 1, CONFIRM_RESET_BINDS, CONFIRM_REMOVE_HOOK, CONFIRM_RESTORE_BACKUP, CONFIRM_RESET_ALL,
       CONFIRM_REPLACE_PACK, CONFIRM_REMOVE_PACK, CONFIRM_DISCARD_REMASTER, CONFIRM_RESTART_REMASTER };

// chrome.cpp
float nav_width();
void draw_nav();
void draw_titlebar();
void draw_footer();
void draw_task_line(const RectF& r);           // Home has no launch bar: what is at work, on one line
void draw_toasts(float dt);
bool app_title_hit(int x, int y);          // WM_NCHITTEST: inside the draggable title bar
void app_toast(const char* text, u32 col = 0, bool undo = false);   // undo: offers to take back the last change
void launch_summary(Str& name, Str& look); // what Play starts: "GOG 1.4.3", "1920 x 1080, 8x AA"
bool save_problem();
void fix_all_issues();                     // pages.cpp

// pages.cpp
void page_home(const RectF& r);
void page_hub(const RectF& r);             // hubview.cpp
float page_heading(const RectF& r, int p, float keep = 0);   // title and subtitle; returns the height used
void remaster_progress(const RemasterStatus& st, Str& title, Str& detail, float& part);
void page_optimize(const RectF& r);
Str max_summary(const MaxPlan& m);         // "1920 x 1080 . 120 Hz . 8x AA . Ultra textures"
Str ago_text(u64 fileTime);                // "3 h ago"
void page_display(const RectF& r);
void page_settings_generic(const RectF& r, int pg);
void page_controls(const RectF& r);
void page_mods(const RectF& r);
void page_launcher(const RectF& r);
void draw_intel_panel(const RectF& r);
Str  setting_value_label(const Setting& s, const char* v);
int page_icon(int p);
const char* page_title(int p);
const char* page_subtitle(int p);

// emblem.cpp
void draw_emblem(Canvas& c, float x, float y, float size);
void emblem_image(Image& out, int size);   // with alpha, for the in-game badge
RectF draw_wordmark(Canvas& c, float cx, float top, float scale);   // returns bounds
