#include "core/log.h"
#include "core/fs.h"

static Str g_logPath;
static HANDLE g_log = INVALID_HANDLE_VALUE;

void log_open(const char* path) {
    g_logPath = path;
    u32 size = 0;
    if (fs_file_info(path, 0, &size) && size > 256 * 1024) {
        Str old = Str(path) + ".old";
        MoveFileExW(WBuf(path), WBuf(old), MOVEFILE_REPLACE_EXISTING);
    }
    g_log = CreateFileW(WBuf(path), FILE_APPEND_DATA, FILE_SHARE_READ, 0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
}

const char* log_path() { return g_logPath.c(); }

void log_write(const char* fmt, ...) {
    char buf[2048];
    SYSTEMTIME st;
    GetLocalTime(&st);
    int n = fmt_buf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d  ", st.wYear, st.wMonth, st.wDay,
                    st.wHour, st.wMinute, st.wSecond);
    va_list ap;
    va_start(ap, fmt);
    n += fmt_v(buf + n, (int)sizeof(buf) - n - 3, fmt, ap);
    va_end(ap);
    buf[n++] = '\r';
    buf[n++] = '\n';
    buf[n] = 0;
    OutputDebugStringA(buf);
    if (g_log != INVALID_HANDLE_VALUE) {
        DWORD w;
        WriteFile(g_log, buf, (DWORD)n, &w, 0);
    }
}
