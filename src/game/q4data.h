// q4data.h - static knowledge about Quake 4 1.4.x, extracted from the GOG
// 1.4.3 build: video mode table, key names, bindable actions, the catalog of
// settings the launcher manages, and quality presets.
//
// Facts worth knowing (see docs/quake4-notes.md for the evidence):
//  * The in-game "Video Quality" switch runs execMachineSpec, which force-sets
//    r_mode to 5/4/3 (1024x768 / 800x600 / 640x480) and r_multiSamples 0.
//  * Sys_GetVideoRam() divides a signed 32-bit WMI value, so every GPU with
//    2 GB+ VRAM reads as negative (< 80 MB) and execMachineSpec then forces
//    image_downSize 1 with a 128 px limit: blurry textures.
//  * g_fov is not archived, so the game forgets it at every restart.
//  * downsize() halves 184 materials (every first-person weapon, many
//    monsters) at every texture level. r_skipDownsize 1 keeps them full size,
//    but only when textures are built from the .tga files (precompressed DDS
//    off, as at Ultra). It is not archived either.
#pragma once
#include "rt/rt.h"

// ---------------------------------------------------------------- video modes
struct Q4VidMode { int mode, w, h; };
extern const Q4VidMode Q4_VIDMODES[];
extern const int Q4_VIDMODE_COUNT;
int  q4_mode_for_size(int w, int h);       // -1 when not in the table (use r_mode -1)
bool q4_mode_size(int mode, int& w, int& h);
int  q4_aspect_for_size(int w, int h);     // r_aspectRatio: 0 = 4:3, 1 = 16:9, 2 = 16:10
const char* q4_aspect_label(int a);

// ---------------------------------------------------------------- keys
const char* q4_key_from_vk(UINT vk, LPARAM lparam);   // keyboard message -> key name (or 0); copy it before the next call
const char* q4_key_from_scan(int scan);               // the same for a key's place on the board, in the player's layout
const char* q4_key_from_mouse(int button);            // 0..4 -> MOUSE1..MOUSE5
const char* q4_key_canonical(const char* key);        // canonical spelling, 0 if unknown
Str q4_key_display(const char* key);                   // "L Ctrl", "Mouse 1", "W" ...

// ---------------------------------------------------------------- actions
enum { AG_MOVE, AG_COMBAT, AG_WEAPONS, AG_INTERFACE, AG_MULTIPLAYER, AG_COUNT };
struct Q4Action { const char* cmd; const char* label; int group; };
extern const char* const Q4_ACTION_GROUPS[AG_COUNT];
extern const Q4Action Q4_ACTIONS[];
extern const int Q4_ACTION_COUNT;
const Q4Action* q4_action_for(const char* cmd);

// ---------------------------------------------------------------- settings
enum SetKind { SK_TOGGLE, SK_CHOICE, SK_SLIDER, SK_TEXT, SK_BUNDLE, SK_COLOR };
enum SetPage { PG_DISPLAY, PG_GRAPHICS, PG_AUDIO, PG_CONTROLS, PG_GAMEPLAY, PG_COUNT };
enum SetFlags {
    SF_INVERT    = 1,    // toggle shows ON when the cvar is 0 (r_skipBump ...)
    SF_NOARCHIVE = 2,    // the game never saves it: must be passed with +set
    SF_ADVANCED  = 4,    // only shown with "show advanced settings"
    SF_MP        = 8,    // multiplayer only
    SF_CMDLINE   = 16,   // also passed with +set at launch (belt and braces)
    SF_PERCENT   = 32,   // slider shows value * 100 %
    SF_INT       = 64,   // slider value is an integer
    SF_HIDDEN    = 128,  // managed but edited by custom UI, not listed
    SF_ATLEAST   = 256,  // any value >= the recommendation counts as recommended
};
struct Choice { const char* value; const char* label; };
struct CvarPair { const char* cvar; const char* value; };
struct BundleOpt { const char* label; const char* desc; const CvarPair* pairs; };
struct Setting {
    const char* id;            // cvar name (or bundle id)
    const char* label;
    const char* desc;
    int page;
    int kind;
    int flags;
    const char* group;         // section heading on the page
    const char* def;           // Quake 4 default
    const char* rec;           // launcher recommendation ("" = personal preference)
    float minv, maxv, step;    // sliders
    const Choice* choices;     // SK_CHOICE, terminated by {0,0}
    const BundleOpt* bundle;   // SK_BUNDLE, terminated by {0,0,0}
    int perf;                  // performance cost 0..3
};
extern const Setting Q4_SETTINGS[];
extern const int Q4_SETTING_COUNT;
const Setting* q4_setting(const char* id);

// Every cvar the launcher manages (catalog + bundle members), deduplicated.
void q4_managed_cvars(Vec<const char*>& out);
// Cvars that describe the display mode; edited by the custom display UI.
extern const char* const Q4_DISPLAY_CVARS[];
extern const int Q4_DISPLAY_CVAR_COUNT;

enum { PRESET_LOW, PRESET_MEDIUM, PRESET_HIGH, PRESET_ULTRA, PRESET_COUNT };
extern const BundleOpt Q4_PRESETS[];
extern const BundleOpt Q4_TEXTURE_LEVELS[];
