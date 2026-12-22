#include "game/openq4.h"
#include "core/fs.h"
#include "core/sys.h"
#include <shlobj.h>

// Play can start a known mission or a validated save slot. Diagnostic
// commands only ever run under the separate, short-lived test profile.
const OqOption OQ_OPTIONS[] = {
    {"renderer","Renderer",4, {"In game","Auto","Vulkan","OpenGL"},
        {""," +set r_renderApi best"," +set r_renderApi vulkan"," +set r_renderApi gl"}},
    {"shadows","Shadows",3, {"In game","Stencil","Soft maps"},
        {""," +set r_shadows 1 +set r_useShadowMap 0",
         " +set r_shadows 1 +set r_useShadowMap 1 +set r_shadowMapFilterMode 2 +set r_shadowMapPointLights 1 +set r_shadowMapCSM 1"}},
    {"occlusion","Occlusion",5, {"In game","Off","SSAO","HBAO","GTAO"},
        {""," +set r_ssao 0"," +set r_ssao 1 +set r_ssaoMethod 0"," +set r_ssao 1 +set r_ssaoMethod 1"," +set r_ssao 1 +set r_ssaoMethod 2"}},
    {"smaa","SMAA",5, {"In game","Off","Medium","High","Ultra"},
        {""," +set r_postAA 0"," +set r_postAA 1"," +set r_postAA 2"," +set r_postAA 3"}},
    {"bloom","Bloom",3, {"In game","Off","On"},
        {""," +set r_bloom 0"," +set r_bloom 1"}},
    {"blur","Motion blur",3, {"In game","Off","On"},
        {""," +set r_motionBlur 0"," +set r_motionBlur 1"}},
    {"volumetrics","Volumetrics",4, {"In game","Off","Half","Full"},
        {""," +set r_rendererFroxelVolumetrics 0",
         " +set r_rendererFroxelVolumetrics 1 +set r_volumetricResolution 2",
         " +set r_rendererFroxelVolumetrics 1 +set r_volumetricResolution 1"}},
    {"reflections","Reflections",3, {"In game","Off","On"},
        {""," +set r_rendererSSR 0"," +set r_rendererSSR 1"}},
    {"bounce","Bounce light",3, {"In game","Off","On"},
        {""," +set r_rendererSSGI 0"," +set r_rendererSSGI 1"}},
    {"lightGrids","Light grids",3, {"In game","Off","On"},
        {""," +set r_useLightGrid 0"," +set r_useLightGrid 1"}},
    {"toneMap","Tone mapping",3, {"In game","Off","On"},
        {""," +set r_hdrToneMap 0"," +set r_hdrToneMap 1"}},
    {"softParticles","Soft particles",3, {"In game","Off","On"},
        {""," +set r_softParticles 0"," +set r_softParticles 1"}},
    {"temporalAA","Temporal AA",4, {"In game","Off","Auto","On"},
        {""," +set r_temporalAA 0"," +set r_temporalAA 2"," +set r_temporalAA 1"}},
    {"taaSharpness","TAA sharpen",4, {"In game","Off","50%","80%"},
        {""," +set r_temporalAASharpness 0"," +set r_temporalAASharpness 0.5"," +set r_temporalAASharpness 0.8"}},
    {"renderScale","Render scale",5, {"In game","70%","85%","100%","Auto"},
        {""," +set r_rendererDynamicResolution 0 +set r_screenFraction 70 +set r_resolutionScaleMode 1",
         " +set r_rendererDynamicResolution 0 +set r_screenFraction 85 +set r_resolutionScaleMode 1",
         " +set r_rendererDynamicResolution 0 +set r_screenFraction 100",
         " +set r_rendererDynamicResolution 1 +set r_dynamicResolutionMinScale 70 +set r_dynamicResolutionMaxScale 100 +set r_screenFraction 100 +set r_resolutionScaleMode 1"}},
    {"msaa","MSAA",5, {"In game","Off","2x","4x","8x"},
        {""," +set r_multiSamples 0"," +set r_multiSamples 2"," +set r_multiSamples 4"," +set r_multiSamples 8"}},
    {"filter","Anisotropy",4, {"In game","4x","8x","16x"},
        {""," +set image_anisotropy 4"," +set image_anisotropy 8"," +set image_anisotropy 16"}},
    {"frameCap","FPS cap",5, {"In game","60","120","144","240"},
        {""," +set com_maxfps 60"," +set com_maxfps 120"," +set com_maxfps 144"," +set com_maxfps 240"}}
};
static_assert(COUNTOF(OQ_OPTIONS) == OQ_COUNT);

static int choice(int i, int v) { return v >= 0 && v < OQ_OPTIONS[i].count ? v : 0; }

void oq_read(const Ini& ini, OqSettings& s) {
    s.packs.read(ini);
    s.active = ini.get_bool("openQ4","active",false);
    s.dir = ini.get("openQ4","dir","");
    for (int i = 0; i < OQ_COUNT; i++) s.values[i] = choice(i,ini.get_int("openQ4",OQ_OPTIONS[i].key));
}
void oq_write(Ini& ini, const OqSettings& s) {
    s.packs.write(ini);
    ini.set_bool("openQ4","active",s.active);
    ini.set("openQ4","dir",s.dir.c());
    for (int i = 0; i < OQ_COUNT; i++) ini.set_int("openQ4",OQ_OPTIONS[i].key,choice(i,s.values[i]));
}
// Effects from Shadows through Motion blur. Keep the selected backend
// independent so the same look can be compared on Vulkan and OpenGL.
static const int looks[][OQ_ADVANCED] = {
    {0,0,0,0,0,0},   // leave everything to openQ4
    {0,1,1,3,1,1},   // stencil, no AO, high SMAA, no bloom or blur
    {0,2,4,4,2,1}    // soft maps, GTAO, ultra SMAA, bloom, no blur
};
void oq_set_look(OqSettings& s, OqLook look) {
    if (look < OQ_DEFAULT || look >= OQ_CUSTOM) return;
    if (look == OQ_DEFAULT) {
        for (int& value : s.values) value = 0;
        return;
    }
    for (int i = OQ_SHADOWS; i < OQ_ADVANCED; ++i) s.values[i] = looks[look][i];
}
const char* oq_look_name(const OqSettings& s) {
    static const char* const names[] = {"In game","Classic","Enhanced"};
    static_assert(COUNTOF(looks) == COUNTOF(names) && COUNTOF(looks) == OQ_CUSTOM);
    for (int n = 0; n < OQ_CUSTOM; ++n) {
        int i = 1;
        while (i < OQ_ADVANCED && choice(i,s.values[i]) == looks[n][i]) ++i;
        if (i == OQ_ADVANCED) return names[n];
    }
    return "Custom";
}

// Volumetrics through soft particles, then TAA, sharpening, scale, MSAA and filtering.
static const int details[][OQ_CAP-OQ_ADVANCED] = {
    {0,0,0,0,0,0, 0,0,0,0,0},
    {2,1,1,2,2,2, 2,2,2,1,3}, // half-resolution haze, 85% scene with automatic TAA
    {2,2,2,2,2,2, 3,2,3,1,3}  // reflections and bounce, native scene with TAA
};
static_assert(COUNTOF(details) == OQ_TUNED);
void oq_set_detail(OqSettings& s, OqDetail detail) {
    if (detail < OQ_INHERIT || detail >= OQ_TUNED) return;
    for (int i = OQ_ADVANCED; i < OQ_CAP; ++i) s.values[i] = details[detail][i-OQ_ADVANCED];
    if (detail == OQ_INHERIT) s.values[OQ_CAP] = 0;
}

OqDetail oq_detail(const OqSettings& s) {
    for (int n = 0; n < OQ_TUNED; ++n) {
        int i = OQ_ADVANCED;
        while (i < OQ_CAP && choice(i,s.values[i]) == details[n][i-OQ_ADVANCED]) ++i;
        if (i == OQ_CAP && (n || !choice(OQ_CAP,s.values[OQ_CAP]))) return (OqDetail)n;
    }
    return OQ_TUNED;
}

const char* oq_detail_name(const OqSettings& s) {
    static const char* const names[] = {"In game","Balanced","Cinematic","Custom"};
    static_assert(COUNTOF(names) == OQ_TUNED+1);
    return names[oq_detail(s)];
}

Str oq_visual_name(const OqSettings& s) {
    const char* base = oq_look_name(s);
    const char* name = oq_detail_name(s);
    if (str_eq(name,"In game") || str_eq(base,name)) return base;
    return str_eq(base,"In game") ? Str(name) : Str::fmt("%s + %s",base,name);
}

Str oq_option_args(const OqSettings& s, int i) {
    const char* args = OQ_OPTIONS[i].args[choice(i,s.values[i])];
    // The three experimental lights share a master switch. Send and check it
    // exactly once, and leave it alone when no effect explicitly needs it.
    if (i >= OQ_VOLUME && i <= OQ_BOUNCE && choice(i,s.values[i]) >= 2) {
        for (int j = OQ_VOLUME; j < i; ++j) if (choice(j,s.values[j]) >= 2) return args;
        return Str(" +set r_rendererModernQuality 1") + args;
    }
    return args;
}

const char* oq_unsupported() {
    if (!sys_os().is64 || !sys_os_at_least(6,1)) return "The openQ4 x64 client needs 64-bit Windows 7 or later.";
    return 0;
}

static bool present(const Str& path) {
    u64 bytes = 0;
    return fs_file_size(path.c(),&bytes) && bytes > 0;
}

// Read a short prefix only. Some builds have VERSION.txt instead of
// a Windows version resource. Display the numeric release, never its notes.
static Str package_version(const OqInstall& pkg) {
    Str path = path_join(pkg.dir.c(),"VERSION.txt"), text;
    u64 bytes = 0;
    if (fs_file_size(path.c(),&bytes) && bytes < 4096 && fs_read_text(path.c(),text)) {
        for (int i = 0; i < text.len(); ++i) {
            if (!is_digit(text[i])) continue;
            int start = i;
            int parts = 1;
            while (i < text.len()) {
                if (is_digit(text[i])) { i++; continue; }
                if (text[i] != '.' || i+1 >= text.len() || !is_digit(text[i+1])) break;
                ++parts;
                ++i;
            }
            if (parts == 3 && i-start <= 14) return text.sub(start,i-start);
        }
    }
    return q4_file_version(pkg.exe.c());
}

OqInstall oq_inspect(const char* folder) {
    OqInstall p;
    if (!folder || !*folder) { p.problem = "Choose the folder containing " OQ_CLIENT "."; return p; }
    Str dir = path_normalize(fs_full_path(folder).c());
    if (path_file(dir.c()).ieq("baseoq4")) dir = path_dir(dir.c());
    p.dir = dir;
    p.exe = path_join(dir.c(),OQ_CLIENT);
    p.client = present(p.exe);
    if (!p.client) {
        p.problem = present(path_join(dir.c(),"openQ4-client_arm64.exe")) ?
            "This build of Reborn supports the Windows x64 client only." :
            "Missing " OQ_CLIENT ". Select the extracted Windows x64 folder.";
        return p;
    }
    p.version = package_version(p);
    // Check package layout here. openQ4 performs its own checksum checks.
    static const char* const modules[] = {"OpenAL32.dll", "renderer-gl_x64.dll", "renderer-vk_x64.dll",
        "baseoq4\\game-sp_x64.dll","baseoq4\\game-mp_x64.dll","baseoq4\\mod.json"};
    static const char* const content[] = {"baseoq4\\pak0.pk4","baseoq4\\pak1.pk4","baseoq4\\pak2.pk4"};
    p.modules = p.content = true;
    auto require = [&](const char* file, bool& status) {
        if (present(path_join(dir.c(),file))) return;
        status = false;
        if (p.problem.empty()) p.problem = Str::fmt("Missing %s. Extract the full Windows x64 release.",file);
    };
    for (const char* file : modules) require(file,p.modules);
    for (const char* file : content) require(file,p.content);
    return p;
}

OqInstall oq_detect(const char* gameDir, const char* selectedDir) {
    // Recheck a folder the player picked, including a repaired installation
    // outside the standard locations. Prefer it over a second copy.
    OqInstall best = oq_inspect(selectedDir);
    if (best.ok()) return best;
    Vec<Str> dirs;
    const char* key = "Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\" OQ_CLIENT;
    HKEY roots[] = {HKEY_CURRENT_USER,HKEY_LOCAL_MACHINE};
    for (HKEY root : roots) for (int view = 64; view >= 32; view -= 32) {
        Str exe;
        if (reg_get_str(root,key,"",exe,view) && !exe.empty()) dirs.push(path_dir(exe.c()));
    }
    Str local = fs_known_folder(CSIDL_LOCAL_APPDATA);
    if (!local.empty()) dirs.push(path_join(local.c(),"Programs\\openQ4"));
    auto nearby = [&](const Str& parent) {
        if (parent.empty()) return;
        dirs.push(path_join(parent.c(),"openQ4"));
        dirs.push(path_join(parent.c(),"openq4-0.15.0-windows-x64"));
    };
    nearby(fs_exe_dir());
    if (gameDir && *gameDir) {
        nearby(Str(gameDir));
        nearby(path_dir(gameDir));
        dirs.push(Str(gameDir));
    }
    for (int i = 0; i < dirs.n; i++) {
        OqInstall found = oq_inspect(dirs[i].c());
        if (found.ok()) return found;
        if (found.client && !best.client) best = found;
    }
    return best;
}

Str oq_game_data(const Q4Install& game, bool* voices) {
    if (voices) *voices = false;
    if (!game.ok || game.dir.empty()) return "Choose your Quake 4 folder on Launcher first.";
    Str base = path_join(game.dir.c(),"q4base");
    for (int i = 1; i <= 22; ++i) {
        Str name = Str::fmt("pak%03d.pk4",i);
        if (!present(path_join(base.c(),name.c())))
            return Str::fmt("Missing q4base\\%s. Verify your Quake 4 game files or choose another game folder.",name.c());
    }
    if (voices) {
        Vec<Str> names;
        fs_list(base.c(),names,false);
        for (int i = 0; i < names.n; ++i) {
            Str name = names[i].lower();
            // zpak_english_01.pk4 and similar numbered patches contain
            // only updates. They cannot supply the original dialogue.
            if (!name.starts_with("zpak_") || !name.ends_with(".pk4") || name.len() <= 9) continue;
            if (is_digit(name[name.len()-5])) continue;
            if (present(path_join(base.c(),name.c()))) { *voices = true; break; }
        }
    }
    return Str();
}

Str oq_home(const char* dataDir) { return path_join(dataDir,"openQ4"); }

static bool valid_path(const Str& dir) {
    if (dir.len() < 3 || dir.len() >= MAX_PATH-24) return false;
    for (int i = 0; i < dir.len(); ++i) if ((u8)dir[i] < 32 || dir[i] == '"') return false;
    return true;
}

bool oq_command(const OqSettings& s, const Q4Install& retail, const char* dataDir, Str& cmd, Str& err) {
    err.clear();
    cmd.clear();
    if (!s.active || !retail.ok || !dataDir || !*dataDir || s.dir.empty()) {
        err = "Select the game and openQ4 folders first.";
        return false;
    }
    Str home = path_normalize(fs_full_path(oq_home(dataDir).c()).c());
    Str base = path_normalize(fs_full_path(retail.dir.c()).c());
    Str dir = path_normalize(fs_full_path(s.dir.c()).c());
    if (path_file(dir.c()).ieq("baseoq4")) dir = path_dir(dir.c());
    if (retail.dir.empty() || !valid_path(base) || !valid_path(home) || !valid_path(dir)) {
        err = "Check the paths and folder lengths for Quake 4, openQ4 and Reborn data.";
        return false;
    }
    if (path_ieq(home.c(),base.c()) || path_ieq(home.c(),dir.c()) ||
        path_is_under(home.c(),path_join(base.c(),"q4base").c()) ||
        path_is_under(home.c(),path_join(dir.c(),"baseoq4").c())) {
        err = "Keep Reborn's openQ4 profile separate from the game and engine folders.";
        return false;
    }
    // openQ4 0.15.0 reads its arguments as UTF-8 but opens files through the ANSI
    // code page, so only ASCII names the same folder in both.
    base = path_for_ascii(base.c());
    home = path_normalize(oq_home(path_for_ascii(fs_full_path(dataDir).c()).c()).c());
    if (!path_is_ascii(base.c()) || !path_is_ascii(home.c())) {
        err = "openQ4 can't open folders with accented or non-Latin letters. Keep Quake 4 and Reborn's data in plain folders.";
        return false;
    }
    // Avoid a terminal backslash escaping the closing quote for a drive root.
    if (base[base.len()-1] == '\\') base.p[base.len()-1] = '/';
    Str exe = path_join(dir.c(),OQ_CLIENT);
    cmd = Str::fmt("\"%s\" +set fs_basepath \"%s\" +set fs_homepath \"%s\" +set fs_savepath \"%s\"",
                   exe.c(),base.c(),home.c(),home.c());
    if (s.packs.active()) {
        Str cache = path_join(home.c(),"visuals");
        if (path_is_under(dir.c(),cache.c()) || path_is_under(base.c(),cache.c())) {
            err = "Keep the game and openQ4 installs outside the visual pack cache.";
            cmd.clear();
            return false;
        }
        cmd += Str::fmt(" +set fs_cachepath \"%s\"",cache.c());
    }
    for (int i = 0; i < OQ_COUNT; i++) cmd += oq_option_args(s,i);
    return true;
}

// With no autoexec in baseoq4, openQ4 can fall through to q4base's
// autoexec and execute the retail Settings Guard. Supply an independent
// file once. A player-edited openQ4 startup file is always left in place.
bool oq_prepare(const char* dataDir, Str& err) {
    Str dir = path_join(oq_home(dataDir).c(),"baseoq4");
    Str path = path_join(dir.c(),"autoexec.cfg");
    if (!fs_mkdirs(dir.c())) { err = "Could not create the openQ4 profile folder."; return false; }
    HANDLE file = CreateFileW(WBuf(path),GENERIC_WRITE,0,0,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,0);
    if (file == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_EXISTS && fs_exists(path.c())) return true;
        err = "Could not access the openQ4 startup file.";
        return false;
    }
    const char note[] = "// openQ4 startup settings for Quake 4 Reborn. Keep this file separate from retail autoexec.cfg.\r\n";
    DWORD n = 0;
    bool ok = WriteFile(file,note,sizeof(note)-1,&n,0) && n == sizeof(note)-1;
    CloseHandle(file);
    if (!ok) { fs_delete(path.c()); err = "Could not write the openQ4 startup file."; }
    return ok;
}

static bool write_queries(OqTest& test, Str& err) {
    Str script = oq_test_queries(test);
    if (script.empty()) return true;
    Str path = path_join(path_dir(test.log.c()).c(),(test.token + ".cfg").c());
    HANDLE file = CreateFileW(WBuf(path),GENERIC_WRITE,0,0,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,0);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD n = 0;
        bool ok = WriteFile(file,script.c(),script.len(),&n,0) && n == (DWORD)script.len();
        CloseHandle(file);
        if (ok) { test.queryPath = path; return true; }
        DeleteFileW(WBuf(path));
    }
    err = "Could not write the settings check in the test profile.";
    return false;
}

static bool start_client(const OqSettings& s, const Q4Install& retail, const char* library,
                         OqTest* test, PROCESS_INFORMATION& pi, Str& cmd, Str& err, const Str& options = Str()) {
    if (const char* why = oq_unsupported()) { err = why; return false; }
    if (q4_game_running() || q4_game_running(0,OQ_CLIENT)) { err = "A game session is already running."; return false; }
    OqInstall pkg = oq_inspect(s.dir.c());
    if (!pkg.ok()) { err = pkg.problem; return false; }
    typedef BOOL (WINAPI *BinaryTypeFn)(LPCWSTR, LPDWORD);
    BinaryTypeFn binaryType = sys_fn<BinaryTypeFn>("kernel32.dll","GetBinaryTypeW");
    DWORD type = 0;
    if (!binaryType || !binaryType(WBuf(pkg.exe),&type) || type != SCS_64BIT_BINARY) {
        err = "The openQ4 client is not a Windows x64 executable. Extract the full Windows x64 release.";
        return false;
    }
    err = oq_game_data(retail);
    if (!err.empty()) return false;
    const char* dataDir = test ? test->data.c() : library;
    if (!oq_command(s,retail,dataDir,cmd,err) || !oq_prepare(dataDir,err)) return false;
    bool dds = false;
    if (test && fs_exists(test->log.c()) && !DeleteFileW(WBuf(test->log))) {
        err = "Close the last test log and try again.";
        return false;
    }
    if (test && !write_queries(*test,err)) return false;
    if (!oq_mount(s.packs,dataDir,dds,err,library,test ? &test->paths : 0)) {
        if (test && !test->queryPath.empty()) DeleteFileW(WBuf(test->queryPath));
        return false;
    }
    if (dds) cmd += " +set image_usePrecompressedTextures 1";
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    if (test) {
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        cmd += oq_test_args(*test);
    }
    cmd += options;
    WBuf line(cmd);
    // The client directory is openQ4's content root. No retail DPI layers,
    // privilege changes, extra arguments, fs_devpath or config rewriting.
    if (!CreateProcessW(WBuf(pkg.exe),line.w,0,0,FALSE,0,0,WBuf(pkg.dir),&si,&pi)) {
        err = "Could not start openQ4. " + sys_error_text(GetLastError());
        if (test && !test->queryPath.empty()) DeleteFileW(WBuf(test->queryPath));
        if (s.packs.active()) oq_unmount(dataDir);
        return false;
    }
    CloseHandle(pi.hThread);
    return true;
}

bool oq_test_start(OqTest& t, const OqSettings& s, const Q4Install& retail, const char* dataDir) {
    if (t.process) return false;
    t = OqTest();
    t.draft = s;
    t.requested = s.packs.active() ? s.packs.ids.n : 0;
    t.data = path_join(path_for_ascii(dataDir).c(),"checks");
    t.log = path_join(oq_home(t.data.c()).c(),"baseoq4\\reborn-test.log");
    t.token = Str::fmt("Q4R_TEST_%u_%u",GetCurrentProcessId(),(unsigned)(sys_time()*1000));
    PROCESS_INFORMATION pi = {};
    Str cmd;
    if (!oq_command(s,retail,dataDir,cmd,t.note) ||
        !start_client(s,retail,dataDir,&t,pi,cmd,t.note)) {
        t.status = OQT_FAILED;
        return false;
    }
    t.start = sys_time();
    t.status = OQT_RUNNING;
    t.process = pi.hProcess;
    return true;
}

bool oq_benchmark(OqTest& t,const OqSettings& s,const Q4Install& retail,const char* dir,bool baseline) {
    if(t.process)return false;
    t=OqTest();
    t.draft=s;
    t.benchmark=true;
    t.requested=s.packs.active()?s.packs.ids.n:0;
    t.data=path_join(path_for_ascii(dir).c(),baseline?"capture\\original":"capture\\current");
    Str base=path_join(oq_home(t.data.c()).c(),"baseoq4");
    t.log=path_join(base.c(),"reborn-test.log");
    t.token=Str::fmt("Q4R_SHOT_%u_%u",GetCurrentProcessId(),GetTickCount());
    t.capture=path_join(base.c(),("screenshots\\"+t.token+".tga").c());
    PROCESS_INFORMATION pi={};
    Str cmd;
    if(!start_client(s,retail,dir,&t,pi,cmd,t.note)){
        t.status=OQT_FAILED;return false;
    }
    t.start=sys_time();
    t.status=OQT_RUNNING;
    t.process=pi.hProcess;
    return true;
}

bool oq_launch(const OqSettings& s, const Q4Install& retail, const char* dataDir,
               GameSession& session, Str& err, const Str& options) {
    if (session.process) { err = "A game session is already running."; return false; }
    PROCESS_INFORMATION pi = {};
    Str cmd;
    if (!start_client(s,retail,dataDir,0,pi,cmd,err,options)) return false;
    session.oqPacks = s.packs.active();
    session.cmdline = cmd;
    session.lostWords = 0;
    session.openQuote = false;
    q4_watch(session,pi.hProcess,pi.dwProcessId,false,true);
    return true;
}
