// sys.h - operating system queries. Every API newer than Windows XP is loaded
// dynamically (sys_proc) so the executable still starts on XP.
#pragma once
#include "rt/rt.h"

struct OsInfo {
    int major = 5, minor = 1, build = 0;
    bool is64 = false;          // 64-bit Windows (we are a WOW64 process)
    Str name;                   // "Windows 11", "Windows XP" ...
};
const OsInfo& sys_os();
bool sys_os_at_least(int major, int minor);

FARPROC sys_proc(const char* dll, const char* name);
template <class F> inline F sys_fn(const char* dll, const char* name) { return (F)sys_proc(dll, name); }

// Registry (values read as UTF-8). view: 0 = default, 32 or 64 = explicit view.
bool reg_get_str(HKEY root, const char* subkey, const char* value, Str& out, int view = 0);
bool reg_get_dword(HKEY root, const char* subkey, const char* value, u32& out, int view = 0);
bool reg_get_qword(HKEY root, const char* subkey, const char* value, u64& out, int view = 0);
bool reg_subkeys(HKEY root, const char* subkey, Vec<Str>& out, int view = 0);

// Display
struct DisplayMode { int w = 0, h = 0, hz = 0, bpp = 0; };
bool sys_desktop_mode(DisplayMode& m);
void sys_display_modes(Vec<DisplayMode>& out);         // unique w x h x hz, 32 bpp, sorted
void sys_refresh_rates(int w, int h, Vec<int>& out);   // for one resolution

// GPU probe. Creating an OpenGL context loads the whole display driver into the
// process, so the probe runs in a short-lived child process
// (Quake4Reborn.exe --probe-gpu <file>) and the launcher only reads the result.
struct GpuInfo {
    bool ok = false;
    Str adapter;                      // EnumDisplayDevices name (always available)
    Str vendor, renderer, version;    // from the OpenGL probe
    int maxAniso = 0, maxSamples = 0, vramMB = 0;
    // Most MSAA samples Quake 4 can get for its window: the highest of 16, 8, 4
    // and 2 for which wglChoosePixelFormatARB finds a format with the game's own
    // attributes (maxSamples is the render-buffer limit, often higher). If the
    // game asks for more, it cannot create its window and falls back to 640x480
    // without anti-aliasing. -1 = not probed (gpu.ini from launcher 1.0).
    int windowMsaa = -1;
};
const int GPU_PROBE_VERSION = 3;      // gpu.ini written by an older probe is probed again
Str  gpu_adapter_name();
int  gpu_probe_child_main(const char* outPath);
void gpu_probe_start(const char* outPath);
bool gpu_probe_poll(const char* outPath, GpuInfo& out);   // true once finished (ok or failed)

struct CpuRamInfo { Str cpu; int cores = 1; int ramMB = 0; };
const CpuRamInfo& sys_cpu_ram();

double sys_time();                 // seconds, high resolution
Str sys_timestamp();               // "2026-12-08 14:31:05"
Str sys_timestamp_file();          // "20261208-143105"
u64 sys_filetime();                // now, as files store it
Str sys_format_filetime(u64 ft);   // local time "2026-12-08 14:31"
Str sys_error_text(DWORD code, const char* file = "the file");     // Windows' message for an error code, without the final period

UINT sys_dpi_for_window(HWND hwnd);
void sys_shell_open(const char* pathOrUrl);
void sys_explore_select(const char* path);
bool sys_browse_folder(HWND owner, const char* title, Str& out);
// File-open dialog (several files may be picked). filterSpec like "*.pk4;*.zip".
bool sys_open_files(HWND owner, const char* title, const char* filterName, const char* filterSpec, Vec<Str>& out);
bool sys_copy_to_clipboard(HWND owner, const char* utf8);
