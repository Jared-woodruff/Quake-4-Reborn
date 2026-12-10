// docs.cpp - the --docs screenshot mode: a made-up PC and Quake 4 install.
//
// README pictures are rendered with --docs so they come out the same on every
// machine, show nobody's hardware or player name, and contain no Quake 4
// artwork: the background is drawn in code (backdrop.cpp), crosshairs and mod
// folders are left out, and nothing is read from a game folder. The profile is
// the kind Quake 4 leaves behind: the in-game Video Quality option has reset
// the resolution and anti-aliasing, and the video memory misread has turned on
// texture downsizing, so the Optimize page has something to fix.
#include "app/app.h"
#include "core/fs.h"

static const char* const DOCS_DIR = "C:\\GOG Games\\Quake 4";

static void docs_binds(Profile& p) {
    static const char* const B[][2] = {
        { "w", "_forward" }, { "s", "_back" }, { "a", "_moveleft" }, { "d", "_moveright" },
        { "SPACE", "_moveup" }, { "c", "_movedown" }, { "SHIFT", "_speed" },
        { "UPARROW", "_forward" }, { "DOWNARROW", "_back" }, { "LEFTARROW", "_left" }, { "RIGHTARROW", "_right" },
        { "MOUSE1", "_attack" }, { "MOUSE2", "_zoom" }, { "r", "_impulse13" },
        { "MWHEELUP", "_impulse15" }, { "MWHEELDOWN", "_impulse14" }, { "f", "_impulse50" },
        { "1", "_impulse0" }, { "2", "_impulse1" }, { "3", "_impulse2" }, { "4", "_impulse3" },
        { "5", "_impulse4" }, { "6", "_impulse5" }, { "7", "_impulse6" }, { "8", "_impulse7" },
        { "9", "_impulse8" }, { "0", "_impulse9" }, { "-", "_impulse10" },
        { "TAB", "_impulse19" }, { "F5", "savegame quick" }, { "F9", "loadgame quick" },
        { "F12", "screenshot" }, { "PAUSE", "pause" }, { "t", "clientmessagemode" },
        { "y", "clientmessagemode 1" }, { "v", "_voicechat" },
    };
    Vec<KeyBind> v;
    for (int i = 0; i < COUNTOF(B); i++) { KeyBind k; k.key = B[i][0]; k.cmd = B[i][1]; v.push(k); }
    p.set_binds(v);
}

void docs_setup() {
    // ---- the install (never read: crosshairs, default binds and mods are skipped)
    Q4Install in;
    in.ok = true;
    in.dir = DOCS_DIR;
    in.exe = path_join(DOCS_DIR, "Quake4.exe");
    in.source = "GOG";
    in.version = "1.4.3";
    in.hasMP = true;
    app.inst = in;
    app.found.clear();
    app.found.push(in);
    app.gameLang = "english";

    // ---- the PC: a common mid-range gaming machine with a 1080p 144 Hz screen
    DisplayMode d;
    d.w = 1920; d.h = 1080; d.hz = 144; d.bpp = 32;
    app.sys.desktop = d;
    app.sys.modes.clear();
    static const int RES[][2] = { { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1152, 864 }, { 1280, 720 }, { 1280, 800 },
                                  { 1280, 960 }, { 1280, 1024 }, { 1366, 768 }, { 1440, 900 }, { 1600, 900 }, { 1680, 1050 }, { 1920, 1080 } };
    static const int HZ[] = { 60, 100, 120, 144 };
    for (int i = 0; i < COUNTOF(RES); i++)
        for (int k = 0; k < COUNTOF(HZ); k++) {
            DisplayMode m;
            m.w = RES[i][0]; m.h = RES[i][1]; m.hz = HZ[k]; m.bpp = 32;
            app.sys.modes.push(m);
        }
    GpuInfo& g = app.sys.gpu;
    g.ok = true;
    g.adapter = "NVIDIA GeForce GTX 1660 SUPER";
    g.vendor = "NVIDIA Corporation";
    g.renderer = "NVIDIA GeForce GTX 1660 SUPER/PCIe/SSE2";
    g.version = "4.6.0 NVIDIA 566.36";
    g.maxAniso = 16;
    g.maxSamples = 32;
    g.windowMsaa = 8;
    g.vramMB = 6144;
    app.sys.gpuKnown = true;
    app.sys.openal = true;

    // ---- launcher options: the defaults, guard on
    app.policy = POLICY_ASK;
    app.afterLaunch = AFTER_MINIMIZE;
    app.guardHook = true;
    app.dpiFix = true;
    app.animations = true;
    app.borderless = false;

    // ---- the profile: recommended settings, then what Quake 4 does to them
    app.profile = Profile();
    for (int i = 0; i < Q4_SETTING_COUNT; i++) {
        const Setting& st = Q4_SETTINGS[i];
        if (st.kind == SK_BUNDLE) continue;
        const char* v = (st.rec && *st.rec) ? st.rec : st.def;
        if (v && *v) app.profile.set(st.id, v);
    }
    DisplaySel ds;
    ds.w = 1024; ds.h = 768; ds.hz = 0; ds.mode = DM_FULLSCREEN;   // Video Quality: 4:3 ...
    q4_display_set(app.profile, ds);
    app.profile.set("r_multiSamples", "0");                          // ... and anti-aliasing off
    app.profile.set("image_downSize", "1");                          // the video memory misread
    app.profile.set("bse_rateLimit", "1");                           // a config from before 1.4.2
    app.profile.set("r_swapInterval", "0");
    app.profile.set("ui_name", "Marine");
    docs_binds(app.profile);
    app.welcomeCvars = 87;
    app.welcomeBinds = 36;
    docs_packs(app.packs);
}

// Made-up packs for the Mods page: names, authors and contents are invented.
void docs_packs(PackLibrary& lib) {
    pack_library_init(lib, "C:\\Users\\Player\\AppData\\Roaming\\Quake 4 Reborn");
    struct Sample { const char* id; const char* name; const char* ver; const char* author; const char* desc;
                    int mb, tex, mtr, snd, maps, other; bool dds, addon, on; };
    static const Sample P[] = {
        { "weapons_x4", "Weapon Textures x4", "1.0", "Remaster kit",
          "Every weapon texture at four times the size, with rebuilt normal maps.", 412, 1204, 0, 0, 0, 0, true, false, true },
        { "tram_hub", "Tram Hub", "1.1", "level_smith",
          "A small single-player map set between Data Networking and the Tram Hub.", 48, 120, 6, 14, 4, 9, false, true, true },
        { "facility_retexture", "Facility Retexture", "0.9", "mapper_jo",
          "New wall, floor and pipe textures for the Stroyent facility levels.", 286, 2310, 58, 0, 0, 3, true, false, true },
        { "classic_mg", "Classic Machinegun Sound", "1.0", "sfxguy",
          "A heavier machinegun sound.", 3, 0, 0, 6, 0, 0, false, false, false },
    };
    for (int i = 0; i < COUNTOF(P); i++) {
        const Sample& d = P[i];
        PackInfo& p = lib.packs.push();
        p.order = COUNTOF(P) - i;
        p.hasOrder = true;
        p.id = d.id;
        p.file = Str::fmt("%03d_%s.pk4", p.order, d.id);
        p.path = path_join(d.on ? lib.onDir.c() : lib.offDir.c(), p.file.c());
        p.name = d.name;
        p.version = d.ver;
        p.author = d.author;
        p.description = d.desc;
        p.size = (u64)d.mb << 20;
        p.enabled = d.on;
        p.addon = d.addon;
        p.dds = d.dds;
        p.normals = d.dds;   // both texture packs have normal maps
        p.readable = true;
        p.textures = d.tex;
        p.materials = d.mtr;
        p.sounds = d.snd;
        p.maps = d.maps;
        p.files = d.tex + d.mtr + d.snd + d.maps + d.other;
    }
    lib.scanned = true;
}

// Made-up mod folders for the Mods page: names and descriptions are invented.
void docs_mod_folders(Vec<ModFolder>& out) {
    struct Sample { const char* folder; const char* desc; int paks; };
    static const Sample M[] = {   // in title order, as the scan sorts them
        { "arenaremix", "Arena Remix\nEight multiplayer arenas rebuilt with new item layouts.", 3 },
        { "classichud", "Classic HUD\nA plainer heads-up display with the counters in the corners.", 1 },
        { "nightops", "Night Ops\nA six-map single-player campaign that picks up after the last level.", 2 },
    };
    out.clear();
    for (int i = 0; i < COUNTOF(M); i++) {
        ModFolder& m = out.push();
        m.folder = M[i].folder;
        m.description = M[i].desc;
        m.title = m.description.sub(0, m.description.find_char('\n'));
        m.paks = M[i].paks;
    }
}

const OsInfo& app_os() {
    if (!app.docs) return sys_os();
    static OsInfo o;
    o.major = 10; o.minor = 0; o.build = 19045; o.is64 = true;
    o.name = "Windows 10 64-bit (build 19045)";
    return o;
}

const CpuRamInfo& app_cpu_ram() {
    if (!app.docs) return sys_cpu_ram();
    static CpuRamInfo c;
    c.cpu = "Intel(R) Core(TM) i5-9600K CPU @ 3.70GHz";
    c.cores = 6;
    c.ramMB = 16384;
    return c;
}
