// remaster.cpp - the Mods page's texture remaster: getting Real-ESRGAN,
// starting and stopping a run (game/q4remaster) and putting the finished pack
// into the library. The page itself is drawn in pages.cpp.
#include "app/tools.h"
#include "app/hub.h"
#include "core/fs.h"
#include "core/log.h"
#include "core/net.h"
#include "core/sha256.h"

static const char* const DOCS_ESRGAN = "C:\\Users\\Player\\AppData\\Roaming\\Quake 4 Reborn\\tools\\realesrgan";

static Str work_dir() { return path_join(q4r_paths().dir.c(), "remaster"); }
static Str esrgan_home() { return path_join(q4r_paths().dir.c(), "tools\\realesrgan"); }

static void notice(const char* text, u32 col) {
    app.rmNotice = text;
    app.rmNoticeCol = col;
}

static void reload_saved() {
    app.rmHasSaved = false;
    app.rmSaved = RemasterSaved();
    if (app.docs) return;
    app.rmHasSaved = remaster_saved(work_dir().c(), app.rmSaved);
    if (!app.rmHasSaved || !app.rmSaved.packed) return;
    if (!app.rmSaved.packs.n) {   // every pack went into the library; only the work folder was left
        remaster_discard(work_dir().c());
        app.rmHasSaved = false;
        app.rmSaved = RemasterSaved();
    } else if (!app.remaster && !app.rmPendingPacks.n) {
        // packs made before the launcher closed (or while Quake 4 ran) still go into the library
        app.rmPendingPacks = app.rmSaved.packs;
        app.rmPendingIds = app.rmSaved.packIds;
        app.rmPendingPreset = app.rmSaved.preset;
    }
}

void app_remaster_init() {
    int p = rm_preset_find(app.ini.get("remaster", "preset", "weapons"));
    app.rmPreset = p < 0 ? RM_WEAPONS : p;
    app.rmScale = app.ini.get_int("remaster", "scale", 2) == 4 ? 4 : 2;
    app.rmStyle = rt_clamp(app.ini.get_int("remaster", "style"), 0, (int)RM_STRONG);
    rm_read_exclusions(app.ini, app.rmExcluded);
    if (app.docs) {
        app.rmStyle = RM_REFINED;
        app.rmExcluded.clear();
        app.rmAI = true;
        app.esrganDir = DOCS_ESRGAN;
        app.esrganExe = path_join(DOCS_ESRGAN, "realesrgan-ncnn-vulkan.exe");
        app.esrganOwn = true;
        app.rmPreset = RM_EVERYTHING;   // the README's picture shows the whole game being remastered
        return;
    }
    app.esrganWhyNot = esrgan_unsupported();
    Str dir = app.ini.get("remaster", "esrgan", "");
    Str exe, err;
    if (dir.empty() || !esrgan_check_dir(dir.c(), exe, err)) {
        dir = esrgan_home();
        if (!esrgan_check_dir(dir.c(), exe, err)) dir.clear(), exe.clear();
    }
    app.rmAI = !app.esrganWhyNot && app.ini.get_bool("remaster", "ai", !exe.empty());
    app.esrganDir = dir;
    app.esrganExe = exe;
    app.esrganOwn = !dir.empty() && dir.ieq(esrgan_home().c());
    reload_saved();
    if (app.rmHasSaved) log_write("remaster: an unfinished %s run waits (%d of %d textures)", rm_preset(app.rmSaved.preset).key,
                                  app.rmSaved.texturesDone, app.rmSaved.textures);
}

// ---------------------------------------------------------------- Real-ESRGAN
static DWORD WINAPI download_thread(LPVOID) {
    EsrganDownload& d = app.esrganDl;
    Str tools = path_join(q4r_paths().dir.c(), "tools");
    Str zip = path_join(tools.c(), "realesrgan-download.zip");
    u8 sha[32];
    u64 bytes = 0;
    Str err;
    bool ok = fs_mkdirs(tools.c());
    if (!ok) err = "The launcher's tools folder couldn't be made: " + sys_error_text(GetLastError()) + ".";
    if (ok) ok = net_download(ESRGAN_URL, zip.c(), &d.permille, &d.cancel, sha, &bytes, err, ESRGAN_ZIP_SIZE);
    Str hex = ok ? sha256_hex(sha) : Str();
    if (ok && bytes != ESRGAN_ZIP_SIZE) { ok = false; err = "The file that came isn't the expected one (its size is wrong)."; }
    if (ok && *ESRGAN_ZIP_SHA256 && !(hex == ESRGAN_ZIP_SHA256)) { ok = false; err = "The file that came isn't the expected one (its checksum is wrong)."; }
    if (ok) ok = esrgan_install_zip(zip.c(), esrgan_home().c(), err);
    fs_delete(zip.c());
    if (ok) log_write("remaster: Real-ESRGAN downloaded, %u bytes, SHA-256 %s", (unsigned)(u32)bytes, hex.c());
    else log_write("remaster: Real-ESRGAN download failed: %s", err.c());
    d.error = err;
    InterlockedExchange(&d.ok, ok ? 1 : 0);
    InterlockedExchange(&d.done, 1);
    return 0;
}

void app_esrgan_download() {
    EsrganDownload& d = app.esrganDl;
    if (app.docs || d.thread) return;
    if (!app_writes_allowed()) { notice("Nothing is downloaded in a test run.", th::warn); return; }
    if (app.esrganWhyNot) { notice(app.esrganWhyNot, th::warn); return; }
    u64 freeBytes = 0;
    fs_mkdirs(q4r_paths().dir.c());
    if (fs_free_space(q4r_paths().dir.c(), &freeBytes) && freeBytes < (200ull << 20)) {
        notice("There isn't enough free space for Real-ESRGAN: it needs about 200 MB on the drive with the launcher's data.", th::bad);
        return;
    }
    app.rmNotice.clear();
    d.permille = d.cancel = d.done = d.ok = 0;
    d.error.clear();
    DWORD tid;
    d.thread = CreateThread(0, 0, download_thread, 0, 0, &tid);
    if (!d.thread) { notice("The download couldn't be started.", th::bad); return; }
    log_write("remaster: downloading Real-ESRGAN from %s", ESRGAN_URL);
}

void app_esrgan_cancel() {
    if (app.esrganDl.thread) InterlockedExchange(&app.esrganDl.cancel, 1);
}

void app_esrgan_choose() {
    if (app.docs) return;
    Str dir;
    if (!sys_browse_folder(app.hwnd, "Choose the folder with realesrgan-ncnn-vulkan.exe", dir)) return;
    Str exe, err;
    if (!esrgan_check_dir(dir.c(), exe, err)) { notice(err.c(), th::bad); return; }
    app.rmNotice.clear();
    app.esrganDir = dir;
    app.esrganExe = exe;
    app.esrganOwn = dir.ieq(esrgan_home().c());
    app.ini.set("remaster", "esrgan", dir.c());
    app_save_options();
    log_write("remaster: Real-ESRGAN in %s", dir.c());
    app_toast("Real-ESRGAN is ready", th::good);
}

// ---------------------------------------------------------------- runs
bool app_remaster_status(RemasterStatus& st) {
    if (app.docs) {
        if (app.rmDocsStart < 0) return false;
        st = RemasterStatus();
        float t = (float)(sys_time() - app.rmDocsStart);
        st.phase = RM_WORKING;
        st.textures = 9100;   // Everything at 2x, part way
        st.texturesDone = rt_min(9100, 3814 + f_itrunc(t * 6.0f));
        st.aiMp = 1295;
        st.aiMpDone = rt_min(1295.0f, 516.0f + t);
        st.seconds = 1353 + t;
        st.eta = rt_max(0.0f, 1786 - t);
        return true;
    }
    if (!app.remaster) return false;
    remaster_status(app.remaster, st);
    return true;
}

const char* app_remaster_blocked(bool carryOn) {
    if (app.docs) return 0;
    // short: the page shows these as the Start row's hint
    if (!app_writes_allowed()) return "Not in a test run";
    bool ai = carryOn && app.rmHasSaved ? app.rmSaved.ai : app.rmAI;
    if (studio_stopping()) return "Closing the last preview";
    if (ai && app.esrganWhyNot) return app.esrganWhyNot;
    if (!app.inst.ok) return "Quake 4 wasn't found";
    if (carryOn && app.rmHasSaved && !path_ieq(app.rmSaved.game.c(), app.inst.dir.c())) return "Made from another Quake 4 folder";
    if (app.esrganDl.thread) return "Once Real-ESRGAN has downloaded";
    if (ai && app.esrganExe.empty()) return "Download Real-ESRGAN first";
    if (app.remaster) return "A remaster is running";
    if (app.rmPendingPacks.n) return "The last pack goes in first";
    return 0;
}

void app_remaster_start(bool carryOn) {
    if (app.docs) {
        if (app.rmDocsStart < 0) app.rmDocsStart = sys_time();
        return;
    }
    if (const char* why = app_remaster_blocked(carryOn)) { notice(why, th::warn); return; }
    if (!carryOn && app.rmHasSaved) {   // a new run would reuse or wipe the unfinished one's folder: ask first
        const RemasterSaved& sv = app.rmSaved;
        app_open_confirm("Start a new remaster",
            Str::fmt("The unfinished remaster (%s at %dx, %d of %d textures done) is deleted first. Carry on keeps it instead.",
                     rm_preset(sv.preset).label, sv.scale, sv.texturesDone, sv.textures).c(), "Start", CONFIRM_RESTART_REMASTER);
        return;
    }
    app.rmNotice.clear();
    RemasterOptions o = app_remaster_options(carryOn);
    app.rmRunPreset = o.preset;
    app.remaster = remaster_start(o);
    log_write("remaster: %s %s at %dx, %s, %s", carryOn ? "carrying on with" : "starting",
              rm_preset(o.preset).key, o.scale, rm_style(o.style), o.esrganExe.empty() ? "Lanczos" : "Real-ESRGAN");
}

RemasterOptions app_remaster_options(bool carryOn) {
    RemasterOptions o;
    o.gameDir = app.inst.dir;
    bool resume = carryOn && app.rmHasSaved;
    o.lang = resume && !app.rmSaved.lang.empty() ? app.rmSaved.lang : app.gameLang.empty() ? Str("english") : app.gameLang;
    o.workDir = work_dir();
    if (resume ? app.rmSaved.ai : app.rmAI) o.esrganExe = app.esrganExe;
    o.style = resume ? app.rmSaved.style : app.rmStyle;
    o.excluded = resume ? app.rmSaved.excluded : app.rmExcluded;
    o.preset = resume ? app.rmSaved.preset : app.rmPreset;
    o.scale = resume ? app.rmSaved.scale : app.rmScale;
    o.maxSize = resume ? app.rmSaved.maxSize : rm_max_size(o.scale);
    return o;
}

void app_remaster_start_over() {
    if (app.docs || app.remaster) return;
    remaster_discard(work_dir().c());
    reload_saved();
    log_write("remaster: the unfinished run was deleted for a new one");
    app_remaster_start(false);
}

void app_remaster_stop() {
    if (app.docs) { app.rmDocsStart = -1; return; }
    if (app.remaster) remaster_stop(app.remaster);
}

void app_remaster_discard() {
    if (!app.rmHasSaved && !app.docs) return;
    app_open_confirm("Discard remaster",
        "Delete the textures the unfinished remaster has made so far? Starting again redoes them.", "Discard", CONFIRM_DISCARD_REMASTER);
}

void app_remaster_discard_now() {
    if (app.docs || app.remaster) return;
    remaster_discard(work_dir().c());
    reload_saved();
    app_toast("The unfinished remaster was deleted", th::good);
}

// Finished packs into the library: each replaces the pack with its name, and
// parts left from an earlier run of the same kind go. A pack that can't be
// added stays in the work folder for Try again.
static void add_packs() {
    // Check all incoming parts and name collisions before replacing the
    // first one. A retry must see changes made outside the launcher.
    if (app.packs.root.empty()) pack_library_init(app.packs,q4r_paths().dir.c());
    pack_scan(app.packs,false);
    Vec<PackInfo> pending;
    Str err;
    for (const Str& path : app.rmPendingPacks) {
        PackInfo& info = pending.push();
        int replace = -1;
        if (pack_check_new(app.packs,path.c(),info,&replace,err)) {
            if (!rm_generated_pack(info,app.rmPendingPreset))
                err = "The finished file does not match this remaster.";
            else if (replace >= 0 && !rm_generated_pack(app.packs.packs[replace],app.rmPendingPreset))
                err = Str::fmt("A different pack uses %s. Move it out of Mods, then choose Try again.",app.packs.packs[replace].file.c());
            else continue;
        }
        notice(err.c(),th::bad);
        app.rmAddFailed = true;
        return;
    }
    for (const PackInfo& info : pending) {
        const Str& path = info.path;
        int replace = pack_find_id(app.packs,info.id.c());
        if (replace >= 0 && !rm_generated_pack(app.packs.packs[replace],app.rmPendingPreset)) {
            notice("The library changed. Check the existing pack and try again.",th::warn);
            app.rmAddFailed = true;
            return;
        }
        if (!pack_finish_add(app.packs, path.c(), info, replace >= 0, app.hwnd, err, true)) {
            notice(Str::fmt("The remastered pack couldn't be added to your packs. %s", err.c()).c(), th::bad);
            log_write("remaster: %s couldn't be added: %s", path.c(), err.c());
            app.rmAddFailed = true;
            return;
        }
        // a replaced pack keeps its place, but the new one is always on
        int idx = pack_find_id(app.packs, info.id.c());
        if (idx >= 0 && !app.packs.packs[idx].enabled && !pack_set_enabled(app.packs, idx, true, err))
            log_write("remaster: %s couldn't be switched on: %s", info.id.c(), err.c());
        app.rmPendingPacks.remove(0);
    }
    const RmPreset& pr = rm_preset(app.rmPendingPreset);
    for (int i = app.packs.packs.n - 1; i >= 0; i--) {
        const PackInfo& existing = app.packs.packs[i];
        if (!rm_generated_pack(existing,app.rmPendingPreset)) continue;
        Str id = existing.id;
        bool current = false;
        for (int k = 0; k < app.rmPendingIds.n; k++) if (app.rmPendingIds[k].ieq(id.c())) current = true;
        if (!current && !pack_remove(app.packs, i, app.hwnd, err)) log_write("remaster: old part %s stays: %s", id.c(), err.c());
    }
    remaster_discard(work_dir().c());
    int parts = app.rmPendingIds.n;
    Str name = parts <= 1 ? Str(pr.packName) : Str::fmt("%s (%d parts)", pr.packName, parts);
    app_toast(Str::fmt("\"%s\" was added to your packs", name.c()).c(), th::good);
    log_write("remaster: %s added to the library", name.c());
    hub_installed();
    app.rmPendingIds.clear();
    app.rmPendingPreset = -1;
    reload_saved();
}

void app_remaster_retry_add() {
    app.rmAddFailed = false;
    app.rmNotice.clear();
}

void app_remaster_update() {
    if (app.docs) return;
    EsrganDownload& d = app.esrganDl;
    if (d.thread && d.done) {
        WaitForSingleObject(d.thread, INFINITE);
        CloseHandle(d.thread);
        d.thread = 0;
        Str exe, err;
        if (d.ok && esrgan_check_dir(esrgan_home().c(), exe, err)) {
            app.esrganDir = esrgan_home();
            app.esrganExe = exe;
            app.esrganOwn = true;
            app.ini.set("remaster", "esrgan", app.esrganDir.c());
            app_save_options();
            app_toast("Real-ESRGAN is ready", th::good);
        } else if (d.cancel) {
            app_toast("The download was cancelled", th::warn);
        } else {
            notice(Str::fmt("Real-ESRGAN couldn't be downloaded. %s You can also get the Windows zip from its release page "
                            "(github.com/xinntao/Real-ESRGAN), unpack it and use Choose folder.",
                            (d.ok ? err : d.error).c()).c(), th::bad);
        }
    }
    if (app.remaster && remaster_finished(app.remaster)) {
        RemasterStatus st;
        remaster_status(app.remaster, st);
        remaster_free(app.remaster);
        app.remaster = 0;
        if (st.phase == RM_DONE) {
            app.rmPendingPacks = st.packs;
            app.rmPendingIds.clear();
            for (int i = 0; i < st.packs.n; i++) app.rmPendingIds.push(pack_make_id(st.packs[i].c()));
            app.rmPendingPreset = app.rmRunPreset;
            app.rmAddFailed = false;
            if (st.texturesFailed)
                notice(Str::fmt("%d texture%s couldn't be remastered and keep%s the game's own look. The launcher log names them.",
                                st.texturesFailed, st.texturesFailed == 1 ? "" : "s", st.texturesFailed == 1 ? "s" : "").c(), th::warn);
        } else if (st.phase == RM_FAILED) {
            notice(Str::fmt("The remaster stopped: %s", st.error.c()).c(), th::bad);
        } else {
            reload_saved();   // nothing is kept when it was stopped while it read the game's files
            app_toast(app.rmHasSaved ? "Remaster stopped. Carry on whenever you like." : "Remaster stopped", th::accent);
        }
        reload_saved();
    }
    // The engine dialog may be checking live links. Finish the job in the
    // background, then install it once the player has closed the dialog.
    if (app.rmPendingPacks.n && !app.rmAddFailed && !app.copy.thread && !app.modal &&
        !app_packs_blocked() && !app_packs_blocked(true)) add_packs();
}

void app_remaster_shutdown() {
    if (app.remaster) {
        log_write("remaster: stopping for the launcher to close");
        remaster_free(app.remaster);   // stops it; what is done is kept for next time
        app.remaster = 0;
    }
    if (app.esrganDl.thread) {
        InterlockedExchange(&app.esrganDl.cancel, 1);
        WaitForSingleObject(app.esrganDl.thread, 10000);
        CloseHandle(app.esrganDl.thread);
        app.esrganDl.thread = 0;
    }
}
