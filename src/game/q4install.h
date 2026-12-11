// q4install.h - finding and validating a Quake 4 installation.
#pragma once
#include "rt/rt.h"

struct Q4Install {
    bool ok = false;
    Str dir;                 // install folder (contains Quake4.exe)
    Str exe;                 // full path to Quake4.exe
    Str source;              // "GOG", "Steam", "Registry", "Folder", "Manual"
    Str version;             // "1.4.3", "1.4.2", ... ("" if unknown)
    Str problem;             // why validation failed
    bool hasMP = false;      // q4mp folder present (1.4.x multiplayer)
    bool protectedDir = false;   // under Program Files / Windows (UAC virtualization applies)
    bool runAsAdmin = false;     // "Run as administrator" compatibility flag on the exe
    Str compatLayers;            // AppCompat layers set on Quake4.exe by the user
};

// Sets compatLayers and runAsAdmin from the exe's Layers values in HKCU (the
// user's own) and HKLM ("Change settings for all users"). Windows applies both.
void q4_set_compat(Q4Install& in, const char* user, const char* allUsers);

bool q4_validate(const char* dir, Q4Install& out, const char* source);
void q4_detect_all(Vec<Q4Install>& out);   // every valid install found, best first

// Path the game actually uses for a file in q4base, or in the mod folder game
// (fs_game) when one is given. Quake4.exe has no manifest, so on Vista+ its
// writes to a protected folder are redirected to the UAC VirtualStore, and
// later reads prefer that copy. The launcher (which is not virtualized) must
// read and write the same copy the game sees.
Str q4_user_file(const Q4Install& in, const char* name, const char* game = 0);
Str q4_real_file(const Q4Install& in, const char* name, const char* game = 0);   // <dir>\<game or q4base>\<name>
// The game's q4base\*.pk4 files in the order it searches them: later names
// override earlier ones, so the newest comes first. Language packs
// (zpak_<language>*.pk4) only count for the language the game runs in.
void q4_paks(const Q4Install& in, const char* sysLang, Vec<Str>& out);

// Is this client currently running? (any install)
bool q4_game_running(DWORD* pidOut = 0, const char* exe = "Quake4.exe");
Str q4_file_version(const char* exe);

// OpenAL runtime present (system or game folder)?
bool q4_openal_present(const Q4Install& in);
