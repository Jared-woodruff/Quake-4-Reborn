// q4profile.h - the user's desired Quake 4 settings and how they are enforced.
//
// The profile (profile.cfg in the launcher data folder) is the source of
// truth. Before every launch it is merged into the game's Quake4Config.cfg;
// cvars the game never saves (g_fov) and the display mode also go on the
// command line, and optionally a small q4reborn.cfg executed from autoexec.cfg
// re-applies everything even when the game is started from GOG Galaxy or a
// shortcut. After the game exits, its config is compared with what the
// launcher wrote (snapshot.cfg) and the differences are offered back to the
// user (keep the game's change or restore the profile).
#pragma once
#include "rt/rt.h"
#include "core/sys.h"
#include "game/q4cfg.h"
#include "game/q4data.h"
#include "game/q4install.h"

// ------------------------------------------------------------ data folder
struct DataPaths {
    Str dir;        // %APPDATA%\Quake 4 Reborn (or <exe dir>\Q4R-Data when portable)
    Str ini;        // launcher.ini
    Str profile;    // profile.cfg
    Str snapshot;   // snapshot.cfg (game config as last written by the launcher)
    Str modSnapshot;    // snapshot-mod.cfg: the same for the mod the profile was last applied to
    Str snapshotGame;   // snapshot-game.txt: that mod's folder; no file when the last apply was for Quake 4
    Str backups;    // backups\ (timestamped copies of Quake4Config.cfg)
    Str log;        // launcher.log
    Str gpu;        // gpu.ini (probe result)
    bool portable = false;
};
const DataPaths& q4r_paths();
// Use another data folder (tests, --data). Call before the first q4r_paths().
void q4r_set_data_dir(const char* dir);

// ------------------------------------------------------------ profile
struct Profile {
    Q4Cfg cfg;      // "seta" entries + optional bind block

    bool load(const char* path);
    bool save(const char* path) const;
    bool empty() const { return cfg.e.n == 0; }

    const char* get(const char* cvar) const;         // managed value, 0 if not managed
    Str  value(const char* cvar) const;              // managed value, else Quake 4 default
    void set(const char* cvar, const char* v);
    void set_int(const char* cvar, int v) { set(cvar, str_from_int(v).c()); }
    void set_float(const char* cvar, float v) { set(cvar, str_from_float(v).c()); }
    void unset(const char* cvar);
    int  ivalue(const char* cvar) const { return value(cvar).to_int(); }
    float fvalue(const char* cvar) const { return value(cvar).to_float(); }

    bool has_binds() const;
    void binds(Vec<KeyBind>& out) const;
    void set_binds(const Vec<KeyBind>& table);
};

// Read the active user config or its physical fallback. Only missing files count as empty.
bool q4_read_config(const Q4Install& in, const char* name, const char* mod, Str& text);

// Values of the managed cvars found in a game config become the profile.
void q4_import(Profile& p, const Q4Cfg& game, const Q4Cfg* autoexec);

// Settings helpers
bool q4_toggle_on(const Setting& s, const Profile& p);
void q4_toggle_set(const Setting& s, Profile& p, bool on);
int  q4_bundle_match(const Profile& p, const BundleOpt* opts);   // -1 = custom
void q4_bundle_apply(Profile& p, const BundleOpt& o);

// ------------------------------------------------------------ display
enum { DM_FULLSCREEN, DM_BORDERLESS, DM_WINDOWED };
struct DisplaySel { int w = 1024, h = 768, hz = 0, mode = DM_FULLSCREEN; };
void q4_display_get(const Profile& p, bool borderless, DisplaySel& d);
void q4_display_set(Profile& p, const DisplaySel& d);

// ------------------------------------------------------------ apply / launch
struct Fix { Str cvar, value; };   // one cvar to set
struct ApplyOptions {
    bool guardHook = true;      // q4reborn.cfg + "exec q4reborn.cfg" in autoexec.cfg
    bool backup = true;
    // A mod folder (fs_game) about to start: the profile goes into the mod's
    // own Quake4Config.cfg instead (made from q4base's the first time), and it
    // gets an empty config.spec, because Quake 4 looks for that only in the
    // mod's folder and would otherwise run its hardware detection.
    Str game;
};
struct ApplyResult {
    bool ok = false;
    Str error;
    Str configPath;             // where the game config was written
    Str backupPath;             // backup made this time ("" if unchanged)
    int cvarsWritten = 0, bindsWritten = 0;
};
ApplyResult q4_apply(const Q4Install& in, const Profile& p, const ApplyOptions& o);
// Remove the autoexec hook and q4reborn.cfg (guard disabled / uninstall).
bool q4_remove_hook(const Q4Install& in);
bool q4_hook_installed(const Q4Install& in);
// Command line arguments (after the exe) that re-apply critical cvars.
Str q4_cmdline_args(const Profile& p, const char* extra);
// The game is about to run with these cvars forced on its command line (asset
// packs): record them in the snapshot, so the values the game saves back are
// not reported as changes made in the game.
void q4_snapshot_force(const Vec<Fix>& forced);
// The game the profile was last applied to: a mod folder (fs_game), or ""
// for Quake 4 itself, and the snapshot of the config written for it. The
// after-play check compares that game's Quake4Config.cfg with that snapshot.
Str q4_snapshot_game();
Str q4_snapshot_path();
// Backups
void q4_list_backups(Vec<Str>& names);                       // newest first
bool q4_restore_backup(const Q4Install& in, const char* name);

// ------------------------------------------------------------ session diff
struct Change {
    Str id;              // cvar name, or key name for binds
    bool isBind = false;
    Str label;           // human readable
    Str mine, game;      // launcher value -> value the game saved ("" = unbound / missing)
    bool restore = false;    // suggested action: true = restore launcher value
    Str why;             // explanation for suspicious changes
    Str gameRaw;         // binds: the raw command the game saved ("" = unbound)
};
// Compare the game's config now with the snapshot written at launch.
void q4_diff(const Q4Cfg& snapshot, const Q4Cfg& game, const Profile& p, Vec<Change>& out);
// Adopt the given changes into the profile (the rest is restored at next apply).
void q4_adopt(Profile& p, const Vec<Change>& changes, const Vec<bool>& keep);

// ------------------------------------------------------------ optimizer
struct SysInfo {
    DisplayMode desktop;
    Vec<DisplayMode> modes;
    GpuInfo gpu;
    bool gpuKnown = false;
    bool openal = false;
};
struct Issue {
    Str id;
    int severity = 1;            // 0 tip, 1 recommended, 2 problem
    Str title, detail;
    Vec<Fix> fixes;
};
void q4_analyze(const Profile& p, bool borderless, const SysInfo& si, Vec<Issue>& out);
void q4_apply_fix(Profile& p, const Issue& is);
// Refresh rates the display offers at w x h (from si.modes, so --docs shows the made-up PC's).
void q4_refresh_rates(const SysInfo& si, int w, int h, Vec<int>& out);

// ------------------------------------------------------------ max out
// The best picture this PC can show: the display's native resolution (in
// fullscreen, or borderless when that is the window mode), a refresh rate
// that shows Quake 4's 60 frames per second evenly, the most anti-aliasing
// the graphics card gives the game's window, 16x filtering, Ultra quality
// and textures (compressed ones on cards with less than 2 GB of video
// memory, or when the memory is unknown; a texture level the player chose
// is never lowered), and every light and effect. Preferences stay as they
// are: field of view, brightness, gamma, sound, mouse, HUD, crosshair and
// key bindings.
enum { MAX_DISPLAY = 1, MAX_QUALITY = 2, MAX_ALL = 3 };
struct MaxPlan {
    Vec<Fix> fixes;               // values that differ from the profile (empty = already maxed out)
    int parts = 0;                // what was planned (MAX_*)
    DisplaySel display;           // MAX_DISPLAY: the display afterwards
    int hz = 0;                   // refresh rate the game runs at (the desktop's when display.hz is 0)
    int msaa = 0, aniso = 1;      // MAX_QUALITY
    int textures = PRESET_ULTRA;  // Q4_TEXTURE_LEVELS index
};
void q4_max_plan(const Profile& p, bool borderless, const SysInfo& si, int parts, MaxPlan& out);
// The most MSAA samples the game's window can have on this PC; -1 = unknown.
int q4_max_msaa(const SysInfo& si);
