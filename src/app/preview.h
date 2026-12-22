// preview.h - what a setting does, drawn live for the Intel panel.
//
// Settings that change the picture get the procedural freight bay (gfx/scene.h)
// with a before / after split. The rest get a small diagram: the desk space a
// turn takes, how frames fall on a 144 Hz screen, which keys are bound.
#pragma once
#include "rt/rt.h"
#include "gfx/canvas.h"

// Draws the preview for a catalog setting's id, one of the launcher's own rows
// ("disp_mode", "disp_res", "disp_hz", "m_invert", "light_pack", "xhair_pick"),
// "bind:<command>", or a page at rest ("all", "all_screen", "all_audio",
// "all_keys", "all_game"). False when there is none: r is untouched then.
bool preview_draw(const char* id, const RectF& r);
bool preview_has(const char* id);
void preview_shutdown();      // stops the renderer's thread

// pages.cpp: the crosshair Quake 4 would draw with this profile's choice, or
// false when its picture isn't available. size: the width it gets, in pixels.
struct Profile;
bool draw_player_crosshair(const Profile& p, float cx, float cy, float size);
