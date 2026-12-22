// gpu.cpp - OpenGL capability probe (runs in a child process, see sys.h).
#include "core/sys.h"
#include "core/fs.h"
#include "core/ini.h"
#include <gl/GL.h>

#define Q4R_GL_MAX_TEXTURE_MAX_ANISOTROPY 0x84FF
#define Q4R_GL_MAX_SAMPLES 0x8D57
#define Q4R_GL_GPU_MEM_TOTAL_NVX 0x9048
#define Q4R_GL_TEXTURE_FREE_MEMORY_ATI 0x87FC

// WGL_ARB_pixel_format / WGL_ARB_multisample
#define Q4R_WGL_DOUBLE_BUFFER_ARB 0x2011
#define Q4R_WGL_RED_BITS_ARB 0x2015
#define Q4R_WGL_GREEN_BITS_ARB 0x2017
#define Q4R_WGL_BLUE_BITS_ARB 0x2019
#define Q4R_WGL_ALPHA_BITS_ARB 0x201B
#define Q4R_WGL_DEPTH_BITS_ARB 0x2022
#define Q4R_WGL_STENCIL_BITS_ARB 0x2023
#define Q4R_WGL_SAMPLE_BUFFERS_ARB 0x2041
#define Q4R_WGL_SAMPLES_ARB 0x2042
typedef BOOL (WINAPI* ChoosePixelFormatArbFn)(HDC, const int*, const FLOAT*, UINT, int*, UINT*);

// The most MSAA samples a window can have, asked for the way the id Tech 4
// renderer asks when r_multiSamples > 1 (double buffered, 24-bit depth,
// 8-bit stencil, 8 bits per colour channel). 0 when the driver offers none.
static int window_msaa(HDC dc) {
    ChoosePixelFormatArbFn choose = (ChoosePixelFormatArbFn)wglGetProcAddress("wglChoosePixelFormatARB");
    if (!choose) return 0;   // the game then ignores r_multiSamples
    static const int COUNTS[] = { 16, 8, 4, 2 };
    for (int i = 0; i < COUNTOF(COUNTS); i++) {
        int attr[] = {
            Q4R_WGL_SAMPLE_BUFFERS_ARB, 1, Q4R_WGL_SAMPLES_ARB, COUNTS[i],
            Q4R_WGL_DOUBLE_BUFFER_ARB, TRUE, Q4R_WGL_STENCIL_BITS_ARB, 8, Q4R_WGL_DEPTH_BITS_ARB, 24,
            Q4R_WGL_RED_BITS_ARB, 8, Q4R_WGL_BLUE_BITS_ARB, 8, Q4R_WGL_GREEN_BITS_ARB, 8, Q4R_WGL_ALPHA_BITS_ARB, 8,
            0, 0,
        };
        FLOAT fattr[] = { 0, 0 };
        int pf = 0;
        UINT n = 0;
        if (choose(dc, attr, fattr, 1, &pf, &n) && n > 0 && pf > 0) return COUNTS[i];
    }
    return 0;
}

Str gpu_adapter_name() {
    DISPLAY_DEVICEW dd;
    memset(&dd, 0, sizeof(dd));
    dd.cb = sizeof(dd);
    for (DWORD i = 0; EnumDisplayDevicesW(0, i, &dd, 0); i++) {
        if (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) return str_from_wide(dd.DeviceString).trim();   // as Ini gives it back
        dd.cb = sizeof(dd);
    }
    return Str();
}

static bool has_ext(const char* list, const char* name) {
    if (!list) return false;
    int n = str_len(name);
    for (const char* p = list; (p = str_ifind(p, name)) != 0; p += n)
        if ((p == list || p[-1] == ' ') && (p[n] == ' ' || p[n] == 0)) return true;
    return false;
}

// Largest dedicated memory reported for any display adapter (Windows 10+
// writes a 64-bit value; older systems a 32-bit one). 0 when unknown.
static int registry_vram_mb() {
    const char* cls = "SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}";
    int best = 0;
    for (int i = 0; i < 8; i++) {
        Str key = Str::fmt("%s\\%04d", cls, i);
        u64 q = 0;
        u32 d = 0;
        if (reg_get_qword(HKEY_LOCAL_MACHINE, key.c(), "HardwareInformation.qwMemorySize", q, 64) ||
            reg_get_qword(HKEY_LOCAL_MACHINE, key.c(), "HardwareInformation.qwMemorySize", q)) {
            int mb = (int)(q >> 20);
            if (mb > best) best = mb;
        } else if (reg_get_dword(HKEY_LOCAL_MACHINE, key.c(), "HardwareInformation.MemorySize", d)) {
            int mb = (int)(d >> 20);
            if (mb > best) best = mb;
        }
    }
    return best;
}

int gpu_probe_child_main(const char* outPath) {
    Ini r;
    r.set("gpu", "ok", "0");
    r.set_int("gpu", "probe", GPU_PROBE_VERSION);
    r.set("gpu", "adapter", gpu_adapter_name().c());
    HINSTANCE inst = GetModuleHandleW(0);
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = inst;
    wc.lpszClassName = L"Q4R_GLProbe";
    wc.style = CS_OWNDC;
    RegisterClassW(&wc);
    HWND w = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP, 0, 0, 32, 32, 0, 0, inst, 0);
    HDC dc = w ? GetDC(w) : 0;
    PIXELFORMATDESCRIPTOR pfd;
    memset(&pfd, 0, sizeof(pfd));
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    int pf = dc ? ChoosePixelFormat(dc, &pfd) : 0;
    HGLRC rc = 0;
    if (pf && SetPixelFormat(dc, pf, &pfd)) rc = wglCreateContext(dc);
    if (rc && wglMakeCurrent(dc, rc)) {
        const char* vendor = (const char*)glGetString(GL_VENDOR);
        const char* renderer = (const char*)glGetString(GL_RENDERER);
        const char* version = (const char*)glGetString(GL_VERSION);
        const char* ext = (const char*)glGetString(GL_EXTENSIONS);
        r.set("gpu", "vendor", vendor ? vendor : "");
        r.set("gpu", "renderer", renderer ? renderer : "");
        r.set("gpu", "version", version ? version : "");
        int aniso = 0;
        if (has_ext(ext, "GL_EXT_texture_filter_anisotropic")) {
            GLfloat a = 0;
            glGetFloatv(Q4R_GL_MAX_TEXTURE_MAX_ANISOTROPY, &a);
            aniso = (int)a;
        }
        int samples = 0;
        int major = version ? parse_int(version, 1) : 1;
        if (major >= 3 || has_ext(ext, "GL_EXT_framebuffer_multisample")) {
            GLint s = 0;
            glGetIntegerv(Q4R_GL_MAX_SAMPLES, &s);
            samples = (int)s;
        } else if (has_ext(ext, "GL_ARB_multisample")) {
            samples = 4;
        }
        int vram = 0;
        if (has_ext(ext, "GL_NVX_gpu_memory_info")) {
            GLint kb = 0;
            glGetIntegerv(Q4R_GL_GPU_MEM_TOTAL_NVX, &kb);
            vram = (int)(kb / 1024);
        }
        glGetError();
        if (vram <= 0) vram = registry_vram_mb();   // Radeon, Intel: later starts read only this file
        r.set_int("gpu", "aniso", aniso);
        r.set_int("gpu", "samples", samples);
        r.set_int("gpu", "msaa", window_msaa(dc));
        r.set_int("gpu", "vram", vram);
        r.set("gpu", "ok", "1");
        wglMakeCurrent(0, 0);
        wglDeleteContext(rc);
    }
    if (dc) ReleaseDC(w, dc);
    if (w) DestroyWindow(w);
    r.save(outPath);
    return 0;
}

static HANDLE g_probeProc;

void gpu_probe_start(const char* outPath) {
    fs_delete(outPath);
    Str cmd = Str::fmt("\"%s\" --probe-gpu \"%s\"", fs_exe_path().c(), outPath);
    STARTUPINFOW si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));
    WBuf wcmd(cmd);
    wchar_t* mutableCmd = (wchar_t*)mem_alloc((wstr_len(wcmd.c()) + 1) * sizeof(wchar_t));
    memcpy(mutableCmd, wcmd.c(), (wstr_len(wcmd.c()) + 1) * sizeof(wchar_t));
    if (CreateProcessW(0, mutableCmd, 0, 0, FALSE, CREATE_NO_WINDOW, 0, 0, &si, &pi)) {
        CloseHandle(pi.hThread);
        g_probeProc = pi.hProcess;
    }
    mem_free(mutableCmd);
}

bool gpu_probe_poll(const char* outPath, GpuInfo& out) {
    if (g_probeProc) {
        if (WaitForSingleObject(g_probeProc, 0) == WAIT_TIMEOUT) return false;
        CloseHandle(g_probeProc);
        g_probeProc = 0;
    }
    out.adapter = gpu_adapter_name();
    Ini r;
    if (r.load(outPath) && r.get_bool("gpu", "ok")) {
        out.ok = true;
        out.vendor = r.get("gpu", "vendor");
        out.renderer = r.get("gpu", "renderer");
        out.version = r.get("gpu", "version");
        out.maxAniso = r.get_int("gpu", "aniso");
        out.maxSamples = r.get_int("gpu", "samples");
        out.windowMsaa = r.get_int("gpu", "msaa", -1);
        out.vramMB = r.get_int("gpu", "vram");
    }
    if (out.vramMB <= 0) out.vramMB = registry_vram_mb();
    return true;
}
