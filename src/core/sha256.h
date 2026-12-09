// sha256.h - SHA-256 (FIPS 180-4), for checking downloads.
#pragma once
#include "rt/rt.h"

struct Sha256 {
    u32 h[8];
    u8 buf[64];
    u64 total = 0;
    int fill = 0;
    Sha256();
    void update(const void* data, size_t n);
    void finish(u8 out[32]);
};

Str sha256_hex(const u8 digest[32]);   // lowercase
bool sha256_file(const char* path, u8 out[32]);
