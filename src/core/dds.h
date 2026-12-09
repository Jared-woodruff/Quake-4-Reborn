// dds.h - DirectDraw Surface textures: reading the game's own (.dds in the
// paks) and writing new ones with block compression and a full mip chain.
//
// Formats are the ones Quake 4 ships: DXT1 (opaque colour), DXT5 (colour
// with alpha) and RXGB, its normal-map layout (DXT5 holding 0, y, z, x so the
// x component gets the better alpha channel), plus uncompressed 32-bit.
#pragma once
#include "rt/rt.h"
#include "core/image.h"

enum DdsFormat { DDS_UNKNOWN, DDS_DXT1, DDS_DXT3, DDS_DXT5, DDS_RXGB, DDS_RGBA, DDS_RGB };

struct DdsInfo {
    int w = 0, h = 0, mips = 1;
    int format = DDS_UNKNOWN;
};

const char* dds_format_name(int format);   // "DXT1", "RXGB", ...
bool dds_info(const u8* data, int n, DdsInfo& out);   // needs the 128-byte header
// The biggest level as 0xAARRGGBB. RXGB normal maps come back as plain RGB
// normals (x moved back from alpha to red) with alpha 255.
bool dds_decode(const u8* data, int n, Image& out);

// Builds the lookup tables of the encoder. Call once on the main thread
// before threads that encode.
void dxt_init();
// A whole file from a mip chain (biggest level first, each one half the size
// of the one before, down to 1x1). format: DDS_DXT1 (alpha is ignored),
// DDS_DXT5, DDS_RXGB (levels already in the 0, y, z, x layout) or DDS_RGBA.
// False when *cancel became nonzero.
bool dds_encode(const Vec<Image>& levels, int format, Vec<u8>& out, volatile LONG* cancel = 0);
u64  dds_bytes(int w, int h, int format);   // file size with every mip level

// Single 4x4 blocks, for tests. px: 16 pixels row by row; mask: bit i set
// when pixel i is inside the image.
void dxt_color_block(const u32* px, u32 mask, bool dxt1, u8 out[8]);
void dxt_alpha_block(const u32* px, u32 mask, u8 out[8]);
void dxt_decode_block(const u8* block, int format, u32 out[16]);
