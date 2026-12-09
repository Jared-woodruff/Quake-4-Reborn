// image.h - 32-bit images, TGA reading and writing, PNG writing.
#pragma once
#include "rt/rt.h"

// Pixels are 0xAARRGGBB (B, G, R, A bytes in memory), rows top-down.
struct Image {
    int w = 0, h = 0;
    Vec<u32> px;
    void alloc(int W, int H) { w = W; h = H; px.resize(W * H); }
    bool ok() const { return w > 0 && h > 0 && px.n == w * h; }
    u32* row(int y) { return px.d + y * w; }
    const u32* row(int y) const { return px.d + y * w; }
};

bool tga_decode(const u8* data, int n, Image& out);
// An uncompressed TGA with rows bottom-up, like the game's own: 32-bit with
// alpha, else 24-bit.
void tga_encode(const Image& img, bool alpha, Vec<u8>& out);
// 8-bit grey, grey + alpha, RGB, RGBA and palette images, not interlaced.
bool png_decode(const u8* data, int n, Image& out);
bool png_write(const char* path, const Image& img);     // stored (uncompressed) deflate
bool png_write_rgba(const char* path, const Image& img); // with alpha; stored deflate

// zlib helpers shared with the archive reader. zlib_init() builds the shared
// tables; call it on the main thread before starting threads that decode.
void zlib_init();
u32  crc32_update(u32 crc, const u8* p, int n);
bool inflate_raw(const u8* src, int srcLen, u8* dst, int dstLen, int* outLen = 0);
// Table-driven inflate, several times faster than inflate_raw, for big data.
// Returns ZINF_DONE at the end of the stream, ZINF_FULL when dst filled up
// first (decoding stops there: reading a file's first bytes), ZINF_ERROR on
// corrupt or truncated data.
enum { ZINF_ERROR = 0, ZINF_DONE = 1, ZINF_FULL = 2 };
int  zinflate(const u8* src, int srcLen, u8* dst, int dstLen, int* outLen);
