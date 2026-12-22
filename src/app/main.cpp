// main.cpp - Quake 4 Reborn entry point: command line, window, message loop,
// frame pacing and the headless screenshot mode used for visual testing.
#include "app/app.h"
#include "app/tools.h"
#include "app/hub.h"
#include "core/fs.h"
#include "core/log.h"
#include "core/image.h"
#include "core/prof.h"
#include "core/sys.h"
#include "gfx/scene.h"
#include "resource.h"
#include <shellapi.h>
#include <ole2.h>

App app;

static const wchar_t* WND_CLASS = L"Quake4RebornWnd";

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef WM_MOUSEHWHEEL
#define WM_MOUSEHWHEEL 0x020E
#endif

int selftest_main(const char* dataDir, const char* aiDir, const char* only);   // selftest.cpp
int remaster_cli_main(const Vec<Str>& args);   // selftest.cpp
int badge_cli_main(const char* dir);           // selftest.cpp

// ============================================================ backbuffer
static void make_backbuffer(int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (app.memdc && app.dib && w == app.bw && h == app.bh) return;
    if (!app.memdc) app.memdc = CreateCompatibleDC(0);
    if (!app.memdc) rt_fatal("Could not create the drawing context.");
    if (app.dib) {
        SelectObject(app.memdc, app.oldbmp);
        DeleteObject(app.dib);
        app.dib = 0;
    }
    BITMAPINFO bi;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;   // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = 0;
    app.dib = CreateDIBSection(app.memdc, &bi, DIB_RGB_COLORS, &bits, 0, 0);
    if (!app.dib) rt_fatal("Could not create the drawing surface.");
    app.oldbmp = (HBITMAP)SelectObject(app.memdc, app.dib);
    app.bits = (u32*)bits;
    app.bw = w;
    app.bh = h;
    app.canvas.bind(app.bits, w, h);
}

// ============================================================ frame
static void reset_frame_input() {
    Input& in = ui.in;
    for (int b = 0; b < 5; b++) in.pressed[b] = in.released[b] = false;
    in.wheel = 0;
    in.dbl = false;
    in.keys.clear();
    in.chars.clear();
}

static void present(HDC dc) {
    BitBlt(dc, 0, 0, app.bw, app.bh, app.memdc, 0, 0, SRCCOPY);
}

// Pickers and questions open inside a frame and keep the messages going. A size or a scale that
// arrives then waits: the frame that is still open uses the fonts and the picture.
static bool g_inFrame, g_sizeLater;

static void draw_now(HWND h, float dt) {
    g_inFrame = true;
    app_frame(dt);
    g_inFrame = false;
    HDC dc = GetDC(h);
    present(dc);
    ReleaseDC(h, dc);
}

static void render_frame() {
    double now = sys_time();
    float dt = (float)(now - app.lastTime);
    app.lastTime = now;
    if (dt < 0) dt = 0;
    app_update(dt);
    dt = rt_min(dt, 0.1f);   // clamp animation time only, never autosave
    if (!app.minimized && app.hwnd) draw_now(app.hwnd, dt);
    reset_frame_input();
    if (g_sizeLater && !IsIconic(app.hwnd)) {
        g_sizeLater = false;
        RECT rc;
        GetClientRect(app.hwnd, &rc);
        app_set_dpi(sys_dpi_for_window(app.hwnd));
        make_backbuffer(rc.right, rc.bottom);
        app_resize(app.bw, app.bh);
    }
}

// ============================================================ window
static void apply_cursor() {
    LPCWSTR id = IDC_ARROW;
    switch (ui.cursor) {
    case 1: id = IDC_HAND; break;
    case 2: id = IDC_IBEAM; break;
    case 3: id = IDC_SIZEWE; break;
    }
    SetCursor(LoadCursorW(0, id));
}

// ============================================================ resizing
// The window has no system frame (WS_POPUP), so the launcher resizes itself:
// the outer few pixels act as borders. Handling it here, rather than
// returning HTLEFT etc. from WM_NCHITTEST, behaves the same on every Windows
// version, frame style or not.
enum { EDGE_L = 1, EDGE_R = 2, EDGE_T = 4, EDGE_B = 8 };
static int g_sizeEdges;      // edges being dragged; 0 = not resizing
static POINT g_sizeStart;    // cursor at the start (screen)
static RECT g_sizeRect;      // window at the start

static int edges_at(HWND h, int x, int y) {   // client coordinates
    if (IsZoomed(h) || IsIconic(h)) return 0;
    RECT rc;
    GetClientRect(h, &rc);
    int b = rt_max(4, f_iround(6 * app.s)), e = 0;
    if (x < b) e |= EDGE_L; else if (x >= rc.right - b) e |= EDGE_R;
    if (y < b) e |= EDGE_T; else if (y >= rc.bottom - b) e |= EDGE_B;
    return e;
}

static LPCWSTR edge_cursor(int e) {
    bool h = (e & (EDGE_L | EDGE_R)) != 0, v = (e & (EDGE_T | EDGE_B)) != 0;
    if (h && v) return (e == (EDGE_L | EDGE_T) || e == (EDGE_R | EDGE_B)) ? IDC_SIZENWSE : IDC_SIZENESW;
    return h ? IDC_SIZEWE : IDC_SIZENS;
}

static void resize_begin(HWND h, int edges, LPARAM lp) {
    g_sizeEdges = edges;
    g_sizeStart.x = (short)LOWORD(lp);
    g_sizeStart.y = (short)HIWORD(lp);
    ClientToScreen(h, &g_sizeStart);
    GetWindowRect(h, &g_sizeRect);
    SetCapture(h);
}

static void resize_track(HWND h, LPARAM lp) {
    POINT p = { (short)LOWORD(lp), (short)HIWORD(lp) };
    ClientToScreen(h, &p);
    int dx = p.x - g_sizeStart.x, dy = p.y - g_sizeStart.y;
    int minW = f_iround(MIN_W * app.dpi / 96.0f), minH = f_iround(MIN_H * app.dpi / 96.0f);
    RECT r = g_sizeRect;
    if (g_sizeEdges & EDGE_L) r.left = rt_min((int)r.left + dx, (int)r.right - minW);
    if (g_sizeEdges & EDGE_R) r.right = rt_max((int)r.right + dx, (int)r.left + minW);
    if (g_sizeEdges & EDGE_T) r.top = rt_min((int)r.top + dy, (int)r.bottom - minH);
    if (g_sizeEdges & EDGE_B) r.bottom = rt_max((int)r.bottom + dy, (int)r.top + minH);
    SetWindowPos(h, 0, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void mouse_button(int b, bool down, LPARAM lp) {
    Input& in = ui.in;
    in.mx = (float)(short)LOWORD(lp);        // a pen or a remote session may press without moving first
    in.my = (float)(short)HIWORD(lp);
    if (down) {
        in.down[b] = true;
        in.pressed[b] = true;
        SetCapture(app.hwnd);
    } else {
        if (in.down[b]) in.released[b] = true;
        in.down[b] = false;
        bool any = false;
        for (int i = 0; i < 5; i++) any |= in.down[i];
        if (!any) ReleaseCapture();
    }
}

static void save_window_placement() {
    if (!app.hwnd || app.headless) return;
    WINDOWPLACEMENT wp;
    memset(&wp, 0, sizeof(wp));
    wp.length = sizeof(wp);
    if (!GetWindowPlacement(app.hwnd, &wp)) return;
    RECT r = wp.rcNormalPosition;           // relative to the work area, unlike where the window is created
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi))
        OffsetRect(&r, mi.rcWork.left - mi.rcMonitor.left, mi.rcWork.top - mi.rcMonitor.top);
    app.ini.set_int("window", "dpi", (int)app.dpi);
    app.ini.set_int("window", "x", r.left);
    app.ini.set_int("window", "y", r.top);
    app.ini.set_int("window", "w", r.right - r.left);
    app.ini.set_int("window", "h", r.bottom - r.top);
    app.ini.set_bool("window", "maximized", wp.showCmd == SW_SHOWMAXIMIZED ||
                     (wp.showCmd == SW_SHOWMINIMIZED && (wp.flags & WPF_RESTORETOMAXIMIZED)));
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Input& in = ui.in;
    switch (m) {
    case WM_NCHITTEST: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(h, &pt);
        if (g_sizeEdges || edges_at(h, pt.x, pt.y)) return HTCLIENT;   // resize borders: handled below
        if (app_title_hit(pt.x, pt.y) && !ui.popupId) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        float s = app.dpi / 96.0f;
        mm->ptMinTrackSize.x = f_iround(MIN_W * s);
        mm->ptMinTrackSize.y = f_iround(MIN_H * s);
        // maximize to the work area of the monitor (a popup window would cover the taskbar)
        HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) {
            mm->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
            mm->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
            mm->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
            mm->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
            mm->ptMinTrackSize.x = rt_min(mm->ptMinTrackSize.x, mm->ptMaxSize.x);
            mm->ptMinTrackSize.y = rt_min(mm->ptMinTrackSize.y, mm->ptMaxSize.y);
        }
        return 0;
    }
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED) { app.minimized = true; return 0; }
        app.minimized = false;
        if (g_inFrame) { g_sizeLater = true; return 0; }
        make_backbuffer(LOWORD(lp), HIWORD(lp));
        app_resize(app.bw, app.bh);
        if (app.lastTime > 0) draw_now(h, 0);   // keep drawing during live resize (the main loop is blocked then)
        return 0;
    case WM_DPICHANGED: {
        if (g_inFrame) g_sizeLater = true;
        else app_set_dpi(HIWORD(wp));
        RECT* r = (RECT*)lp;
        SetWindowPos(h, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_ACTIVATE:
        app.focused = LOWORD(wp) != WA_INACTIVE;
        if (!app.focused) {
            for (int b = 0; b < 5; b++) in.down[b] = false;
            ui.active = ui.capturing = ui.popupId = 0;
            reset_frame_input();
        }
        return 0;
    case WM_MOUSEMOVE: {
        if (g_sizeEdges) { resize_track(h, lp); return 0; }
        in.mx = (float)(short)LOWORD(lp);
        in.my = (float)(short)HIWORD(lp);
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = h;
        tme.dwHoverTime = 0;
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (GetCapture() != h) in.mx = in.my = -1;
        return 0;
    case WM_LBUTTONDOWN: {
        int e = ui.popupId ? 0 : edges_at(h, (short)LOWORD(lp), (short)HIWORD(lp));
        if (e) { resize_begin(h, e, lp); return 0; }
        mouse_button(0, true, lp);
        // Timed here: with CS_DBLCLKS the second of two quick presses would be another message
        static DWORD lastDown;
        static int lastX, lastY;
        DWORD t = (DWORD)GetMessageTime();
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int rx = GetSystemMetrics(SM_CXDOUBLECLK) / 2, ry = GetSystemMetrics(SM_CYDOUBLECLK) / 2;
        in.dbl = lastDown && t - lastDown <= GetDoubleClickTime() && x >= lastX - rx && x <= lastX + rx && y >= lastY - ry && y <= lastY + ry;
        lastDown = in.dbl ? 0 : t;
        lastX = x;
        lastY = y;
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_sizeEdges) { g_sizeEdges = 0; ReleaseCapture(); return 0; }
        mouse_button(0, false, lp);
        return 0;
    case WM_RBUTTONDOWN: mouse_button(1, true, lp); return 0;
    case WM_RBUTTONUP: mouse_button(1, false, lp); return 0;
    case WM_MBUTTONDOWN: mouse_button(2, true, lp); return 0;
    case WM_MBUTTONUP: mouse_button(2, false, lp); return 0;
    case WM_XBUTTONDOWN: mouse_button(HIWORD(wp) == XBUTTON1 ? 3 : 4, true, lp); return TRUE;
    case WM_XBUTTONUP: mouse_button(HIWORD(wp) == XBUTTON1 ? 3 : 4, false, lp); return TRUE;
    case WM_CAPTURECHANGED:
        if ((HWND)lp != h) {
            g_sizeEdges = 0;
            for (int b = 0; b < 5; b++) { if (in.down[b]) in.released[b] = true; in.down[b] = false; }
        }
        return 0;
    case WM_MOUSEWHEEL:
        in.wheel += (float)(short)HIWORD(wp) / 120.0f;
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        // A quick chord can be released before the next frame is drawn. AltGr reports Ctrl as well,
        // but it types a character: not a shortcut.
        KeyEvent k = { (UINT)wp, lp, true, (GetKeyState(VK_CONTROL) & 0x8000) != 0 && !(GetKeyState(VK_MENU) & 0x8000),
                       (GetKeyState(VK_SHIFT) & 0x8000) != 0 };
        in.keys.push(k);
        if (m == WM_SYSKEYDOWN && (wp == VK_F4)) break;   // Alt+F4 closes
        if (m == WM_SYSKEYDOWN) return 0;                 // no menu beeps / F10 menu
        return 0;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (wp == VK_SNAPSHOT) {   // Print Screen only reports key-up
            KeyEvent k = { (UINT)wp, lp, true };
            in.keys.push(k);
        }
        if (m == WM_SYSKEYUP) return 0;
        return 0;
    case WM_CHAR: {
        static u32 high = 0;
        u32 ch = (u32)wp;
        if (ch >= 0xD800 && ch < 0xDC00) { high = ch; return 0; }
        if (ch >= 0xDC00 && ch < 0xE000) {
            if (!high) return 0;
            ch = 0x10000 + ((high - 0xD800) << 10) + ch - 0xDC00;
        }
        high = 0;
        if (ch >= 32 && ch != 127) in.chars.push(ch);
        return 0;
    }
    case WM_SYSCHAR:
        return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_KEYMENU) return 0;
        break;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            int e = g_sizeEdges ? g_sizeEdges : (ui.popupId ? 0 : edges_at(h, p.x, p.y));
            if (e) SetCursor(LoadCursorW(0, edge_cursor(e)));
            else apply_cursor();
            return TRUE;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (app.memdc) present(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DROPFILES: {
        HDROP drop = (HDROP)wp;
        UINT n = DragQueryFileW(drop, 0xFFFFFFFF, 0, 0);
        Vec<Str> files;
        for (UINT i = 0; i < n && i < 256; i++) {
            UINT len = DragQueryFileW(drop, i, 0, 0);
            Vec<wchar_t> buf;
            buf.resize((int)len + 1);
            if (DragQueryFileW(drop, i, buf.d, len + 1)) files.push(str_from_wide(buf.d));
        }
        DragFinish(drop);
        if (files.n == 1 && app.page == P_HUB && !app.modal && hub::h.tab == hub::MODS) {
            if (!hub_offer(files[0])) { close_tool(); app_go_to(P_MODS); app_packs_add(files); }
        } else if (files.n && app.modal == MODAL_NONE) {
            app_go_to(P_MODS);
            app_packs_add(files);
            ui.request_frames();
        } else if (files.n) app_toast("Close this dialog, then drop the files again.", th::warn);
        return 0;
    }
    case WM_CLOSE:
        if (app.profileDirty) app_save_now();
        if (app.optionsSaveFailed) app_save_options();
        if ((app.profileSaveFailed || app.optionsSaveFailed) &&
            MessageBoxW(h, L"Some changes could not be saved. Close Quake 4 Reborn and lose these changes?",
                        L"Unsaved changes", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return 0;
        save_window_placement();
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static UINT initial_dpi() {
    HDC dc = GetDC(0);
    int d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(0, dc);
    return d > 0 ? (UINT)d : 96;
}

static bool create_window() {
    HINSTANCE hi = GetModuleHandleW(0);
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = wndproc;
    wc.hInstance = hi;
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.hCursor = LoadCursorW(0, IDC_ARROW);
    wc.lpszClassName = WND_CLASS;
    if (!RegisterClassExW(&wc)) return false;

    app_set_dpi(initial_dpi());
    int w = f_iround(BASE_W * app.s), h = f_iround(BASE_H * app.s);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int ww = work.right - work.left, wh = work.bottom - work.top;
    if (w > ww) w = ww;
    if (h > wh) h = wh;
    int x = work.left + (ww - w) / 2, y = work.top + (wh - h) / 2;
    bool restored = false;
    // restore the last position if it is still on a monitor
    if (app.ini.has("window", "w")) {
        RECT r;
        r.left = app.ini.get_int("window", "x");
        r.top = app.ini.get_int("window", "y");
        r.right = r.left + rt_max(400, app.ini.get_int("window", "w"));
        r.bottom = r.top + rt_max(300, app.ini.get_int("window", "h"));
        RECT title = { r.left + 40, r.top, r.right - 120, r.top + 30 };
        HMONITOR mon = MonitorFromRect(&title, MONITOR_DEFAULTTONULL);
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        if (mon && GetMonitorInfoW(mon, &mi)) {
            restored = true;
            work = mi.rcWork;
            ww = work.right - work.left;
            wh = work.bottom - work.top;
            w = rt_min(ww, (int)(r.right - r.left));
            h = rt_min(wh, (int)(r.bottom - r.top));
            x = rt_clamp((int)r.left, (int)work.left, (int)work.right - w);
            y = rt_clamp((int)r.top, (int)work.top, (int)work.bottom - h);
        }
    }
    // files dropped on the window are added to the pack library (WM_DROPFILES)
    app.hwnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_ACCEPTFILES, WND_CLASS, L"Quake 4 Reborn",
                               WS_POPUP | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
                               x, y, w, h, 0, 0, hi, 0);
    if (!app.hwnd) return false;
    // This monitor's scale can differ from the main one's. A saved size is in the pixels of the scale it was saved at.
    UINT dpi = sys_dpi_for_window(app.hwnd);
    int was = restored ? app.ini.get_int("window", "dpi", (int)dpi) : (int)app.dpi;
    float k = dpi / (float)rt_clamp(was, 48, 960), least = dpi / 96.0f;
    if (dpi != app.dpi) app_set_dpi(dpi);
    int nw = rt_min(ww, rt_max(f_iround(MIN_W * least), f_iround(w * k)));
    int nh = rt_min(wh, rt_max(f_iround(MIN_H * least), f_iround(h * k)));
    if (nw != w || nh != h)
        SetWindowPos(app.hwnd, 0, rt_min(x, (int)work.right - nw), rt_min(y, (int)work.bottom - nh), nw, nh,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    RECT rc;
    GetClientRect(app.hwnd, &rc);
    make_backbuffer(rc.right, rc.bottom);
    return true;
}

// ============================================================ timing
typedef UINT(WINAPI* TimePeriodFn)(UINT);

static void message_loop() {
    app.lastTime = sys_time();
    double lastFrame = 0;
    double frameCost = 0.004;   // smoothed time to draw a frame (seconds)
    bool input = false;
    while (app.running) {
        MSG msg;
        while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { app.running = false; break; }
            if ((msg.message >= WM_MOUSEFIRST && msg.message <= WM_MOUSELAST) || (msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST))
                input = true;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!app.running) break;
        bool playing = q4_session_active(app.session) || app.externalPlay || hub::h.test.process;
        double interval;
        if (app.minimized) interval = 0.25;
        else if (playing && !app.focused) interval = 0.2;      // the game is in front: stay out of its way
        else if (input) interval = 1.0 / 60;
        else if (ui.animating) interval = app.focused ? 1.0 / 60 : 1.0 / 30;
        else if (!app.animations) interval = 0.25;
        else interval = app.focused ? 1.0 / 30 : 1.0 / 20;
        // slow (XP-era) machines: spend at most about half the time drawing while
        // the user interacts, a quarter while idle; the rest stays with the system
        interval = rt_max(interval, frameCost * ((input || ui.animating) ? 2.0 : 4.0));
        double now = sys_time();
        if (now - lastFrame >= interval - 0.0015) {
            lastFrame = now;
            render_frame();
            input = false;
            double t = sys_time();
            if (!app.minimized) frameCost += (rt_min(t - now, 0.25) - frameCost) * 0.1;
            now = t;
        }
        double wait = interval - (now - lastFrame);
        DWORD ms = wait > 0 ? (DWORD)(wait * 1000) : 0;
        if (ms > 0) MsgWaitForMultipleObjects(0, 0, FALSE, ms, QS_ALLINPUT);
    }
}

// ============================================================ headless screenshots
struct ShotOptions {
    Str path, page, modal;
    int frames = 30, w = 0, h = 0;
    float scale = 1, mx = -1, my = -1;
    int clickFrame = -1;
    float scroll = 0;
    int art = 0;                 // background image: fixed so screenshots can be compared
    bool demoReport = false;
    int bench = 0;               // > 0: time this many extra frames and log the cost per section
    bool docs = false;           // --docs: made-up PC and install, no game art (README pictures)
    Str record;                  // folder: save every frame as frame_NNNNN.png (for GIFs)
    int fps = 0;                 // simulated frames per second (default 60)
    Str script;                  // timed actions, see run_script_event
    bool cursor = false;         // draw a mouse pointer (always on when recording)
    Str intel;                   // the row the side panel describes, by its preview id
};

// ---- scripted input for recordings: "F:action;F:action;..." where F is the
// frame number and positions are in 96-DPI units (they scale with --scale).
// A position can also be a control by the name it has in the code, and how far
// across and down it to point: @fix_all, @nav/4, @r_multiSamples/3:0.7:0.5.
// Tabs are counted from 0 in the same way: @hub_tabs/2, @sections/3/1.
// The run fails (exit code 4, see the log) when that control isn't there.
//   move=x,y[,frames]   glide the pointer there (default 12 frames, eased)
//   mouse=x,y           put the pointer there
//   row=name            scroll to a row of the page: a setting, or an id like set_backups
//   click[=frames]      hold the left button for this many frames (default 1)
//   wheel=n             turn the mouse wheel n notches (positive = up)
//   text=string type text into the focused field
//   key=vk[,ctrl,shift] virtual key code and optional modifiers, for one frame
//   page=name           switch page directly
//   modal=name          none, welcome, notfound, confirm, report, newdisplay, newgpu or newhardware
//   hide / show         the pointer
struct ShotEvent { int frame; Str cmd, arg; };
struct ShotState {
    float fromX = -1, fromY = -1, toX = -1, toY = -1;
    int glideStart = 0, glideLen = 0;
    int releaseAt = -1;
    int rippleAt = -1000;
    float rippleX = 0, rippleY = 0;
    int rowAt = -1;
    bool cursor = false, failed = false;
};

static void split_on(const Str& s, char sep, Vec<Str>& out) {
    out.clear();
    int start = 0;
    for (;;) {
        int i = s.find_char(sep, start);
        if (i < 0) { if (start < s.len()) out.push(s.sub(start)); return; }
        out.push(s.sub(start, i - start));
        start = i + 1;
    }
}

static void parse_script(const Str& s, Vec<ShotEvent>& out) {
    Vec<Str> parts;
    split_on(s, ';', parts);
    for (int i = 0; i < parts.n; i++) {
        Str p = parts[i];
        int colon = p.find_char(':');
        if (colon <= 0) continue;
        ShotEvent e;
        e.frame = p.sub(0, colon).to_int();
        Str rest = p.sub(colon + 1, p.len() - colon - 1);
        int eq = rest.find_char('=');
        if (eq >= 0) { e.cmd = rest.sub(0, eq).trim(); e.arg = rest.sub(eq + 1, rest.len() - eq - 1); }
        else e.cmd = rest.trim();
        if (!e.cmd.ieq("text")) e.arg = e.arg.trim();      // text can be a space
        out.push(e);
    }
}

static int page_from_name(const Str& n);

static void open_modal(const Str& m) {
    if (tool_modal()) close_tool();
    if (m.ieq("none")) app.modal = MODAL_NONE;
    else if (m.ieq("help")) open_tool(MODAL_SHORTCUTS);
    else if (m.ieq("find")) open_tool(MODAL_FIND);
    else if (m.ieq("presets")) open_tool(MODAL_PRESETS);
    else if (m.istarts_with("hub") && app.headless) {
        if (!app.docs) hub::restoreBenchmark();
        hub_open(m.sub(3).to_int());
    }
    else if (m.ieq("engine") && app.docs) open_tool(MODAL_ENGINE);
    else if (m.ieq("visualpacks") && app.docs) { open_tool(MODAL_ENGINE); engine_show_packs(); }
    else if (m.ieq("studio") && app.docs) open_tool(MODAL_STUDIO);
    else if (m.ieq("atmosphere") && app.docs) open_tool(MODAL_ATMOSPHERE);
    else if (m.ieq("welcome")) app.modal = MODAL_WELCOME;
    else if (m.ieq("notfound")) app.modal = MODAL_NOTFOUND;
    else if (m.ieq("confirm")) app_open_confirm("Reset everything", "Set every setting to the recommended value at your desktop resolution? Key bindings are kept.", "Reset", CONFIRM_RESET_ALL);
    else if (m.ieq("report")) app_demo_report();
    else if (m.ieq("newdisplay")) app_demo_hardware(true, false);
    else if (m.ieq("newgpu")) app_demo_hardware(false, true);
    else if (m.ieq("newhardware")) app_demo_hardware(true, true);
}

// Where an event points. The rest of its arguments, if any, follow in a[0].
static bool script_point(Vec<Str>& a, float& x, float& y) {
    if (!a.n) return false;
    if (a[0].starts_with("@")) {
        Vec<Str> parts;
        split_on(a[0].sub(1), ':', parts);
        a.remove(0);
        if (!parts.n) return false;
        Vec<Str> name;
        split_on(parts[0], '/', name);
        if (!name.n) return false;
        int n = name.n > 1 ? name[1].to_int() : 0;
        u32 id = ui_id(name[0].c(), n), tab = 0;
        if (name.n == 2) tab = ui_id2(ui_id(name[0].c()), n);
        else if (name.n > 2) id = ui_id2(id, name[2].to_int());
        for (int i = 0; i < ui.stops.n; i++) {
            if (ui.stops[i].id != id && (!tab || ui.stops[i].id != tab)) continue;
            const RectF& r = ui.stops[i].r;
            x = r.x + r.w * (parts.n > 1 ? parts[1].to_float() : 0.5f);
            y = r.y + r.h * (parts.n > 2 ? parts[2].to_float() : 0.5f);
            return true;
        }
        return false;
    }
    if (a.n < 2) return false;
    x = a[0].to_float() * app.s;
    y = a[1].to_float() * app.s;
    a.remove(0);
    a.remove(0);
    return true;
}

static void run_script_event(const ShotEvent& e, int f, ShotState& st) {
    Vec<Str> a;
    split_on(e.arg, ',', a);
    if (e.cmd.ieq("move") || e.cmd.ieq("mouse")) {
        float x = 0, y = 0;
        if (!script_point(a, x, y)) {
            log_write("script: nothing to point at for %s=%s in frame %d", e.cmd.c(), e.arg.c(), f);
            st.failed = true;
            return;
        }
        if (e.cmd.ieq("mouse")) {
            ui.in.mx = x; ui.in.my = y;
            st.glideLen = 0;
            return;
        }
        st.fromX = ui.in.mx < 0 ? x : ui.in.mx;
        st.fromY = ui.in.mx < 0 ? y : ui.in.my;
        st.toX = x; st.toY = y;
        st.glideStart = f;
        st.glideLen = a.n ? rt_max(1, a[0].to_int()) : 12;
    } else if (e.cmd.ieq("row")) {
        app.findRow = ui_id(e.arg.c());
        app.findPending = true;
        app.findUntil = ui.time + 0.2f;
        st.rowAt = f;
    } else if (e.cmd.ieq("click")) {
        ui.in.down[0] = true; ui.in.pressed[0] = true;
        st.releaseAt = f + (a.n ? rt_clamp(a[0].to_int(), 1, 10000) : 1);
        st.rippleAt = f; st.rippleX = ui.in.mx; st.rippleY = ui.in.my;
    } else if (e.cmd.ieq("wheel")) ui.in.wheel = e.arg.to_float();
    else if (e.cmd.ieq("text")) {
        const char* p = e.arg.c();
        while (*p) ui.in.chars.push(utf8_decode(p));
    } else if (e.cmd.ieq("key") && a.n) {
        ui.in.keys.push(KeyEvent{ (UINT)a[0].to_int(), 0, true, a.n > 1 && a[1].to_int() != 0,
                                 a.n > 2 && a[2].to_int() != 0 });
    } else if (e.cmd.ieq("page")) {
        int pg = page_from_name(e.arg);
        app_go_to(pg);
    } else if (e.cmd.ieq("modal")) { open_modal(e.arg); app.modalT = 0; }
    else if (e.cmd.ieq("hide")) st.cursor = false;
    else if (e.cmd.ieq("show")) st.cursor = true;
}

// The pointer and a click ripple, drawn over the frame (recordings only).
static void draw_pointer(const ShotState& st, int f) {
    Canvas& c = app.canvas;
    float s = app.s;
    int age = f - st.rippleAt;
    if (age >= 0 && age < 14) {
        float t = age / 14.0f;
        c.stroke_circle(st.rippleX, st.rippleY, s * (6 + 22 * t), s * 2.0f * (1 - t) + 0.5f, rgba(255, 150, 60, (int)(230 * (1 - t))));
    }
    if (!st.cursor || ui.in.mx < 0) return;
    static const V2 ARROW[] = { { 0, 0 }, { 0, 17 }, { 4.2f, 13.2f }, { 7.0f, 19.6f }, { 9.9f, 18.4f }, { 7.1f, 12.2f }, { 12.4f, 12.2f } };
    V2 p[7];
    for (int i = 0; i < 7; i++) p[i] = { ui.in.mx + ARROW[i].x * s, ui.in.my + ARROW[i].y * s };
    c.fill_poly(p, 7, rgba(255, 255, 255));
    c.stroke_poly(p, 7, s * 1.1f, rgba(10, 10, 12, 235), true);
}

static int page_from_name(const Str& n) {
    static const char* const names[P_COUNT] = { "home", "hub", "optimize", "display", "graphics", "audio", "controls", "gameplay", "mods", "launcher" };
    for (int i = 0; i < P_COUNT; i++) if (n.ieq(names[i])) return i;
    return -1;
}

static int run_screenshot(const ShotOptions& o) {
    app.headless = true;
    app.docs = o.docs;
    app.bgStill = !o.record.empty();
    app_set_dpi((UINT)f_iround(96 * o.scale));
    int w = o.w > 0 ? o.w : f_iround(BASE_W * app.s), h = o.h > 0 ? o.h : f_iround(BASE_H * app.s);
    make_backbuffer(w, h);
    app_resize(w, h);
    app_init_state();
    app.artIndex = rt_max(0, o.art);
    app_start_art_sync();
    int pg = page_from_name(o.page);
    if (pg >= 0) app.page = pg;
    if (pg == P_HUB) hub_enter();
    app.scroll[app.page] = o.scroll * app.s;
    if (!o.modal.empty()) open_modal(o.modal);
    if (o.demoReport) app_demo_report();
    if (const Setting* st = q4_setting(o.intel.c())) app.intel = st;
    else if (!o.intel.empty()) { app.intelTitle = o.intel; app.intelView = o.intel; }
    app.pageT = 1;
    app.modalT = 1;
    ui.in.mx = o.mx;
    ui.in.my = o.my;
    float dt = o.fps > 0 ? 1.0f / o.fps : 1.0f / 60;
    Vec<ShotEvent> events;
    parse_script(o.script, events);
    ShotState st;
    st.cursor = o.cursor || !o.record.empty();
    if (!o.record.empty()) fs_mkdirs(o.record.c());
    Image frame;
    for (int f = 0; f < o.frames; f++) {
        if (f == o.clickFrame) { ui.in.down[0] = true; ui.in.pressed[0] = true; }
        if (f == o.clickFrame + 1) { ui.in.down[0] = false; ui.in.released[0] = true; }
        if (f == st.releaseAt) { ui.in.down[0] = false; ui.in.released[0] = true; }
        for (int i = 0; i < events.n; i++) if (events[i].frame == f) run_script_event(events[i], f, st);
        if (st.glideLen > 0 && f >= st.glideStart) {
            float t = f_smooth(rt_min(1.0f, (float)(f - st.glideStart + 1) / st.glideLen));
            ui.in.mx = f_lerp(st.fromX, st.toX, t);
            ui.in.my = f_lerp(st.fromY, st.toY, t);
            if (t >= 1) st.glideLen = 0;
        }
        app_update(dt);
        app_frame(dt);
        if (st.rowAt == f && app.findPending) {
            log_write("script: the page has no such row in frame %d", f);
            st.failed = true;
        }
        if (st.failed) return 4;
        if (!o.record.empty()) {
            draw_pointer(st, f);
            frame.alloc(app.bw, app.bh);
            for (int i = 0; i < app.bw * app.bh; i++) frame.px[i] = app.bits[i] | 0xFF000000u;
            if (!png_write(Str::fmt("%s\\frame_%05d.png", o.record.c(), f).c(), frame)) return 3;
        } else if (f == o.frames - 1 && o.cursor) draw_pointer(st, f);
        reset_frame_input();
    }
    if (!o.record.empty() && o.path.empty()) return 0;
    if (o.bench > 0) {   // steady-state cost per frame, by section
        prof_reset();
        g_profOn = true;
        double t0 = sys_time();
        for (int f = 0; f < o.bench; f++) {
            app_update(1.0f / 60);
            { PROF("frame (total)"); app_frame(1.0f / 60); }
            reset_frame_input();
        }
        double ms = (sys_time() - t0) * 1000.0 / o.bench;
        g_profOn = false;
        Str rep = Str::fmt("bench %dx%d page=%s modal=%s: %.2f ms/frame\n", app.bw, app.bh, o.page.c(), o.modal.c(), ms);
        prof_report(rep, o.bench);
        log_write("%s", rep.c());
    }
    Image img;
    img.alloc(app.bw, app.bh);
    for (int i = 0; i < app.bw * app.bh; i++) img.px[i] = app.bits[i] | 0xFF000000u;
    if (!png_write(o.path.c(), img)) return 2;
    return 0;
}

// dev: --scene <file.png> [WxH] [key=value;...] draws the scene of the setting
// previews on its own, with the fields of SceneLook as keys.
static int scene_cli(const Vec<Str>& args, int at) {
    SceneLook k;
    int w = 520, h = 292, bench = 0;
    for (int i = at + 1; i < args.n; i++) {
        int x = args[i].find_char('x');
        if (x > 0 && args[i].find_char('=') < 0) { w = args[i].sub(0, x).to_int(); h = args[i].sub(x + 1).to_int(); continue; }
        Vec<Str> parts;
        split_on(args[i], ';', parts);
        for (int j = 0; j < parts.n; j++) {
            int eq = parts[j].find_char('=');
            if (eq < 0) continue;
            Str key = parts[j].sub(0, eq);
            float v = parts[j].sub(eq + 1).to_float();
            int n = f_iround(v);
            if (key.ieq("bench")) bench = n;      // also time this many frames, into <file.png>.txt
            struct { const char* name; int* i; float* f; bool* b; } to[] = {
                { "shot", &k.shot, 0, 0 }, { "fov", 0, &k.fov, 0 }, { "samples", &k.samples, 0, 0 }, { "a2c", 0, 0, &k.alphaToCoverage },
                { "aniso", &k.aniso, 0, 0 }, { "lodbias", 0, &k.lodBias, 0 }, { "texels", &k.texels, 0, 0 },
                { "compressed", 0, 0, &k.compressed }, { "packed", 0, 0, &k.packedNormals }, { "shadows", 0, 0, &k.shadows },
                { "specular", 0, 0, &k.specular }, { "bump", 0, 0, &k.bump }, { "ambient", 0, 0, &k.ambient }, { "flat", 0, &k.flatLight, 0 },
                { "bolt", &k.bolt, 0, 0 }, { "flash", &k.flash, 0, 0 }, { "player", &k.player, 0, 0 }, { "sparks", 0, &k.sparks, 0 },
                { "impacts", &k.impacts, 0, 0 }, { "decals", 0, 0, &k.decals }, { "brass", &k.brass, 0, 0 }, { "sky", 0, 0, &k.sky },
                { "blacksky", 0, 0, &k.blackSky }, { "double", 0, 0, &k.doubleVision }, { "brightness", 0, &k.brightness, 0 },
                { "gamma", 0, &k.gamma, 0 }, { "sharpness", 0, &k.sharpness, 0 }, { "tear", 0, 0, &k.tear } };
            for (int t = 0; t < COUNTOF(to); t++) if (key.ieq(to[t].name)) {
                if (to[t].i) *to[t].i = n;
                if (to[t].f) *to[t].f = v;
                if (to[t].b) *to[t].b = n != 0;
            }
        }
    }
    Image img;
    if (w < 8 || h < 8 || w > 4096 || h > 4096 || !scene_render(k, w, h, img)) return 2;
    if (bench > 0) {
        double t0 = sys_time();
        for (int i = 0; i < bench; i++) scene_render(k, w, h, img);
        Str line = Str::fmt("%.2f ms\n", (sys_time() - t0) * 1000 / bench);
        fs_write_text((args[at] + ".txt").c(), line);
    }
    return png_write(args[at].c(), img) ? 0 : 3;
}

// ============================================================ entry
int app_main() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    Vec<Str> args;
    for (int i = 1; i < argc; i++) args.push(str_from_wide(argv[i]));
    if (argv) LocalFree(argv);

    ShotOptions shot;
    Str dataDir, selftestDir, badgeDir, testAI, testOnly;
    bool selftest = false;
    for (int i = 0; i < args.n; i++) {
        const Str& a = args[i];
        bool more = i + 1 < args.n;
        if (a.ieq("--probe-gpu") && more) return gpu_probe_child_main(args[i + 1].c());
        else if (a.ieq("--screenshot") && more) shot.path = args[++i];
        else if (a.ieq("--frames") && more) shot.frames = args[++i].to_int();
        else if (a.ieq("--page") && more) shot.page = args[++i];
        else if (a.ieq("--modal") && more) shot.modal = args[++i];
        else if (a.ieq("--scale") && more) shot.scale = args[++i].to_float();
        else if (a.ieq("--size") && more) {
            Str v = args[++i];
            int x = v.find_char('x');
            if (x > 0) { shot.w = v.sub(0, x).to_int(); shot.h = v.sub(x + 1, v.len() - x - 1).to_int(); }
        } else if (a.ieq("--mouse") && more) {
            Str v = args[++i];
            int c = v.find_char(',');
            if (c > 0) { shot.mx = (float)v.sub(0, c).to_int(); shot.my = (float)v.sub(c + 1, v.len() - c - 1).to_int(); }
        } else if (a.ieq("--click") && more) shot.clickFrame = args[++i].to_int();
        else if (a.ieq("--demo-report")) shot.demoReport = true;
        else if (a.ieq("--scroll") && more) shot.scroll = args[++i].to_float();
        else if (a.ieq("--art") && more) shot.art = args[++i].to_int();
        else if (a.ieq("--bench") && more) shot.bench = args[++i].to_int();
        else if (a.ieq("--docs")) shot.docs = true;
        else if (a.ieq("--record") && more) shot.record = args[++i];
        else if (a.ieq("--fps") && more) shot.fps = args[++i].to_int();
        else if (a.ieq("--script") && more) shot.script = args[++i];
        else if (a.ieq("--cursor")) shot.cursor = true;
        else if (a.ieq("--intel") && more) shot.intel = args[++i];
        else if (a.ieq("--backdrop") && more) {   // dev: the code-drawn background, before grading
            Image img;
            make_backdrop(img);
            return png_write(args[i + 1].c(), img) ? 0 : 2;
        }
        else if (a.ieq("--scene") && more) return scene_cli(args, i + 1);
        else if (a.ieq("--data") && more) dataDir = args[++i];
        else if (a.ieq("--selftest")) { selftest = true; if (more && !args[i + 1].starts_with("--")) selftestDir = args[++i]; }
        else if (a.ieq("--test-esrgan") && more) testAI = args[++i];
        else if (a.ieq("--only") && more) testOnly = args[++i];
        else if (a.ieq("--remaster") && more) return remaster_cli_main(args);
        else if (a.ieq("--badge") && more) badgeDir = args[++i];
    }
    if (shot.scale < 0.5f || shot.scale > 4) shot.scale = 1;
    if (!dataDir.empty()) q4r_set_data_dir(dataDir.c());
    if (selftest) return selftest_main(selftestDir.c(), testAI.c(), testOnly.c());
    if (!badgeDir.empty()) return badge_cli_main(badgeDir.c());

    TimePeriodFn tbegin = sys_fn<TimePeriodFn>("winmm.dll", "timeBeginPeriod");
    TimePeriodFn tend = sys_fn<TimePeriodFn>("winmm.dll", "timeEndPeriod");
    HRESULT ole = OleInitialize(0);
    bool headless = !shot.path.empty() || !shot.record.empty();
    // screenshot runs only log when given their own data folder
    if (!headless || !dataDir.empty()) log_open(q4r_paths().log.c());
    log_write("Quake 4 Reborn %s starting on %s", Q4R_VERSION_STR, sys_os().name.c());
    if (!fonts_init()) log_write("Embedded fonts could not be registered; using fallbacks");
    ui_key_name_fn = q4_key_from_vk;
    ui_mouse_name_fn = q4_key_from_mouse;
    zlib_init();                 // shared decoder tables, before any worker thread

    int rc = 0;
    if (headless) {
        rc = run_screenshot(shot);
    } else {
        // a second launcher instance just brings the first one forward
        HANDLE mutex = CreateMutexW(0, TRUE, L"Quake4Reborn.SingleInstance");
        if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
            // Without a window it is still opening, or closing and finishing a task: then this one takes over.
            HWND other = 0;
            DWORD wait = WAIT_TIMEOUT;
            for (int i = 0; i < 40 && wait == WAIT_TIMEOUT && !(other = FindWindowW(WND_CLASS, 0)); i++)
                wait = WaitForSingleObject(mutex, 250);
            if (other || wait == WAIT_TIMEOUT) {
                if (!other) MessageBoxW(0, L"Quake 4 Reborn is still finishing its last task. Try again in a moment.",
                                        L"Quake 4 Reborn", MB_OK | MB_ICONINFORMATION);
                else {
                    if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
                    SetForegroundWindow(other);
                }
                CloseHandle(mutex);
                if (SUCCEEDED(ole)) OleUninitialize();
                return 0;
            }
        }
        app.ini.load(q4r_paths().ini.c());   // window placement (app_init_state reloads it)
        if (tbegin) tbegin(1);
        if (!create_window()) rt_fatal("Could not create the launcher window.");
        ui.clipboardOwner = app.hwnd;
        app_init_state();
        bool maxed = app.ini.get_bool("window", "maximized", false);
        ShowWindow(app.hwnd, maxed ? SW_SHOWMAXIMIZED : SW_SHOW);
        UpdateWindow(app.hwnd);
        message_loop();
        app_shutdown();
        if (app.bgJobThread) WaitForSingleObject(app.bgJobThread, 2000);
        if (app.artThread) WaitForSingleObject(app.artThread, 2000);
        if (tend) tend(1);
        if (mutex) CloseHandle(mutex);
    }
    if (SUCCEEDED(ole)) OleUninitialize();
    return rc;
}
