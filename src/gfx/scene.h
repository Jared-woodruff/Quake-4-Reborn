// scene.h - the small 3D scene behind the live setting previews.
//
// An original freight bay, modelled, textured and lit in code and drawn by a
// ray caster at preview size. It exists so the launcher can show what a
// graphics setting does to a picture instead of only describing it. Nothing in
// it comes from Quake 4, and it is a study of the technique, not a capture of
// the game's renderer: jagged edges are real coverage sampling, blurry floors
// are real mip selection, stencil shadows are real shadow rays.
#pragma once
#include "rt/rt.h"
#include "core/image.h"

enum SceneShot {
    SHOT_BAY,       // down the bay: lights, shadows, effects
    SHOT_FLOOR,     // low, along the deck plates: texture filtering
    SHOT_PANEL,     // close to the blast door: texture detail
    SHOT_CABLES,    // up at the cables and the mesh: edges
    SHOT_BARRIER,   // the barricade that gets shot at: decals, impacts
    SHOT_DOOR,      // out through the open door: the sky
    SHOT_COUNT
};

struct SceneLook {
    int shot = SHOT_BAY;
    float fov = 84;                 // horizontal degrees on a 4:3 screen, as g_fov counts them
    // edges and texture filtering
    int samples = 1;                // coverage samples per pixel on edges (MSAA)
    bool alphaToCoverage = false;   // the mesh's cut-outs get them too
    int aniso = 1;
    float lodBias = 0;
    // texture storage; only SHOT_PANEL gets close enough to tell
    int texels = 512;               // the largest side kept: colour,
    int bumpTexels = 512;           // normal maps
    int glossTexels = 512;          // and gloss maps
    bool compressed = false;        // colour as DXT1
    bool packedNormals = false;     // normals as RXGB (DXT5)
    // light
    bool shadows = true, specular = true, bump = true, ambient = true;
    float flatLight = 0;            // r_forceAmbient, 0..1
    int bolt = 0;                   // a shot in flight: 1 = drawn, 2 = it lights the bay too
    int flash = 0;                  // muzzle flash: the same
    int player = 0;                 // a lamp behind the viewer: 2 = their shadow falls ahead
    // effects
    float sparks = 0;               // bse_scale
    int impacts = 0;                // pellet hits that get their effect
    bool decals = false;
    int brass = 0;                  // shell casings on the deck
    bool sky = false, blackSky = false;   // the door stands open
    bool doubleVision = false;
    // output
    float brightness = 1, gamma = 1;
    float sharpness = 1;            // below 1: rendered smaller and scaled up
    bool tear = false;

    bool operator==(const SceneLook& o) const = default;
};

// Where the muzzle of a weapon held at the lower right is, as a fraction of the
// picture: the flash is drawn there, and the caller's weapon should end there.
static const float SCENE_MUZZLE_X = 0.60f, SCENE_MUZZLE_Y = 0.62f;

// Draws the scene w x h. The textures are made on the first call and kept.
// Not reentrant: one thread at a time (it starts helpers of its own). Call
// dxt_init() first. False when *cancel became nonzero.
bool scene_render(const SceneLook& look, int w, int h, Image& out, volatile LONG* cancel = 0);
