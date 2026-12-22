// Atmosphere: preview and create a small, reversible library pack.
#include "app/tools.h"
#include "game/q4atmosphere.h"
#include "core/resample.h"

namespace {
float S(float x) { return app.s * x; }
Font* F(int face, float px) { return font_get(face, f_iround(S(px))); }

struct LightScan {
    Q4Install game;
    Str lang, error;
    Vec<LightMap> maps;
    HANDLE thread = 0;
    volatile LONG stop = 0;
};
struct Editor {
    LightScan* scan = 0;
    Vec<LightMap> maps;
    Vec<Str> choices;
    Str error;
    bool existing = false, enabled = false, conflict = false;
    LightMix mix = LIGHT_LOOKS[0].mix, previous, shown;
    int index = 0, cached = -1, mode = 0;
    float split = 0.37f;
    Image bay, original, result, light;
};
Editor ed;

DWORD WINAPI read_lights(LPVOID ptr) {
    LightScan& job = *(LightScan*)ptr;
    light_scan(job.game, job.lang.c(), job.maps, job.error, &job.stop);
    return 0;
}

void map_names() {
    for (int i = 0; i < ed.maps.n; ++i) ed.choices.push(ed.maps[i].path.sub(11));
}

void poll() {
    if (!ed.scan) return;
    if (WaitForSingleObject(ed.scan->thread, 0) != WAIT_OBJECT_0) { ui.request_frames(); return; }
    CloseHandle(ed.scan->thread);
    ed.maps = mv(ed.scan->maps);
    ed.error = ed.scan->error;
    delete ed.scan;
    ed.scan = 0;
    map_names();
}

// For public screenshots, generate three example projection masks.
void sample_maps() {
    static const char* const files[] = {"bay_square", "soft_pool", "window_slats"};
    for (int n = 0; n < COUNTOF(files); ++n) {
        LightMap& m = ed.maps.push();
        m.path = Str::fmt("gfx/lights/%s.tga",files[n]);
        m.original.alloc(128,128);
        for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) {
            float u = (x-63.5f)/63.5f, v = (y-63.5f)/63.5f;
            float a = f_clamp01((1-u*u)*(1-v*v));
            if (n == 1) a = f_clamp01(1-u*u-v*v);
            if (n == 2 && (x+29-y/3)%26 < 6) a *= 0.08f;
            int b = f_iround(255*a);
            m.original.row(y)[x] = rgba(b,b,b);
        }
    }
    map_names();
}

// A neutral test surface, drawn once at double resolution. Only the
// projected light changes between the two halves of the comparison.
void make_bay(Image& bay) {
    Image im;
    im.alloc(1200,600);
    Canvas c;
    c.bind(im);
    c.clear(rgba(28,30,32));
    auto steel = [&](RectF r, float cut, int high, int low) {
        c.fill_chamfer_grad_v(r,cut,rgba(high,high+2,high+1),rgba(low,low+2,low+4),15);
        c.stroke_chamfer(r,cut,5,rgba(11,13,15),15);
        c.stroke_chamfer(r.inset(4),cut*0.88f,2,rgba(236,240,238,130),15);
    };
    auto stripes = [&](RectF r) {
        c.fill_rect(r,rgba(21,23,22));
        c.push_clip(r);
        for (float x = r.x-r.h; x < r.r(); x += r.h*1.5f) {
            float w = r.h*0.77f;
            V2 p[] = {{x,r.y},{x+w,r.y},{x+2*w,r.b()},{x+w,r.b()}};
            c.fill_poly(p,4,rgba(192,144,62));
        }
        c.pop_clip();
    };
    // Recessed loading door, interrupted seams, stencilled bay number.
    steel(RectF(255,14,690,532),106,136,52);
    steel(RectF(275,37,650,492),96,66,149);
    c.fill_chamfer(RectF(308,67,584,460),80,rgba(13,14,17),15);
    steel(RectF(327,85,546,427),72,171,85);
    for (int j = 0; j < 15; ++j) {
        float y = 122.0f+25*j;
        float d = rt_max(0.0f, f_abs(y-298)-125);
        c.fill_rect(RectF(340+d,y,520-2*d,4),rgba(19,21,21,180));
        c.fill_rect(RectF(340+d,y+4,520-2*d,2),rgba(223,227,220,160));
    }
    c.fill_rect(RectF(338,197,524,164),rgba(17,26,30,117));
    draw_text_in(c, font_get(FACE_DISPLAY,142,FW_BOLD), RectF(350,185,500,178),"04",rgba(206,204,183),ALIGN_CENTER,8);
    c.fill_rect(RectF(337,283,526,5),rgba(35,40,42,240));
    draw_text_in(c, font_get(FACE_BOLD,24), RectF(370,362,460,48),"FREIGHT  ACCESS",rgba(220,219,203),ALIGN_CENTER,7);
    stripes(RectF(358,438,484,19));
    for (int side = 0; side < 2; ++side) {
        auto X = [&](float x, float w) { return side ? 1200-x-w : x; };
        for (int i = 0; i < 4; ++i) {
            float x = X(24.0f+i*48,42);
            c.fill_grad_h(RectF(x,0,19,520),rgba(40,43,43),rgba(170,176,174));
            c.fill_grad_h(RectF(x+19,0,23,520),rgba(170,176,174),rgba(17,20,24));
            for (int k = 0; k < 4; k++) steel(RectF(x-2,32.0f+135*k,46,28),5,160,51);
        }
        for (int i = 0; i < 8; ++i) {
            float y = 24.0f+i*57;
            steel(RectF(X(176,92),y,92,56),6,106,43);
            for (int j = 0; j < 3; j++) c.fill_rect(RectF(X(189,66),y+11+12*j,66,7),rgba(14,17,18));
        }
        steel(RectF(X(211,97),-30,97,564),19,166,54);
        steel(RectF(X(225,69),110,69,260),14,65,91);
        c.fill_rect(RectF(X(244,31),130,31,220),rgba(13,17,18));
        for (int j = 0; j < 6; j++) {
            float x = X(248,23);
            c.fill_rect(RectF(x,133.0f+36*j,23,31),rgba(225,229,221));
        }
        stripes(RectF(X(219,81),396,81,58));
        steel(RectF(X(308,72),157,72,254),13,138,38);
        steel(RectF(X(325,38),181,38,206),6,39,99);
        for (int j = 0; j < 8; j++) {
            float x = X(334,20), y = 193.0f+j*25;
            c.fill_circle(x+10,y,8,rgba(28,30,29));
            c.fill_circle(x+10,y-2,6,rgba(132,140,139));
        }
        for (int j = 0; j < 3; j++) {
            float x = 88.0f+j*27;
            c.line(X(x,0),4,X(x+220,0),145,24,rgba(18,20,21));
            c.line(X(x,0),0,X(x+220,0),141,14,rgba(101,110,111));
        }
    }
    steel(RectF(213,-36,774,136),59,148,64);
    steel(RectF(378,28,444,87),31,40,116);
    c.fill_chamfer(RectF(408,47,384,49),13,rgba(15,17,17),15);
    for (int i = 0; i < 5; i++) c.fill_rect(RectF(418.0f+i*74,57,68,27),rgba(222,229,229));
    c.fill_grad_v(RectF(0,495,1200,105),rgba(28,31,31),rgba(116,118,111));
    for (int i = -12; i <= 12; ++i) {
        float u = (float)i;
        c.line(600+u*55,495,600+u*95,603,6,rgba(19,22,22));
        c.line(604+u*55,495,604+u*95,603,2,rgba(181,187,184));
    }
    for (int j = 0; j < 7; ++j) {
        float y = 497.0f + j*6 + j*j*1.8f;
        c.fill_rect(RectF(0,y,1200,5),rgba(15,18,20));
        c.fill_rect(RectF(0,y+5,1200,2),rgba(145,152,157));
    }
    u32 seed = 8369;
    for (int i = 0; i < im.px.n; i++) {
        seed = seed*1664525u + 1013904223u;
        im.px[i] = col_mul(im.px[i],0.74f+(float)(seed>>24)*0.002f);
    }
    resample(im,600,300,RS_BOX,bay);
}

// Diffuse test lighting, with a small fixed ambient term. Map view
// displays the unmodified pixels instead of this approximation.
void project(const Image& map, Image& dst) {
    if (!ed.bay.ok()) make_bay(ed.bay);
    img_scale(map,dst,600,300);
    for (int i = 0; i < dst.px.n; ++i) {
        u32 m = dst.px[i], s = ed.bay.px[i];
        dst.px[i] = rgba(rt_min(255,col_r(s)*(36+col_r(m)*5/4)/256),
                         rt_min(255,col_g(s)*(41+col_g(m)*5/4)/256),
                         rt_min(255,col_b(s)*(48+col_b(m)*5/4)/256));
    }
}

void comparison(const RectF& v) {
    Canvas& c = app.canvas;
    c.fill_rect(v,rgba(8,11,10));
    ui_grid(v,S(22),col_alpha(th::textDim,0.13f));
    if (!ed.maps.n) {
        if (ed.scan) ui_spinner(v.cx(),v.cy()-S(14),S(14),th::accent);
        draw_text_in(c,F(FACE_BODY,17),v.offset(0,S(20)),ed.scan ? "Reading light maps" : "No light maps available",th::textDim,ALIGN_CENTER);
        return;
    }
    const Image& src = ed.maps[ed.index].original;
    if (ed.cached != ed.index) project(src,ed.original);
    if (ed.cached != ed.index || !(ed.shown == ed.mix)) {
        light_grade(src,ed.mix,ed.light);
        project(ed.light,ed.result);
        ed.cached = ed.index;
        ed.shown = ed.mix;
    }
    bool hover = ui.hover(v);
    u32 id = ui_id("light_split");
    if (hover && ui.in.pressed[0]) ui.active = id;
    if (hover || ui.active == id) ui.cursor = 3;
    if (ui.active == id) {
        ed.split = f_clamp01((ui.in.mx-v.x)/v.w);
        if (!ui.in.down[0]) ui.active = 0;
    }
    if (hover && ui.in.dbl) { ed.split = 0.5f; ui.active = 0; }
    ui_split(id, v, &ed.split);
    RectF dst = v;
    if (ed.mode) {
        float k = rt_min(v.w/src.w, v.h/src.h);
        dst = RectF(v.cx()-src.w*k/2,v.cy()-src.h*k/2,src.w*k,src.h*k);
    }
    float sx = f_floor(v.x+ed.split*v.w);
    c.push_clip(v);
    for (int side = 0; side < 2; ++side) {
        RectF half = side ? RectF(sx,v.y,v.r()-sx,v.h) : RectF(v.x,v.y,sx-v.x,v.h);
        if (half.w <= 0) continue;
        c.push_clip(half);
        c.blit_scaled(ed.mode ? (side ? ed.light : src) : (side ? ed.result : ed.original),dst);
        c.pop_clip();
    }
    c.fill_grad_v(RectF(v.x,v.y,v.w,S(65)),rgba(3,6,5,221),rgba(3,6,5,0));
    RectF top(v.x+S(15),v.y+S(8),v.w-S(30),S(23));
    draw_text_in(c,F(FACE_MONO,14),top,"ORIGINAL",th::text,ALIGN_LEFT,S(1));
    draw_text_in(c,F(FACE_MONO,14),top,Str(light_look(ed.mix)).upper().c(),th::accentHi,ALIGN_RIGHT,S(1));
    c.fill_rect(RectF(sx,v.y,S(2),v.h),th::accent);
    c.fill_circle(sx,v.cy(),S(15),th::accent);
    for (int d = -1; d <= 1; d += 2) for (int j = -1; j <= 1; j += 2)
        c.line(sx+S(8)*d,v.cy(),sx+S(4)*d,v.cy()+j*S(4),S(2),th::bg);
    c.pop_clip();
    ui_brackets(v,S(12),col_alpha(th::accent,0.7f));
}

void controls(float x, float y, float w) {
    Canvas& c = app.canvas;
    ui_section(x,y+S(8),w-S(50),"Light profiles");
    draw_text_in(c,F(FACE_MONO,13),RectF(x,y+S(2),w,S(24)),"1 - 4",th::textFaint,ALIGN_RIGHT);
    for (int i = 0; i < LIGHT_LOOK_COUNT; ++i) {
        const LightLook& look = LIGHT_LOOKS[i];
        RectF row(x,y+S(28.0f+i*56),w,S(52));
        bool hover;
        if (ui_hit(ui_id("light_look",i),row,&hover)) { ed.mix = look.mix; ui.request_frames(); }
        bool sel = ed.mix == look.mix;
        float a = ui.approach(ui_id("light_profile",i),0,hover ? 1.0f : 0.0f,15);
        c.fill_chamfer(row,S(6),sel ? rgba(42,55,26) : col_lerp(rgba(25,31,29),rgba(39,49,43),a));
        if (sel) c.stroke_chamfer(row,S(6),1,th::accent);
        // Miniature samples use the same colour transform as the pack.
        Image ramp, tint;
        ramp.alloc(1,28);
        for (int n = 0; n < 28; n++) {
            int v = 245-8*n;
            ramp.px[n] = rgba(v,v,v);
        }
        light_grade(ramp,look.mix,tint);
        RectF bar(row.x+S(12),row.y+S(10),S(9),S(32));
        c.blit_scaled(tint,bar);
        RectF tx(row.x+S(32),row.y+S(4),row.w-S(53),S(23));
        draw_text_in(c,F(FACE_BOLD,18),tx,look.name,sel ? th::accentHi : th::text);
        draw_text_in(c,F(FACE_BODY,15),tx.offset(0,S(20)),look.hint,th::textDim);
        if (sel) ui_icon(IC_CHECK,RectF(row.r()-S(30),row.y+S(8),S(16),S(16)),th::accentHi);
    }
    const char* labels[] = {"Power","Spread","Warmth"};
    int* values[] = {&ed.mix.power,&ed.mix.spread,&ed.mix.warmth};
    for (int i = 0; i < 3; ++i) {
        RectF row(x,y+S(258.0f+41*i),w,S(36));
        draw_text_in(c,F(FACE_BOLD,16),row.cut_left(S(68)),labels[i],th::text);
        float v = (float)*values[i];
        Str label = Str::fmt(i ? (v > 0 ? "+%d" : "%d") : "%d%%",*values[i]);
        if (ui_slider(ui_id("light_adjust",i),row,&v,i ? -100.0f : 70.0f,i ? 100.0f : 130.0f,1.0f,label.c()))
            { *values[i] = f_iround(v); ui.request_frames(); }
    }
}

void save_pack() {
    if (app.docs) { close_tool(); return; }
    if (const char* why = app_packs_blocked(true)) { ed.error = why; return; }
    if (app.copy.thread || app.packQueue.n) { ed.error = "Wait for the pack import to finish."; return; }
    if (!light_install(app.packs,ed.maps,ed.mix,ed.existing ? &ed.previous : 0,app.hwnd,ed.error)) return;
    int idx = pack_find_id(app.packs,ATMOSPHERE_ID);
    bool on = idx >= 0 && app.packs.packs[idx].enabled;
    close_tool();
    if (app.oq.active) {
        bool linked = app.oq.packs.active() && app.oq.packs.index(ATMOSPHERE_ID) >= 0;
        app_toast(linked ? "Atmosphere updated for your next openQ4 launch." :
                           "Atmosphere saved. Select it in Engine setup under Visual packs.",th::good);
    } else app_toast(on ? "Atmosphere is on. Launch Quake 4 to see the lights." :
                   "Pack updated. Switch it on in Mods to use it.",th::good);
}
} // namespace

void atmosphere_end() {
    if (ui.popupId == ui_id("light_sample")) ui.popupId = 0;
    if (ed.scan) {
        InterlockedExchange(&ed.scan->stop,1);
        WaitForSingleObject(ed.scan->thread,INFINITE);
        CloseHandle(ed.scan->thread);
        delete ed.scan;
    }
    ed = Editor();
}

void atmosphere_begin() {
    atmosphere_end();
    if (app.docs) { sample_maps(); return; }
    if (!app.inst.ok) { ed.error = "Choose a Quake 4 installation first."; return; }
    // Preview is read-only. In particular, don't tidy the library on entry.
    if (app.packs.root.empty()) pack_library_init(app.packs,q4r_paths().dir.c());
    pack_scan(app.packs,false);
    int idx = pack_find_id(app.packs,ATMOSPHERE_ID);
    if (idx >= 0) {
        const PackInfo& info = app.packs.packs[idx];
        ed.existing = light_recipe(info,ed.previous);
        ed.conflict = !ed.existing;
        ed.enabled = info.enabled;
        if (ed.existing) ed.mix = ed.previous;
    }
    zlib_init();
    ed.scan = new LightScan();
    ed.scan->game = app.inst;
    ed.scan->lang = app.gameLang;
    ed.scan->thread = CreateThread(0,0,read_lights,ed.scan,0,0);
    if (!ed.scan->thread) {
        delete ed.scan;
        ed.scan = 0;
        ed.error = "Could not start the light map scan. Reopen Atmosphere to try again.";
    }
}

void draw_atmosphere(const RectF& r) {
    poll();
    for (int i = 0; i < ui.in.keys.n && !ui.popupId; i++) {
        const KeyEvent& k = ui.in.keys[i];
        if (!k.down) continue;
        if (k.vk == VK_ESCAPE) { close_tool(); return; }
        if (ed.maps.n && !(ui.keyNav && ui.key) && (k.vk == VK_LEFT || k.vk == VK_RIGHT)) {
            ed.index = (ed.index+ed.maps.n+(k.vk == VK_LEFT ? -1 : 1)) % ed.maps.n;
            ui.in.keys[i].down = false;
        }
        if (k.vk >= '1' && k.vk <= '4' && !k.ctrl) ed.mix = LIGHT_LOOKS[k.vk-'1'].mix;
    }
    Canvas& c = app.canvas;
    float x = r.x+S(28), y = r.y+S(82);
    const char* state = app.docs ? "ILLUSTRATIVE SAMPLE" : ed.existing ? (ed.enabled ? "PACK ON" : "PACK OFF") : "NEW LIGHT PACK";
    draw_text_in(c,F(FACE_MONO,14),RectF(x,r.y+S(5),r.w-S(180),S(58)),state,th::textDim,ALIGN_RIGHT,S(1));
    controls(x,y,S(282));
    RectF view(x+S(304),y,r.w-S(360),S(298));
    comparison(view);
    RectF bar(view.x,view.b()+S(10),view.w,S(34));
    const char* modes[] = {"Scene","Light map"};
    if (ui_segmented(ui_id("light_mode"),bar.cut_left(S(222)),modes,2,&ed.mode)) ui.request_frames();
    bar.cut_left(S(18));
    if (ed.maps.n) {
        RectF count = bar.cut_right(S(80));
        draw_text_in(c,F(FACE_MONO,14),count,Str::fmt("%02d / %02d",ed.index+1,ed.maps.n).c(),th::textDim,ALIGN_RIGHT);
        if (ui_dropdown(ui_id("light_sample"),bar,ed.choices,&ed.index)) ui.request_frames();
    }
    RectF help(view.x,bar.b()+S(7),view.w,S(26));
    draw_text_in(c,F(FACE_BODY,15),help,ed.mode ? "Drag to compare the actual light map. Left / Right cycles through maps." :
        "Drag to compare simulated lighting. Left / Right changes the light map.",th::textDim);

    RectF foot(x,r.b()-S(68),r.w-S(56),S(40));
    c.fill_rect(RectF(x,foot.y-S(16),foot.w,1),th::lineStrong);
    if (ui_button(ui_id("light_reset"),foot.cut_left(S(112)),"Reset",BTN_SECONDARY,true,IC_REFRESH)) {
        ed.mix = ed.existing ? ed.previous : LightMix();
        ed.split = 0.5f;
        if (ed.maps.n) ed.error.clear();
        ui.request_frames();
    }
    RectF save = foot.cut_right(S(176));
    foot.cut_right(S(12));
    if (ui_button(ui_id("light_cancel"),foot.cut_right(S(90)),"Cancel",BTN_GHOST)) { close_tool(); return; }
    const char* why = app_packs_blocked();
    if (app.copy.thread || app.packQueue.n) why = "Wait for the pack import to finish.";
    if (ed.conflict) why = "Another pack uses this name. Rename it before building.";
    bool canSave = !why && ed.maps.n && !(ed.mix == LightMix());
    if (ui_button(ui_id("light_save"),save,ed.existing ? "Update pack" : "Build pack",BTN_PRIMARY,canSave,IC_MODS)) {
        save_pack();
        return;
    }
    RectF stats = foot.inset(S(22),0);
    Font* body = F(FACE_BODY,15);
    if (why || !ed.error.empty()) {
        Vec<Str> lines;
        text_wrap(body,why ? why : ed.error.c(),stats.w,lines);
        for (int i = 0; i < rt_min(lines.n,2); ++i)
            draw_text_in(c,body,stats.offset(0,S(20.0f*i-(lines.n>1?10:0))),text_ellipsize(body,lines[i].c(),stats.w).c(),th::warn);
    } else {
        Str summary = Str::fmt("%s   /   %d light maps",light_look(ed.mix),ed.maps.n);
        draw_text_in(c,F(FACE_BOLD,16),stats.offset(0,-S(10)),ed.scan ? "Scanning..." : summary.c(),th::text);
        const char* hint = ed.existing ? (ed.enabled ? "Replaces your pack. Switch it off in Mods to restore the lights." :
            "Your pack stays off until you enable it in Mods.") : "Adds a pack to Mods. Switch it off to restore the lights.";
        draw_text_in(c,body,stats.offset(0,S(11)),hint,th::textDim);
    }
}
