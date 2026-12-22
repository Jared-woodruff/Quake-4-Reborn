// docs.cpp - the --docs screenshot mode: a made-up PC and Quake 4 install.
//
// README pictures are rendered with --docs so they come out the same on every
// machine, show nobody's hardware or player name, and contain no Quake 4
// artwork. Home uses the bundled illustration and settings use backdrop.cpp.
// No files are read from a game folder. The profile is
// the kind Quake 4 leaves behind: the in-game Video Quality option has reset
// the resolution and anti-aliasing, and the video memory misread has turned on
// texture downsizing, so the Optimize page has something to fix.
#include "app/app.h"
#include "app/hub.h"
#include "core/dds.h"
#include "core/fs.h"
#include "gfx/scene.h"

static const char* const DOCS_DIR = "C:\\GOG Games\\Quake 4";

static void docs_binds(Profile& p) {
    static const char* const B[][2] = {
        { "w", "_forward" }, { "s", "_back" }, { "a", "_moveleft" }, { "d", "_moveright" },
        { "SPACE", "_moveup" }, { "c", "_movedown" }, { "LEFTSHIFT", "_speed" },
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
    app.oq = OqSettings();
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
OqInstall docs_engine() {
    OqInstall p;
    p.dir = "C:\\Games\\openQ4";
    p.exe = path_join(p.dir.c(), OQ_CLIENT);
    p.version = "0.15.0";
    p.client = p.modules = p.content = true;
    return p;
}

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

// Made-up saves: a player twelve hours into the campaign.
void docs_saves(Vec<library::Entry>& out) {
    static const struct { const char* id; const char* name; int hours; } SAVES[] = {
        { "autosave_game_medlabs", "", 3 }, { "Before_the_medlabs", "Before the medlabs", 4 },
        { "autosave_game_hub2", "", 27 }, { "autosave_game_hub1", "", 29 }, { "autosave_game_convoy2b", "", 51 },
    };
    u64 now = sys_filetime();
    for (int i = 0; i < COUNTOF(SAVES); i++) {
        library::Entry& e = out.push();
        e.folder = "C:\\GOG Games\\Quake 4\\q4base\\savegames";
        e.id = SAVES[i].id;
        e.name = SAVES[i].name;
        e.path = path_join(e.folder.c(), (e.id + ".save").c());
        e.image = Str::fmt("docs:%d", i);
        e.time = now - (u64)SAVES[i].hours * 3600u * 10000000u;
    }
    if (!app.ini.has("playtime", hub::scopeKey().c())) app.ini.set_int("playtime", hub::scopeKey().c(), 45240);
}

void docs_shots(Vec<library::Entry>& out) {
    u64 now = sys_filetime();
    for (int i = 0; i < 12; i++) {
        library::Entry& e = out.push();
        e.folder = "C:\\GOG Games\\Quake 4\\q4base\\screenshots";
        e.id = Str::fmt("shot%05d", 12 - i);
        e.name = e.id;
        e.path = path_join(e.folder.c(), (e.id + ".tga").c());
        e.image = Str::fmt("docs:%d", (i * 5 + 3) % 12);
        e.time = now - (u64)(3 + i * 7) * 3600u * 10000000u;
    }
}

void docs_profiles(Vec<Str>& names, Vec<Str>& notes) {
    static const char* const SETUPS[][2] = {
        { "Campaign, everything on", "openQ4  \xC2\xB7  Enhanced  \xC2\xB7  Vulkan  \xC2\xB7  3 packs" },
        { "LAN night", "Quake 4  \xC2\xB7  1920 \xC3\x97 1080  \xC2\xB7  8x AA" },
        { "Old laptop", "Quake 4  \xC2\xB7  1024 \xC3\x97 768  \xC2\xB7  No AA" },
    };
    names.clear();
    notes.clear();
    for (const auto& s : SETUPS) {
        names.push(s[0]);
        notes.push(s[1]);
    }
}

// The page marks these numbers as a sample.
static const int BENCH_PICTURE = 100;
void docs_benchmark(Str* captures, library::Sample* samples) {
    static const library::Sample RUNS[] = { { 240, 212, 47, 61 }, { 240, 148, 68, 94 } };
    for (int i = 0; i < 2; i++) {
        captures[i] = Str::fmt("docs:%d", BENCH_PICTURE + i);
        samples[i] = RUNS[i];
    }
}

// Looks around the launcher's own freight bay stand in for the game.
void docs_picture(int which, Image& im) {
    SceneLook k;
    k.samples = 8;
    k.aniso = 16;
    k.alphaToCoverage = true;
    static const struct { int shot; float fov; } VIEWS[] = {
        { SHOT_DOOR, 84 }, { SHOT_BAY, 78 }, { SHOT_BARRIER, 90 }, { SHOT_CABLES, 84 }, { SHOT_FLOOR, 84 }, { SHOT_BAY, 100 },
        { SHOT_PANEL, 84 }, { SHOT_BAY, 60 }, { SHOT_DOOR, 104 }, { SHOT_BARRIER, 64 }, { SHOT_CABLES, 108 }, { SHOT_FLOOR, 110 },
    };
    int i = which % COUNTOF(VIEWS);
    k.shot = VIEWS[i].shot;
    k.fov = VIEWS[i].fov;
    k.sky = k.shot == SHOT_DOOR;
    k.decals = k.shot == SHOT_BARRIER;
    k.impacts = i == 2 ? 4 : 0;
    k.sparks = i == 2 || i == 5 ? 1.0f : 0;
    k.bolt = i == 1 ? 2 : 0;
    k.flash = i == 7 ? 2 : 0;
    k.brass = i == 9 ? 12 : 0;
    if (which >= BENCH_PICTURE) {   // one moment in both looks
        k = SceneLook();
        k.shot = SHOT_FLOOR;
        k.fov = 78;
        k.bolt = 2;
        bool plain = which == BENCH_PICTURE;
        k.samples = plain ? 1 : 16;
        k.aniso = plain ? 1 : 16;
        k.alphaToCoverage = !plain;
        k.texels = plain ? 128 : 512;
        k.specular = k.ambient = !plain;
    }
    dxt_init();
    scene_render(k, 1280, 720, im);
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

// Original, procedural samples for the guide. No game textures or player
// data enter documentation. Both sides use the same fictional design.
#include "core/resample.h"
void docs_materials(Vec<RmEntry>& list) {
    static const char* names[] = { "service_hatch", "service_hatch_local", "service_hatch_s",
        "conduit_03", "conduit_03_local", "airlock_seal", "airlock_bolts", "carbon_panels" };
    for (int i = 0; i < COUNTOF(names); ++i)
        list.push({Str::fmt("textures/foundry/%s.dds",names[i]), i % 3, 1024, 1024, 699176});
}

void docs_material_preview(const RmEntry& entry, int index, int style, RmComparison& sample) {
    sample.index = index;
    sample.style = style;
    sample.memory = entry.bytes - 128;
    Image& im = sample.result;
    im.alloc(entry.w,entry.h);
    Canvas c;
    c.bind(im);
    c.clear(rgba(20,24,23));
    for (int i = 0; i < 4; ++i) {
        float x = 256.0f*i;
        c.fill_chamfer_grad_v(RectF(x+5,20,246,984),17,rgba(115,118,111),rgba(45,54,50));
        c.stroke_chamfer(RectF(x+8,23,240,978),16,4,rgba(160,160,148));
    }
    RectF panel(94,267,836,490);
    c.shadow_rect(panel.inset(13),0,45,rgba(0,0,0,225));
    c.fill_chamfer_grad_v(panel,56,rgba(121,129,124),rgba(30,37,34),15);
    c.stroke_chamfer(panel,56,6,rgba(10,15,14),15);
    c.stroke_chamfer(panel.inset(10),51,3,rgba(177,178,162),15);
    RectF inset = panel.inset(49);
    c.fill_chamfer(inset,30,rgba(16,20,18),15);
    c.stroke_chamfer(inset,30,6,rgba(6,10,9),15);
    c.push_clip(inset.inset(34,11));
    for (int i = -2; i < 10; i++) {
        float x = 160.0f + 84*i;
        V2 a[] = {{x,322},{x+42,322},{x+90,388},{x+48,388}};
        c.fill_poly(a,4,rgba(202,124,32));
    }
    c.pop_clip();
    c.fill_chamfer_grad_v(RectF(147,383,730,304),32,rgba(117,119,105),rgba(35,46,40),15);
    c.fill_chamfer(RectF(205,429,614,208),23,rgba(11,15,14),15);
    for (int i = 0; i < 8; i++) {
        RectF l(231,443+i*23.0f,562,16);
        c.fill_chamfer_grad_v(l,5,rgba(101,108,95),rgba(26,29,27));
        c.fill_rect(RectF(l.x+7,l.y+1,l.w-14,1),rgba(171,172,156));
    }
    for (int i = 0; i < 4; i++) {
        float x = (i%2) ? 851.0f : 173.0f, y = (i/2) ? 643.0f : 423.0f;
        c.fill_circle(x,y,17,rgba(25,27,24));
        c.fill_circle(x,y-2,12,rgba(132,131,118));
        c.line(x-6,y+4,x+6,y-8,4,rgba(23,27,23));
    }
    c.fill_chamfer_grad_v(RectF(386,459,252,142),17,rgba(144,146,131),rgba(27,33,33));
    c.stroke_chamfer(RectF(386,459,252,142),17,5,rgba(14,17,14));
    c.fill_chamfer(RectF(398,471,228,118),10,rgba(38,46,40));
    draw_text_in(c,font_get(FACE_DISPLAY,49),RectF(398,471,228,84),"07",rgba(213,209,183),ALIGN_CENTER,7);
    RectF led(435,558,154,8);
    c.glow_rect(led,23,rgba(163,233,48,180));
    c.fill_rect(led,rgba(194,249,78));
    u32 seed = 2839;
    for (int i = im.px.n - 1; i >= 0; i--) {
        seed = seed * 1664525u + 1013904223u;
        u32& p = im.px[i];
        int noise = (int)(seed >> 27) - 16;
        if (entry.kind == MAT_NORMAL) {
            int dx = col_g(p)-col_g(im.px[rt_max(0,i-1)]);
            int dy = col_g(p)-col_g(im.px[rt_max(0,i-im.w)]);
            p = rgba(rt_clamp(128+dx,0,255),rt_clamp(128+dy,0,255),246);
        } else if (entry.kind == MAT_SPECULAR) p = rgba(col_g(p),col_g(p),col_g(p));
        else p = col_mul(p,1+noise*0.009f);
    }
    resample(im,512,512,RS_BOX,sample.original);
    rm_detail(im,entry.kind,style,2,false);
}
