// Network and archive work use snapshots. Only the UI thread commits engine and profile changes.
#include "app/hub.h"
#include "core/fs.h"
#include "core/net.h"
#include "core/sha256.h"
#include "resource.h"
namespace hub {
static DWORD WINAPI worker(void*) {
    Work& w = work;
    if (w.job == INSTALL) {
        if (!install(w.game, w.bundle, w.error) && w.error.empty()) w.error = "Could not install the mod.";
        return 0;
    }
    if (w.job == OVERLAPS) {
        w.overlap = conflicts(w.game, w.mod, w.packs);
        return 0;
    }
    if (!fs_mkdirs(w.root.c()) || !plain(w.root)) {
        w.error = "Check write access to the engine library.";
        return 1;
    }
    // downloads a crash or a power cut left behind: one launcher and one job run at a time
    Vec<Str> junk;
    fs_list(w.root.c(), junk, false);
    for (const Str& name : junk)
        if (name.starts_with("download-")) fs_delete(join(w.root, name).c());
    bool engine = w.job == DOWNLOAD;
    Str dest =
        join(w.root, Str::fmt("download-%u-%u", GetCurrentProcessId(), GetTickCount()) + (engine ? ".zip" : ".json"));
    Str url = engine
                  ? w.release.url
                  : Str(w.job == CHECK ? "https://api.github.com/repos/Jared-woodruff/Quake-4-Reborn/releases/latest"
                                       : "https://api.github.com/repos/themuffinator/openQ4/releases?per_page=8");
    u8 hash[32];
    u64 size = 0;
    if (!net_download(url.c(), dest.c(), &w.progress, &w.cancel, hash, &size, w.error,
                      engine ? (2ull << 30) : (4ull << 20)))
        return 1;
    if (engine) {
        if (sha256_hex(hash) != w.release.hash)
            w.error = "SHA-256 mismatch. The package was rejected.";
        else if (!w.cancel)
            clientZip(dest, w.target, w.error, &w.cancel);
    } else {
        Str json;
        if (size > 4 * 1024 * 1024 || !fs_read_text(dest.c(), json))
            w.error = "Could not read GitHub release information.";
        else if (w.job == RELEASES) {
            releases(json, w.feed);
            if (!w.feed.n) w.error = "No Windows x64 releases with SHA-256 digests were found.";
        } else {
            int i = json.find("\"tag_name\"");
            if (i >= 0) i = json.find_char(':', i);
            if (i >= 0) i = json.find_char('"', i);
            int j = i < 0 ? -1 : json.find_char('"', i + 1);
            Str tag = j < 0 ? Str() : json.sub(i + 1, j - i - 1);
            if (newer(tag, Q4R_VERSION_STR))
                w.newTag = tag;
            else if (!newer(tag, "0.0.0"))
                w.error = "The release version could not be read.";
        }
    }
    fs_delete(dest.c());
    return 0;
}
void start(Job job) {
    if (!app_writes_allowed() || hub_busy()) return;
    if (work.thread) {
        notify("Still looking for launcher updates. Try again in a moment.", true);
        return;
    }
    if ((job == INSTALL || job == DOWNLOAD || job == OVERLAPS) && !ready()) return;
    Work& w = work;
    w.job = job;
    w.game = app.inst;
    w.root = location("Engines");
    w.progress = 0;
    w.cancel = 0;
    w.feed.clear();
    w.error.clear();
    w.newTag.clear();
    w.bundle = h.offer;
    if (job == DOWNLOAD) {
        w.release = h.feed[h.release];
        w.target = join(w.root, w.release.tag);
        u64 free = 0;
        if (fs_free_space(data().c(), &free) && free < ((u64)3500 << 20)) {
            notify("Free 3.5 GB for download and extraction.", true);
            return;
        }
        if (fs_dir_exists(w.target.c())) {
            if (oq_inspect(w.target.c()).ok()) {
                notify("That version is already here. Press Use to switch to it.", true);
                return;
            }
            // files are missing: set it aside and download a complete copy
            if (!fs_move(w.target.c(), (w.target + Str::fmt("-damaged-%u", GetTickCount())).c())) {
                notify("The engine folder is damaged and in use. Close openQ4 and try again.", true);
                return;
            }
        }
    }
    if (job == OVERLAPS) {
        w.mod = h.selected > 0 && h.selected <= h.mods.n ? h.mods[h.selected - 1].folder : Str();   // 0 is the campaign
        w.packs = app.packs;
    }
    w.thread = CreateThread(0, 0, worker, 0, 0, 0);
    if (!w.thread) notify("Could not start a background task.", true);
}
static void finish() {
    Work& w = work;
    CloseHandle(w.thread);
    w.thread = 0;
    bool open = app.page == P_HUB && !app.modal, resume = h.wizardDownload && open && h.tab == WIZARD;
    h.wizardDownload = false;
    if (w.cancel) {
        notify("Download cancelled.", true);
        return;
    }
    if (!w.error.empty()) {
        if (w.job != CHECK || open) notify(w.error, true);
        return;
    }
    switch (w.job) {
    case DOWNLOAD:
        if (resume)
            wizard();
        else
            notify("openQ4 " + w.release.tag + " is downloaded and verified. Press Use to switch to it.");
        break;
    case RELEASES:
        h.feed = mv(w.feed);
        h.release = 0;
        notify("Windows x64 releases refreshed from GitHub.");
        break;
    case INSTALL:
        if (h.offer.source == w.bundle.source) h.offer = Bundle();   // not a ZIP dropped meanwhile
        refresh();
        if (h.tab == MODS)
            for (int i = 0; i < h.mods.n; i++)
                if (h.mods[i].folder.ieq(w.bundle.folder.c())) h.selected = i + 1;
        notify(w.bundle.update ? "Updated. The previous folder is in Reborn-archive."
                               : "Mod installed and verified.");
        break;
    case CHECK:
        h.newTag = w.newTag;
        if (!h.newTag.empty())
            notify("Reborn " + h.newTag + " is available. Play Hub > Engines has the link.");
        else if (open)
            notify("Your launcher is up to date.");
        break;
    case OVERLAPS: {
        auto& o = w.overlap;
        Str text = w.mod + ":  " + (o.count ? Str::fmt("%d shared path%s", o.count, o.count == 1 ? "" : "s") : Str("no shared paths")) +
                   (o.partial ? "  /  scan incomplete" : "");
        if (o.count) text += "   •   " + o.winner + " wins   /   " + o.path;
        notify(text, o.partial || o.count > 0);
        w.packs = PackLibrary();
        break;
    }
    default:
        break;
    }
}
// The game's tools get an 8.3 path when the folder has other characters, so a capture can lie under either.
static bool ourCapture(const Str& path) {
    return path_is_under(path.c(), location("capture").c()) ||
           path_is_under(path.c(), join(path_for_ascii(data().c()), "capture").c());
}
void benchmark() {
    if (!ready()) return;
    if (!supported()) {
        notify("Connect a compatible openQ4 client in Engines first.", true);
        return;
    }
    h.compareDraft = app.oq;
    h.compareDraft.active = true;
    OqSettings s = h.compareDraft;
    s.packs.enabled = false;
    oq_set_look(s, OQ_CLASSIC);
    s.values[OQ_API] = app.oq.values[OQ_API];
    for (int i = OQ_VOLUME; i <= OQ_TEMPORAL; i++)
        s.values[i] = 1;
    h.pass = 0;
    // Keep the previous pair visible until both new passes are valid.
    if (!h.pendingCapture.empty()) fs_delete(h.pendingCapture.c());   // from a run whose second pass failed
    h.pendingCapture.clear();
    h.pendingSample = Sample();
    if (!oq_benchmark(h.test, s, app.inst, data().c(), true)) notify(h.test.note, true);
}
static void pollBenchmark() {
    oq_test_poll(h.test);
    if (h.test.process) return;
    OqTest& t = h.test;
    if (t.status != OQT_OK || !fs_exists(t.capture.c())) {
        notify(t.status == OQT_OK ? "Capture unavailable. Check the benchmark log." : t.note.c(), true);
        return;
    }
    Str log;
    u64 size = 0;
    if (fs_file_size(t.log.c(), &size) && size <= 8 * 1024 * 1024) fs_read_text(t.log.c(), log);
    auto sample = timings(log);
    if (!sample.frames) {
        notify("No complete frame timings. Check the benchmark log.", true);
        return;
    }
    if (h.pass == 0) {
        h.pendingCapture = t.capture;
        h.pendingSample = sample;
        h.pass = 1;
        if (!oq_benchmark(h.test, h.compareDraft, app.inst, data().c(), false)) notify(h.test.note, true);
    } else {
        if (!plain(h.pendingCapture) || !h.pendingSample.frames) {
            notify("The first capture is unavailable. Run both passes again.", true);
            return;
        }
        for (const Str& old : h.captures)   // the pair this run replaces
            if (!old.empty() && ourCapture(old)) fs_delete(old.c());
        h.captures[0] = mv(h.pendingCapture);
        h.samples[0] = h.pendingSample;
        h.captures[1] = t.capture;
        h.samples[1] = sample;
        for (int i = 0; i < 2; i++) {
            auto& s = h.samples[i];
            Str key = i ? "current" : "classic";
            app.ini.set("benchmark", key.c(), h.captures[i].c());
            app.ini.set_int(key.c(), "average", s.average10);
            app.ini.set_int(key.c(), "slow", s.slow10);
            app.ini.set_int(key.c(), "fps", s.fps);
            app.ini.set_int(key.c(), "frames", s.frames);
        }
        app_save_options();
        notify("Benchmark complete. Move the divider to compare both captures.");
    }
}
// A quiet synthesized, seamless loop. The PCM buffer lives until PlaySound stops.
void audio() {
    typedef BOOL(WINAPI * PlayFn)(LPCWSTR, HMODULE, DWORD);
    bool on = app_writes_allowed() && app.ini.get_bool("hub", "music") && !app.minimized && app.focused &&
              !app.session.process && !h.test.process && app.running;
    if (on == h.playing) return;
    PlayFn play = sys_fn<PlayFn>("winmm.dll", "PlaySoundW");
    if (!play) return;
    if (!on) {
        play(0, 0, 0);
        h.playing = false;
        return;
    }
    if (!h.wave.n) {
        const int rate = 16000, n = rate * 16;
        h.wave.resize(44 + n * 2);
        u8* b = h.wave.d;
        auto word = [&](int pos, int v) {
            b[pos] = (u8)v;
            b[pos + 1] = (u8)(v >> 8);
        };
        auto dword = [&](int pos, int v) {
            word(pos, v);
            word(pos + 2, v >> 16);
        };
        dword(0, 0x46464952);
        dword(4, n * 2 + 36);
        dword(8, 0x45564157);
        dword(12, 0x20746d66);
        dword(16, 16);
        word(20, 1);
        word(22, 1);
        dword(24, rate);
        dword(28, rate * 2);
        word(32, 2);
        word(34, 16);
        dword(36, 0x61746164);
        dword(40, n * 2);
        static const float melody[] = {110, 130.8128f, 164.81f, 123.47f, 110, 98, 146.83f, 123.47f};
        for (int i = 0; i < n; i++) {
            float t = i / (float)rate, p = 6.2831853f * t, beat = (i % (2 * rate)) / (float)rate;
            float env = f_sin(1.5707963f * beat);
            float v = 900 * f_sin(55 * p) + 450 * f_sin(82.5f * p + f_sin(p / 8)) + 400 * f_sin(55.25f * p);
            v += env * env * 620 * f_sin(melody[i / (rate * 2)] * p);
            word(44 + i * 2, (int)v);
        }
    }
    h.playing = play((LPCWSTR)h.wave.d, 0, 1 | 2 | 4 | 8) != 0;
}
void restoreBenchmark() {
    Str files[2];
    Sample samples[2];
    for (int i = 0; i < 2; i++) {
        Str key = i ? "current" : "classic";
        Str path = app.ini.get("benchmark", key.c());
        if (!path.empty() && ourCapture(path) && plain(path) && fs_exists(path.c())) {
            files[i] = path;
            Sample& s = samples[i];
            s.average10 = app.ini.get_int(key.c(), "average");
            s.slow10 = app.ini.get_int(key.c(), "slow");
            s.fps = app.ini.get_int(key.c(), "fps");
            s.frames = app.ini.get_int(key.c(), "frames");
        }
    }
    if (!samples[0].frames || !samples[1].frames || path_ieq(files[0].c(), files[1].c())) return;
    for (int i = 0; i < 2; i++) {
        h.captures[i] = files[i];
        h.samples[i] = samples[i];
    }
}
} // namespace hub
using namespace hub;
bool hub_task(TaskInfo& t) {
    t.page = P_HUB;
    if (h.test.process) {
        t.title = h.pass ? "Benchmark, second run" : "Benchmark, first run";
        t.detail = h.pass ? "Your settings, played out of sight" : "Classic settings, played out of sight";
        t.tab = BENCH;
        t.cancelLabel = "Stop";
        t.cancel = [] {
            oq_test_poll(h.test, true);
            notify("Benchmark stopped.");
        };
        return true;
    }
    if (!work.thread || (work.job == CHECK && app.page != P_HUB)) return false;
    switch (work.job) {
    case DOWNLOAD:
        t.title = "Downloading openQ4 " + work.release.tag;
        t.part = work.progress / 1000.0f;
        t.detail = t.part < 1 ? "From GitHub. Its SHA-256 is checked before it is unpacked." : "Checking and unpacking";
        t.tab = h.wizardDownload ? WIZARD : ENGINES;
        t.cancel = [] { InterlockedExchange(&work.cancel, 1); };
        break;
    case INSTALL:
        t.title = (work.bundle.update ? "Updating " : "Installing ") + work.bundle.title;
        t.detail = "Copying and verifying its files";
        t.tab = MODS;
        break;
    case OVERLAPS:
        t.title = "Checking for conflicts";
        t.detail = "Comparing " + work.mod + " with your packs";
        t.tab = MODS;
        break;
    default:
        t.title = "Asking GitHub";
        t.detail = "Looking up the latest releases";
        t.tab = ENGINES;
    }
    return true;
}
void hub_tick() {
    if (!app_writes_allowed()) return;
    if (!h.autoChecked) {
        h.autoChecked = true;
        restoreBenchmark();
        if (app.ini.get_bool("hub", "updates")) start(CHECK);
    }
    if (work.thread && WaitForSingleObject(work.thread, 0) == WAIT_OBJECT_0) finish();
    if (h.test.process) pollBenchmark();
    if (h.pending && !app.esrganDl.thread) {
        h.pending = false;
        if (app.esrganExe.empty())
            notify("Real-ESRGAN could not be installed. Check Mods.", true);
        else if (app.page == P_HUB && !app.modal && h.tab == WIZARD)
            wizard();
        else
            notify("Real-ESRGAN installed. Return to Remaster to start your build.");
    }
    if (h.building && !app.remaster && !app.rmPendingPacks.n) h.building = false;
    audio();
}
void hub_shutdown() {
    app.running = false;
    if (h.test.process) oq_test_poll(h.test, true);
    if (work.thread) {
        InterlockedExchange(&work.cancel, 1);
        WaitForSingleObject(work.thread, INFINITE);
        CloseHandle(work.thread);
        work.thread = 0;
    }
    picturesEnd();
    audio();
}
