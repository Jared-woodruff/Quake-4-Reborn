// Inspect only the post-initialization diagnostics from this particular
// client. The startup log can include the command line and duplicate paths.
#include "game/openq4.h"
#include "core/fs.h"
#include "core/sys.h"

namespace {
void expected(const OqSettings& s, Vec<OqCheck>& settings) {
    settings.clear();
    // Derive comparisons from the same +set arguments used for Play.
    for (int i = OQ_SHADOWS; i < OQ_COUNT; ++i) {
        int v = s.values[i];
        if (v <= 0 || v >= OQ_OPTIONS[i].count) continue;
        Str args = oq_option_args(s,i);
        int pos = 0;
        while ((pos = args.find(" +set ",pos)) >= 0) {
            pos += 6;
            int space = args.find_char(' ',pos);
            if (space < 0) break;
            int end = args.find_char(' ',space+1);
            if (end < 0) end = args.len();
            settings.push({i,args.sub(pos,space-pos),args.sub(space+1,end-space-1)});
            pos = end;
        }
    }
}

void archive(OqTest& t, const Str& line, Vec<u8>& found) {
    int end = line.find(".pk4 (");
    if (end < 0 || !(line.ends_with(" files)") || line.ends_with(" file)"))) return;
    Str path = line.sub(0,end+4);
    Str name = path_file(path.c());
    if (!name.istarts_with("q4r_") || name.len() != 36) return;
    int index = t.paths.n - name.sub(4,3).to_int();
    if (index < 0 || index >= t.paths.n || found[index] ||
        !path_ieq(path.c(),t.paths[index].c())) return;
    if (index != t.seen) t.ordered = false;
    found[index] = 1;
    ++t.seen;
}
} // namespace

// openQ4 0.15.0 discards commands after the first 64. Batch only the
// readbacks so a full draft still reaches the completion marker and quit.
// All keys come from OQ_OPTIONS, never from user text or the client log.
Str oq_test_queries(OqTest& t) {
    expected(t.draft,t.checks);
    Str script;
    for (const OqCheck& item : t.checks) script += item.key + "\r\n";
    if(t.benchmark) {
        script += "wait 534\nset g_showHud 0\nscreenshot screenshots/"+t.token+".tga\n";
        script += "wait 16\necho Q4R_START\nset com_speeds 1\nwait 248\nset com_speeds 0\necho Q4R_END\n";
        script += "echo "+t.token+"\nquit\n";
    }
    return script;
}

Str oq_test_args(const OqTest& t) {
    if(t.benchmark) return Str(" +set r_hiddenWindow 1 +set r_fullscreen 0 +set r_borderless 0"
            " +set r_windowWidth 1280 +set r_windowHeight 720 +set win_viewlog 0 +set s_noSound 1"
            " +set logFile 1 +set logFileName reborn-test.log +set com_fixedTic 1 +set com_skipLoadingContinue 1"
            " +set g_autoSkipCinematics 0 +set r_swapInterval 0 +gfxInfo +path +devmap game/airdefense1 +wait 90 +exec ")+t.token+".cfg";
    Str args = " +set r_hiddenWindow 1 +set r_fullscreen 0 +set r_borderless 0"
               " +set r_windowWidth 960 +set r_windowHeight 540 +set win_viewlog 0 +set s_noSound 1"
               " +set logFile 2 +set logFileName reborn-test.log +gfxInfo +path";
    if (t.checks.n) args += " +exec " + t.token + ".cfg";
    return args + " +echo " + t.token + " +quit";
}

void oq_test_read(OqTest& t, const Str& log, DWORD code) {
    expected(t.draft,t.checks);
    t.seen = t.effects = t.matched = 0;
    t.initialized = t.completed = false;
    t.ordered = true;
    t.renderer.clear();
    t.device.clear();
    Vec<u8> found;
    found.resize(t.paths.n);
    int need[OQ_COUNT] = {}, got[OQ_COUNT] = {};
    bool search = false;
    for (int pos = 0; pos < log.len();) {
        int end = log.find_char('\n',pos);
        if (end < 0) end = log.len();
        Str line = log.sub(pos,end-pos).trim();
        pos = end+1;
        if (line == "--- Common Initialization Complete ---") t.initialized = true;
        if (!t.initialized || line.empty()) continue;
        if (!t.token.empty() && line == t.token) { t.completed = true; break; }
        if (line.starts_with("GL_RENDERER: ")) t.device = line.sub(13).trim();
        if (line.starts_with("Renderer API: requested=")) {
            int start = line.find(" active=");
            if (start >= 0) {
                start += 8;
                int space = line.find_char(' ',start);
                Str api = line.sub(start,space < 0 ? -1 : space-start);
                if (api == "vulkan") t.renderer = "Vulkan";
                if (api == "gl" || api == "gl-module") t.renderer = "OpenGL";
            }
        }
        if (line == "Current search path:") search = true;
        if (search && t.paths.n) archive(t,line,found);
        if (line[0] != '"') continue;
        search = false;
        int split = line.find("\" is:\"");
        if (split <= 1) continue;
        Str key = line.sub(1,split-1);
        int close = line.find_char('"',split+6);
        if (close < 0) continue;
        Str value = line.sub(split+6,close-split-6);
        for (OqCheck& s : t.checks) {
            if (s.reported || !s.key.ieq(key.c())) continue;
            s.actual = value;
            s.reported = true;
            break;
        }
    }
    // Each enabled lighting effect depends on the same master, even though
    // the launch command only needs to set and query it once.
    for (const OqCheck& check : t.checks) {
        if (check.lightingMaster()) {
            for (int i = OQ_VOLUME; i <= OQ_BOUNCE; ++i) {
                if (t.draft.values[i] < 2 || t.draft.values[i] >= OQ_OPTIONS[i].count) continue;
                ++need[i];
                if (check.matches()) ++got[i];
            }
        } else {
            ++need[check.option];
            if (check.matches()) ++got[check.option];
        }
    }
    Str missed;
    for (int i = OQ_SHADOWS; i < OQ_COUNT; ++i) {
        if (!need[i]) continue;
        ++t.effects;
        if (got[i] == need[i]) ++t.matched;
        else {
            if (!missed.empty()) missed += ", ";
            missed += OQ_OPTIONS[i].label;
        }
    }
    int api = t.draft.values[OQ_API];
    t.status = OQT_FAILED;
    if (code) t.note = Str::fmt("The client exited with code 0x%08X. Check the test log and try another renderer.",(unsigned)code);
    else if (!t.completed) t.note = "No complete startup report. Check the client version and test log.";
    else if (t.renderer.empty()) t.note = "The client started but did not report an active graphics API.";
    else {
        t.status = OQT_WARNING;
        if ((api == 2 && t.renderer != "Vulkan") || (api == 3 && t.renderer != "OpenGL"))
            t.note = Str::fmt("You selected %s. The engine started with %s.",OQ_OPTIONS[OQ_API].choices[api],t.renderer.c());
        else if (t.seen != t.requested) t.note = "Some selected archives are missing from the search path. Check Visual packs.";
        else if (t.device.empty()) t.note = "The client did not identify the graphics device. Check the log.";
        else if (!t.ordered) t.note = "The engine reported a different pack order. Check the search path in the log.";
        else if (!missed.empty()) t.note = "Could not confirm these settings in the client log. " + missed;
        else {
            t.status = OQT_OK;
            t.note = "The client started and closed cleanly. Select Apply in Engine setup to use these choices.";
        }
    }
}

void oq_test_poll(OqTest& t, bool stop) {
    if (!t.process) return;
    t.seconds = sys_time() - t.start;
    DWORD state = WaitForSingleObject(t.process,0);
    bool cancel = t.cancelled || (state == WAIT_TIMEOUT && (stop || t.seconds >= OQ_TEST_MINUTES * 60));
    if (cancel && !t.cancelled) {
        t.cancelled = true;
        t.stopped = stop;
        // Only the short-lived diagnostic process we created. Never locate
        // a process by name or terminate the normal Play session.
        typedef BOOL (WINAPI *TerminateFn)(HANDLE,UINT);
        TerminateFn terminate = sys_fn<TerminateFn>("kernel32.dll","TerminateProcess");
        if (terminate) terminate(t.process,ERROR_CANCELLED);
        state = WaitForSingleObject(t.process,1000);
    }
    if (state == WAIT_TIMEOUT) return;   // also a client that is still closing: a later poll cleans up
    DWORD code = 1;
    if (state == WAIT_OBJECT_0) GetExitCodeProcess(t.process,&code);
    CloseHandle(t.process);
    t.process = 0;
    t.hasLog = fs_exists(t.log.c());
    t.status = OQT_FAILED;
    if (state != WAIT_OBJECT_0) {
        t.note = "Could not confirm that the test closed. Close the client before trying again.";
        return;
    }
    if (!t.queryPath.empty()) DeleteFileW(WBuf(t.queryPath));
    if (cancel) {
        if (t.stopped) t.status = OQT_STOPPED;
        t.note = t.stopped ? "Test stopped. Your choices are still here." :
                        "Startup took longer than three minutes. Try a different renderer.";
    } else {
        Str log;
        u64 size = 0;
        if (fs_file_size(t.log.c(),&size) && size <= 8 * 1024 * 1024) fs_read_text(t.log.c(),log);
        oq_test_read(t,log,code);
    }
    if (t.requested && !oq_unmount(t.data.c())) {
        t.status = OQT_FAILED;
        t.note = "Check the test profile. Some temporary pack links could not be removed.";
    }
}
