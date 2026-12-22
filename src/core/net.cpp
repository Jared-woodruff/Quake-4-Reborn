#include "core/net.h"
#include "core/sha256.h"
#include "core/sys.h"
#include "resource.h"

typedef void* HNET;
typedef HNET(WINAPI* InternetOpenW_t)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
typedef HNET(WINAPI* InternetOpenUrlW_t)(HNET, LPCWSTR, LPCWSTR, DWORD, DWORD, DWORD_PTR);
typedef BOOL(WINAPI* InternetReadFile_t)(HNET, LPVOID, DWORD, LPDWORD);
typedef BOOL(WINAPI* InternetCloseHandle_t)(HNET);
typedef BOOL(WINAPI* InternetSetOptionW_t)(HNET, DWORD, LPVOID, DWORD);
typedef BOOL(WINAPI* HttpQueryInfoW_t)(HNET, DWORD, LPVOID, LPDWORD, LPDWORD);

static const DWORD NET_OPEN_PRECONFIG = 0;
static const DWORD NET_FLAG_RELOAD = 0x80000000, NET_FLAG_NO_CACHE_WRITE = 0x04000000, NET_FLAG_NO_UI = 0x00000200,
                   NET_FLAG_NO_COOKIES = 0x00080000;
static const DWORD NET_OPT_CONNECT_TIMEOUT = 2, NET_OPT_RECEIVE_TIMEOUT = 6;
static const DWORD HTTP_STATUS = 19, HTTP_LENGTH = 5, HTTP_NUMBER = 0x20000000;

// WinINet's calls block for up to their timeouts. Closing the session from
// another thread ends them at once (error 12017), so *cancel works right away.
struct NetWatch { HNET net; InternetCloseHandle_t close; volatile LONG* cancel; HANDLE done; volatile LONG closed; };
static DWORD WINAPI net_watch(LPVOID p) {
    NetWatch* w = (NetWatch*)p;
    while (WaitForSingleObject(w->done, 100) == WAIT_TIMEOUT)
        if (*w->cancel) { InterlockedExchange(&w->closed, 1); w->close(w->net); break; }
    return 0;
}

bool net_download(const char* url, const char* path, volatile LONG* permille, volatile LONG* cancel,
                  u8 sha[32], u64* bytes, Str& err, u64 limit) {
    auto iOpen = sys_fn<InternetOpenW_t>("wininet.dll", "InternetOpenW");
    auto iOpenUrl = sys_fn<InternetOpenUrlW_t>("wininet.dll", "InternetOpenUrlW");
    auto iRead = sys_fn<InternetReadFile_t>("wininet.dll", "InternetReadFile");
    auto iClose = sys_fn<InternetCloseHandle_t>("wininet.dll", "InternetCloseHandle");
    auto iSetOpt = sys_fn<InternetSetOptionW_t>("wininet.dll", "InternetSetOptionW");
    auto hQuery = sys_fn<HttpQueryInfoW_t>("wininet.dll", "HttpQueryInfoW");
    if (!iOpen || !iOpenUrl || !iRead || !iClose || !hQuery) { err = "Windows' internet functions (WinINet) aren't available."; return false; }
    if (permille) *permille = 0;
    if (bytes) *bytes = 0;
    HNET net = iOpen(L"Quake4Reborn/" TEXT(Q4R_VERSION_STR), NET_OPEN_PRECONFIG, 0, 0, 0);
    if (!net) { err = "The internet connection couldn't be opened: " + sys_error_text(GetLastError()); return false; }
    DWORD timeout = 30000;
    if (iSetOpt) {
        iSetOpt(net, NET_OPT_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
        iSetOpt(net, NET_OPT_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
    }
    NetWatch watch = { net, iClose, cancel, cancel ? CreateEventW(0, TRUE, FALSE, 0) : 0, 0 };
    HANDLE watcher = watch.done ? CreateThread(0, 0, net_watch, &watch, 0, 0) : 0;
    auto finish = [&](HNET req) {   // ends the watcher first: it uses the session
        if (watcher) { SetEvent(watch.done); WaitForSingleObject(watcher, INFINITE); CloseHandle(watcher); }
        if (watch.done) CloseHandle(watch.done);
        if (watch.closed) return;   // the watcher closed the session, and the request with it
        if (req) iClose(req);
        iClose(net);
    };
    HNET req = iOpenUrl(net, WBuf(url), 0, 0, NET_FLAG_RELOAD | NET_FLAG_NO_CACHE_WRITE | NET_FLAG_NO_UI | NET_FLAG_NO_COOKIES, 0);
    if (!req) {
        DWORD e = GetLastError();
        finish(0);
        err = watch.closed ? Str("The download was cancelled.")
                           : Str::fmt("The download couldn't start (error %u). Check the internet connection.", (unsigned)e);
        return false;
    }
    DWORD status = 0, len = sizeof(status), index = 0;
    if (hQuery(req, HTTP_STATUS | HTTP_NUMBER, &status, &len, &index) && status != 200) {
        finish(req);
        err = Str::fmt("The server answered with HTTP %u.", (unsigned)status);
        return false;
    }
    DWORD total = 0;
    len = sizeof(total);
    index = 0;
    if (!hQuery(req, HTTP_LENGTH | HTTP_NUMBER, &total, &len, &index)) total = 0;
    Str part = Str(path) + ".part";
    HANDLE f = CreateFileW(WBuf(part), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) {
        err = "The download couldn't be saved: " + sys_error_text(GetLastError());
        finish(req);
        return false;
    }
    Sha256 h;
    Vec<u8> buf;
    buf.resize(64 * 1024);
    u64 got = 0;
    bool ok = true;
    for (;;) {
        if (cancel && *cancel) { ok = false; err = "The download was cancelled."; break; }
        DWORD n = 0;
        if (!iRead(req, buf.d, (DWORD)buf.n, &n)) {
            ok = false;
            err = watch.closed ? Str("The download was cancelled.") : "The download stopped: " + sys_error_text(GetLastError());
            break;
        }
        if (!n) break;
        if (limit && got + n > limit) { ok = false; err = "Download exceeds the permitted file size."; break; }
        DWORD w = 0;
        if (!WriteFile(f, buf.d, n, &w, 0) || w != n) { ok = false; err = "The download couldn't be saved: " + sys_error_text(GetLastError()); break; }
        h.update(buf.d, n);
        got += n;
        if (permille && total) {
            float done = (float)(int)(u32)(got >> 10), all = (float)(int)rt_max<u32>(1, total >> 10);
            InterlockedExchange(permille, (LONG)rt_min(1000, f_itrunc(done * 1000.0f / all)));
        }
    }
    CloseHandle(f);
    finish(req);
    if (ok && total && got != total) { ok = false; err = "The download ended early. Try again."; }
    if (!ok) { DeleteFileW(WBuf(part)); return false; }
    h.finish(sha);
    if (bytes) *bytes = got;
    if (!MoveFileExW(WBuf(part), WBuf(path), MOVEFILE_REPLACE_EXISTING)) {
        err = "The download couldn't be saved: " + sys_error_text(GetLastError());
        DeleteFileW(WBuf(part));
        return false;
    }
    if (permille) InterlockedExchange(permille, 1000);
    return true;
}
