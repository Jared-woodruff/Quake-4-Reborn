#include "game/q4launch.h"
#include "core/fs.h"
#include "core/log.h"
#include "core/sys.h"
#include <shellapi.h>

// ------------------------------------------------------------ borderless
struct FindCtx { DWORD pid; HWND found; };

static BOOL CALLBACK find_game_window(HWND h, LPARAM lp) {
    FindCtx* c = (FindCtx*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != c->pid || !IsWindowVisible(h)) return TRUE;
    wchar_t cls[64];
    if (GetClassNameW(h, cls, COUNTOF(cls)) && str_from_wide(cls).ieq("QUAKE4")) { c->found = h; return FALSE; }
    RECT r;
    if (!c->found && GetWindowRect(h, &r) && r.right - r.left >= 640 && r.bottom - r.top >= 400) c->found = h;
    return TRUE;
}

static void make_borderless(GameSession* s) {
    FindCtx c = { s->pid, 0 };
    EnumWindows(find_game_window, (LPARAM)&c);
    if (!c.found) return;
    HWND h = c.found;
    LONG style = GetWindowLongW(h, GWL_STYLE);
    HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) return;
    RECT want = mi.rcMonitor, cur;
    GetWindowRect(h, &cur);
    const LONG frame = WS_CAPTION | WS_THICKFRAME | WS_BORDER | WS_DLGFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    bool styled = (style & frame) == 0;
    bool placed = cur.left == want.left && cur.top == want.top && cur.right == want.right && cur.bottom == want.bottom;
    if (styled && placed) return;
    SetWindowLongW(h, GWL_STYLE, (style & ~frame) | WS_POPUP);
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    SetWindowLongW(h, GWL_EXSTYLE, ex & ~(WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE));
    SetWindowPos(h, HWND_TOP, want.left, want.top, want.right - want.left, want.bottom - want.top,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
    InterlockedIncrement(&s->windowFixes);
}

static DWORD WINAPI monitor_thread(LPVOID arg) {
    GameSession* s = (GameSession*)arg;
    for (;;) {
        DWORD w = WaitForSingleObject(s->process, 200);
        if (w == WAIT_OBJECT_0 || w == WAIT_FAILED) break;
        if (s->stop) return 0;
        if (s->borderless) make_borderless(s);
    }
    DWORD code = 0;
    GetExitCodeProcess(s->process, &code);
    InterlockedExchange(&s->exitCode, (LONG)code);
    InterlockedExchange(&s->running, 0);
    return 0;
}

// ------------------------------------------------------------ launch
static const DWORD ELEVATION_REQUIRED = 740;   // ERROR_ELEVATION_REQUIRED (Vista+)

static void add_layers(Str& out, const char* list) {
    Str l(list);
    int i = 0;
    while (i < l.len()) {
        while (i < l.len() && (l[i] == ' ' || l[i] == '\t')) i++;
        int s = i;
        while (i < l.len() && l[i] != ' ' && l[i] != '\t') i++;
        if (i == s) break;
        Str t = l.sub(s, i - s);
        // "~" marks layers set on the Compatibility tab; RunAs* would undo RunAsInvoker
        if (t.eq("~") || t.lower().starts_with("runas")) continue;
        bool dup = false;
        for (int k = 0, n = out.len(); k < n && !dup;) {
            int e = k;
            while (e < n && out[e] != ' ') e++;
            if (out.sub(k, e - k).ieq(t.c())) dup = true;
            k = e + 1;
        }
        if (dup) continue;
        if (!out.empty()) out += " ";
        out += t;
    }
}

Str q4_invoker_layers(const char* current, const char* user) {
    Str out("RunAsInvoker");
    add_layers(out, current ? current : "");
    add_layers(out, user ? user : "");
    return out;
}

static BOOL start_process(const Str& cmdline, const Str& dir, DWORD flags, PROCESS_INFORMATION& pi) {
    STARTUPINFOW si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    WBuf wcmd(cmdline), wdir(dir);
    int cl = wstr_len(wcmd.c());
    wchar_t* cmdbuf = (wchar_t*)mem_alloc((cl + 1) * sizeof(wchar_t));   // CreateProcessW may write to it
    memcpy(cmdbuf, wcmd.c(), (cl + 1) * sizeof(wchar_t));
    BOOL ok = CreateProcessW(0, cmdbuf, 0, 0, FALSE, flags, 0, wdir, &si, &pi);
    DWORD le = ok ? 0 : GetLastError();
    mem_free(cmdbuf);
    SetLastError(le);
    return ok;
}

bool q4_create_process(const Q4Install& in, const Str& cmdline, bool dpiFix, DWORD flags,
                       PROCESS_INFORMATION& pi, DWORD& le, bool* asInvoker) {
    if (asInvoker) *asInvoker = false;
    // HighDpiAware: on scaled desktops (125%, 150% ...) Windows would otherwise
    // render the game at a virtual lower resolution and upscale it (blurry).
    // Respect the user's own compatibility settings on the exe if there are any.
    wchar_t oldLayer[512];
    DWORD oldLen = GetEnvironmentVariableW(L"__COMPAT_LAYER", oldLayer, COUNTOF(oldLayer));
    bool hadOld = oldLen && oldLen < COUNTOF(oldLayer);
    bool setLayer = dpiFix && sys_os_at_least(6, 0) && in.compatLayers.empty();
    if (setLayer) SetEnvironmentVariableW(L"__COMPAT_LAYER", L"HighDpiAware");
    bool changed = setLayer;

    BOOL ok = start_process(cmdline, in.dir, flags, pi);
    le = ok ? 0 : GetLastError();
    if (!ok && le == ELEVATION_REQUIRED && !in.runAsAdmin) {
        // Not the user's choice (that would be RUNASADMIN): Windows' list matches
        // the exe by name (PunkBuster in pb\ once needed the rights). Start it as
        // the user, as q4_user_file expects for protected installs.
        Str cur = setLayer ? Str("HighDpiAware") : (hadOld ? str_from_wide(oldLayer) : Str());
        Str layers = q4_invoker_layers(cur.c(), in.compatLayers.c());
        SetEnvironmentVariableW(L"__COMPAT_LAYER", WBuf(layers));
        changed = true;
        ok = start_process(cmdline, in.dir, flags, pi);
        le = ok ? 0 : GetLastError();
        if (ok) {
            if (asInvoker) *asInvoker = true;
            log_write("Windows asked for administrator rights for Quake4.exe; started it without them (__COMPAT_LAYER=%s)", layers.c());
        }
    }
    if (changed) SetEnvironmentVariableW(L"__COMPAT_LAYER", hadOld ? oldLayer : 0);
    return ok != 0;
}

// ---------------------------------------------------------------- command line
// The game splits its command line with its lexer in "only strings" mode
// (idCmdArgs::TokenizeString and idLexer in the Doom 3 source): bytes up to
// ' ' are spaces, and so is every byte above 127 (char is signed); "//" and
// "/*" start comments; a quoted word runs to the same quote, and one that
// never closes ends the line; an unquoted word is its first byte, then
// letters, digits and _ - / \ : .
static bool cmd_name_char(int c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '_' || c == '-' || c == '/' || c == '\\' || c == ':' || c == '.';
}

// Spaces and comments, as idLexer::ReadWhiteSpace skips them; false at the end.
static bool cmd_skip_space(const signed char*& p) {
    for (;;) {
        while (*p && *p <= ' ') p++;
        if (!*p) return false;
        if (p[0] == '/' && p[1] == '/') {
            p++;
            do { p++; if (!*p) return false; } while (*p != '\n');
            continue;
        }
        if (p[0] == '/' && p[1] == '*') {
            p++;   // on the '*': a '/' right after it closes the comment ("/*/")
            for (;;) {
                p++;
                if (!*p) return false;
                if (*p == '/' && p[-1] == '*') break;
            }
            p++;
            if (!*p) return false;
            p++;   // the lexer steps over the byte after "*/" too
            if (!*p) return false;
            continue;
        }
        return true;
    }
}

// One token: its text (without quotes) in text/len; open when its quote
// never closes. False at the end.
static bool cmd_token(const signed char*& p, const signed char*& text, int& len, bool& open) {
    if (!cmd_skip_space(p)) return false;
    len = 0;
    open = false;
    if (*p == '"' || *p == '\'') {
        signed char q = *p++;
        text = p;
        while (*p && *p != q && *p != '\n') { p++; len++; }
        if (*p == q) p++;
        else open = true;
    } else {
        text = p;
        do { p++; len++; } while (cmd_name_char(*p));
    }
    return true;
}

int q4_cmdline_words(const char* args, int* keptOut, bool* openOut) {
    const int MAX_WORDS = 64, MAX_BYTES = 2048;   // MAX_COMMAND_ARGS, MAX_COMMAND_STRING
    const signed char* p = (const signed char*)(args ? args : "");
    int words = 0, kept = 0, bytes = 0;
    bool keeping = true, open = false;
    for (;;) {
        const signed char* text = 0;
        int len = 0;
        if (!cmd_token(p, text, len, open)) break;
        if (!open && len == 1 && text[0] == '$') {
            // "$ name" is one word: the value of the cvar name, which is empty
            // while the game reads its command line (no cvar exists yet); a
            // "$" at the end is dropped
            if (!cmd_token(p, text, len, open)) break;
            if (!open) len = 0;
        }
        words++;
        // the game stops at the first word that doesn't fit, or at a quote that never closes
        if (keeping && !open && kept < MAX_WORDS && bytes + len + 1 <= MAX_BYTES) { kept++; bytes += len + 1; }
        else keeping = false;
        if (open) break;
    }
    if (keptOut) *keptOut = kept;
    if (openOut) *openOut = open;
    return words;
}

int q4_launch_words(const char* args, int* kept, bool* openQuote) {
    return q4_cmdline_words(str_to_acp(args ? args : "").c(), kept, openQuote);
}

// Where the commands of args start: the game begins a console command at
// each word that starts with '+' and gives it the words up to the next
// (idCommonLocal::ParseCommandLine). Offsets of those words, quote included.
// '+', quotes and comment marks are ASCII, so they sit at the same places in
// the UTF-8 line and in the game's ANSI copy.
static void cmd_starts(const char* args, Vec<int>& out) {
    const signed char* base = (const signed char*)args;
    const signed char* p = base;
    for (;;) {
        if (!cmd_skip_space(p)) break;
        const signed char* start = p;
        const signed char* text = 0;
        int len = 0;
        bool open = false;
        if (!cmd_token(p, text, len, open)) break;
        if (!open && len == 1 && text[0] == '$') {   // "$ name": one word, the (empty) value
            if (!cmd_token(p, text, len, open)) break;
            continue;
        }
        if (len > 0 && text[0] == '+') out.push((int)(start - base));
        if (open) break;
    }
}

Str q4_launch_args(const Profile& p, const LaunchOptions& o, int* lostOut, bool* openOut) {
    Str a = q4_cmdline_args(p, o.extraArgs.c());
    if (o.borderless) a += " +set win_xpos 0 +set win_ypos 0";
    Str user = o.userArgs.trim();
    int lost = 0;
    bool open = false;
    if (!user.empty()) {
        Str all = a + " " + user;
        int kept = 0;
        int words = q4_launch_words(all.c(), &kept, &open);
        if (kept == words && !open) {
            a = all;
        } else {
            // The game would keep part of a command and still run it ("+set name"
            // without its value empties the cvar), so the user's words go only up
            // to the last command that reaches it whole.
            Vec<int> starts;
            cmd_starts(user.c(), starts);
            Str best = a;
            int bestWords = q4_launch_words(a.c());
            for (int i = 0; i < starts.n; i++) {
                if (starts[i] == 0) continue;
                Str t = a + " " + user.sub(0, starts[i]).trim();
                int k = 0;
                bool op = false;
                int w = q4_launch_words(t.c(), &k, &op);
                if (k < w || op) break;
                best = t;
                bestWords = w;
            }
            lost = rt_max(0, words - bestWords);
            a = best;
        }
    }
    if (lostOut) *lostOut = lost;
    if (openOut) *openOut = open;
    return a;
}

bool q4_launch(const Q4Install& in, const Profile& p, const LaunchOptions& o, GameSession& s, Str& err) {
    if (!in.ok || !fs_exists(in.exe.c())) { err = "Quake4.exe was not found."; return false; }
    if (q4_session_active(s)) { err = "Quake 4 is already running."; return false; }
    q4_session_close(s);

    int lost = 0;
    bool open = false;
    Str args = q4_launch_args(p, o, &lost, &open);
    s.cmdline = Str("\"") + in.exe + "\"" + args;
    s.lostWords = lost;
    s.openQuote = open;
    log_write("Launching (%d words): %s", q4_launch_words(args.c()), s.cmdline.c());
    if (open)
        log_write("Left out the extra arguments from the command with a quote that isn't closed: Quake 4 stops reading there");
    else if (lost > 0)
        log_write("Left out the last %d words of the extra arguments: Quake 4 keeps the first 64 words of its command line", lost);

    PROCESS_INFORMATION pi;
    DWORD le = 0;
    bool ok = q4_create_process(in, s.cmdline, o.dpiFix, 0, pi, le);

    HANDLE proc = 0;
    DWORD pid = 0;
    if (ok) {
        CloseHandle(pi.hThread);
        proc = pi.hProcess;
        pid = pi.dwProcessId;
    } else if (le == ELEVATION_REQUIRED) {
        // "Run as administrator" is set on the exe, or starting it as the user failed
        WBuf wexe(in.exe), wargs(args), wdir(in.dir);
        SHELLEXECUTEINFOW se;
        memset(&se, 0, sizeof(se));
        se.cbSize = sizeof(se);
        se.fMask = SEE_MASK_NOCLOSEPROCESS;
        se.lpVerb = L"runas";
        se.lpFile = wexe;
        se.lpParameters = wargs;
        se.lpDirectory = wdir;
        se.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&se) && se.hProcess) {
            proc = se.hProcess;
            typedef DWORD (WINAPI *GetPidFn)(HANDLE);
            GetPidFn gp = sys_fn<GetPidFn>("kernel32.dll", "GetProcessId");   // XP SP1+
            pid = gp ? gp(proc) : 0;
        } else {
            le = GetLastError();
        }
    }

    if (!proc) {
        wchar_t msg[512];
        msg[0] = 0;
        FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, 0, le, 0, msg, COUNTOF(msg), 0);
        err = Str::fmt("Could not start Quake4.exe: %s (error %u)", str_from_wide(msg).trim().c(), (unsigned)le);
        log_write("%s", err.c());
        return false;
    }
    q4_watch(s, proc, pid, o.borderless, false);
    return true;
}

void q4_watch(GameSession& s, HANDLE proc, DWORD pid, bool borderless, bool openQ4) {
    s.openQ4 = openQ4;
    s.process = proc;
    s.pid = pid;
    s.startTime = sys_time();
    s.running = 1;
    s.exitCode = 0;
    s.windowFixes = 0;
    s.stop = 0;
    s.borderless = borderless && pid != 0;
    DWORD tid;
    s.thread = CreateThread(0, 0, monitor_thread, &s, 0, &tid);
    log_write("%s started, pid %u%s", openQ4 ? "openQ4" : "Quake 4", (unsigned)pid, s.borderless ? " (borderless)" : "");
}

bool q4_session_active(const GameSession& s) { return s.process && s.running; }

void q4_session_close(GameSession& s) {
    if (s.thread) {
        if (s.running) InterlockedExchange(&s.stop, 1);
        WaitForSingleObject(s.thread, 2000);
        CloseHandle(s.thread);
        s.thread = 0;
    }
    if (s.process) { CloseHandle(s.process); s.process = 0; }
    s.running = 0;
}
