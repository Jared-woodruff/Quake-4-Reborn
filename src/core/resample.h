// resample.h - resizing images with the filters Pillow uses (Lanczos-3 and
// box, the same tap positions and weights), so textures the launcher remasters
// come out like the ones the Python kit in tools/remaster made.
#pragma once
#include "rt/rt.h"
#include "core/image.h"

enum { RS_BOX, RS_LANCZOS };

// 8-bit RGBA with every channel on its own: alpha is not premultiplied,
// because game textures keep other things than coverage in it.
void resample(const Image& src, int w, int h, int filter, Image& out);
// Interleaved float channels (normal vectors), ch per pixel.
void resample_f(const float* src, int sw, int sh, int ch, int w, int h, int filter, Vec<float>& out);
// Half the size (at least 1x1): 2x2 averages, the box filter for odd sizes.
void downsample_half(const Image& src, Image& out);
