#include "game/q4install.h"
#include "core/fs.h"
#include "core/sys.h"
#include "core/log.h"
#include <tlhelp32.h>

static Str env_var(const wchar_t* name) {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(name, buf, COUNTOF(buf));
    if (n == 0 || n >= (DWORD)COUNTOF(buf)) return Str();
    return str_from_wide(buf, (int)n);
}

Str q4_file_version(const char* exe) {
    typedef DWORD (WINAPI *SizeFn)(LPCWSTR, LPDWORD);
    typedef BOOL (WINAPI *InfoFn)(LPCWSTR, DWORD, DWORD, LPVOID);
    typedef BOOL (WINAPI *QueryFn)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
    SizeFn gsize = sys_fn<SizeFn>("version.dll", "GetFileVersionInfoSizeW");
    InfoFn ginfo = sys_fn<InfoFn>("version.dll", "GetFileVersionInfoW");
    QueryFn query = sys_fn<QueryFn>("version.dll", "VerQueryValueW");
    if (!gsize || !ginfo || !query) return Str();
    WBuf w(exe);
    DWORD h = 0, sz = gsize(w, &h);
    if (!sz) return Str();
    void* data = mem_alloc(sz);
    Str r;
    if (ginfo(w, 0, sz, data)) {
        VS_FIXEDFILEINFO* fi = 0;
        UINT len = 0;
        if (query(data, L"\\", (void**)&fi, &len) && fi && len >= sizeof(VS_FIXEDFILEINFO)) {
            r = Str::fmt("%d.%d.%d", (int)HIWORD(fi->dwFileVersionMS), (int)LOWORD(fi->dwFileVersionMS),
                         (int)HIWORD(fi->dwFileVersionLS));
        }
    }
    mem_free(data);
    return r;
}

static bool is_protected(const char* dir) {
    if (!sys_os_at_least(6, 0)) return false;   // no UAC before Vista
    const wchar_t* vars[] = { L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramW6432", L"SystemRoot", L"ProgramData" };
    for (int i = 0; i < COUNTOF(vars); i++) {
        Str root = env_var(vars[i]);
        if (!root.empty() && path_is_under(dir, root.c())) return true;
    }
    return false;
}

void q4_set_compat(Q4Install& in, const char* user, const char* allUsers) {
    Str u = Str(user ? user : "").trim(), m = Str(allUsers ? allUsers : "").trim();
    in.compatLayers = (m.empty() || m.ieq(u.c())) ? u : u.empty() ? m : u + " " + m;
    in.runAsAdmin = str_ifind(in.compatLayers.c(), "RUNASADMIN") != 0;
}

static void read_compat(Q4Install& out) {
    // The values for all users are only in the 64-bit view of HKLM: a 32-bit
    // program's default view (WOW6432Node) has none of them
    const char* key = "Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers";
    Str user, all;
    reg_get_str(HKEY_CURRENT_USER, key, out.exe.c(), user, 64);
    reg_get_str(HKEY_LOCAL_MACHINE, key, out.exe.c(), all, 64);
    q4_set_compat(out, user.c(), all.c());
}

bool q4_validate(const char* dirIn, Q4Install& out, const char* source) {
    out = Q4Install();
    out.dir = path_normalize(dirIn);
    out.source = source;
    if (out.dir.empty() || !fs_dir_exists(out.dir.c())) { out.problem = "Folder not found."; return false; }
    out.exe = path_join(out.dir.c(), "Quake4.exe");
    if (!fs_exists(out.exe.c())) { out.problem = "Quake4.exe is not in this folder."; return false; }
    Str base = path_join(out.dir.c(), "q4base");
    if (!fs_dir_exists(base.c())) { out.problem = "The q4base folder is missing."; return false; }
    if (!fs_exists(path_join(base.c(), "pak001.pk4").c())) { out.problem = "q4base\\pak001.pk4 is missing: incomplete install."; return false; }
    out.version = q4_file_version(out.exe.c());
    // GOG's build reports 1.4.2.0 in its version resource but is the 1.4.3 release
    Str changes;
    if (fs_read_text(path_join(out.dir.c(), "CHANGES_14.txt").c(), changes) && changes.find("1.4.3") >= 0) out.version = "1.4.3";
    out.hasMP = fs_dir_exists(path_join(out.dir.c(), "q4mp").c());
    out.protectedDir = is_protected(out.dir.c());
    read_compat(out);
    out.ok = true;
    return true;
}

// ------------------------------------------------------------ detection
static void add_candidate(Vec<Q4Install>& out, const char* dir, const char* source) {
    if (!dir || !*dir) return;
    Str d = path_normalize(dir);
    for (int i = 0; i < out.n; i++) if (path_ieq(out[i].dir.c(), d.c())) return;
    Q4Install in;
    if (q4_validate(d.c(), in, source)) {
        log_write("Found Quake 4 (%s): %s, version %s", source, in.dir.c(), in.version.empty() ? "?" : in.version.c());
        out.push(mv(in));
    }
}

static bool name_is_quake4(const char* n) {
    if (str_ifind(n, "Reborn")) return false;
    return str_ifind(n, "Quake 4") || str_ifind(n, "Quake IV") || str_ifind(n, "Quake4");
}

static void detect_gog(Vec<Q4Install>& out) {
    const char* root = "SOFTWARE\\GOG.com\\Games";
    for (int view = 32; view <= 64; view += 32) {
        Vec<Str> ids;
        reg_subkeys(HKEY_LOCAL_MACHINE, root, ids, view);
        for (int i = 0; i < ids.n; i++) {
            Str key = Str::fmt("%s\\%s", root, ids[i].c());
            Str name, exeFile, path;
            reg_get_str(HKEY_LOCAL_MACHINE, key.c(), "gameName", name, view);
            reg_get_str(HKEY_LOCAL_MACHINE, key.c(), "exeFile", exeFile, view);
            if (!exeFile.ieq("Quake4.exe") && !name_is_quake4(name.c())) continue;
            if (reg_get_str(HKEY_LOCAL_MACHINE, key.c(), "path", path, view)) add_candidate(out, path.c(), "GOG");
        }
    }
}

static void steam_library_paths(const char* steam, Vec<Str>& libs) {
    libs.push(Str(steam));
    Str vdf;
    if (!fs_read_text(path_join(steam, "steamapps\\libraryfolders.vdf").c(), vdf)) return;
    // lines like:  "path"   "D:\\SteamLibrary"   (or old format "1"  "D:\\SteamLibrary")
    const char* s = vdf.c();
    while (*s) {
        const char* e = s;
        while (*e && *e != '\n') e++;
        Str line = Str(s, (int)(e - s)).trim();
        s = *e ? e + 1 : e;
        int q[4], nq = 0;
        for (int i = 0; i < line.n && nq < 4; i++) if (line[i] == '"') q[nq++] = i;
        if (nq < 4) continue;
        Str k = line.sub(q[0] + 1, q[1] - q[0] - 1);
        Str v = line.sub(q[2] + 1, q[3] - q[2] - 1);
        bool isPath = k.ieq("path") || (k.len() <= 3 && is_digit(k[0]));
        if (!isPath || v.len() < 3 || v[1] != ':') continue;
        // unescape "\\" -> "\"
        Str un;
        for (int i = 0; i < v.n; i++) { if (v[i] == '\\' && i + 1 < v.n && v[i + 1] == '\\') i++; un.append_char(v[i]); }
        libs.push(mv(un));
    }
}

static void detect_steam(Vec<Q4Install>& out) {
    Str steam;
    if (!reg_get_str(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", steam))
        reg_get_str(HKEY_LOCAL_MACHINE, "SOFTWARE\\Valve\\Steam", "InstallPath", steam);
    if (!steam.empty()) {
        Vec<Str> libs;
        steam_library_paths(path_normalize(steam.c()).c(), libs);
        for (int i = 0; i < libs.n; i++)
            add_candidate(out, path_join(libs[i].c(), "steamapps\\common\\Quake 4").c(), "Steam");
    }
    Str loc;
    const char* app = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 2210";
    if (reg_get_str(HKEY_LOCAL_MACHINE, app, "InstallLocation", loc, 64) || reg_get_str(HKEY_LOCAL_MACHINE, app, "InstallLocation", loc, 32))
        add_candidate(out, loc.c(), "Steam");
}

static void detect_uninstall(Vec<Q4Install>& out) {
    const char* root = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    HKEY hives[2] = { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER };
    for (int h = 0; h < 2; h++) {
        for (int view = 32; view <= 64; view += 32) {
            Vec<Str> keys;
            reg_subkeys(hives[h], root, keys, view);
            for (int i = 0; i < keys.n; i++) {
                Str key = Str::fmt("%s\\%s", root, keys[i].c());
                Str name;
                if (!reg_get_str(hives[h], key.c(), "DisplayName", name, view) || !name_is_quake4(name.c())) continue;
                Str loc;
                if (reg_get_str(hives[h], key.c(), "InstallLocation", loc, view) && !loc.empty()) {
                    add_candidate(out, loc.c(), "Registry");
                } else if (reg_get_str(hives[h], key.c(), "DisplayIcon", loc, view) && !loc.empty()) {
                    Str p = loc;
                    if (p[0] == '"') p = p.sub(1);
                    int c = p.find_char(',');
                    if (c >= 0) p.truncate(c);
                    int q = p.find_char('"');
                    if (q >= 0) p.truncate(q);
                    add_candidate(out, path_dir(p.c()).c(), "Registry");
                }
            }
        }
    }
    // retail installers
    const char* retail[][2] = {
        { "SOFTWARE\\id\\Quake 4", "InstallPath" }, { "SOFTWARE\\Activision\\Quake 4", "InstallPath" },
        { "SOFTWARE\\Activision\\Quake 4", "Install Path" }, { "SOFTWARE\\Raven Software\\Quake 4", "InstallPath" },
    };
    for (int i = 0; i < COUNTOF(retail); i++) {
        Str p;
        if (reg_get_str(HKEY_LOCAL_MACHINE, retail[i][0], retail[i][1], p, 32)) add_candidate(out, p.c(), "Registry");
    }
}

static void detect_folders(Vec<Q4Install>& out) {
    // the launcher sitting in (or below) the game folder
    Str exeDir = fs_exe_dir();
    add_candidate(out, exeDir.c(), "Folder");
    add_candidate(out, path_dir(exeDir.c()).c(), "Folder");

    static const char* const rel[] = {
        "GOG Games\\Quake 4", "GOG Games\\Quake IV", "GOG Galaxy\\Games\\Quake 4", "Games\\Quake 4", "Quake 4",
        "Program Files\\Quake 4", "Program Files (x86)\\Quake 4",
        "Program Files\\id Software\\Quake 4", "Program Files (x86)\\id Software\\Quake 4",
        "Program Files\\Activision\\Quake 4", "Program Files (x86)\\Activision\\Quake 4",
        "Program Files (x86)\\Steam\\steamapps\\common\\Quake 4", "Program Files\\Steam\\steamapps\\common\\Quake 4",
        "SteamLibrary\\steamapps\\common\\Quake 4",
    };
    wchar_t drives[256];
    DWORD n = GetLogicalDriveStringsW(COUNTOF(drives) - 1, drives);
    if (n == 0 || n >= COUNTOF(drives)) return;
    UINT oldMode = SetErrorMode(SEM_FAILCRITICALERRORS);   // no "insert disk" boxes
    for (const wchar_t* d = drives; *d; d += wstr_len(d) + 1) {
        if (GetDriveTypeW(d) != DRIVE_FIXED) continue;
        Str root = str_from_wide(d);
        for (int i = 0; i < COUNTOF(rel); i++) add_candidate(out, path_join(root.c(), rel[i]).c(), "Folder");
    }
    SetErrorMode(oldMode);
}

void q4_detect_all(Vec<Q4Install>& out) {
    out.clear();
    detect_gog(out);
    detect_steam(out);
    detect_uninstall(out);
    detect_folders(out);
}

// ------------------------------------------------------------ paths
Str q4_real_file(const Q4Install& in, const char* name, const char* game) {
    return path_join(path_join(in.dir.c(), game && *game ? game : "q4base").c(), name);
}

void q4_paks(const Q4Install& in, const char* sysLang, Vec<Str>& out) {
    out.clear();
    if (in.dir.empty()) return;
    Str base = path_join(in.dir.c(), "q4base");
    Vec<Str> files;
    fs_list(base.c(), files, false);
    Str lang = Str("zpak_") + ((sysLang && *sysLang) ? sysLang : "english");
    lang = lang.lower();
    for (int i = 0; i < files.n; i++) {
        Str l = files[i].lower();
        if (!l.ends_with(".pk4")) continue;
        if (l.starts_with("zpak_") && !l.starts_with(lang.c())) continue;   // another language
        out.push(path_join(base.c(), files[i].c()));
    }
    vec_sort(out, [](const Str& a, const Str& b) { return str_icmp(a.c(), b.c()) > 0; });
}

Str q4_user_file(const Q4Install& in, const char* name, const char* game) {
    Str real = q4_real_file(in, name, game);
    if (!in.protectedDir || in.runAsAdmin) return real;
    // started as administrator, the launcher passes that on to the game, and Windows redirects neither
    static const bool admin = [] { auto fn = sys_fn<BOOL (WINAPI*)()>("shell32.dll", "IsUserAnAdmin"); return fn && fn(); }();
    if (admin) return real;
    // %LOCALAPPDATA%\VirtualStore\<path without drive>
    Str local = env_var(L"LOCALAPPDATA");
    if (local.empty() || real.len() < 3 || real[1] != ':') return real;
    Str vs = path_join(path_join(local.c(), "VirtualStore").c(), real.c() + 3);
    if (fs_exists(vs.c())) return vs;
    if (fs_dir_writable(path_dir(real.c()).c())) return real;
    return vs;
}

// ------------------------------------------------------------ processes
bool q4_game_running(DWORD* pidOut, const char* exe) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (str_from_wide(pe.szExeFile).ieq(exe)) {
                found = true;
                if (pidOut) *pidOut = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

bool q4_openal_present(const Q4Install& in) {
    if (fs_exists(path_join(in.dir.c(), "OpenAL32.dll").c())) return true;
    // a 32-bit process sees SysWOW64 as System32, which is where the x86 runtime lives
    wchar_t sys[MAX_PATH];
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (n && n < MAX_PATH) {
        Str p = path_join(str_from_wide(sys).c(), "OpenAL32.dll");
        if (fs_exists(p.c())) return true;
    }
    return false;
}
