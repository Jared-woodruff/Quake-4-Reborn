// q4launch.h - starting Quake 4 and watching it until it exits.
#pragma once
#include "rt/rt.h"
#include "game/q4install.h"
#include "game/q4profile.h"

struct LaunchOptions {
    Str extraArgs;              // user-supplied extra command line
    bool borderless = false;    // strip the window frame and cover the monitor
    bool dpiFix = true;         // run the game with the HighDpiAware compatibility layer
};

struct GameSession {
    HANDLE process = 0;
    HANDLE thread = 0;          // monitor thread
    DWORD pid = 0;
    double startTime = 0;
    volatile LONG running = 0;
    volatile LONG exitCode = 0;
    volatile LONG windowFixes = 0;   // times the borderless style was applied
    volatile LONG stop = 0;
    bool borderless = false;
    Str cmdline;
};

// Starts the game. On failure returns false and sets err.
bool q4_launch(const Q4Install& in, const Profile& p, const LaunchOptions& o, GameSession& s, Str& err);

// CreateProcess for Quake4.exe, without a UAC prompt. Windows' own
// compatibility list asks for administrator rights for any exe named
// Quake4.exe (CreateProcess fails with ERROR_ELEVATION_REQUIRED); the game
// doesn't need them, so unless the user set "Run as administrator" on the exe
// it is started again with the RunAsInvoker layer. *asInvoker tells whether
// that happened. On failure returns false and sets le (740: elevation needed).
bool q4_create_process(const Q4Install& in, const Str& cmdline, bool dpiFix, DWORD flags,
                       PROCESS_INFORMATION& pi, DWORD& le, bool* asInvoker = 0);

// The __COMPAT_LAYER value for that second try: RunAsInvoker, then the layers
// the game would have had (current: the variable as the launcher set it,
// user: the exe's registry layers), without "~", other RunAs* layers or repeats.
Str q4_invoker_layers(const char* current, const char* user);
bool q4_session_active(const GameSession& s);
void q4_session_close(GameSession& s);   // after the process exited
