// Optional openQ4 Windows client with a separate profile and pack order.
#pragma once
#include "game/q4launch.h"
#include "core/ini.h"
#include "game/oqpacks.h"

#define OQ_CLIENT "openQ4-client_x64.exe"
#define OQ_RELEASES "https://github.com/themuffinator/openQ4/releases/latest"

enum {
    OQ_API, OQ_SHADOWS, OQ_OCCLUSION, OQ_SMAA, OQ_BLOOM, OQ_BLUR,
    OQ_VOLUME, OQ_REFLECTIONS, OQ_BOUNCE, OQ_GRID, OQ_TONEMAP, OQ_PARTICLES,
    OQ_TEMPORAL, OQ_SHARPNESS, OQ_SCALE, OQ_MSAA, OQ_FILTER, OQ_CAP, OQ_COUNT
};
static const int OQ_ADVANCED = OQ_VOLUME;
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
// Advanced presets preserve the main look, renderer and frame cap.
enum OqDetail { OQ_INHERIT, OQ_BALANCED, OQ_CINEMATIC, OQ_TUNED };
void oq_set_detail(OqSettings& settings, OqDetail detail);
OqDetail oq_detail(const OqSettings& settings);
const char* oq_detail_name(const OqSettings& settings);
Str oq_visual_name(const OqSettings& settings);
Str oq_option_args(const OqSettings& settings, int i);

struct OqInstall {
    Str dir, exe, version, problem;
    bool client = false, modules = false, content = false;
    bool ok() const { return problem.empty() && client && modules && content; }
};
const char* oq_unsupported();
OqInstall oq_inspect(const char* dir);
OqInstall oq_detect(const char* gameDir, const char* selectedDir = "");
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
struct OqCheck {
    int option = 0;
    Str key, expected, actual;
    bool reported = false;
    bool lightingMaster() const { return key == "r_rendererModernQuality"; }
    bool matches() const { return reported && actual == expected; }
};
struct OqTest {
    bool benchmark = false;
    Str capture;
    HANDLE process = 0;
    double start = 0, seconds = 0;
    OqTestStatus status = OQT_IDLE;
    int requested = 0, seen = 0, effects = 0, matched = 0;
    bool initialized = false, completed = false, ordered = true, hasLog = false;
    Vec<Str> paths;  // exact links in expected search order
    Vec<OqCheck> checks;
    Str data, log, token, queryPath, renderer, device, note;
    OqSettings draft;
};
bool oq_benchmark(OqTest& t,const OqSettings& s,const Q4Install& retail,const char* dir,bool baseline);
bool oq_test_start(OqTest& t, const OqSettings& s, const Q4Install& retail, const char* dataDir);
void oq_test_poll(OqTest& t, bool stop = false);
Str oq_test_queries(OqTest& t);
Str oq_test_args(const OqTest& t);
void oq_test_read(OqTest& t, const Str& log, DWORD code);

bool oq_launch(const OqSettings& settings, const Q4Install& retail, const char* dataDir,
               GameSession& session, Str& err, const Str& options = Str());
