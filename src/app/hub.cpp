// Play hub state shared by Home, the hub's own page and session tracking.
#include "app/hub.h"
#include "core/fs.h"
#include "resource.h"

namespace hub {
State h;
Work work;
const char* const maps[] = {"airdefense1", "airdefense2", "hangar1",   "hangar2",  "mcc_landing", "mcc_1",
                            "convoy1",     "building_b",  "convoy2",   "convoy2b", "hub1",        "hub2",
                            "medlabs",     "walker",      "dispersal", "recomp",   "putra",       "waste",
                            "mcc_2",       "storage1",    "storage2",  "tram1",    "tram1b",      "process1",
                            "process2",    "network1",    "network2",  "core1",    "core2"};
const char* const levels[] = {"Air Defense Bunker",
                              "Air Defense Trenches",
                              "Hangar Perimeter",
                              "Interior Hangar",
                              "MCC Landing Site",
                              "Operation Advantage",
                              "Canyon",
                              "Perimeter Defense Station",
                              "Aqueducts",
                              "Aqueducts Annex",
                              "Nexus Hub Tunnels",
                              "Nexus Hub",
                              "Strogg Medical Facilities",
                              "Construction Zone",
                              "Dispersal Facility",
                              "Recomposition Center",
                              "Putrification Center",
                              "Waste Processing Facility",
                              "Operation Last Hope",
                              "Data Storage Terminal",
                              "Data Storage Security",
                              "Tram Hub Station",
                              "Tram Rail",
                              "Data Processing Terminal",
                              "Data Processing Security",
                              "Data Networking Terminal",
                              "Data Networking Security",
                              "Nexus Core",
                              "The Nexus"};
const int levelCount = COUNTOF(maps);
static_assert(COUNTOF(maps) == COUNTOF(levels));
Str data() {
    return q4r_paths().dir;
}
Str location(const char* sub) {
    return join(data(), sub);
}
Str folderKey() {
    return scope(app.inst, false, "");
}
Str scopeKey() {
    return scope(app.inst, app.oq.active, hub_mod());
}
Str playtime() {
    int t = app.ini.get_int("playtime", scopeKey().c());
    if (t < 60) return Str();     // a launcher that closes when the game starts can't tell
    return t < 3600 ? Str::fmt("%d min played", t / 60) : Str::fmt("%d h %02d min played", t / 3600, t / 60 % 60);
}
Str saveDir(bool backup, const Str& id) {
    if (backup) return join(location("Save backups"), scopeKey());
    if (app.oq.active) return join(oq_home(data().c()), "baseoq4\\savegames");
    // Use the game’s own writable location. The newest slot may be in a protected real directory.
    if (!slot(id)) return Str();
    Str file = "savegames\\" + id + ".save";
    return path_dir(q4_user_file(app.inst, file.c(), hub_mod().c()).c());
}
void notify(const Str& message, bool error) {
    app_toast(message.c(), error ? th::warn : th::good);
}
bool ready() {
    if (!app_writes_allowed()) return false;
    if (hub_busy() || app.copy.thread || app.packQueue.n || app.remaster || app.rmPendingPacks.n ||
        app.session.process || app.externalPlay) {
        notify("Finish the active session or library task first.", true);
        return false;
    }
    if (const char* why = app_packs_blocked(true)) {
        notify(why, true);
        return false;
    }
    return true;
}
void setMod(const Str& mod) {
    app.ini.set("playMod", folderKey().c(), mod.c());
    app_save_options();
    h.key.clear();
}
int mission(const Str& id) {
    for (int i = 0; i < levelCount; i++) {
        Str autosave = "autosave_game_" + Str(maps[i]);
        if (id.ieq(autosave.c()) || id.ieq((autosave + "_first").c()) || id.ieq((autosave + "_second").c())) return i;
    }
    return -1;
}
int reached() {
    for (const auto& save : h.saves)
        if (mission(save.id) >= 0) return mission(save.id);
    return -1;
}
Str progress() {
    int current = reached();
    return current < 0 ? Str() : Str::fmt("%02d / %02d   ", current + 1, levelCount) + levels[current];
}
void scanSaves() {
    h.key = scopeKey();
    h.nextScan = sys_time() + 15;
    h.saves.clear();
    if (!app.inst.ok) return;
    if (app.docs) docs_saves(h.saves);
    else scan(app.inst, data(), app.oq.active, hub_mod(), false, h.saves);
    for (auto& e : h.saves) {
        int i = mission(e.id);
        if (i >= 0) e.name = levels[i];
    }
}
static void scanDirectory(const char* which, Vec<Str>& list, const char* extension) {
    Vec<Str> files;
    list.clear();
    fs_list(which, files, false);
    for (const auto& file : files)
        if (path_ext(file.c()) == extension) {
            Str name = file.sub(0, file.len() - str_len(extension));
            if (slot(name)) list.push(name);
        }
    vec_sort(list, [](const Str& a, const Str& b) { return str_cmp(a.c(), b.c()) < 0; });
}
void refresh() {
    h.confirm = false;
    h.selected = 0;
    h.compare = -1;
    h.scroll = 0;
    h.engine = !app.docs ? oq_inspect(app.oq.dir.c()) : app.oq.dir.empty() ? OqInstall() : docs_engine();
    if (!app.copy.thread && !app.remaster && !work.thread) app_packs_refresh();
    h.mods.clear();
    h.loadedMod.clear();
    h.archive.clear();
    h.available = 0;
    if (!app.docs) fs_free_space(data().c(), &h.available);
    if (h.tab == MODS && !app.docs) archives(app.inst, h.archive);
    if (app.docs)
        docs_mod_folders(h.mods);
    else if (app.inst.ok)
        mod_folders_scan(app.inst, h.mods);
    h.mod = hub_mod();
    Str recent = app.ini.get("recent", folderKey().c());
    auto rank = [](const ModFolder& item) {
        return app.ini.get_int("recentOrder", scope(app.inst, false, item.folder).c());
    };
    vec_sort(h.mods, [&](const ModFolder& a, const ModFolder& b) {
        int x = rank(a), y = rank(b);
        return x != y ? x > y : str_icmp(a.title.c(), b.title.c()) < 0;
    });
    for (int i = 0; i < h.mods.n; i++)
        if (h.mods[i].folder.ieq((h.mod.empty() ? recent : h.mod).c())) h.selected = i + 1;   // 0 is the campaign
    if (h.tab != MODS) h.selected = 0;
    h.groups.clear();
    for (const auto& p : app.packs.packs) {
        int preset = -1;
        for (int i = 0; i < RM_PRESET_COUNT; i++)
            if (rm_generated_pack(p, i)) {
                preset = i;
                break;
            }
        int idx = -1;
        if (preset >= 0)
            for (int i = 0; i < h.groups.n; i++)
                if (h.groups[i].preset == preset) idx = i;
        if (idx < 0) {
            idx = h.groups.n;
            Group& group = h.groups.push();
            group.preset = preset;
            group.title = preset < 0 ? p.name : Str(rm_preset(preset).packName) + "  /  " + p.version;
        }
        h.groups[idx].ids.push(p.id);
    }
    scanSaves();
    if (h.tab == PROFILES) {
        if (app.docs) docs_profiles(h.profiles, h.profileNotes);
        else {
            scanDirectory(location("PlayProfiles").c(), h.profiles, ".q4r");
            h.profileNotes.clear();
            for (const Str& name : h.profiles) h.profileNotes.push(profileNote(name));
        }
    }
    if (app.docs) {   // only for the benchmark's own page: the remaster page shows these pictures too
        if (h.tab == BENCH) docs_benchmark(h.captures, h.samples);
        else for (int i = 0; i < 2; i++) { h.captures[i].clear(); h.samples[i] = Sample(); }
    }
    if (h.tab == SHOTS) {
        h.shots.clear();
        if (app.docs) docs_shots(h.shots);
        else scan(app.inst, data(), app.oq.active, h.mod, true, h.shots);
    }
    if (h.tab == SAVES) {
        h.backups.clear();
        Vec<Str> names;
        Str root = saveDir(true);
        scanDirectory(root.c(), names, ".save");
        for (auto& id : names) {
            Entry e;
            e.folder = root;
            e.name = e.id = id;
            e.path = join(root, id + ".save");
            e.image = join(root, id + ".tga");
            if (!fs_exists(e.image.c())) e.image = join(root, id + ".png");
            if (plain(e.path) && fs_file_info(e.path.c(), &e.time, 0)) h.backups.push(mv(e));
        }
        vec_sort(h.backups, [](const Entry& a, const Entry& b) { return a.time > b.time; });
    }
    if (!h.feed.n)
        h.feed.push(
            {"v0.15.0", "4359c85cf1500fbbd830ff0a75af655ccdff111ce010c5e48665e7e27cfc2219",
             "https://github.com/themuffinator/openQ4/releases/download/v0.15.0/openq4-0.15.0-windows-x64.zip"});
}
void selectMap() {
    h.lighting = rt_clamp(app.ini.get_int("mapLighting", maps[h.map]), 0, 3);
}
void choose(int tab) {
    bool first = h.edition < 0;
    h.tab = rt_clamp(tab, 0, (int)COUNT - 1);
    h.name.clear();
    h.source = 0;
    refresh();
    if (first) {
        h.edition = recommended();
        h.map = rt_max(0, reached());
    }
    selectMap();
}
int recommended() {
    if (app.esrganWhyNot || oq_unsupported()) return 0;
    int vram = app.sys.gpu.vramMB;
    bool large = app.sys.desktop.w > 3000 || app.sys.desktop.h > 1800;
    return vram >= (large ? 12288 : 8192) ? 2 : vram && vram < 4096 ? 0 : 1;
}
bool supported() {
    return h.engine.ok() && !h.engine.version.empty() && !newer("0.15.0", h.engine.version) &&
           newer(h.engine.version, "0.0.0");
}
bool complete(const Group& group, int scale) {
    if (!group.ids.n || group.preset < 0) return false;
    const auto& pr = rm_preset(group.preset);
    for (int i = 0; i < group.ids.n; i++) {
        Str id = group.ids.n == 1 ? Str(pr.packId) : Str::fmt("%s_%d", pr.packId, i + 1);
        int j = pack_find_id(app.packs, id.c());
        if (j < 0) return false;
        const auto& p = app.packs.packs[j];
        if (!rm_generated_pack(p, group.preset)) return false;
        Str expected =
            group.ids.n == 1 ? Str(pr.packName) : Str::fmt("%s (%d of %d)", pr.packName, i + 1, group.ids.n);
        if (p.name != expected) return false;
        if (scale && (p.version != Str::fmt("%dx", scale) || p.description.find("Real-ESRGAN") < 0 ||
                      (p.description.find("Finish:") >= 0 && p.description.find("Finish: Refined") < 0)))
            return false;
    }
    return true;
}
bool original();
static bool activate(const Vec<Str>& ids) {
    OqSettings s = app.oq;
    s.active = true;
    if (!h.wizardDir.empty() && path_ieq(s.dir.c(), h.wizardFrom.c())) s.dir = h.wizardDir;   // or another was connected
    if (!oq_inspect(s.dir.c()).ok()) {
        notify("Build finished. Connect the engine in Engine setup.", true);
        return false;
    }
    // Explicit renderer choices match the clear, low-haze cinematic capture.
    for (int i = 0; i < OQ_COUNT; i++)
        s.values[i] = 1;
    s.values[OQ_API] = 2;
    s.values[OQ_SHADOWS] = 2;
    s.values[OQ_OCCLUSION] = 4;
    s.values[OQ_SMAA] = 3;
    s.values[OQ_PARTICLES] = 2;
    s.values[OQ_SCALE] = 3;
    s.values[OQ_FILTER] = 3;
    s.values[OQ_VOLUME] = (h.building ? h.buildVolumes : h.volumes) ? 2 : 1;
    s.values[OQ_CAP] = s.values[OQ_SHARPNESS] = 0;
    s.packs.ids = ids;
    s.packs.enabled = ids.n > 0;
    Str err = oq_check_selection(s.packs, app.packs);
    if (!err.empty()) {
        notify(err, true);
        return false;
    }
    if (!app_apply_engine(s)) {
        notify("Could not save the remaster setup.", true);
        return false;
    }
    setMod("");
    notify("Remaster ready. Play openQ4 or run the benchmark to compare.");
    return true;
}
void wizard() {
    if (!ready()) return;
    if (!app.inst.ok) {
        notify("Locate Quake 4 on Home first.", true);
        return;
    }
    if (!h.edition) {
        h.confirm = false;
        original();
        return;
    }
    if (app.esrganWhyNot || oq_unsupported()) {
        notify(app.esrganWhyNot ? app.esrganWhyNot : oq_unsupported(), true);
        return;
    }
    if (!oq_game_data(app.inst).empty()) {
        notify(oq_game_data(app.inst), true);
        return;
    }
    h.wizardDir = h.wizardFrom = app.oq.dir;
    if (!supported()) {
        h.release = 0;
        h.wizardDir = join(location("Engines"), h.feed[0].tag);
        OqInstall pkg = oq_inspect(h.wizardDir.c());
        if (!pkg.ok()) {
            start(DOWNLOAD);
            h.wizardDownload = work.thread != 0;
            return;
        }
        if (!newer(pkg.version, "0.0.0") || newer("0.15.0", pkg.version)) {
            notify("Connect openQ4 0.15.0 or newer in Engines.", true);
            return;
        }
    }
    int scale = h.edition == 2 ? 4 : 2;
    for (auto& group : h.groups)
        if (group.preset == RM_EVERYTHING) {
            if (complete(group, scale)) {
                h.confirm = false;
                activate(group.ids);
                return;
            }
            if (!h.confirm || h.task != str_from_int(scale)) {
                h.task = str_from_int(scale);
                h.confirm = true;
                notify("This replaces the Everything pack you have. Press Replace and build to go ahead.", true);
                return;
            }
        }
    if (app.rmHasSaved) {
        notify("An unfinished build is safe in Mods. Resume or discard it there before starting a new one.", true);
        return;
    }
    if (h.available && h.available < (scale == 4 ? 32ull : 9ull) * 1024 * 1024 * 1024) {
        notify("Allow 32 GB free for Ultra or 9 GB for Reborn, including temporary files.", true);
        return;
    }
    if (app.esrganExe.empty()) {
        app_esrgan_download();
        h.pending = app.esrganDl.thread != 0;
        notify(h.pending ? "Downloading the verified Real-ESRGAN tool. Your build will start automatically."
                         : app.rmNotice.c(),
               !h.pending);
        return;
    }
    h.confirm = false;
    app.rmAI = true;
    app.rmScale = scale;
    app.rmStyle = RM_REFINED;
    app.rmPreset = RM_EVERYTHING;              // textures skipped in Material Studio stay skipped
    h.buildVolumes = h.volumes;
    if (const char* why = app_remaster_blocked()) {
        notify(why, true);
        return;
    }
    close_tool();
    app_go_to(P_MODS);
    app_remaster_start(false);
    h.building = app.remaster != 0;
}
} // namespace hub

using namespace hub;
bool hub_busy() {
    return h.test.process || (work.thread && work.job != CHECK) || h.pending;   // the check at start-up only reads GitHub
}
Str hub_mod() {
    if (!app.inst.ok || app.oq.active) return Str();
    Str mod = app.ini.get("playMod", folderKey().c());
    return modId(mod) ? mod : Str();
}
void hub_installed() {
    if (h.building && app.rmPendingPreset == RM_EVERYTHING) activate(app.rmPendingIds);
    h.building = false;
}
void hub_enter() {
    choose(h.tab);
}
void hub_open(int tab) {
    if (tool_modal()) close_tool();
    if (app.modal) return;                   // a question waits for its answer
    if (tab >= 0) h.tab = rt_clamp(tab, 0, (int)COUNT - 1);
    if (app.page == P_HUB) hub_enter();
    else app_go_to(P_HUB);
}
bool hub_offer(const Str& zip) {
    if (path_ext(zip.c()) != ".zip" || !app_writes_allowed()) return false;
    Bundle plan = inspect(app.inst, zip);
    if (!plan.full) return false;
    hub_open(MODS);
    h.offer = plan;
    return true;
}
void hub_started(bool oq, const Str& mod) {
    h.lastScope = scope(app.inst, oq, mod);
    if (!mod.empty() && modId(mod)) {
        int sequence = rt_clamp(app.ini.get_int("hub", "sequence"), 0, 2000000000) + 1;
        app.ini.set_int("hub", "sequence", sequence);
        app.ini.set_int("recentOrder", h.lastScope.c(), sequence);
        app.ini.set("recent", folderKey().c(), mod.c());
        app.ini.set_int("recentCount", h.lastScope.c(),
                        rt_clamp(app.ini.get_int("recentCount", h.lastScope.c()), 0, 2000000000) + 1);
        app_save_options();
    }
}
void hub_finished(double elapsed) {
    if (h.lastScope.empty()) return;
    int old = app.ini.get_int("playtime", h.lastScope.c());
    app.ini.set_int("playtime", h.lastScope.c(),
                    rt_clamp(old, 0, 2000000000) + (int)rt_clamp(elapsed, 0.0, 604800.0));
    app_save_options();
    h.lastScope.clear();
    h.key.clear();
}
Str hub_args(const char* save) {
    Str args;
    if (app.oq.active) {
        Str version = oq_inspect(app.oq.dir.c()).version;
        bool compatible = newer(version, "0.0.0") && !newer("0.15.0", version);
        int overlay = app.ini.get_int("hub", "overlay");
        if (overlay > 0) args += " +set com_showFPS 1";
        if (compatible && app.ini.has("hub", "overlay")) {
            if (!overlay) args += " +set com_showFPS 0";
            args += overlay == 2 ? " +set com_showFramePacing 1 +set r_showMemory 1"
                                 : " +set com_showFramePacing 0 +set r_showMemory 0";
        }
        Str map = h.activeMap;
        if (save && mission(save) >= 0) map = maps[mission(save)];
        if (compatible && !map.empty()) {
            int mode = app.ini.get_int("mapLighting", map.c());
            if (mode > 0) {
                if (mode == 3) args += " +set r_rendererModernQuality 1";
                args += OQ_OPTIONS[OQ_VOLUME].args[mode == 3 ? 2 : 1];
                args += OQ_OPTIONS[OQ_BLOOM].args[mode == 2 ? 2 : 1];
                args += OQ_OPTIONS[OQ_OCCLUSION].args[mode == 2 ? 2 : 4];
            }
        }
        if (compatible && !h.activeMap.empty()) {
            args += " +map game/" + h.activeMap;
            if (h.activeMap == "storage1" || h.activeMap == "process1") args += " first";
        }
    }
    if (save && slot(save)) args += Str(" +loadGame \"") + save + "\"";
    return args;
}
