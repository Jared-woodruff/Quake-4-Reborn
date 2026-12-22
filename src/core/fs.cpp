#include "core/fs.h"
#include <shlobj.h>
#include <shellapi.h>

bool fs_read(const char* path, Vec<u8>& out) {
    out.clear();
    HANDLE h = CreateFileW(WBuf(path), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD hi = 0;
    DWORD lo = GetFileSize(h, &hi);
    if (lo == INVALID_FILE_SIZE && GetLastError() != NO_ERROR) { CloseHandle(h); return false; }
    if (hi != 0 || lo > 0x7FFFFFF0u) { CloseHandle(h); return false; }   // >2 GB not supported
    out.resize((int)lo);
    DWORD got = 0;
    BOOL ok = lo ? ReadFile(h, out.d, lo, &got, 0) : TRUE;
    CloseHandle(h);
    if (!ok || got != lo) { out.clear(); return false; }
    return true;
}

bool fs_read_text(const char* path, Str& out) {
    Vec<u8> b;
    u64 size = 0;
    // no text the launcher reads is near this big; a 1 GB one would end in "Out of memory."
    if (!fs_file_size(path, &size) || size > (16u << 20) || !fs_read(path, b)) { out.clear(); return false; }
    int skip = (b.n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) ? 3 : 0;   // UTF-8 BOM
    out = b.n ? Str((const char*)b.d + skip, b.n - skip) : Str();
    return true;
}

static bool write_all(HANDLE h, const void* data, int n) {
    const u8* p = (const u8*)data;
    while (n > 0) {
        DWORD wrote = 0;
        if (!WriteFile(h, p, (DWORD)n, &wrote, 0) || wrote == 0) return false;
        p += wrote;
        n -= (int)wrote;
    }
    return true;
}

// Use a fresh sibling for each write. A previous crash, or a second process
// writing the same file, must never make us truncate somebody else's temp.
static Str temporary_name(const char* path) {
    static volatile LONG serial = 0;
    return Str::fmt("%s.%u-%u.tmp", path, GetCurrentProcessId(), (unsigned)InterlockedIncrement(&serial));
}

// A virus scanner or the search index often has a file open for a moment right after it was
// written. Moving over it fails then, and works a little later: 0.3 s are tried at most.
static bool move_file(const wchar_t* from, const wchar_t* to, DWORD flags) {
    for (DWORD wait = 10;; wait *= 2) {
        if (MoveFileExW(from, to, flags)) return true;
        DWORD error = GetLastError();
        bool busy = error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION || error == ERROR_ACCESS_DENIED;
        if (!busy || wait > 160) { SetLastError(error); return false; }
        Sleep(wait);
    }
}

bool fs_write(const char* path, const void* data, int n) {
    Str tmp = temporary_name(path);
    WBuf wtmp(tmp), wpath(path);
    HANDLE h = CreateFileW(wtmp, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = write_all(h, data, n) && FlushFileBuffers(h);
    DWORD error = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(h);
    if (ok) {
        DWORD attrs = GetFileAttributesW(wpath);
        bool locked = attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY);
        if (locked) fs_clear_readonly(path);
        // Never fall back to copying over the only good version in place.
        ok = move_file(wtmp, wpath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!ok) error = GetLastError();
        if (locked) SetFileAttributesW(wpath, ok ? FILE_ATTRIBUTE_READONLY : attrs);
    }
    if (!ok) { DeleteFileW(wtmp); SetLastError(error); }
    return ok;
}

bool fs_write_text(const char* path, const Str& s) { return fs_write(path, s.c(), s.len()); }

bool fs_exists(const char* path) {
    DWORD a = GetFileAttributesW(WBuf(path));
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool fs_dir_exists(const char* path) {
    DWORD a = GetFileAttributesW(WBuf(path));
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool fs_mkdirs(const char* path) {
    Str p = path_normalize(path);
    if (p.empty() || fs_dir_exists(p.c())) return true;
    Str parent = path_dir(p.c());
    if (!parent.empty() && parent.len() < p.len() && !fs_dir_exists(parent.c()))
        if (!fs_mkdirs(parent.c())) return false;
    if (CreateDirectoryW(WBuf(p), 0)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

bool fs_copy(const char* src, const char* dst, bool overwrite) {
    return CopyFileW(WBuf(src), WBuf(dst), overwrite ? FALSE : TRUE) != 0;
}

bool fs_delete(const char* path) {
    if (fs_is_readonly(path)) fs_clear_readonly(path);
    return DeleteFileW(WBuf(path)) != 0;
}

bool fs_list(const char* dir, Vec<Str>& names, bool wantDirs) {
    names.clear();
    Str pattern = path_join(dir, "*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(WBuf(pattern), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    do {
        bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (isDir != wantDirs) continue;
        if (fd.cFileName[0] == '.' && (!fd.cFileName[1] || (fd.cFileName[1] == '.' && !fd.cFileName[2]))) continue;
        names.push(str_from_wide(fd.cFileName));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    vec_sort(names, [](const Str& a, const Str& b) { return str_icmp(a.c(), b.c()) < 0; });
    return true;
}

bool fs_file_info(const char* path, u64* writeTime, u32* size) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(WBuf(path), GetFileExInfoStandard, &d)) return false;
    if (writeTime) *writeTime = ((u64)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
    if (size) *size = d.nFileSizeHigh ? 0xFFFFFFFFu : d.nFileSizeLow;
    return true;
}

bool fs_is_readonly(const char* path) {
    DWORD a = GetFileAttributesW(WBuf(path));
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY);
}

bool fs_clear_readonly(const char* path) {
    WBuf w(path);
    DWORD a = GetFileAttributesW(w);
    if (a == INVALID_FILE_ATTRIBUTES) return false;
    return SetFileAttributesW(w, a & ~FILE_ATTRIBUTE_READONLY) != 0;
}

bool fs_dir_writable(const char* dir) {
    Str probe = temporary_name(path_join(dir, ".q4r-write-test").c());
    HANDLE h = CreateFileW(WBuf(probe), GENERIC_WRITE, 0, 0, CREATE_NEW,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, 0);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

bool fs_move(const char* src, const char* dst) {
    return move_file(WBuf(src), WBuf(dst), MOVEFILE_WRITE_THROUGH);
}

bool fs_file_size(const char* path, u64* size) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(WBuf(path), GetFileExInfoStandard, &d)) return false;
    if (size) *size = ((u64)d.nFileSizeHigh << 32) | d.nFileSizeLow;
    return true;
}

bool fs_free_space(const char* dir, u64* bytes) {
    ULARGE_INTEGER avail, total, freeAll;
    if (!GetDiskFreeSpaceExW(WBuf(dir), &avail, &total, &freeAll)) return false;
    if (bytes) *bytes = avail.QuadPart;
    return true;
}

bool fs_fixed_drive(const char* path) {
    Str full = fs_full_path(path);
    if (full.len() < 3 || full[1] != ':') return false;   // UNC paths: network shares have no Recycle Bin
    wchar_t root[4] = { (wchar_t)full[0], L':', L'\\', 0 };
    return GetDriveTypeW(root) == DRIVE_FIXED;
}

bool fs_recycle(const char* path, HWND owner) {
    Str full = fs_full_path(path);
    WBuf w(full);
    int n = wstr_len(w.c());
    wchar_t* from = (wchar_t*)mem_allocz((n + 2) * sizeof(wchar_t));   // double-null terminated
    memcpy(from, w.c(), n * sizeof(wchar_t));
    SHFILEOPSTRUCTW op;
    memset(&op, 0, sizeof(op));
    op.hwnd = owner;
    op.wFunc = FO_DELETE;
    op.pFrom = from;
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT | FOF_NOERRORUI;
    int r = SHFileOperationW(&op);
    mem_free(from);
    return r == 0 && !op.fAnyOperationsAborted && !fs_exists(full.c());
}

namespace {
struct CopyCtx { volatile LONG* permille; volatile LONG* cancel; BOOL* stop; };
}

static DWORD CALLBACK copy_progress(LARGE_INTEGER total, LARGE_INTEGER done, LARGE_INTEGER, LARGE_INTEGER,
                                    DWORD, DWORD, HANDLE, HANDLE, LPVOID data) {
    CopyCtx* c = (CopyCtx*)data;
    // scale both into int range with shifts (there is no CRT helper for 64-bit division)
    u64 t = (u64)total.QuadPart, d = (u64)done.QuadPart;
    while (t > 0x7FFFFFFFu) { t >>= 1; d >>= 1; }
    LONG pm = t ? (LONG)rt_min(1000.0f, (float)(int)d * 1000.0f / (float)(int)t) : 1000;
    if (c->permille) InterlockedExchange(c->permille, pm);
    if (c->cancel && *c->cancel) { *c->stop = TRUE; return PROGRESS_CANCEL; }
    return PROGRESS_CONTINUE;
}

bool fs_copy_progress(const char* src, const char* dst, volatile LONG* permille, volatile LONG* cancel) {
    BOOL stop = FALSE;
    CopyCtx ctx = { permille, cancel, &stop };
    if (permille) InterlockedExchange(permille, 0);
    BOOL ok = CopyFileExW(WBuf(src), WBuf(dst), copy_progress, &ctx, &stop, COPY_FILE_FAIL_IF_EXISTS);
    if (ok && permille) InterlockedExchange(permille, 1000);
    if (!ok) {
        DWORD le = GetLastError();
        if (le != ERROR_FILE_EXISTS) DeleteFileW(WBuf(dst));   // a cancelled or failed copy leaves nothing behind
        SetLastError(le);
    }
    return ok != 0;
}

// ---------------------------------------------------------------- paths
bool path_ansi_safe(const char* p) {
    WBuf w(p);
    BOOL lossy = FALSE;
    // UTF-8 as the system code page (a Windows 10 option) rejects these flags: every character fits then
    int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w, -1, 0, 0, 0, &lossy);
    return n <= 0 || !lossy;
}

Str path_for_ansi(const char* p) {
    if (path_ansi_safe(p)) return Str(p);
    WBuf w(p);
    wchar_t buf[MAX_PATH * 2];
    DWORD m = GetShortPathNameW(w, buf, COUNTOF(buf));
    if (m == 0 || m >= (DWORD)COUNTOF(buf)) return Str(p);   // no 8.3 names on this volume: the best we have
    return str_from_wide(buf, (int)m);
}

bool path_is_ascii(const char* p) {
    for (; *p; ++p) if ((u8)*p >= 0x80) return false;
    return true;
}

Str path_for_ascii(const char* p) {
    if (path_is_ascii(p)) return Str(p);
    WBuf w(p);
    wchar_t buf[MAX_PATH * 2];
    DWORD m = GetShortPathNameW(w, buf, COUNTOF(buf));
    return m && m < (DWORD)COUNTOF(buf) ? str_from_wide(buf, (int)m) : Str(p);
}

Str path_normalize(const char* p) {
    Str r(p);
    for (int i = 0; i < r.n; i++) if (r.p[i] == '/') r.p[i] = '\\';
    while (r.n > 3 && r.p[r.n - 1] == '\\') r.truncate(r.n - 1);   // keep "C:\"
    return r;
}

Str path_join(const char* a, const char* b) {
    Str r(a);
    if (r.n && r.p[r.n - 1] != '\\' && r.p[r.n - 1] != '/') r += '\\';
    while (*b == '\\' || *b == '/') b++;
    r += b;
    return r;
}

Str path_dir(const char* p) {
    Str s(p);
    for (int i = s.n - 1; i >= 0; i--)
        if (s.p[i] == '\\' || s.p[i] == '/') {
            if (i == 2 && s.p[1] == ':') return s.sub(0, 3);
            return s.sub(0, i);
        }
    return Str();
}

Str path_file(const char* p) {
    int n = str_len(p);
    for (int i = n - 1; i >= 0; i--)
        if (p[i] == '\\' || p[i] == '/') return Str(p + i + 1);
    return Str(p);
}

Str path_ext(const char* p) {
    Str f = path_file(p);
    int i = f.rfind_char('.');
    return i < 0 ? Str() : f.sub(i).lower();
}

bool path_ieq(const char* a, const char* b) {
    Str x = path_normalize(a), y = path_normalize(b);
    return str_ieq(x.c(), y.c());
}

bool path_is_under(const char* path, const char* root) {
    Str p = path_normalize(path), r = path_normalize(root);
    if (r.empty() || p.len() < r.len()) return false;
    if (str_nicmp(p.c(), r.c(), r.len()) != 0) return false;
    return p.len() == r.len() || p[r.len()] == '\\' || r[r.len() - 1] == '\\';
}

Str fs_exe_path() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(0, buf, COUNTOF(buf));
    if (n == 0 || n >= (DWORD)COUNTOF(buf)) return Str();
    return str_from_wide(buf, (int)n);
}

Str fs_exe_dir() { return path_dir(fs_exe_path().c()); }

Str fs_known_folder(int csidl) {
    wchar_t buf[MAX_PATH];
    if (SHGetFolderPathW(0, csidl | CSIDL_FLAG_CREATE, 0, SHGFP_TYPE_CURRENT, buf) != S_OK) {
        if (SHGetFolderPathW(0, csidl, 0, SHGFP_TYPE_CURRENT, buf) != S_OK) return Str();
    }
    return str_from_wide(buf);
}

Str fs_full_path(const char* p) {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetFullPathNameW(WBuf(p), COUNTOF(buf), buf, 0);
    if (n == 0 || n >= (DWORD)COUNTOF(buf)) return Str(p);
    return str_from_wide(buf, (int)n);
}
