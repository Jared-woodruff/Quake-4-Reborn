// Optional openQ4 Windows client with a separate profile and pack order.
#pragma once
#include "game/q4launch.h"
#include "core/ini.h"
#include "game/oqpacks.h"

#define OQ_CLIENT "openQ4-client_x64.exe"
#define OQ_RELEASES "https://github.com/themuffinator/openQ4/releases/latest"

enum { OQ_API, OQ_SHADOWS, OQ_OCCLUSION, OQ_SMAA, OQ_BLOOM, OQ_BLUR, OQ_COUNT };
struct OqOption {
    const char* key;
    const char* label;
    int count;
    const char* choices[5];
    const char* args[5];
};
extern const OqOption OQ_OPTIONS[OQ_COUNT];

struct OqSettings {
    bool active = false;      // retail remains the default until Apply
    Str dir;
    OqPacks packs;
    int values[OQ_COUNT] = {};   // zero always leaves the setting to openQ4
};
void oq_read(const Ini& ini, OqSettings& settings);
void oq_write(Ini& ini, const OqSettings& settings);
// The two Reborn looks change effects only. Reset clears the renderer too.
enum OqLook { OQ_DEFAULT, OQ_CLASSIC, OQ_ENHANCED, OQ_CUSTOM };
void oq_set_look(OqSettings& settings, OqLook look);
const char* oq_look_name(const OqSettings& settings);

struct OqInstall {
    Str dir, exe, version, problem;
    bool client = false, modules = false, content = false;
    bool ok() const { return problem.empty() && client && modules && content; }
};
const char* oq_unsupported();
OqInstall oq_inspect(const char* dir);
OqInstall oq_detect(const char* gameDir);
// A missing retail archive is fatal. A missing main voice archive is
// advisory because a player may have installed a custom translation.
Str oq_game_data(const Q4Install& game, bool* voices = 0);
Str oq_home(const char* dataDir);
bool oq_command(const OqSettings& settings, const Q4Install& retail, const char* dataDir,
                Str& cmd, Str& err);
bool oq_prepare(const char* dataDir, Str& err);
// A hidden startup check runs the draft without saving it. The process
// handle belongs to the check and is never a player's game session.
static const int OQ_TEST_MINUTES = 3;
enum OqTestStatus { OQT_IDLE, OQT_RUNNING, OQT_OK, OQT_WARNING, OQT_FAILED, OQT_STOPPED };
struct OqTest {
    HANDLE process = 0;
    double start = 0, seconds = 0;
    OqTestStatus status = OQT_IDLE;
    int requested = 0, seen = 0, effects = 0, matched = 0;
    bool initialized = false, completed = false, ordered = true, hasLog = false;
    Vec<Str> paths;  // exact links in expected search order
    Str data, log, token, renderer, device, note;
    OqSettings draft;
};
bool oq_test_start(OqTest& t, const OqSettings& s, const Q4Install& retail, const char* dataDir);
void oq_test_poll(OqTest& t, bool stop = false);
Str oq_test_args(const OqTest& t);
void oq_test_read(OqTest& t, const Str& log, DWORD code);

bool oq_launch(const OqSettings& settings, const Q4Install& retail, const char* dataDir,
               GameSession& session, Str& err);
