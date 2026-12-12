// net.h - HTTPS downloads through WinINet, which is loaded only when a
// download starts (most launches never need it).
#pragma once
#include "rt/rt.h"

// Fetches url into path: written as path + ".part" and renamed once complete.
// Blocks, so run it on a worker thread. *permille goes 0..1000 when the size
// is known; a nonzero *cancel stops it. sha gets the file's SHA-256 and
// *bytes its size. False with err set when it fails.
bool net_download(const char* url, const char* path, volatile LONG* permille, volatile LONG* cancel,
                  u8 sha[32], u64* bytes, Str& err, u64 limit = 0);
