#include "game/q4atmosphere.h"
#include "core/fs.h"
#include "core/ini.h"
#include "core/pk4.h"

const LightLook LIGHT_LOOKS[] = {
    { "Foundry",    "Warm pools of industrial light",    { 106, -32,  64 } },
    { "Cold Steel", "Cool spill across metal surfaces",  { 104,  32, -70 } },
    { "Blacksite",  "Tight beams and deep shadows",     {  96, -74, -16 } },
    { "Beacon",     "Broader light in dark corridors",  { 110,  70,   8 } }
};

const char* light_look(const LightMix& mix) {
    for (const LightLook& look : LIGHT_LOOKS) if (mix == look.mix) return look.name;
    return mix == LightMix() ? "Original" : "Custom";
}

static bool valid(const LightMix& mix) {
    return mix.power >= 70 && mix.power <= 130 && mix.spread >= -100 && mix.spread <= 100 &&
           mix.warmth >= -100 && mix.warmth <= 100;
}

// Positive list of 2D room and fixture projections. No falloff strips,
// makeIntensity inputs, fog, flashlight, fire or lights with a DDS sibling.
static const char* const FIXTURES[] = {
    "squarelight1", "round", "round2", "round3", "squareishlight", "rav_squarebevel",
    "rav_spot", "rav_spot_02", "j_square", "j_square2", "p_light1", "p_light2",
    "processspot01", "ceiling01_1_lit", "t5_ceiling_1", "med_light_1", "med_light_3",
    "med_light_3a", "floor3_1_round", "floor_06a", "floor_06a2", "floor_06a3",
    "stroy_floor_06a", "t_floor_1a", "t_floor_1a_1x2", "t_floor_1a_1x3", "t_floor_1a_1x4",
    "t_floor_1a_2", "t_window_1", "wall_light_1_5", "wall_light_1_7", "wall_light_1_7b"
};

static Str fixture_path(int i) { return Str::fmt("gfx/lights/%s.tga", FIXTURES[i]); }

static int fixture_index(const Str& path) {
    if (!path.starts_with("gfx/lights/")) return -1;
    for (int i = 0; i < COUNTOF(FIXTURES); ++i) if (path == fixture_path(i)) return i;
    return -1;
}

bool light_scan(const Q4Install& game, const char* lang, Vec<LightMap>& maps, Str& err, volatile LONG* stop) {
    maps.clear();
    err.clear();
    Vec<Str> archives;
    q4_paks(game, lang, archives);
    // Use the highest priority instance of each image. A broken override
    // cannot silently expose an older version underneath.
    LightMap found[COUNTOF(FIXTURES)];
    for (int i = 0; i < archives.n; ++i) {
        if (stop && *stop) return false;
        Pk4 z;
        if (!z.open(archives[i].c()) || z.find("addon.conf") >= 0) continue;   // add-on paks load only for their own maps
        for (int j = 0; j < z.entries.n; ++j) {
            const Pk4::Entry& e = z.entries[j];
            if (!str_istarts(e.name.c(), "gfx/") && !str_istarts(e.name.c(), "gfx\\")) continue;
            Str path = e.name.lower();
            for (int k = 0; k < path.len(); k++) if (path.p[k] == '\\') path.p[k] = '/';
            int n = fixture_index(path);
            if (n < 0 || !found[n].path.empty()) continue;
            found[n].path = path;
            Vec<u8> data;
            if (e.usize > 512*1024 || !z.read(j, data) || data.n < 18 || data[1] ||
                (data[2] != 2 && data[2] != 10) || data[16] != 24 || (data[17] & 0xD0) ||
                18 + data[0] > data.n) continue;
            int w = data[12] + 256*data[13], h = data[14] + 256*data[15];
            if (w < 16 || h < 16 || w > 256 || h > 256) continue;
            Image im;
            if (tga_decode(data.d, data.n, im)) found[n].original = mv(im);
        }
    }
    for (LightMap& m : found) if (m.original.ok()) maps.push(mv(m));
    if (!maps.n) err = "No compatible room lights found in the game archives.";
    return maps.n > 0;
}

// Fixed endpoints on the spread curve keep dark cutouts black. The tint
// attenuates opposing channels rather than adding colour in the shadows.
// Calculate three small tables once per map, including for the live preview.
void light_grade(const Image& src, const LightMix& m, Image& dst) {
    float t = m.warmth * 0.01f, s = m.spread * 0.0065f;
    float gain[] = { 1.0f - rt_max(t, 0.0f)*0.64f,
                     1.0f - rt_max(t*0.31f, -t*0.17f),
                     1.0f + rt_min(t, 0.0f)*0.58f };
    u32 lut[3][256];
    for (int i = 0; i < 256; ++i) {
        float x = i / 255.0f;
        float v = x * (1+s) / (1-s + 2*s*x);
        for (int c = 0; c < 3; ++c) {
            // Ease positive gain back toward white to keep gradients at
            // the heart of a beam instead of clipping whole bands.
            float k = gain[c] * (m.power * 0.01f);
            float y = k > 1 ? v*k/(1+(k-1)*v) : v*k;
            lut[c][i] = (u32)rt_clamp(f_iround(255*y), 0, 255) << (8*c);
        }
    }
    dst.alloc(src.w, src.h);
    for (int i = 0; i < src.px.n; ++i) {
        u32 p = src.px[i];
        dst.px[i] = (p & 0xff000000u) | lut[0][p & 255] | lut[1][(p>>8) & 255] | lut[2][(p>>16) & 255];
    }
}

static const char* const MANIFEST = "q4reborn/pack.ini";
bool light_recipe(const PackInfo& info, LightMix& mix) {
    if (!info.id.ieq(ATMOSPHERE_ID) || info.size > (8u << 20) || !info.problem.empty()) return false;
    Pk4 z;
    if (!z.open(info.path.c()) || z.entries.n < 2 || z.entries.n > COUNTOF(FIXTURES)+1) return false;
    int index = -1;
    bool seen[COUNTOF(FIXTURES)] = {};
    for (int i = 0; i < z.entries.n; ++i) {
        const Str& path = z.entries[i].name;
        if (path == MANIFEST && index < 0) { index = i; continue; }
        int f = fixture_index(path);
        if (f < 0 || seen[f]) return false;
        seen[f] = true;
    }
    Vec<u8> data;
    if (index < 0 || z.entries[index].usize > 4096 || !z.read(index, data)) return false;
    data.push((u8)0);
    Ini ini;
    ini.parse((const char*)data.d);
    if (ini.get_int("atmosphere","format") != 1) return false;
    LightMix m{ini.get_int("atmosphere","power",-999), ini.get_int("atmosphere","spread",-999),
               ini.get_int("atmosphere","warmth",-999)};
    if (!valid(m)) return false;
    mix = m;
    return true;
}

bool light_install(PackLibrary& lib, const Vec<LightMap>& maps, const LightMix& mix,
                   const LightMix* previous, HWND owner, Str& err) {
    err.clear();
    if (lib.root.empty() || !maps.n || !valid(mix) || mix == LightMix()) {
        err = "Select a light profile or adjust a slider first.";
        return false;
    }
    pack_scan(lib, false);
    int idx = pack_find_id(lib, ATMOSPHERE_ID);
    LightMix last;
    if ((idx >= 0) != (previous != 0) || (idx >= 0 && (!light_recipe(lib.packs[idx],last) || !(last == *previous)))) {
        err = "The pack changed or its name is in use. Reopen Atmosphere to review it.";
        return false;
    }
    bool seen[COUNTOF(FIXTURES)] = {};
    u64 bytes = 4096;
    for (int i = 0; i < maps.n; ++i) {
        const LightMap& m = maps[i];
        int n = fixture_index(m.path);
        if (n < 0 || seen[n] || !m.original.ok() || m.original.w > 256 || m.original.h > 256) {
            err = "The light map list is invalid. Reopen Atmosphere.";
            return false;
        }
        seen[n] = true;
        bytes += 256 + 3*m.original.px.n;
    }
    if (!pack_check_space(lib, bytes, err)) return false;
    Str tmp = pack_incoming_path(lib, ATMOSPHERE_ID);
    Pk4Writer writer;
    if (!writer.open(tmp.c())) { err = "Could not create a pack in the launcher library."; return false; }
    Str manifest = Str::fmt("[pack]\r\nname=Atmosphere - %s\r\nversion=1.0\r\nauthor=Quake 4 Reborn\r\n"
        "description=Room lights and fixtures. Power %d%%, spread %d, warmth %d. Edit in Graphics > Atmosphere.\r\n"
        "[atmosphere]\r\nformat=1\r\npower=%d\r\nspread=%d\r\nwarmth=%d\r\n",
        light_look(mix), mix.power, mix.spread, mix.warmth, mix.power, mix.spread, mix.warmth);
    bool ok = writer.add(MANIFEST, manifest.c(), manifest.len());
    Image result;
    Vec<u8> data;
    for (int i = 0; ok && i < maps.n; ++i) {
        light_grade(maps[i].original, mix, result);
        tga_encode(result, false, data);
        ok = writer.add(maps[i].path.c(), data.d, data.n);
    }
    if (ok) ok = writer.finish();
    writer.abort();
    PackInfo info;
    info.id = ATMOSPHERE_ID;
    info.path = tmp;
    LightMix check;
    if (!ok || !pack_inspect(tmp.c(), info) || info.textures != maps.n ||
        !light_recipe(info, check) || !(check == mix)) {
        fs_delete(tmp.c());
        err = "The new light pack could not be verified. Check the free space in the library.";
        return false;
    }
    return pack_finish_add(lib, tmp.c(), info, idx >= 0, owner, err);
}
