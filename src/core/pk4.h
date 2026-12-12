// pk4.h - Quake 4 .pk4 archives (plain zip files): reading, and writing
// packs with stored (uncompressed) entries.
#pragma once
#include "rt/rt.h"

struct Pk4 {
    struct Entry {
        Str name;            // as stored, '/' separators
        u32 crc = 0;
        u32 offset = 0;      // local header offset
        u32 csize = 0, usize = 0;
        u16 method = 0;      // 0 stored, 8 deflate
        u16 flags = 0;       // bit 0: encrypted
    };
    HANDLE f = INVALID_HANDLE_VALUE;
    Vec<Entry> entries;

    ~Pk4() { close(); }
    bool open(const char* path);
    void close();
    int  find(const char* name) const;                       // case-insensitive; '\' or '/'
    // Reads use the offset of each call, so threads may share one open Pk4.
    bool read(int idx, Vec<u8>& out);
    bool extract(int idx, const char* destination);
    // The first n bytes of a file (fewer when it is shorter), without
    // decompressing the rest: headers of big images.
    bool read_head(int idx, int n, Vec<u8>& out);
    void list(const char* prefix, const char* ext, Vec<Str>& out) const;
};

// Writes a plain zip with stored (uncompressed) entries dated now. Small
// archives only: the self-test's sample packs.
struct Pk4File { Str name; Vec<u8> data; };
bool pk4_write_stored(const char* path, const Vec<Pk4File>& files);

// A zip written file by file with stored entries dated now (Quake 4 ignores a
// .dds older than the image it replaces). Under 4 GB: no zip64.
struct Pk4Writer {
    HANDLE f = INVALID_HANDLE_VALUE;
    Vec<u8> cd;          // central directory so far
    u32 offset = 0, count = 0;
    u32 dosTime = 0, dosDate = 0;
    bool failed = false;
    ~Pk4Writer() { abort(); }
    bool open(const char* path);
    bool add(const char* name, const void* data, u32 n);
    bool finish();       // writes the directory and closes; false if anything failed
    void abort();        // closes without finishing (the caller deletes the file)
};
