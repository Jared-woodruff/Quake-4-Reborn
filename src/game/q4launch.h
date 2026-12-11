// q4launch.h - starting Quake 4 and watching it until it exits.
#pragma once
#include "rt/rt.h"
#include "game/q4install.h"
#include "game/q4profile.h"

struct LaunchOptions {
    Str extraArgs;              // the launcher's own extra arguments: a mod's, the packs'
    Str userArgs;               // the user's own (Launcher page), last so they can override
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
    bool openQ4 = false, oqPacks = false;
    Str cmdline;
    int lostWords = 0;          // words at the end of the command line the game didn't keep
    bool openQuote = false;     // it stopped at a quote that isn't closed
};

// Starts the game. On failure returns false and sets err.
bool q4_launch(const Q4Install& in, const Profile& p, const LaunchOptions& o, GameSession& s, Str& err);

// The arguments q4_launch passes: the settings, the launcher's extra
// arguments and borderless's window position, then the user's own. Past 64
// words, or from a quote that isn't closed, the game drops the rest of the
// line but still runs a command it got part of ("+set name" without its
// value empties the cvar), so the user's words stop at the last command
// that reaches it whole. *lost gets how many of them were left out,
// *openQuote whether a quote that isn't closed was the reason.
Str q4_launch_args(const Profile& p, const LaunchOptions& o, int* lost = 0, bool* openQuote = 0);

// Quake 4 keeps the first 64 words of its command line, in at most 2048
// bytes, and drops the rest without a message (idCmdArgs in the Doom 3
// source; quake4-notes.md). Counts the words of args (bytes, as the game
// gets them) the way the game splits them; *kept gets how many it keeps, and
// *openQuote whether it stops early at a quote that isn't closed.
int q4_cmdline_words(const char* args, int* kept = 0, bool* openQuote = 0);

// The same for a launch line in UTF-8: the game reads it in the ANSI code
// page (GetCommandLineA), where a character the code page lacks is a '?'.
int q4_launch_words(const char* args, int* kept = 0, bool* openQuote = 0);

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
void q4_watch(GameSession& s, HANDLE proc, DWORD pid, bool borderless, bool openQ4);
bool q4_session_active(const GameSession& s);
void q4_session_close(GameSession& s);   // after the process exited
