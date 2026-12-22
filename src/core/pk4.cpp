#include "core/pk4.h"
#include "core/image.h"
#include "core/fs.h"

static u16 rd16(const u8* p) { return (u16)(p[0] | (p[1] << 8)); }
static u32 rd32(const u8* p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }

// Positioned read: the offset travels with the call, so threads can share the handle.
static bool read_at(HANDLE f, u32 off, void* buf, u32 n) {
    OVERLAPPED ov;
    memset(&ov, 0, sizeof(ov));
    ov.Offset = off;
    DWORD got = 0;
    return ReadFile(f, buf, n, &got, &ov) && got == n;
}

bool Pk4::open(const char* path) {
    close();
    WBuf w(path);
    f = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD hi = 0;
    DWORD size = GetFileSize(f, &hi);
    if (hi || size < 22) { close(); return false; }
    // end of central directory: in the last 64 KB + 22 bytes
    u32 tail = rt_min<u32>(size, 65557u);
    Vec<u8> buf;
    buf.resize((int)tail);
    if (!read_at(f, size - tail, buf.d, tail)) { close(); return false; }
    int eocd = -1;
    for (int i = (int)tail - 22; i >= 0; i--)
        if (rd32(buf.d + i) == 0x06054b50) { eocd = i; break; }
    if (eocd < 0) { close(); return false; }
    u32 count = rd16(buf.d + eocd + 10);
    u32 cdSize = rd32(buf.d + eocd + 12);
    u32 cdOff = rd32(buf.d + eocd + 16);
    if (cdOff > size || cdSize > size - cdOff || cdSize > (64u << 20)) { close(); return false; }
    Vec<u8> cd;
    cd.resize((int)cdSize);
    if (!read_at(f, cdOff, cd.d, cdSize)) { close(); return false; }
    entries.reserve((int)count);
    u32 p = 0;
    while (p + 46 <= cdSize && rd32(cd.d + p) == 0x02014b50) {
        const u8* h = cd.d + p;
        int nl = rd16(h + 28), xl = rd16(h + 30), cl = rd16(h + 32);
        if (!nl || p + 46 + nl + xl + cl > cdSize || (u32)entries.n >= count) { close(); return false; }
        Entry& e = entries.push();
        e.flags = rd16(h + 8);
        e.method = rd16(h + 10);
        e.crc = rd32(h + 16);
        e.csize = rd32(h + 20);
        e.usize = rd32(h + 24);
        e.offset = rd32(h + 42);
        e.name = Str((const char*)h + 46, nl);
        p += 46 + nl + xl + cl;
    }
    if (!entries.n || (u32)entries.n != count) { close(); return false; }
    return true;
}

void Pk4::close() {
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    f = INVALID_HANDLE_VALUE;
    entries.clear();
}

static bool name_eq(const char* a, const char* b) {
    for (;; a++, b++) {
        char x = *a == '\\' ? '/' : to_lower(*a);
        char y = *b == '\\' ? '/' : to_lower(*b);
        if (x != y) return false;
        if (!x) return true;
    }
}

int Pk4::find(const char* name) const {
    for (int i = 0; i < entries.n; i++) if (name_eq(entries[i].name.c(), name)) return i;
    return -1;
}

static bool data_offset(HANDLE f, const Pk4::Entry& e, u32* data) {
    u8 lh[30];
    if (!read_at(f, e.offset, lh, 30) || rd32(lh) != 0x04034b50) return false;
    *data = e.offset + 30 + rd16(lh + 26) + rd16(lh + 28);
    return true;
}

bool Pk4::read(int idx, Vec<u8>& out) {
    if (idx < 0 || idx >= entries.n || f == INVALID_HANDLE_VALUE) return false;
    const Entry& e = entries[idx];
    if (e.usize > (64u << 20) || e.csize > (65u << 20) || (e.flags & 1)) return false;
    u32 data;
    if (!data_offset(f, e, &data)) return false;
    out.resize((int)e.usize);
    if (e.method == 0) return e.csize == e.usize && read_at(f, data, out.d, e.usize);
    if (e.method != 8) return false;
    Vec<u8> comp;
    comp.resize((int)e.csize);
    if (!read_at(f, data, comp.d, e.csize)) return false;
    int got = 0;
    return zinflate(comp.d, comp.n, out.d, out.n, &got) == ZINF_DONE && got == (int)e.usize;
}

// File-backed buffers keep the full Windows engine package out of the heap.
// The caller owns a new, private staging directory. Never replace an existing file.
bool Pk4::extract(int idx, const char* destination) {
    if (idx < 0 || idx >= entries.n || f == INVALID_HANDLE_VALUE) return false;
    const Entry& e = entries[idx];
    u32 offset;
    if (e.usize > (1024u << 20) || e.csize > (1025u << 20) || (e.flags & 1) ||
        (e.method != 0 && e.method != 8) || !data_offset(f,e,&offset) ||
        offset > GetFileSize(f,0) || e.csize > GetFileSize(f,0)-offset) return false;
    WBuf file(destination);
    HANDLE out = CreateFileW(file,GENERIC_READ|GENERIC_WRITE,0,0,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,0);
    if (out == INVALID_HANDLE_VALUE) return false;
    bool ok = false;
    if (!e.usize) {
        ok = e.crc == 0;
    } else if (e.csize) {
        SYSTEM_INFO sys; GetSystemInfo(&sys);
        DWORD gap = offset % sys.dwAllocationGranularity;
        HANDLE inMap = CreateFileMappingW(f,0,PAGE_READONLY,0,0,0);
        HANDLE outMap = CreateFileMappingW(out,0,PAGE_READWRITE,0,e.usize,0);
        const u8* base = inMap ? (const u8*)MapViewOfFile(inMap,FILE_MAP_READ,0,offset-gap,e.csize+gap) : 0;
        u8* dst = outMap ? (u8*)MapViewOfFile(outMap,FILE_MAP_WRITE,0,0,e.usize) : 0;
        if (base && dst) {
            int written = 0;
            if (e.method == 8)
                ok = zinflate(base+gap,e.csize,dst,e.usize,&written) == ZINF_DONE && written == (int)e.usize;
            else if (e.csize == e.usize) { memcpy(dst,base+gap,e.usize); ok = true; }
            ok = ok && crc32_update(0,dst,e.usize) == e.crc && FlushViewOfFile(dst,0);
        }
        if (dst) UnmapViewOfFile(dst);
        if (base) UnmapViewOfFile(base);
        if (outMap) CloseHandle(outMap);
        if (inMap) CloseHandle(inMap);
    }
    if (ok) ok = FlushFileBuffers(out) != 0;
    CloseHandle(out);
    if (!ok) DeleteFileW(file);
    return ok;
}

bool Pk4::read_head(int idx, int n, Vec<u8>& out) {
    if (idx < 0 || idx >= entries.n || f == INVALID_HANDLE_VALUE || n <= 0) return false;
    const Entry& e = entries[idx];
    if (e.flags & 1) return false;
    u32 data;
    if (!data_offset(f, e, &data)) return false;
    u32 want = rt_min<u32>((u32)n, e.usize);
    out.resize((int)want);
    if (!want) return true;
    if (e.method == 0) return read_at(f, data, out.d, want);
    if (e.method != 8 || e.csize > (65u << 20)) return false;   // read()'s limit
    // a few KB of compressed data hold the first bytes; read more only when they don't
    for (u32 take = rt_min<u32>(e.csize, 4096 + want);; take = e.csize) {
        Vec<u8> comp;
        comp.resize((int)take);
        if (!read_at(f, data, comp.d, take)) return false;
        int got = 0;
        int r = zinflate(comp.d, comp.n, out.d, out.n, &got);
        if (r != ZINF_ERROR && got == (int)want) return true;
        if (take == e.csize) return false;
    }
}

void Pk4::list(const char* prefix, const char* ext, Vec<Str>& out) const {
    int pl = str_len(prefix);
    for (int i = 0; i < entries.n; i++) {
        const Str& n = entries[i].name;
        if (n.len() <= pl || str_nicmp(n.c(), prefix, pl) != 0) continue;
        if (ext && !n.lower().ends_with(ext)) continue;
        out.push(n);
    }
}

// ============================================================ writing
static void put16(Vec<u8>& o, u32 v) { o.push((u8)v); o.push((u8)(v >> 8)); }
static void put32(Vec<u8>& o, u32 v) { put16(o, v & 0xFFFF); put16(o, v >> 16); }

bool pk4_write_stored(const char* path, const Vec<Pk4File>& files) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    u32 dosTime = ((u32)st.wHour << 11) | ((u32)st.wMinute << 5) | ((u32)st.wSecond >> 1);
    u32 dosDate = ((u32)(st.wYear - 1980) << 9) | ((u32)st.wMonth << 5) | (u32)st.wDay;
    Vec<u8> out, cd;
    for (int i = 0; i < files.n; i++) {
        const Pk4File& f = files[i];
        u32 crc = crc32_update(0, f.data.d, f.data.n);
        u32 off = (u32)out.n;
        for (int pass = 0; pass < 2; pass++) {   // local header, then the central directory record
            Vec<u8>& o = pass ? cd : out;
            put32(o, pass ? 0x02014b50u : 0x04034b50u);
            if (pass) put16(o, 20);              // made by
            put16(o, 20);                        // version needed
            put16(o, 0);                         // flags
            put16(o, 0);                         // stored
            put16(o, dosTime);
            put16(o, dosDate);
            put32(o, crc);
            put32(o, (u32)f.data.n);
            put32(o, (u32)f.data.n);
            put16(o, (u32)f.name.len());
            put16(o, 0);                         // extra
            if (pass) {
                put16(o, 0); put16(o, 0); put16(o, 0);   // comment, disk, internal attributes
                put32(o, 0);                     // external attributes
                put32(o, off);
            }
            for (int k = 0; k < f.name.len(); k++) o.push((u8)f.name[k]);
            if (!pass) for (int k = 0; k < f.data.n; k++) o.push(f.data[k]);
        }
    }
    u32 cdOff = (u32)out.n;
    for (int i = 0; i < cd.n; i++) out.push(cd[i]);
    put32(out, 0x06054b50u);
    put16(out, 0); put16(out, 0);
    put16(out, (u32)files.n); put16(out, (u32)files.n);
    put32(out, (u32)cd.n);
    put32(out, cdOff);
    put16(out, 0);
    return fs_write(path, out.d, out.n);
}

// ============================================================ streaming writer
bool Pk4Writer::open(const char* path) {
    abort();
    f = CreateFileW(WBuf(path), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    SYSTEMTIME st;
    GetLocalTime(&st);
    dosTime = ((u32)st.wHour << 11) | ((u32)st.wMinute << 5) | ((u32)st.wSecond >> 1);
    dosDate = ((u32)(st.wYear - 1980) << 9) | ((u32)st.wMonth << 5) | (u32)st.wDay;
    cd.clear();
    offset = count = 0;
    failed = false;
    return true;
}

static bool write_all(HANDLE f, const void* p, u32 n) {
    DWORD w = 0;
    return WriteFile(f, p, n, &w, 0) && w == n;
}

bool Pk4Writer::add(const char* name, const void* data, u32 n) {
    if (f == INVALID_HANDLE_VALUE || failed) return false;
    int nl = str_len(name);
    if ((u64)offset + 30 + nl + n > 0xFFFFFFF0ull || count >= 0xFFFF) { failed = true; return false; }
    u32 crc = crc32_update(0, (const u8*)data, (int)n);
    Vec<u8> lh;
    put32(lh, 0x04034b50u);
    put16(lh, 20); put16(lh, 0); put16(lh, 0);
    put16(lh, dosTime); put16(lh, dosDate);
    put32(lh, crc); put32(lh, n); put32(lh, n);
    put16(lh, (u32)nl); put16(lh, 0);
    for (int k = 0; k < nl; k++) lh.push((u8)name[k]);
    if (!write_all(f, lh.d, (u32)lh.n) || (n && !write_all(f, data, n))) { failed = true; return false; }
    put32(cd, 0x02014b50u);
    put16(cd, 20); put16(cd, 20); put16(cd, 0); put16(cd, 0);
    put16(cd, dosTime); put16(cd, dosDate);
    put32(cd, crc); put32(cd, n); put32(cd, n);
    put16(cd, (u32)nl); put16(cd, 0); put16(cd, 0); put16(cd, 0); put16(cd, 0);
    put32(cd, 0);
    put32(cd, offset);
    for (int k = 0; k < nl; k++) cd.push((u8)name[k]);
    offset += (u32)lh.n + n;
    count++;
    return true;
}

bool Pk4Writer::finish() {
    if (f == INVALID_HANDLE_VALUE) return false;
    Vec<u8> end;
    put32(end, 0x06054b50u);
    put16(end, 0); put16(end, 0);
    put16(end, count); put16(end, count);
    put32(end, (u32)cd.n);
    put32(end, offset);
    put16(end, 0);
    bool ok = !failed && write_all(f, cd.d, (u32)cd.n) && write_all(f, end.d, (u32)end.n) && FlushFileBuffers(f);
    CloseHandle(f);
    f = INVALID_HANDLE_VALUE;
    return ok;
}

void Pk4Writer::abort() {
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    f = INVALID_HANDLE_VALUE;
}
