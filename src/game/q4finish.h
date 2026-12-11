// Optional finishing passes shared by the pack writer and Material Studio.
#pragma once
#include "core/image.h"

enum { RM_CLASSIC, RM_REFINED, RM_STRONG };
enum { MAT_COLOUR, MAT_NORMAL, MAT_SPECULAR, MAT_EFFECT, MAT_REFLECTION, MAT_GUI, MAT_MASK };
const char* rm_style(int style);
const char* rm_kind(int kind);
void rm_detail(Image& img, int kind, int style, int scale, bool tiled);
void rm_relief(float* xyz, int count, int style);
void rm_effect_half(const Image& src, Image& dst);
