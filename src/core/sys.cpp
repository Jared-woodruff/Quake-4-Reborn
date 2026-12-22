#include "core/sys.h"
#include "core/fs.h"
#include <shlobj.h>
#include <shellapi.h>
#include <commdlg.h>

// ---------------------------------------------------------------- dynamic API
FARPROC sys_proc(const char* dll, const char* name) {
    WBuf wdll(dll);
    HMODULE m = GetModuleHandleW(wdll);
    if (!m) {
        // Load system DLLs by absolute path (no current-directory DLL planting).
        wchar_t sysdir[MAX_PATH];
        UINT n = GetSystemDirectoryW(sysdir, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return 0;
        Str full = path_join(str_from_wide(sysdir).c(), dll);
        m = LoadLibraryW(WBuf(full));
        if (!m) return 0;
    }
    return GetProcAddress(m, name);
}

// ---------------------------------------------------------------- OS version
static OsInfo g_os;
static bool g_osInit;

const OsInfo& sys_os() {
    if (g_osInit) return g_os;
    g_osInit = true;
    OSVERSIONINFOW vi;
    memset(&vi, 0, sizeof(vi));
    vi.dwOSVersionInfoSize = sizeof(vi);
    typedef LONG(WINAPI * RtlGetVersion_t)(OSVERSIONINFOW*);
    RtlGetVersion_t rgv = sys_fn<RtlGetVersion_t>("ntdll.dll", "RtlGetVersion");
    if (!rgv || rgv(&vi) != 0) GetVersionExW(&vi);
    g_os.major = (int)vi.dwMajorVersion;
    g_os.minor = (int)vi.dwMinorVersion;
    g_os.build = (int)vi.dwBuildNumber;
    typedef BOOL(WINAPI * IsWow64Process_t)(HANDLE, PBOOL);
    IsWow64Process_t iw = sys_fn<IsWow64Process_t>("kernel32.dll", "IsWow64Process");
    BOOL wow = FALSE;
    if (iw && iw(GetCurrentProcess(), &wow)) g_os.is64 = wow != FALSE;
    const char* name = "Windows";
    if (g_os.major == 5 && g_os.minor == 1) name = "Windows XP";
    else if (g_os.major == 5 && g_os.minor == 2) name = "Windows XP x64";
    else if (g_os.major == 6 && g_os.minor == 0) name = "Windows Vista";
    else if (g_os.major == 6 && g_os.minor == 1) name = "Windows 7";
    else if (g_os.major == 6 && g_os.minor == 2) name = "Windows 8";
    else if (g_os.major == 6 && g_os.minor == 3) name = "Windows 8.1";
    else if (g_os.major == 10) name = g_os.build >= 22000 ? "Windows 11" : "Windows 10";
    else if (g_os.major > 10) name = "Windows (newer)";
    g_os.name = Str::fmt("%s%s (build %d)", name, g_os.is64 ? " 64-bit" : " 32-bit", g_os.build);
    return g_os;
}

bool sys_os_at_least(int major, int minor) {
    const OsInfo& o = sys_os();
    return o.major > major || (o.major == major && o.minor >= minor);
}

// ---------------------------------------------------------------- registry
static REGSAM view_flags(int view) {
    if (!sys_os().is64) return 0;
    if (view == 32) return KEY_WOW64_32KEY;
    if (view == 64) return KEY_WOW64_64KEY;
    return 0;
}

static HKEY reg_open(HKEY root, const char* subkey, int view) {
    HKEY k = 0;
    if (RegOpenKeyExW(root, WBuf(subkey), 0, KEY_READ | view_flags(view), &k) != ERROR_SUCCESS) return 0;
    return k;
}

bool reg_get_str(HKEY root, const char* subkey, const char* value, Str& out, int view) {
    HKEY k = reg_open(root, subkey, view);
    if (!k) return false;
    DWORD type = 0, size = 0;
    WBuf wv(value);
    bool ok = false;
    if (RegQueryValueExW(k, wv, 0, &type, 0, &size) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && size < 64 * 1024) {
        wchar_t* buf = (wchar_t*)mem_allocz(size + 4);
        if (RegQueryValueExW(k, wv, 0, &type, (BYTE*)buf, &size) == ERROR_SUCCESS) {
            if (type == REG_EXPAND_SZ) {
                wchar_t exp[MAX_PATH * 2];
                DWORD n = ExpandEnvironmentStringsW(buf, exp, COUNTOF(exp));
                out = (n && n <= (DWORD)COUNTOF(exp)) ? str_from_wide(exp) : str_from_wide(buf);
            } else {
                out = str_from_wide(buf);
            }
            ok = true;
        }
        mem_free(buf);
    }
    RegCloseKey(k);
    return ok;
}

bool reg_get_dword(HKEY root, const char* subkey, const char* value, u32& out, int view) {
    HKEY k = reg_open(root, subkey, view);
    if (!k) return false;
    DWORD type = 0, v = 0, size = sizeof(v);
    bool ok = RegQueryValueExW(k, WBuf(value), 0, &type, (BYTE*)&v, &size) == ERROR_SUCCESS && type == REG_DWORD;
    if (ok) out = v;
    RegCloseKey(k);
    return ok;
}

bool reg_get_qword(HKEY root, const char* subkey, const char* value, u64& out, int view) {
    HKEY k = reg_open(root, subkey, view);
    if (!k) return false;
    DWORD type = 0, size = 8;
    u64 v = 0;
    bool ok = RegQueryValueExW(k, WBuf(value), 0, &type, (BYTE*)&v, &size) == ERROR_SUCCESS &&
              (type == REG_QWORD || (type == REG_BINARY && size == 8));
    if (ok) out = v;
    RegCloseKey(k);
    return ok;
}

bool reg_subkeys(HKEY root, const char* subkey, Vec<Str>& out, int view) {
    out.clear();
    HKEY k = reg_open(root, subkey, view);
    if (!k) return false;
    wchar_t name[256];
    for (DWORD i = 0;; i++) {
        DWORD len = COUNTOF(name);
        if (RegEnumKeyExW(k, i, name, &len, 0, 0, 0, 0) != ERROR_SUCCESS) break;
        out.push(str_from_wide(name, (int)len));
    }
    RegCloseKey(k);
    return true;
}

// ---------------------------------------------------------------- display
bool sys_desktop_mode(DisplayMode& m) {
    DEVMODEW dm;
    memset(&dm, 0, sizeof(dm));
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsW(0, ENUM_CURRENT_SETTINGS, &dm)) return false;
    m.w = (int)dm.dmPelsWidth;
    m.h = (int)dm.dmPelsHeight;
    m.hz = (int)dm.dmDisplayFrequency;
    m.bpp = (int)dm.dmBitsPerPel;
    return true;
}

void sys_display_modes(Vec<DisplayMode>& out) {
    out.clear();
    DEVMODEW dm;
    memset(&dm, 0, sizeof(dm));
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(0, i, &dm); i++) {
        if (dm.dmBitsPerPel != 32) continue;
        if (dm.dmPelsWidth < 640 || dm.dmPelsHeight < 480) continue;
        bool dup = false;
        for (int k = 0; k < out.n; k++)
            if (out[k].w == (int)dm.dmPelsWidth && out[k].h == (int)dm.dmPelsHeight &&
                out[k].hz == (int)dm.dmDisplayFrequency) { dup = true; break; }
        if (dup) continue;
        DisplayMode& m = out.push();
        m.w = (int)dm.dmPelsWidth;
        m.h = (int)dm.dmPelsHeight;
        m.hz = (int)dm.dmDisplayFrequency;
        m.bpp = 32;
    }
    vec_sort(out, [](const DisplayMode& a, const DisplayMode& b) {
        if (a.w != b.w) return a.w < b.w;
        if (a.h != b.h) return a.h < b.h;
        return a.hz < b.hz;
    });
}

void sys_refresh_rates(int w, int h, Vec<int>& out) {
    out.clear();
    Vec<DisplayMode> modes;
    sys_display_modes(modes);
    for (int i = 0; i < modes.n; i++)
        if (modes[i].w == w && modes[i].h == h && modes[i].hz > 1) out.push(modes[i].hz);
}

// ---------------------------------------------------------------- CPU / RAM
static CpuRamInfo g_cpu;
static bool g_cpuInit;

const CpuRamInfo& sys_cpu_ram() {
    if (g_cpuInit) return g_cpu;
    g_cpuInit = true;
    Str name;
    if (reg_get_str(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString", name))
        g_cpu.cpu = name.trim();
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    g_cpu.cores = (int)si.dwNumberOfProcessors;
    MEMORYSTATUSEX ms;
    memset(&ms, 0, sizeof(ms));
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) g_cpu.ramMB = (int)(ms.ullTotalPhys >> 20);
    return g_cpu;
}

// ---------------------------------------------------------------- time
double sys_time() {
    static LARGE_INTEGER freq;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)freq.QuadPart;
}

Str sys_timestamp() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return Str::fmt("%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

Str sys_timestamp_file() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return Str::fmt("%04d%02d%02d-%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

u64 sys_filetime() {
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    return ((u64)f.dwHighDateTime << 32) | f.dwLowDateTime;
}

Str sys_format_filetime(u64 ft) {
    FILETIME f;
    f.dwLowDateTime = (DWORD)ft;
    f.dwHighDateTime = (DWORD)(ft >> 32);
    SYSTEMTIME utc, st;
    // FileTimeToLocalFileTime would use today's daylight saving time for a date in the other half of the year
    if (!FileTimeToSystemTime(&f, &utc) || !SystemTimeToTzSpecificLocalTime(0, &utc, &st)) return Str("?");
    return Str::fmt("%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
}

// ---------------------------------------------------------------- shell / DPI
UINT sys_dpi_for_window(HWND hwnd) {
    typedef UINT(WINAPI * GetDpiForWindow_t)(HWND);
    static GetDpiForWindow_t gdfw = sys_fn<GetDpiForWindow_t>("user32.dll", "GetDpiForWindow");
    if (gdfw && hwnd) {
        UINT d = gdfw(hwnd);
        if (d) return d;
    }
    typedef HRESULT(WINAPI * GetDpiForMonitor_t)(HMONITOR, int, UINT*, UINT*);
    static GetDpiForMonitor_t gdfm = sys_fn<GetDpiForMonitor_t>("shcore.dll", "GetDpiForMonitor");
    if (gdfm && hwnd) {
        UINT x = 0, y = 0;
        if (gdfm(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), 0, &x, &y) == S_OK && x) return x;
    }
    HDC dc = GetDC(0);
    UINT d = (UINT)GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(0, dc);
    return d ? d : 96;
}

void sys_shell_open(const char* pathOrUrl) {
    ShellExecuteW(0, L"open", WBuf(pathOrUrl), 0, 0, SW_SHOWNORMAL);
}

void sys_explore_select(const char* path) {
    Str args = Str("/select,\"") + path + "\"";
    ShellExecuteW(0, L"open", L"explorer.exe", WBuf(args), 0, SW_SHOWNORMAL);
}

static int CALLBACK browse_cb(HWND hwnd, UINT msg, LPARAM, LPARAM data) {
    if (msg == BFFM_INITIALIZED && data) SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data);
    return 0;
}

Str sys_error_text(DWORD code, const char* file) {
    wchar_t msg[512];
    msg[0] = 0;
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, 0, code, 0, msg, COUNTOF(msg), 0);
    Str t = str_from_wide(msg).trim();
    while (t.len() && t[t.len() - 1] == '.') t.truncate(t.len() - 1);
    for (int at = 0; (at = t.find("%1", at)) >= 0;) {           // some messages have a place for the file's name
        Str name = file;
        if (!at) name = name.sub(0, 1).upper() + name.sub(1);
        t = t.sub(0, at) + name + t.sub(at + 2);
        at += name.len();
    }
    return t.empty() ? Str::fmt("error %u", (unsigned)code) : t;
}

bool sys_browse_folder(HWND owner, const char* title, Str& out) {
    BROWSEINFOW bi;
    memset(&bi, 0, sizeof(bi));
    WBuf wt(title), winit(out);
    bi.hwndOwner = owner;
    bi.lpszTitle = wt;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    bi.lpfn = browse_cb;
    bi.lParam = out.empty() ? 0 : (LPARAM)winit.c();
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return false;
    wchar_t path[MAX_PATH];
    bool ok = SHGetPathFromIDListW(pidl, path) != 0;
    CoTaskMemFree(pidl);
    if (ok) out = str_from_wide(path);
    return ok;
}

bool sys_open_files(HWND owner, const char* title, const char* filterName, const char* filterSpec, Vec<Str>& out) {
    out.clear();
    // filter: "name\0spec\0All files\0*.*\0\0"
    WBuf wn(filterName), ws(filterSpec);
    Vec<wchar_t> filter;
    const wchar_t* parts[4] = { wn.c(), ws.c(), L"All files", L"*.*" };
    for (int i = 0; i < 4; i++) {
        for (const wchar_t* c = parts[i]; *c; c++) filter.push(*c);
        filter.push(0);
    }
    filter.push(0);
    const int cap = 32768;   // room for many names in one multi-select
    wchar_t* buf = (wchar_t*)mem_allocz(cap * sizeof(wchar_t));
    WBuf wt(title);
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.d;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = cap;
    ofn.lpstrTitle = wt;
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT;
    if (GetOpenFileNameW(&ofn)) {
        // one file: its full path; several: the folder, then each name, each null terminated
        Str first = str_from_wide(buf);
        const wchar_t* p = buf + wstr_len(buf) + 1;
        if (!*p) out.push(first);
        for (; *p; p += wstr_len(p) + 1) {
            Str name = str_from_wide(p);
            Str full = first;
            if (!full.ends_with("\\")) full += "\\";
            full += name;
            out.push(full);
        }
    }
    mem_free(buf);
    return out.n > 0;
}

bool sys_copy_to_clipboard(HWND owner, const char* utf8) {
    if (!OpenClipboard(owner)) return false;
    bool ok = false;
    WBuf w(utf8);
    int n = wstr_len(w.c()) + 1;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n * sizeof(wchar_t));
    if (h) {
        void* p = GlobalLock(h);
        if (p) {
            memcpy(p, w.c(), n * sizeof(wchar_t));
            GlobalUnlock(h);
            ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, h);
        }
        if (!ok) GlobalFree(h);
    }
    CloseClipboard();
    return ok;
}
