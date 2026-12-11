// The light projections are native-size TGA images, separate from the
// material remaster. The library pack itself stores the editable recipe.
#pragma once
#include "game/q4mods.h"
#include "core/image.h"

#define ATMOSPHERE_ID "q4reborn_atmosphere"
struct LightMix {
    int power = 100;   // 70..130
    int spread = 0;    // -100..100, changes midtones
    int warmth = 0;    // -100..100
    bool operator==(const LightMix&) const = default;
};
struct LightLook { const char* name; const char* hint; LightMix mix; };
enum { LIGHT_LOOK_COUNT = 4 };
extern const LightLook LIGHT_LOOKS[LIGHT_LOOK_COUNT];
const char* light_look(const LightMix& mix);

struct LightMap {
    Str path;
    Image original;
};
bool light_scan(const Q4Install& game, const char* lang, Vec<LightMap>& maps, Str& err, volatile LONG* stop = 0);
void light_grade(const Image& source, const LightMix& mix, Image& result);
bool light_recipe(const PackInfo& info, LightMix& mix);
// Replacing a previous Atmosphere pack preserves its order and on/off state.
// Pass its last recipe on update. A name collision must never replace a mod.
bool light_install(PackLibrary& lib, const Vec<LightMap>& maps, const LightMix& mix,
                   const LightMix* previous, HWND owner, Str& err);
