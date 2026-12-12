// Native engine selector. Edits stay in the dialog until Apply.
#include "app/tools.h"
#include "app/hub.h"
#include "core/fs.h"

namespace {
struct EngineDialog {
    OqSettings edit;
    OqInstall pkg;
    Str message, gameProblem;
    bool voices = true, packTab = false, testTab = false;
    bool advanced = false, details = false;
    bool confirmInstaller = false;
    float reportScroll = 0;
    OqTest test;
    PackLibrary lib;
    OqOverlap overlap;
    int hoverPack = -1;
    Str selectionError;
    float scroll = 0;
};
EngineDialog ed;
float S(float x) { return app.s*x; }
Font* F(int face, float px) { return font_get(face,f_iround(S(px))); }

void select_install(const OqInstall& p) {
    ed.pkg = p;
    ed.edit.dir = p.dir;
    ed.message.clear();
}

void sample_install() {
    OqInstall p;
    p.dir = "C:\\Games\\openQ4";
    p.exe = path_join(p.dir.c(),OQ_CLIENT);
    p.version = "0.15.0";
    p.client = p.modules = p.content = true;
    select_install(p);
}

void card(const RectF& box, bool modern) {
    Canvas& c = app.canvas;
    bool hover = ui.hover(box);
    if (hover) {
        ui.cursor = 1;
        if (ui.in.pressed[0]) { ed.edit.active = modern; ed.message.clear(); ui.request_frames(); }
    }
    bool selected = ed.edit.active == modern;
    float a = ui.approach(ui_id("choose_engine",modern),0,hover ? 1.0f : 0.0f,15);
    u32 ink = selected ? th::accentHi : th::text;
    c.fill_chamfer_grad_v(box,S(9),selected ? rgba(54,69,30) : col_lerp(rgba(32,39,36),rgba(42,52,44),a),
                          selected ? rgba(25,35,18) : rgba(15,20,18));
    c.stroke_chamfer(box,S(9),1,selected ? th::accent : col_lerp(th::lineStrong,th::textFaint,a));
    RectF icon(box.x+S(18),box.cy()-S(17),S(34),S(34));
    ui_icon(modern ? IC_CHIP : IC_GRAPHICS,icon,selected ? th::accent : th::textDim);
    RectF title(box.x+S(68),box.y+S(10),box.w-S(112),S(27));
    draw_text_in(c,F(FACE_BOLD,23),title,modern ? "openQ4" : "Quake 4",ink);
    const char* summary = modern ? "Vulkan or OpenGL   /   Separate saves" : "Retail   /   Settings Guard and asset packs";
    draw_text_in(c,F(FACE_BODY,16),title.offset(0,S(25)),summary,th::textDim);
    c.stroke_circle(box.r()-S(26),box.cy(),S(10),S(1.5f),selected ? th::accent : th::textFaint);
    if (selected) c.fill_circle(box.r()-S(26),box.cy(),S(5.5f),th::accent);
}

void check_row(RectF row, const char* label, bool ok, bool retail = false) {
    Canvas& c = app.canvas;
    bool unknown = !retail && ed.pkg.dir.empty();
    u32 ink = ok ? th::good : unknown ? th::textFaint : th::warn;
    ui_icon(ok ? IC_CHECK : IC_DOT,row.cut_left(S(17)).inset(0,S(8)),ink);
    row.cut_left(S(10));
    draw_text_in(c,F(FACE_BODY,16),row,label,ok ? th::text : th::textDim);
    const char* text = ok ? "FOUND" : unknown ? "-" : "CHECK";
    draw_text_in(c,F(FACE_MONO,13),row,text,ink,ALIGN_RIGHT,S(0.6f));
}

void setup(float x, float y, float w) {
    Canvas& c = app.canvas;
    ui_section(x,y+S(8),w,"openQ4 installation");
    RectF row(x,y+S(30),w,S(32));
    Str heading = ed.pkg.dir.empty() ? Str("Select a Windows x64 folder") :
                  !ed.pkg.client ? Str("Check the client folder") :
                  ed.pkg.version.empty() ? Str("openQ4   /   Windows x64") : Str::fmt("openQ4   /   %s",ed.pkg.version.c());
    draw_text_in(c,F(FACE_BOLD,19),row,heading.c(),th::text);
    Font* mono = F(FACE_MONO,13);
    const char* path = ed.pkg.dir.empty() ? OQ_CLIENT : ed.pkg.dir.c();
    draw_text_in(c,mono,row.offset(0,S(23)),text_ellipsize(mono,path,w).c(),th::textDim);
    check_row(row.offset(0,S(53)),"Windows client",ed.pkg.client);
    check_row(row.offset(0,S(80)),"Renderers and modules",ed.pkg.modules);
    check_row(row.offset(0,S(107)),"Three content packs",ed.pkg.content);
    check_row(row.offset(0,S(134)),"Retail data and voices",ed.gameProblem.empty() && ed.voices,true);
    c.fill_rect(RectF(x,y+S(196),w,1),th::line);
    RectF btn(x,y+S(212),w,S(36));
    float half = (w-S(10))/2;
    if (ui_button(ui_id("oq_detect"),btn.cut_left(half),"Detect",BTN_SECONDARY,true,IC_REFRESH)) {
        if (app.docs) sample_install();
        else {
            ed.gameProblem = oq_game_data(app.inst,&ed.voices);
            select_install(oq_detect(app.inst.dir.c(),ed.edit.dir.c()));
        }
    }
    btn.cut_left(S(10));
    if (ui_button(ui_id("oq_pick"),btn,"Browse...",BTN_SECONDARY,true,IC_FOLDER) && !app.docs && app_writes_allowed()) {
        Str dir;
        if (sys_browse_folder(app.hwnd,"Select the folder containing " OQ_CLIENT,dir)) select_install(oq_inspect(dir.c()));
    }
    RectF links(x,y+S(260),w,S(34));
    if (ui_button(ui_id("oq_releases"),links.cut_left(half),
                  ed.confirmInstaller ? "Discard edits" : ed.pkg.ok() ? "Updates" : "Install",
                  BTN_GHOST,true,IC_ARROW_RIGHT)) {
        bool dirty = ed.edit.packs.enabled != app.oq.packs.enabled || ed.edit.packs.ids.n != app.oq.packs.ids.n;
        for (int i=0; !dirty && i<ed.edit.packs.ids.n; ++i) dirty = ed.edit.packs.ids[i] != app.oq.packs.ids[i];
        for (int i=0; i<OQ_COUNT; ++i) if (ed.edit.values[i] != app.oq.values[i]) dirty = true;
        if (dirty && !ed.confirmInstaller) {
            ed.confirmInstaller = true;
            ed.message = "Apply changes first or select Discard edits to open the installer.";
        } else {
            close_tool();
            hub_open(hub::ENGINES);
            return;
        }
    }
    links.cut_left(S(10));
    if (ui_button(ui_id("oq_folder"),links,"Profile",BTN_GHOST,true,IC_FOLDER) && app_writes_allowed() && !app.docs) {
        Str dir = oq_home(q4r_paths().dir.c());
        if (fs_dir_exists(dir.c())) sys_shell_open(dir.c());
        else ed.message = "Reborn creates this separate profile the first time you play openQ4.";
    }
}

const char* visuals(float x, float y, float w) {
    Canvas& c = app.canvas;
    ui_section(x,y+S(8),w-S(354),"openQ4 visuals");
    const char* hint = 0;
    auto quick = [&](OqLook look, RectF b, const char* name, const char* help) {
        if (ui.hover(b)) hint = help;
        if (ui_button(ui_id("oq_look",look),b,name,look == OQ_DEFAULT ? BTN_GHOST : BTN_SECONDARY,
                      true,look == OQ_DEFAULT ? IC_UNDO : 0)) {
            oq_set_look(ed.edit,look);
            ed.message.clear();
            ui.request_frames();
        }
    };
    RectF bar(x+w-S(338),y-S(9),S(338),S(34));
    quick(OQ_CLASSIC,bar.cut_left(S(102)),"Classic","Stencil shadows and High SMAA. No occlusion, bloom or motion blur.");
    bar.cut_left(S(8));
    quick(OQ_ENHANCED,bar.cut_left(S(122)),"Enhanced","Soft shadows, GTAO, Ultra SMAA and bloom. Keeps your renderer.");
    bar.cut_left(S(6));
    quick(OQ_DEFAULT,bar,"Reset","Clear renderer, effects and Advanced overrides. Keeps visual packs.");
    static const char* const hints[] = {
        "Auto lets openQ4 pick the backend. Try OpenGL if Vulkan has trouble.",
        "Soft maps soften edges on moving shadows. Stencil keeps hard edges.",
        "Adds depth where surfaces meet. GTAO softens shading in corners.",
        "Smooths jagged edges. Ultra also catches low-contrast edges.",
        "Adds a glow around bright lights and luminous surfaces.",
        "Softens fast movement. Turn it off to keep the view crisp as you turn."
    };
    static_assert(COUNTOF(hints) == OQ_ADVANCED);
    for (int i = 0; i < OQ_ADVANCED; i++) {
        const OqOption& opt = OQ_OPTIONS[i];
        RectF b(x,y+S(32.0f+i*43),w,S(35));
        if (ui.hover(b)) hint = hints[i];
        draw_text_in(c,F(FACE_BOLD,16),b.cut_left(S(116)),opt.label,th::text);
        if (ui_segmented(ui_id("oq_option",i),b,opt.choices,opt.count,&ed.edit.values[i])) {
            ed.message.clear();
            ui.request_frames();
        }
    }
    return hint;
}

const char* advanced_panel(float x, float y, float w) {
    Canvas& c = app.canvas;
    OqSettings& s = ed.edit;
    OqDetail selected = oq_detail(s);
    RectF hero(x,y,w,S(70));
    c.fill_chamfer_grad_v(hero,S(9),rgba(39,51,33),rgba(16,23,19));
    c.stroke_chamfer(hero,S(9),1,th::lineStrong);
    ui_icon(IC_GRAPHICS,RectF(x+S(19),y+S(18),S(34),S(34)),th::accent);
    RectF title(x+S(71),y+S(9),w-S(496),S(28));
    draw_text_in(c,F(FACE_BOLD,22),title,"Advanced visuals",th::text);
    draw_text_in(c,F(FACE_BODY,15),title.offset(0,S(24)),
                 "Presets keep your main effects, renderer and FPS cap.",th::textDim);
    const char* hint = 0;
    RectF buttons(hero.r()-S(408),y+S(16),S(392),S(38));
    auto preset = [&](OqDetail value, RectF box, const char* label, const char* help) {
        if (ui.hover(box)) hint = help;
        int style = value == OQ_INHERIT ? BTN_GHOST : selected == value ? BTN_PRIMARY : BTN_SECONDARY;
        if (ui_button(ui_id("oq_detail",value),box,label,style,true,value == OQ_INHERIT ? IC_UNDO : IC_NONE)) {
            oq_set_detail(s,value);
            ed.message.clear();
            ui.request_frames();
        }
    };
    preset(OQ_BALANCED,buttons.cut_left(S(132)),"Balanced","85% scale with automatic TAA, half-resolution beams and light grids.");
    buttons.cut_left(S(10));
    preset(OQ_CINEMATIC,buttons.cut_left(S(142)),"Cinematic","Native scale, temporal AA, beams, reflections and bounced light.");
    buttons.cut_left(S(6));
    preset(OQ_INHERIT,buttons,"Reset","Leave all twelve Advanced choices to openQ4. Keeps main effects and packs.");

    static const char* const hints[] = {
        "Experimental light shafts. Half and Full set haze resolution. Use Soft maps for shadows.",
        "Experimental screen-space reflections use surfaces visible in the current view.",
        "Experimental indirect light from nearby surfaces visible on screen.",
        "Uses baked indirect lighting in levels that include a light grid.",
        "Balances detail in very bright and dark areas. This controls scene tone mapping.",
        "Softens the seam where smoke and other particles meet solid surfaces.",
        "On replaces SMAA with temporal AA. Auto usually enables it below native scale.",
        "Sharpening only applies when temporal AA is active. Reduce it if edges shimmer.",
        "Auto adjusts the 3D view from 70% to 100%. Menus and HUD stay at full size.",
        "Smooths geometry edges. Check the actual sample count in openQ4's Display menu.",
        "Keeps floors and walls sharp when seen at an angle. 16x is the highest setting.",
        "Limits frames per second in openQ4. Your monitor refresh rate stays unchanged."
    };
    static_assert(COUNTOF(hints) == OQ_COUNT-OQ_ADVANCED);
    const float half = (w-S(34))/2;
    c.fill_rect(RectF(x+w/2,y+S(90),1,S(288)),th::lineStrong);
    ui_section(x,y+S(97),half,"Lighting and surfaces");
    ui_section(x+half+S(34),y+S(97),half,"Image quality and speed");
    for (int i = OQ_ADVANCED; i < OQ_COUNT; ++i) {
        bool right = i >= OQ_TEMPORAL;
        int row = i - (right ? OQ_TEMPORAL : OQ_ADVANCED);
        RectF b(x+(right ? half+S(34) : 0),y+S(120.0f+row*44),half,S(36));
        const OqOption& opt = OQ_OPTIONS[i];
        if (ui.hover(b)) hint = hints[i-OQ_ADVANCED];
        draw_text_in(c,F(FACE_BOLD,16),b.cut_left(S(112)),opt.label,th::text);
        if (ui_segmented(ui_id("oq_option",i),b,opt.choices,opt.count,&s.values[i])) {
            ed.message.clear();
            ui.request_frames();
        }
    }
    if (hint) return hint;
    if (s.values[OQ_VOLUME] >= 2 && s.values[OQ_SHADOWS] == 1)
        return "Stencil shadows limit light shafts. Choose Soft maps in Engine setup.";
    if (s.values[OQ_TEMPORAL] == 1 && s.values[OQ_SHARPNESS] >= 2)
        return "TAA sharpening has no effect while temporal AA is off.";
    if (s.values[OQ_TEMPORAL] == 3 && s.values[OQ_SMAA] > 1)
        return "Temporal AA takes priority over SMAA. Turn it off to use your SMAA choice.";
    if (s.values[OQ_TEMPORAL] == 2 && s.values[OQ_SCALE] == 2 && s.values[OQ_SMAA] > 1)
        return "At 85% scale, Auto normally uses temporal AA in place of SMAA.";
    return "Beams, reflections and bounce light are experimental. Hover a row for tips.";
}

void check_order() {
    OqPacks& packs = ed.edit.packs;
    ed.selectionError = oq_check_selection(packs,ed.lib);
    ed.hoverPack = -1;
    if (!app.docs) {
        oq_pack_conflicts(packs,ed.lib,ed.overlap);
        return;
    }
    ed.overlap = OqOverlap();
    ed.overlap.rows.resize(packs.ids.n);
    int a = packs.index("effects_hd"), b = packs.index("levels_hd");
    if (a >= 0 && b >= 0) {
        ed.overlap.shared = 16;
        ed.overlap.rows[rt_max(a,b)] = {16,rt_min(a,b),Str("textures/decals/scorch.dds")};
    }
}

// Read the library without auto-fixing it. A pack can be off in retail and
// on here. Missing selections remain visible so the player can remove them.
void show_packs() {
    ed.packTab = true;
    ed.message.clear();
    ed.scroll = ui.anim(ui_id("oq_pack_list"),1) = 0;
    ed.lib = PackLibrary();
    if (app.docs) {
        auto sample = [](const char* id, const char* name, int mb, int dds, int tga, int programs, int maps) {
            PackInfo& p = ed.lib.packs.push();
            p.id = id; p.name = name; p.size = (u64)mb << 20;
            p.files = dds + tga + maps;
            p.ddsFiles = dds; p.tgaFiles = tga; p.programFiles = programs;
            p.maps = maps; p.readable = true;
        };
        sample("lights","Atmosphere - Foundry",2,0,24,0,0);
        sample("effects_hd","Effects HD",176,336,84,26,0);
        sample("levels_hd","Facility surfaces",610,830,160,115,0);
        sample("reflections_hd","Reflections HD",98,132,0,84,0);
        sample("tram_hub","Tram Hub",48,120,0,0,4);
    } else {
        pack_library_init(ed.lib,q4r_paths().dir.c());
        pack_scan(ed.lib,false);
    }
    ed.lib.scanned = true;
    check_order();
    ui.request_frames();
}

void pack_summary(RectF panel) {
    Canvas& c = app.canvas;
    OqPacks& packs = ed.edit.packs;
    int counts[3] = {};
    u64 bytes = 0;
    for (const Str& id : packs.ids) {
        int i = pack_find_id(ed.lib,id.c());
        if (i < 0) continue;
        const PackInfo& p = ed.lib.packs[i];
        counts[0] += p.ddsFiles - p.programFiles;
        counts[1] += p.tgaFiles;
        counts[2] += p.programFiles;
        bytes += p.size;
    }
    ui_panel(panel,10,rgba(15,22,19),th::lineStrong);
    float x = panel.x + S(18), w = panel.w-S(36), y = panel.y + S(12);
    RectF row(x,y,w,S(28));
    draw_text_in(c,F(FACE_BOLD,15),row,"USE VISUAL PACKS",th::text,ALIGN_LEFT,S(1));
    if (ui_toggle(ui_id("oq_pack_enable"),RectF(row.r()-S(50),y,S(48),S(28)),&packs.enabled))
        ed.selectionError = oq_check_selection(packs,ed.lib);
    c.fill_rect(RectF(x,y+S(42),w,1),th::line);
    draw_text_in(c,F(FACE_BOLD,23),row.offset(0,S(57)),Str::fmt("%d selected",packs.ids.n).c(),th::text);
    draw_text_in(c,F(FACE_MONO,15),row.offset(0,S(57)),pack_size_text(bytes).c(),th::textDim,ALIGN_RIGHT);
    const char* labels[] = {"DDS images","TGA images","Image programs"};
    const u32 colors[] = {th::accent,th::info,th::warn};
    int total = counts[0]+counts[1]+counts[2];
    RectF bar(x,y+S(97),w,S(7));
    c.fill_rect(bar,th::line);
    for (int i = 0; i < 3; ++i) {
        if (counts[i]) c.fill_rect(bar.cut_left(w*counts[i]/total),colors[i]);
        RectF key = row.offset(0,S(118.0f+i*29));
        c.fill_rect(RectF(x,key.cy()-S(4),S(8),S(8)),colors[i]);
        key.cut_left(S(18));
        draw_text_in(c,F(FACE_BODY,16),key,labels[i],th::textDim);
        draw_text_in(c,F(FACE_MONO,15),key,str_from_int(counts[i]).c(),th::text,ALIGN_RIGHT);
    }
    c.fill_rect(RectF(x,y+S(218),w,1),th::line);
    const OqOverlap& overlap = ed.overlap;
    Str heading = overlap.partial ? Str("Partial check") : overlap.shared ?
        Str::fmt("%d shared path%s",overlap.shared,overlap.shared == 1 ? "" : "s") : Str("Load order");
    ui_section(x,y+S(238),w,heading.c());
    Font* f = F(FACE_BODY,15);
    Vec<Str> lines;
    if (ed.hoverPack >= 0 && ed.hoverPack < overlap.rows.n && overlap.rows[ed.hoverPack].overridden) {
        const OqOverlap::Row& r = overlap.rows[ed.hoverPack];
        int i = pack_find_id(ed.lib,packs.ids[r.winner].c());
        if (i >= 0) {
            lines.push(text_ellipsize(f,ed.lib.packs[i].name.c(),w));
            lines.push(Str("takes priority for"));
            lines.push(text_ellipsize(f,r.path.c(),w));
        }
    } else {
        const char* help = overlap.partial ? "Only part of the pack list could be checked. The top pack wins when two texture paths match." :
            overlap.shared ? "The top pack wins for matching paths. Hover over an overridden pack to see an example. Use the arrows to change priority." :
            counts[2] ? "The top pack wins for matching paths. A replacement input can take priority over a finished image program in openQ4." :
                        "The top pack wins for matching paths. Reorder with the arrows. These choices leave your retail library unchanged.";
        text_wrap(f,help,w,lines);
    }
    for (int i = 0; i < lines.n; ++i)
        draw_text_in(c,f,row.offset(0,S(261.0f+i*19)),lines[i].c(),th::textDim);
    draw_text_in(c,F(FACE_MONO,13),row.offset(0,S(342)),packs.active() ? "LINK ON PLAY   /   NTFS" : "NO PACKS ON PLAY",
                 packs.active() ? th::accent : th::textFaint,ALIGN_LEFT,S(0.6f));
}

void pack_list(float x, float y, float w) {
    OqPacks& packs = ed.edit.packs;
    Canvas& c = app.canvas;
    float left = w-S(332);
    ui_section(x,y+S(11),left-S(108),"openQ4 visual packs");
    if (ui_button(ui_id("oq_pack_clear"),RectF(x+left-S(100),y-S(3),S(98),S(34)),
                  "Clear",BTN_GHOST,packs.ids.n != 0,IC_UNDO)) {
        packs.ids.clear();
        packs.enabled = false;
        check_order();
    }
    RectF view(x,y+S(42),left,S(342));
    Vec<int> rows;
    for (const Str& id : packs.ids) rows.push(pack_find_id(ed.lib,id.c()));
    for (int i = 0; i < ed.lib.packs.n; ++i) if (packs.index(ed.lib.packs[i].id.c()) < 0) rows.push(i);
    if (!rows.n) {
        ui_panel(view,10);
        ui_icon(IC_MODS,RectF(view.cx()-S(20),view.cy()-S(57),S(40),S(40)),th::textFaint);
        draw_text_in(c,F(FACE_BOLD,20),view,"No packs in your library",th::text,ALIGN_CENTER);
        draw_text_in(c,F(FACE_BODY,16),view.offset(0,S(29)),"Build a pack in Atmosphere or Remaster Textures.",th::textDim,ALIGN_CENTER);
    }
    ed.hoverPack = -1;
    int action = -1, move = 0;
    float top = ui_scroll_begin(ui_id("oq_pack_list"),view,&ed.scroll,S(62.0f*rows.n));
    for (int i = 0; i < rows.n; ++i) {
        RectF row(view.x,top+S(i*62.0f),view.w-S(13),S(57));
        if (row.b() < view.y || row.y > view.b()) continue;
        bool picked = i < packs.ids.n;
        const PackInfo* p = rows[i] >= 0 ? &ed.lib.packs[rows[i]] : 0;
        const char* problem = p ? oq_pack_problem(*p) : "Missing from Mods. Remove or reinstall this pack.";
        u32 color = problem ? th::warn : picked ? th::accent : th::textFaint;
        bool hover = ui.hover(row);
        if (hover && picked) ed.hoverPack = i;
        c.fill_chamfer(row,S(7),picked ? rgba(35,45,28) : rgba(22,29,26));
        c.stroke_chamfer(row,S(7),1,hover ? color : picked ? th::accentLo : th::line);
        RectF number = row.cut_left(S(46));
        if (picked) draw_text_in(c,F(FACE_MONO,16),number,Str::fmt("%02d",i+1).c(),color,ALIGN_CENTER);
        else ui_icon(problem ? IC_INFO : IC_GRAPHICS,number.inset(S(13),S(18)),color);
        row.cut_right(S(9));
        RectF button = row.cut_right(S(98)).inset(0,S(11));
        if (picked || !problem) {
            if (ui_button(ui_id("oq_pack_add",i),button,picked ? "Remove" : "Add",picked ? BTN_GHOST : BTN_SECONDARY,
                          picked || packs.ids.n < PACK_MAX_ORDER,picked ? IC_NONE : IC_PLUS)) action = i;
        } else draw_text_in(c,F(FACE_BOLD,13),button,"RETAIL",th::textFaint,ALIGN_CENTER,S(1));
        RectF dn = row.cut_right(S(32)).inset(0,S(12));
        RectF up = row.cut_right(S(32)).inset(0,S(12));
        if (picked && i > 0 && ui_icon_button(ui_id("oq_pack_up",i),up,IC_CHEVRON_UP)) { action = i; move = -1; }
        if (picked && i+1 < packs.ids.n && ui_icon_button(ui_id("oq_pack_dn",i),dn,IC_CHEVRON_DOWN)) { action = i; move = 1; }
        Font* f = F(FACE_BOLD,18);
        const char* name = p ? p->name.c() : packs.ids[i].c();
        draw_text_in(c,f,row.offset(0,-S(10)),text_ellipsize(f,name,row.w-S(6)).c(),problem && !picked ? th::textDim : th::text);
        f = F(FACE_BODY,15);
        Str detail = problem ? Str(problem) : Str::fmt("%d images   /   %s",p->files,pack_size_text(p->size).c());
        int overridden = picked ? ed.overlap.rows[i].overridden : 0;
        if (overridden) detail += Str::fmt("   /   %d overridden",overridden);
        draw_text_in(c,f,row.offset(0,S(11)),text_ellipsize(f,detail.c(),row.w-S(4)).c(),
                     (problem && picked) || overridden ? th::warn : th::textDim);
    }
    ui_scroll_end();
    if (action >= 0) {
        if (move) {
            Str tmp = packs.ids[action];
            packs.ids[action] = packs.ids[action+move];
            packs.ids[action+move] = tmp;
        } else if (action < packs.ids.n) {
            packs.ids.remove(action);
            if (!packs.ids.n) packs.enabled = false;
        } else {
            packs.ids.push(ed.lib.packs[rows[action]].id);
            packs.enabled = true;
        }
        check_order();
        ui.request_frames();
    }
    pack_summary(RectF(x+left+S(22),y,w-left-S(22),S(384)));
}

void show_test() {
    ed.test = OqTest();
    ed.testTab = true;
    ed.details = false;
    ed.message.clear();
    ui.request_frames();
}

void run_test() {
    OqTest& t = ed.test;
    ed.details = false;
    ed.reportScroll = ui.anim(ui_id("oq_check_list"),1) = 0;
    if (app.docs) {
        t.draft = ed.edit;
        oq_test_queries(t);
        for (OqCheck& check : t.checks) {
            check.actual = check.expected;
            check.reported = true;
        }
        t.status = OQT_OK;
        t.seconds = 5.2;
        t.renderer = ed.edit.values[OQ_API] == 3 ? "OpenGL" : "Vulkan";
        t.device = "NVIDIA GeForce RTX 4070 Ti";
        t.hasLog = true;
        t.effects = 0;
        for (int i = OQ_SHADOWS; i < OQ_COUNT; ++i) if (ed.edit.values[i]) ++t.effects;
        t.matched = t.effects;
        t.seen = t.requested = ed.edit.packs.active() ? ed.edit.packs.ids.n : 0;
        t.note = "The client started and closed cleanly. Select Apply in Engine setup to use these choices.";
    } else if (app_writes_allowed() && !app.session.process && !app.externalPlay)
        oq_test_start(t,ed.edit,app.inst,q4r_paths().dir.c());
    ui.request_frames();
}

void test_details(float x, float y, float w) {
    Canvas& c = app.canvas;
    const OqTest& t = ed.test;
    RectF heading(x,y,w,S(30));
    draw_text_in(c,F(FACE_BOLD,23),heading,"Startup values",th::text);
    draw_text_in(c,F(FACE_MONO,15),heading,Str::fmt("%d / %d SETTINGS CONFIRMED",t.matched,t.effects).c(),
                 t.matched == t.effects ? th::good : th::warn,ALIGN_RIGHT);
    draw_text_in(c,F(FACE_BODY,16),heading.offset(0,S(28)),
                 "These are client settings at startup. Effects and sample counts can change when a level loads.",th::textDim);
    RectF columns(x,y+S(64),w-S(14),S(28));
    auto labels = [&](RectF row, const char* label, const char* key, const char* requested, const char* actual, u32 ink) {
        RectF name = row.cut_left(S(188));
        name.cut_left(S(30));
        draw_text_in(c,F(FACE_BOLD,16),name,label,ink);
        draw_text_in(c,F(FACE_MONO,15),row.cut_left(S(385)),key,th::textDim);
        draw_text_in(c,F(FACE_MONO,15),row.cut_left(S(142)),requested,th::text,ALIGN_CENTER);
        Font* mono = F(FACE_MONO,15);
        draw_text_in(c,mono,row,text_ellipsize(mono,actual,row.w-S(8)).c(),ink,ALIGN_CENTER);
    };
    labels(columns,"SETTING","CONSOLE VARIABLE","REQUESTED","REPORTED",th::textDim);
    RectF view(x,y+S(98),w,S(340));
    float top = ui_scroll_begin(ui_id("oq_check_list"),view,&ed.reportScroll,S(34.0f*t.checks.n));
    int n = 0;
    // Keep unresolved checks visible at the top, preserving order within a group.
    for (int pass = 0; pass < 2; ++pass) for (const OqCheck& check : t.checks) {
        if (check.matches() != (pass == 1)) continue;
        RectF row(x,top+S(34.0f*n++),view.w-S(14),S(31));
        if (row.b() < view.y || row.y > view.b()) continue;
        u32 ink = pass ? th::good : th::warn;
        c.fill_chamfer(row,S(4),pass ? rgba(19,27,23) : rgba(45,34,18));
        ui_icon(pass ? IC_CHECK : IC_WARN,RectF(x+S(6),row.cy()-S(9),S(18),S(18)),ink);
        labels(row,check.lightingMaster() ? "Lighting master" : OQ_OPTIONS[check.option].label,check.key.c(),check.expected.c(),check.reported ? check.actual.c() : "Missing",ink);
    }
    ui_scroll_end();
}

void test_panel(float x, float y, float w, const Str& block) {
    Canvas& c = app.canvas;
    OqTest& t = ed.test;
    bool idle = t.status == OQT_IDLE, running = t.status == OQT_RUNNING;
    bool ok = t.status == OQT_OK, warn = t.status == OQT_WARNING;
    bool result = ok || warn;
    if (result && t.checks.n) {
        if (ui_button(ui_id("oq_details"),RectF(x+w-S(528),y-S(66),S(168),S(36)),
                      ed.details ? "Summary" : "View values",BTN_SECONDARY,true,ed.details ? IC_UNDO : IC_SEARCH))
            ed.details = !ed.details;
        if (ed.details) { test_details(x,y,w); return; }
    }
    bool failed = t.status == OQT_FAILED;
    u32 ink = ok ? th::good : warn || failed ? th::warn : running ? th::info : th::accent;
    int glyph = ok ? IC_CHECK : warn || failed ? IC_WARN : running ? IC_REFRESH : IC_SHIELD;
    const char* title = idle ? "Test your openQ4 setup" : running ? "Starting openQ4" :
        ok ? "Startup verified" : warn ? "Review your setup" : failed ? "Startup unconfirmed" : "Test stopped";
    const char* detail = idle ? "Run the selected client in a hidden window. It closes automatically after startup." :
        running ? "The first run can take longer while the engine prepares shaders." :
        result ? "These results come from the test profile. In game choices use that profile's settings." :
                 "Return to Engine setup to adjust your choices, or run the check again.";
    RectF hero(x,y,w,S(94));
    c.fill_chamfer_grad_v(hero,S(9),col_lerp(rgba(24,32,28),ink,0.12f),rgba(15,20,18));
    c.stroke_chamfer(hero,S(9),1,col_lerp(th::lineStrong,ink,0.5f));
    c.stroke_circle(x+S(46),hero.cy(),S(26),S(1.5f),ink);
    ui_icon(glyph,RectF(x+S(33),hero.cy()-S(13),S(26),S(26)),ink);
    RectF heading(x+S(92),y+S(15),w-S(116),S(32));
    draw_text_in(c,F(FACE_BOLD,26),heading,title,ink);
    draw_text_in(c,F(FACE_BODY,16),heading.offset(0,S(30)),detail,th::text);
    Str time = idle ? Str::fmt("UP TO %d MIN",OQ_TEST_MINUTES) : Str::fmt("%.1f s",t.seconds);
    draw_text_in(c,F(FACE_MONO,16),heading,time.c(),th::textDim,ALIGN_RIGHT);
    if (running) {
        RectF track(x+S(10),hero.b()-S(3),w-S(20),S(3));
        c.fill_rect(track.cut_left(track.w*rt_min(1.f,(float)t.seconds/(OQ_TEST_MINUTES*60))),ink);
    }

    ui_section(x,y+S(121),w,result ? "Client report" : "Selected for this test");
    int count = ed.edit.packs.active() ? ed.edit.packs.ids.n : 0;
    int api = ed.edit.values[OQ_API];
    const char* requested = OQ_OPTIONS[OQ_API].choices[api];
    Str renderer = result ? t.renderer : Str(requested);
    Str effects = result && t.effects ? Str::fmt("%d / %d confirmed",t.matched,t.effects) : oq_visual_name(ed.edit);
    Str packs = !count ? Str("Off") : result ? Str::fmt("%d / %d mounted",t.seen,count) : Str::fmt("%d selected",count);
    Str hardware = !result ? "Identify the active graphics API and GPU." : t.device.empty() ? "No GPU name reported" : t.device;
    Str look;
    for (int i = OQ_SHADOWS; i < OQ_ADVANCED; ++i) {
        int v = ed.edit.values[i];
        if (!v) continue;
        if (!look.empty()) look += "   /   ";
        if (i >= OQ_SMAA || (i == OQ_OCCLUSION && v == 1)) {
            look += OQ_OPTIONS[i].label;
            look += " ";
        }
        look += OQ_OPTIONS[i].choices[v];
    }
    int extra = 0;
    for (int i = OQ_ADVANCED; i < OQ_COUNT; ++i) if (ed.edit.values[i]) ++extra;
    if (extra) look += Str::fmt("%s%d advanced setting%s",look.empty() ? "" : "   /   ",extra,extra == 1 ? "" : "s");
    if (look.empty()) look = "No visual overrides to check.";
    const char* order = !count ? "The test runs without linked packs." :
        !result ? "Check that the engine finds each archive in your chosen order." :
        t.seen != count ? "One or more archives are missing." : !t.ordered ? "Search order differs from your selection." :
        "All selected archives appear in the expected order.";
    auto row = [&](int i, int icon, const char* label, const Str& value, const Str& summary, bool issue) {
        RectF box(x,y+S(145.0f+73*i),w,S(66));
        ui_panel(box,6,rgba(16,22,20),th::line);
        u32 color = !result ? th::text : issue ? th::warn : th::good;
        ui_icon(icon,RectF(x+S(18),box.cy()-S(13),S(26),S(26)),th::textDim);
        RectF text(x+S(63),box.y+S(7),w-S(84),S(26));
        draw_text_in(c,F(FACE_BOLD,19),text,label,th::text);
        draw_text_in(c,F(FACE_BOLD,19),text,value.c(),color,ALIGN_RIGHT);
        Font* small = F(FACE_BODY,16);
        draw_text_in(c,small,text.offset(0,S(24)),text_ellipsize(small,summary.c(),text.w).c(),th::textDim);
    };
    row(0,IC_CHIP,"Renderer",renderer,hardware,t.device.empty() || (api >= 2 && renderer != requested));
    row(1,IC_GRAPHICS,"Visual settings",effects,look,t.effects != t.matched);
    row(2,IC_MODS,"Visual packs",packs,order,t.seen != count || !t.ordered);
    RectF foot(x,y+S(406),w,S(40));
    c.fill_rect(RectF(x,foot.y-S(13),w,1),th::lineStrong);
    RectF primary = foot.cut_right(S(160));
    foot.cut_right(S(12));
    if (t.hasLog) {
        if (ui_button(ui_id("oq_log"),foot.cut_right(S(130)),"Show log",BTN_GHOST,true,IC_FOLDER) &&
            !app.docs && app_writes_allowed()) sys_explore_select(t.log.c());
        foot.cut_right(S(10));
    }
    Str note = idle || running ? Str("Uses a separate test profile. Your game saves and launcher settings stay unchanged.") : t.note;
    if (idle && !block.empty()) note = block;
    Font* f = F(FACE_BODY,16);
    Vec<Str> lines;
    text_wrap(f,note.c(),foot.w-S(12),lines);
    for (int i = 0; i < rt_min(2,lines.n); ++i)
        draw_text_in(c,f,foot.offset(0,S(20.0f*i-(lines.n>1?10:0))),lines[i].c(),
                     warn || failed || (idle && !block.empty()) ? th::warn : th::textDim);
    if (running) {
        if (ui_button(ui_id("oq_stop"),primary,"Stop test",BTN_SECONDARY,true,IC_CLOSE)) oq_test_poll(t,true);
    } else if (ui_button(ui_id("oq_run"),primary,idle ? "Run test" : "Run again",
                         idle ? BTN_PRIMARY : BTN_SECONDARY,block.empty() && (app.docs || app_writes_allowed()),
                         idle ? IC_PLAY : IC_REFRESH)) run_test();
}

} // namespace

void engine_tick() {
    if (ed.test.process) oq_test_poll(ed.test);
}
void engine_end() {
    if (ed.test.process) oq_test_poll(ed.test,true);
}

// Shortcuts labelled openQ4 always show the modern controls, even
// when retail is active. Only Apply commits the draft to app.oq.
void open_oq_settings(OqPage page) {
    open_tool(MODAL_ENGINE);
    ed.edit.active = true;
    if (page == OQ_PACK_PAGE && !ed.packTab) show_packs();
    ed.packTab = page == OQ_PACK_PAGE;
    ed.advanced = page == OQ_ADVANCED_PAGE;
    ui.request_frames();
}

void engine_show_packs() { show_packs(); }

void engine_begin() {
    engine_end();
    ed = EngineDialog();
    ed.edit = app.oq;
    if (app.docs) sample_install();
    else {
        ed.gameProblem = oq_game_data(app.inst,&ed.voices);
        if (ed.edit.dir.empty()) select_install(oq_detect(app.inst.dir.c()));
        else select_install(oq_inspect(ed.edit.dir.c()));
    }
    if (ed.edit.packs.active()) {
        show_packs();
        ed.packTab = !ed.selectionError.empty();
    }
}

void draw_engine(const RectF& r) {
    for (int i = 0; i < ui.in.keys.n; i++) {
        const KeyEvent& k = ui.in.keys[i];
        if (!k.down || (k.lp & (1 << 30))) continue;
        if (k.vk == VK_ESCAPE) {
            if (ed.test.process) engine_end();
            else if (ed.details) ed.details = false;
            else if (ed.testTab) ed.testTab = false;
            else if (ed.packTab) ed.packTab = false;
            else if (ed.advanced) ed.advanced = false;
            else close_tool();
            return;
        }
        if (ed.testTab) continue;
        if (!ed.packTab && ed.edit.active && k.vk == 'A' && !k.ctrl) {
            ed.advanced = !ed.advanced;
            ed.message.clear();
            continue;
        }
        if (ed.edit.active && !ed.packTab && k.vk == 'T' && !k.ctrl) { show_test(); continue; }
        if (k.vk == 'P' && !k.ctrl) {
            if (ed.packTab) ed.packTab = false;
            else show_packs();
        }
        if (!ed.packTab && !ed.advanced && (k.vk == VK_LEFT || k.vk == VK_RIGHT)) {
            ed.edit.active = k.vk == VK_RIGHT;
            ed.message.clear();
        }
    }
    Canvas& c = app.canvas;
    float x = r.x+S(28), y = r.y+S(80), w = r.w-S(56);
    if (ed.edit.active && !ed.testTab && !ed.packTab && !ed.advanced &&
        ui_button(ui_id("oq_advanced_tab"),RectF(r.r()-S(716),r.y+S(14),S(148),S(36)),
                  "Advanced",BTN_SECONDARY,true,IC_GRAPHICS)) {
        ed.advanced = true;
        ed.message.clear();
    }
    if (ed.edit.active && !ed.testTab && !ed.packTab &&
        ui_button(ui_id("oq_test_tab"),RectF(r.r()-S(556),r.y+S(14),S(168),S(36)),
                  "Test setup",BTN_SECONDARY,true,IC_SHIELD)) show_test();
    bool back = ed.packTab || ed.testTab || ed.advanced;
    Str tab = back ? Str(ed.advanced && (ed.packTab || ed.testTab) ? "Back to advanced" : "Back to engine") : ed.edit.packs.active() ?
              Str::fmt("Visual packs  /  %d",ed.edit.packs.ids.n) : Str("Visual packs");
    if (ui_button(ui_id("oq_pack_tab"),RectF(r.r()-S(376),r.y+S(14),S(218),S(36)),tab.c(),
                  ed.testTab && ed.test.status == OQT_OK ? BTN_PRIMARY : BTN_SECONDARY,
                  !ed.test.process,back ? IC_UNDO : IC_MODS)) {
        if (ed.testTab) ed.testTab = ed.details = false;
        else if (ed.packTab) ed.packTab = false;
        else if (ed.advanced) ed.advanced = false;
        else show_packs();
    }
    const char* hint = 0;
    if (ed.packTab) pack_list(x,y,w);
    else if (ed.advanced && !ed.testTab) hint = advanced_panel(x,y,w);
    else if (!ed.testTab) {
        RectF cards(x,y,w,S(74));
        card(cards.cut_left((w-S(14))/2),false);
        cards.cut_left(S(14));
        card(cards,true);
        y += S(96);
        setup(x,y,S(290));
        if (app.modal != MODAL_ENGINE) return;
        c.fill_rect(RectF(x+S(310),y,S(1),S(294)),th::lineStrong);
        hint = visuals(x+S(330),y,w-S(330));
    }
    RectF foot(x,r.b()-S(68),w,S(40));
    if (!ed.testTab) c.fill_rect(RectF(x,foot.y-S(13),w,1),th::lineStrong);
    bool modern = ed.edit.active;
    Str block;
    if (app.session.process || app.externalPlay) block = "Close the game before switching engines.";
    else if (modern && app.copy.thread) block = "Wait for the current pack to finish copying.";
    else if (modern && !app.docs && oq_unsupported()) block = oq_unsupported();
    else if (modern && !ed.pkg.client && (ed.advanced || ed.packTab || ed.testTab))
        block = "Return to Engine setup and browse to the folder containing " OQ_CLIENT ".";
    else if (modern && ed.edit.dir.empty())
        block = "Choose Get openQ4 for the full Windows x64 package. Extract it, then browse to the folder containing " OQ_CLIENT ".";
    else if (modern && !ed.pkg.ok()) block = ed.pkg.problem;
    else if (modern && !ed.gameProblem.empty()) block = ed.gameProblem;
    else if (modern) {
        if (ed.lib.scanned) block = ed.selectionError;
        if (!block.empty() && !ed.packTab) block = "Review your selection in Visual packs. " + block;
        if (block.empty() && !app.docs) {
            Str cmd;
            oq_command(ed.edit,app.inst,q4r_paths().dir.c(),cmd,block);
        }
    }
    if (ed.testTab) { test_panel(x,y,w,block); return; }
    RectF apply = foot.cut_right(S(160));
    foot.cut_right(S(12));
    if (ui_button(ui_id("oq_cancel"),foot.cut_right(S(100)),"Cancel",BTN_GHOST)) { close_tool(); return; }
    if (ui_button(ui_id("oq_apply"),apply,"Apply",BTN_PRIMARY,block.empty(),IC_CHECK)) {
        OqSettings next = ed.edit;
        if (!modern && !ed.pkg.ok()) next.dir = app.oq.dir;
        if (!app_apply_engine(next)) {
            ed.message = "Could not save launcher.ini. Check the launcher data folder, then try Apply again. Your draft is still here.";
            ui.request_frames();
            return;
        }
        close_tool();
        app_toast(modern ? "Play now starts openQ4." : "Play now starts retail Quake 4.",th::good);
        return;
    }
    Str msg = block.empty() ? ed.message : block;
    if (msg.empty() && modern && !ed.voices)
        msg = "No main language archive found. Verify Quake 4's files if voices are silent. Numbered language patches need the original archive.";
    if (!msg.empty()) {
        Font* f = F(FACE_BODY,16);
        Vec<Str> lines;
        text_wrap(f,msg.c(),foot.w-S(16),lines);
        for (int i = 0; i < rt_min(lines.n,2); i++)
            draw_text_in(c,f,foot.offset(0,S(20.0f*i-(lines.n>1?10:0))),lines[i].c(),th::warn);
    } else if (ed.packTab) {
        draw_text_in(c,F(FACE_BOLD,17),foot.offset(0,-S(10)),modern ?
            "Visual packs for openQ4   /   Experimental" : "Retail selected   /   These choices only affect openQ4",th::text);
        draw_text_in(c,F(FACE_BODY,15),foot.offset(0,S(12)),
            modern && !app.oq.active ? "Apply switches Play to openQ4 and saves this pack order." :
            "Turn packs off to compare without losing your order. Apply saves both screens.",th::textDim);
    } else {
        Str title = modern ? Str::fmt("openQ4   /   %s   /   %s",oq_visual_name(ed.edit).c(),
                             ed.advanced && !app.oq.active ? "Apply switches Play to openQ4" : "Separate settings and saves") :
                             Str("Play will start retail Quake 4.");
        draw_text_in(c,F(FACE_BOLD,17),foot.offset(0,-S(10)),title.c(),th::text);
        draw_text_in(c,F(FACE_BODY,15),foot.offset(0,S(12)),hint ? hint :
            modern && !app.oq.active ? "Test setup checks your choices. Apply switches Play to openQ4." :
            modern ? "Choose In game to let openQ4 decide. Other choices apply at every launch." :
                     "Select the openQ4 card to switch engines and use these visuals.",th::textDim);
    }
}
