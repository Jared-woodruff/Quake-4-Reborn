// Play Hub. Coordinates are logical pixels, scaled once alongside the rest of the launcher.
#include "app/hub.h"
#include "core/fs.h"
#include "resource.h"

namespace hub {
static float S(float x) {
    return x * app.s;
}
static RectF body;
static RectF box(float x, float y, float w, float height = 38) {
    return RectF(body.x + S(x), body.y + S(y), S(w), S(height));
}
static void label(RectF r, const Str& s, u32 color = th::text, float size = 17, int face = FACE_BOLD) {
    Font* f = font_get(face, f_iround(S(size)));
    draw_text_in(app.canvas, f, r, text_ellipsize(f, s.c(), r.w).c(), color, ALIGN_LEFT);
}
static void line(float y, const Str& s, u32 color = th::textDim) {
    label(box(0, y, 738, 26), s, color, 17, FACE_BODY);
}
static void title(const Str& text, const Str& sub) {
    label(box(0, 0, 736, 31), text, th::text, 23);
    line(30, sub);
}
static bool button(const char* id, float x, float y, float w, const char* text, int icon = 0,
                   int style = BTN_SECONDARY, bool enabled = true) {
    return ui_button(ui_id(id), box(x, y, w, 41), text, style, enabled, icon);
}
static void change(const char* key, float x, float y, float w, const char* text) {
    bool on = app.ini.get_bool("hub", key);
    if (ui_checkbox(ui_id(key), box(x, y, w, 32), &on, text) && app_writes_allowed()) {
        app.ini.set_bool("hub", key, on);
        app_save_options();
        audio();
    }
}
static void noteBox(float y, const Str& a, const Str& b) {
    ui_panel(box(0, y, 738, 82), 8, rgba(8, 14, 13, 171), th::line);
    label(box(18, y + 10, 701, 29), a, th::text, 18);
    label(box(18, y + 40, 701, 28), b, th::textDim, 16, FACE_BODY);
}
static void photo(const Image& im, RectF r, bool cover = false) {
    if (!im.ok()) return;
    float scale = cover ? rt_max(r.w / im.w, r.h / im.h) : rt_min(r.w / im.w, r.h / im.h);
    float w = scale * im.w, height = scale * im.h;
    app.canvas.push_clip(r);
    app.canvas.blit_scaled(im, RectF(r.cx() - w / 2, r.cy() - height / 2, w, height));
    app.canvas.pop_clip();
}
static const Image& texture(const Str& path, int i = 0) {
    if (h.images[i] != path) {
        h.images[i] = path;
        picture(path, h.textures[i]);
    }
    return h.textures[i];
}
static void divider(RectF r, const Image& left, const Image& right, const char* a, const char* b, bool cropped) {
    Canvas& c = app.canvas;
    c.fill_rect(r, rgba(5, 9, 9));
    if (!left.ok() || !right.ok()) {
        label(r.inset(S(16), 0), "Image unavailable", th::textDim);
        return;
    }
    u32 handle = ui_id("hub_divider");
    if (ui.hover(r) || ui.active == handle) ui.cursor = 3;
    if (ui.hover(r) && ui.in.pressed[0]) ui.active = handle;
    if (ui.active == handle) {
        h.split = 100 * f_clamp01((ui.in.mx - r.x) / r.w);
        if (!ui.in.down[0]) ui.active = 0;
    }
    float split = r.x + r.w * h.split * .01f;
    photo(left, r, cropped);
    c.push_clip(RectF(split, r.y, r.r() - split, r.h));
    c.fill_rect(r, rgba(5, 9, 9));
    photo(right, r, cropped);
    c.pop_clip();
    for (int i = 0; i < 2; i++) {
        RectF chip(i ? r.r() - S(116) : r.x + S(10), r.y + S(10), S(106), S(25));
        c.fill_chamfer(chip, S(4), rgba(6, 11, 11, 218));
        label(chip.inset(S(10), 0), i ? b : a, i ? th::accent : th::text, 14, FACE_MONO);
    }
    c.fill_rect(RectF(split - S(1), r.y, S(2), r.h), th::accent);
    ui_slider(ui_id("hub_split"), RectF(r.x, r.b() + S(3), r.w, S(30)), &h.split, 0, 100, 1,
              Str::fmt("%d%%", (int)h.split).c());
}
static void preview(RectF r, bool wizard) {
    if (!h.captures[0].empty() && !h.captures[1].empty()) {
        divider(r, texture(h.captures[0]), texture(h.captures[1], 1), "CLASSIC", "CURRENT", wizard);
        return;
    }
    if (!wizard) {
        ui_panel(r);
        label(r.inset(S(22), 0),
              h.test.process ? "Capturing Air Defense Bunker..."
                             : "Run both passes to unlock the in-engine comparison.",
              th::textDim);
        return;
    }
    if (h.images[0] != "sample") {
        RmEntry sample;
        sample.w = sample.h = 1024;
        sample.bytes = 1024 * 1024;
        RmComparison result;
        docs_material_preview(sample, 0, RM_REFINED, result);
        h.textures[0] = mv(result.original);
        h.textures[1] = mv(result.result);
        h.images[0] = "sample";
        h.images[1] = "sample";
    }
    divider(r, h.textures[0], h.textures[1], "ORIGINAL", "REFINED", true);
}
static void remaster() {
    static const char* choices[] = {"Original", "Reborn  /  2x", "Reborn Ultra  /  4x"};
    int best = recommended(), vram = app.sys.gpu.vramMB;
    Str gpu = app.sys.gpu.renderer.empty() ? app.sys.gpu.adapter : app.sys.gpu.renderer;
    if (gpu.empty()) gpu = app.gpuProbing ? "Checking GPU" : "Graphics adapter";
    Str memory = vram > 0 ? Str::fmt("%d MB VRAM", vram) : Str("VRAM unknown");
    title("Build your remaster",
          gpu + "    /    " + memory + Str::fmt("    /    %d x %d", app.sys.desktop.w, app.sys.desktop.h));
    int edition = h.edition;
    if (ui_segmented(ui_id("editions"), box(0, 70, 738, 43), choices, 3, &edition) && !hub_busy())
        h.edition = edition;
    bool ultra = h.edition == 2;
    label(box(0, 129, 366, 29), "RECOMMENDED   /   " + Str(choices[best]).upper(), th::accent, 15, FACE_MONO);
    label(box(0, 172, 365, 28),
          !h.edition ? "Retail engine and original assets"
          : ultra    ? "4x materials   /   up to 4096 px"
                     : "2x materials   /   up to 2048 px",
          th::text, 19);
    auto desc = [](float y, const char* s) { label(box(0, y, 360, 24), s, th::textDim, 16, FACE_BODY); };
    if (!h.edition) {
        desc(207, "Return to the campaign with retail visuals.");
        desc(232, "Keeps your installed packs and both save sets.");
        desc(257, "No download. Takes a few seconds.");
    } else {
        desc(207, "Vulkan   /   Soft shadows   /   GTAO   /   High SMAA");
        desc(232, "Refined finish, soft particles and native scale");
        desc(257,
             ultra ? "Approx. 15 GB output   /   allow 2–8 hours" : "Approx. 3.6 GB output   /   allow 1–4 hours");
        ui_checkbox(ui_id("wizardFog"), box(0, 288, 350, 30), &h.volumes, "Add volumetric light");
    }
    preview(box(378, 137, 360, 164), true);
    label(box(378, 337, 360, 26),
          h.captures[1].empty() ? "SAMPLE MATERIAL   /   DRAG TO COMPARE" : "LAST BENCHMARK   /   DRAG TO COMPARE",
          th::textDim, 14, FACE_MONO);
    if (h.edition && !supported() && !app.docs)
        label(box(0, 337, 370, 26), "Build includes openQ4 and the AI tool if missing.", th::warn, 16);
    else if (h.available)
        label(box(0, 337, 366, 26), pack_size_text(h.available) + " available on library drive", th::textDim, 16);
    else if (app.docs && h.edition)
        label(box(0, 337, 366, 26),
              ultra ? "Allow 32 GB free including temporary files" : "Allow 9 GB free including temporary files",
              th::textDim, 16);
    bool reuse = false;
    if (h.edition)
        for (const auto& g : h.groups)
            if (g.preset == RM_EVERYTHING && complete(g, ultra ? 4 : 2)) reuse = true;
    if (button("build_wizard", 0, 382, 330,
               !h.edition ? "Use original"
               : reuse    ? "Use installed remaster"
                          : "Build my remaster",
               IC_OPTIMIZE, BTN_PRIMARY, !hub_busy()))
        wizard();
    if (button("wizardEngine", 344, 382, 192, "Engines", IC_CHIP)) choose(ENGINES);
    if (button("wizardPreview", 548, 382, 190, "Benchmark", IC_DISPLAY)) choose(BENCH);
}
static void addZip() {
    Vec<Str> files;
    if (!app_writes_allowed() ||
        !sys_open_files(app.hwnd, "Choose a mod ZIP or asset packs", "ZIP or PK4", "*.zip;*.pk4", files) || !files.n)
        return;
    if (files.n == 1 && hub_offer(files[0])) return;
    close_tool();
    app_go_to(P_MODS);
    app_packs_add(files);
}
static void modPage() {
    if (h.offer.full) {
        auto& b = h.offer;
        title(b.update ? "Update a mod" : "Install a mod", path_file(b.source.c()));
        noteBox(83, b.title + (b.version.empty() ? Str() : "   /   " + b.version),
                Str::fmt("%d PK4 files    /    ", b.packs) + pack_size_text(b.size) + "    /    " + b.folder);
        line(188,
             b.reason.empty()
                 ? "Only install trusted mods. Their assets and game scripts can change how the game behaves."
                 : b.reason,
             b.reason.empty() ? th::text : th::warn);
        line(229, b.update ? "The old folder is archived. Settings, screenshots and saves carry over."
                           : "This installs a separate retail mod folder beside q4base.");
        if (button("installMod", 0, 382, 268, b.update ? "Update and archive" : "Install mod", IC_PLUS, BTN_PRIMARY,
                   !hub_busy() && b.reason.empty()))
            start(INSTALL);
        if (button("backMod", 282, 382, 174, "Cancel", 0, BTN_SECONDARY, !hub_busy())) h.offer = Bundle();
        return;
    }
    title("Mod library", "Drop a ZIP here or choose a package. Full mods run with retail Quake 4.");
    Vec<Str> names;
    for (auto& m : h.mods)
        names.push(m.title);
    if (ui_dropdown(ui_id("mods_list"), box(0, 67, 512), names, &h.selected, "No mod folders found"))
        h.confirm = false;
    if (button("zip", 525, 66, 213, "Install ZIP", IC_PLUS, BTN_PRIMARY, !hub_busy())) {
        addZip();
        return;
    }
    if (h.archive.n) {
        Vec<Str> versions;
        for (const auto& a : h.archive)
            versions.push("Archive   /   " + path_file(a.path.c()));
        ui_dropdown(ui_id("restore_mod"), box(0, 332, 490, 36), versions, &h.archived);
        if (ui_button(ui_id("unarchive"), box(504, 332, 234, 36), "Restore", BTN_SECONDARY, !hub_busy(),
                      IC_RESTORE) &&
            ready()) {
            Str err;
            if (!restore(app.inst, h.archive[h.archived], err)) {
                notify(err, true);
                return;
            }
            refresh();
            notify("Mod restored with its saved games.");
            return;
        }
    }
    if (!names.n) {
        noteBox(131, "Start with a mod ZIP",
                "Use a single mod folder containing PK4 files. Standalone texture packs open in Mods.");
        return;
    }
    if (h.selected >= h.mods.n) return;
    auto& m = h.mods[h.selected];
    Str dir = join(app.inst.dir, m.folder);
    if (h.loadedMod != dir) {
        h.loadedMod = dir;
        h.version.clear();
        h.cover = join(dir, "cover.png");
        if (!fs_exists(h.cover.c())) h.cover = join(dir, "cover.tga");
        u32 size = 0;
        Str file = join(dir, "version.txt");
        if (plain(file) && fs_file_info(file.c(), 0, &size) && size < 2048) fs_read_text(file.c(), h.version);
    }
    const Image& im = texture(h.cover);
    const Str& version = h.version;
    photo(im.ok() ? im : app.marine, box(0, 130, 247, h.archive.n ? 193.f : 222.f), true);
    label(box(269, 127, 467, 35), m.title, th::text, 22);
    label(box(269, 167, 467, 24), m.folder + "   /   " + (version.empty() ? Str("LOCAL") : version.trim()),
          th::accent, 15, FACE_MONO);
    Str description = m.description.trim();
    int end = description.find_char('\n');
    if (end >= 0) description = description.sub(end + 1).trim();
    label(box(269, 202, 467, 29), description.empty() ? "No description supplied." : description.c(), th::textDim, 17,
          FACE_BODY);
    label(box(269, 234, 467, 25),
          m.problem.empty()
              ? Str::fmt("Played %d times    /    %s",
                         app.ini.get_int("recentCount", scope(app.inst, false, m.folder).c()),
                         m.folder.ieq(app.ini.get("recent", folderKey().c())) ? "Last played" : "Retail")
              : m.problem,
          th::textDim, 16);
    if (button("modPlay", 269, 285, 219, "Play mod", IC_PLAY, BTN_PRIMARY, m.problem.empty() && !hub_busy()) &&
        ready()) {
        OqSettings s = app.oq;
        s.active = false;
        if (!app_apply_engine(s)) return;
        setMod(m.folder);
        close_tool();
        app_launch(m.folder.c());
        return;
    }
    if (button("modCheck", 501, 285, 237, "Check conflicts", IC_SEARCH, BTN_SECONDARY, !hub_busy())) start(OVERLAPS);
    if (button("modHome", 0, 382, 240, "Select campaign", IC_HOME) && ready()) {
        setMod("");
        notify("Home now starts the base campaign.");
    }
    if (button("modFolder", 252, 382, 190, "Folder", IC_FOLDER) && app_writes_allowed()) sys_shell_open(dir.c());
    if (button("modArchive", 455, 382, 283, h.confirm ? "Confirm archive" : "Uninstall", IC_TRASH, BTN_DANGER,
               fs_exists(join(dir, "reborn-managed.ini").c()) && !hub_busy()) &&
        ready()) {
        if (!h.confirm) {
            h.confirm = true;
            notify("Select again to move this mod and all its saves to Reborn-archive.");
            return;
        }
        Str where;
        if (!retire(app.inst, m.folder, where)) {
            notify("Could not move this mod. Check permissions and the managed marker.", true);
            return;
        }
        if (m.folder.ieq(app.ini.get("playMod", folderKey().c()))) setMod("");
        if (m.folder.ieq(app.ini.get("recent", folderKey().c()))) {
            app.ini.remove("recent", folderKey().c());
            app_save_options();
        }
        refresh();
        notify("Mod and saves archived. Choose the version above and select Restore to bring it back.");
    }
}
static void packPage() {
    title("Pack collections",
          app.oq.active
              ? "openQ4   /   Visual packs. Choose Order and details to set priority."
              : "Retail   /   Generated parts share one switch. Individual files remain available in Mods.");
    RectF view = box(0, 67, 738, 293);
    float y = ui_scroll_begin(ui_id("group_scroll"), view, &h.scroll, S(69) * h.groups.n);
    if (!h.groups.n) line(116, "No installed packs. Use Remaster or add a PK4 to get started.");
    for (int i = 0; i < h.groups.n; i++, y += S(69)) {
        if (y >= view.b() || y + S(66) < view.y) continue;
        Group& g = h.groups[i];
        int active = 0;
        for (auto& id : g.ids) {
            int j = pack_find_id(app.packs, id.c());
            if (app.oq.active ? (app.oq.packs.active() && app.oq.packs.index(id.c()) >= 0)
                              : (j >= 0 && app.packs.packs[j].enabled))
                active++;
        }
        RectF r(view.x, y, view.w - S(16), S(62));
        ui_panel(r, 6);
        label(RectF(r.x + S(15), r.y + S(4), r.w - S(136), S(29)), g.title, th::text, 18);
        label(RectF(r.x + S(15), r.y + S(30), r.w - S(136), S(25)),
              Str::fmt("%d / %d ACTIVE    •    ", active, g.ids.n) + g.ids[0], active ? th::accent : th::textDim, 14,
              FACE_MONO);
        bool on = active == g.ids.n;
        if (ui_toggle(ui_id("group", i), RectF(r.r() - S(76), r.cy() - S(13), S(51), S(26)), &on)) groupSwitch(g, on);
    }
    ui_scroll_end();
    if (button("packadd", 0, 382, 204, "Add packs", IC_PLUS)) addZip();
    if (button("manage", 217, 382, 244, "Order and details", IC_MODS, BTN_SECONDARY, !hub_busy())) {
        close_tool();
        if (app.oq.active)
            open_oq_settings(OQ_PACK_PAGE);
        else
            app_go_to(P_MODS);
    }
    if (button("startWizard", 474, 382, 264, "Remaster", IC_OPTIMIZE, BTN_PRIMARY)) choose(WIZARD);
}
static void profiles() {
    title("Play profiles",
          "Switch graphics, engine, mod folder and both pack lists together. Your key bindings stay local.");
    if (ui_dropdown(ui_id("profiles"), box(0, 72, 527), h.profiles, &h.selected, "No profiles yet") && h.profiles.n) {
        h.name = h.profiles[h.selected];
        h.confirm = false;
    }
    if (button("profile_load", 539, 70, 199, "Load", IC_CHECK, BTN_PRIMARY, h.profiles.n && !hub_busy()))
        profileLoad();
    Vec<Str> mods;
    mods.push("Main campaign");
    int selected = 0;
    for (auto& m : h.mods) {
        mods.push(m.title);
        if (m.folder.ieq(h.mod.c())) selected = mods.n - 1;
    }
    label(box(0, 140, 190), "Full mod   /   Retail", th::textDim);
    if (!app.oq.active) {
        if (ui_dropdown(ui_id("profile_mod"), box(201, 140, 537), mods, &selected))
            h.mod = selected ? h.mods[selected - 1].folder : Str();
    } else
        label(box(201, 140, 537), "openQ4 campaign");
    noteBox(198, app.oq.active ? "Current setup    /    openQ4" : "Current setup    /    Retail",
            Str::fmt("%d enabled retail packs    /    %d openQ4 selections    /    %s", pack_enabled_count(app.packs),
                     app.oq.packs.ids.n, app.borderless ? "Borderless" : "Game display settings"));
    if (ui_textbox(ui_id("profile_name"), box(0, 306, 738), &h.name, 42, false, "Name this setup")) h.confirm = false;
    if (button("profile_save", 0, 382, 255, "Save profile", IC_PRESETS, BTN_PRIMARY)) profileSave(false);
    if (button("profile_export", 268, 382, 240, "Export setup", IC_FOLDER)) profileSave(true);
    if (button("profile_import", 521, 382, 217, "Import", IC_PLUS)) profileImport();
}

static Str context() {
    Str mod = hub_mod();
    return app.oq.active ? Str("openQ4") : mod.empty() ? Str("Retail") : mod;
}
static void savePage() {
    title("Campaign saves", context() + "    /    " + playtime() + " played    /    " +
                                Str::fmt("%d saves     %d backups     ", h.saves.n, h.backups.n) + progress());
    const char* modes[] = {"Active saves", "Backups"};
    if (ui_segmented(ui_id("savetabs"), box(0, 68, 395), modes, 2, &h.source)) {
        h.selected = 0;
        h.name.clear();
    }
    if (button("refreshsaves", 553, 66, 185, "Refresh", IC_REFRESH)) refresh();
    auto& list = h.source ? h.backups : h.saves;
    if (!list.n) {
        noteBox(141, h.source ? "No backups yet" : "No saves in this campaign",
                h.source ? "Select an active save and choose Back up."
                         : "Start a campaign and save in game. Each engine and mod has a separate list.");
        return;
    }
    Vec<Str> names;
    for (const auto& e : list)
        names.push(e.id + "   /   " + e.name);
    ui_dropdown(ui_id("savepicker"), box(0, 127, 738), names, &h.selected);
    if (h.selected >= list.n) return;
    Entry e = list[h.selected];
    const Image& shot = texture(e.image);
    RectF thumb = box(0, 187, 264, 171);
    if (shot.ok())
        photo(shot, thumb);
    else {
        ui_panel(thumb);
        label(thumb.inset(S(24), 0), "No thumbnail", th::textDim);
    }
    label(box(289, 194, 448, 36), e.name, th::text, 21);
    label(box(289, 238, 448, 25), sys_format_filetime(e.time), th::accent, 16, FACE_MONO);
    ui_textbox(ui_id("save_as"), box(289, 305, 448), &h.name, 48, false,
               h.source ? "Restore as a new save" : "Name a new copy");
    if (!h.source && button("continueSave", 0, 382, 264, "Load save", IC_PLAY, BTN_PRIMARY, !hub_busy()) && ready()) {
        close_tool();
        app_launch(hub_mod().c(), e.id.c());
        return;
    }
    if (h.source && button("backupFolder", 0, 382, 264, "Show backup", IC_FOLDER) && app_writes_allowed())
        sys_explore_select(e.path.c());
    bool backup = !h.source && button("backUp", 281, 382, 192, "Back up", IC_SHIELD);
    bool copy = button("saveCopy", h.source ? 281.f : 486.f, 382, h.source ? 457.f : 252.f,
                       h.source ? "Restore copy" : "Save a copy", IC_PLUS, h.source ? BTN_PRIMARY : BTN_SECONDARY,
                       !h.name.trim().empty());
    if ((copy || backup) && ready()) {
        Str err, id = backup ? e.id.sub(0, 56) + "_" + Str::fmt("%u_%u", (u32)(e.time >> 32), GetTickCount())
                             : h.name.trim();
        if (!backup) {
            if (!slot(id)) {
                notify("Use letters, numbers, spaces or underscores for the new save.", true);
                return;
            }
            for (const auto& existing : h.saves)
                if (existing.id.ieq(id.c())) {
                    notify("Choose a different name to keep the existing save.", true);
                    return;
                }
        }
        if (!copySave(e, saveDir(backup, id), id, err, !backup)) {
            notify(err, true);
            return;
        }
        h.name.clear();
        h.source = 0;
        refresh();
        notify(backup ? "Backup saved. Open Backups to restore a copy."
                      : "Saved a new copy. The original is unchanged.");
    }
}
static void gallery() {
    title("Screenshot gallery",
          context() + "    /    " +
              Str::fmt("%d captures    /    Select two frames and drag the divider.", h.shots.n));
    if (h.shots.n) {
        Vec<Str> files;
        for (auto& e : h.shots)
            files.push(path_file(e.path.c()));
        ui_dropdown(ui_id("gallery_left"), box(0, 69, 359), files, &h.selected);
        ui_dropdown(ui_id("gallery_right"), box(376, 69, 362), files, &h.compare);
        if (h.selected >= files.n || h.compare >= files.n) return;
        auto& a = h.shots[h.selected];
        auto& b = h.shots[h.compare];
        if (h.selected == h.compare)
            photo(texture(a.image), box(0, 122, 738, 244));
        else
            divider(box(0, 121, 738, 215), texture(a.image), texture(b.image, 1), "LEFT", "RIGHT", false);
        if (button("showCapture", 0, 382, 263, "Show in folder", IC_FOLDER) && app_writes_allowed())
            sys_explore_select(a.path.c());
    } else
        noteBox(91, "Your screenshots will appear here",
                "Take a PNG or TGA screenshot in game, then refresh the gallery.");
    if (button("galleryRefresh", 547, 382, 191, "Refresh", IC_REFRESH)) refresh();
}
static void benchPage() {
    bool running = h.test.process != 0;
    title("Air Defense Bunker",
          running && h.samples[1].frames
              ? "Showing the last completed comparison until both new runs finish."
              : "Two isolated runs    /    1280 x 720    /    Fixed simulation step    /    Startup frames excluded");
    preview(box(0, 76, 425, 239), false);
    for (int i = 0; i < 2; i++) {
        float y = 71 + i * 106.0f;
        const auto& s = h.samples[i];
        label(box(451, y, 283, 24), i ? "CURRENT SETUP" : "CLASSIC   /   NO PACKS", i ? th::accent : th::textDim, 14,
              FACE_MONO);
        label(box(451, y + 25, 283, 35),
              s.frames ? Str::fmt("%d FPS    /    %d frames", s.fps, s.frames) : Str("Awaiting run"), th::text, 20);
        label(box(451, y + 62, 283, 26),
              s.frames ? Str::fmt("Mean %d.%d ms    /    P95 %d.%d ms", s.average10 / 10, s.average10 % 10,
                                  s.slow10 / 10, s.slow10 % 10)
                       : Str("Frame time and 95th percentile"),
              th::textDim, 16, FACE_BODY);
    }
    if (h.samples[1].frames) {
        bool slow = h.samples[1].slow10 > 220;
        label(box(451, 299, 281, 26), slow ? "Try 85% render scale." : "Keep your current settings.",
              slow ? th::warn : th::good);
        label(box(451, 326, 281, 26), "Fixed step can limit FPS.", th::textDim, 15, FACE_BODY);
    }
    if (button("runBench", 0, 382, 260, running ? "Stop benchmark" : "Run benchmark", running ? IC_CLOSE : IC_PLAY,
               BTN_PRIMARY, running || !hub_busy())) {
        if (running) {
            oq_test_poll(h.test, true);
            notify("Benchmark stopped.");
        } else
            benchmark();
    }
    if (button("benchLog", 274, 382, 190, "View log", IC_FOLDER, BTN_SECONDARY, h.test.hasLog) &&
        app_writes_allowed())
        sys_explore_select(h.test.log.c());
    if (button("benchSettings", 477, 382, 261, "Tune visuals", IC_SETTINGS, BTN_SECONDARY, !running)) {
        close_tool();
        open_oq_settings(OQ_ADVANCED_PAGE);
    }
}
static void levelPage() {
    title("Mission lighting",
          "Choose a starting map and a lighting override. This starts a new level with standard equipment.");
    Vec<Str> items;
    for (int i = 0; i < levelCount; i++)
        items.push(Str(levels[i]) + "    /    " + maps[i]);
    if (ui_dropdown(ui_id("map"), box(0, 74, 738), items, &h.map)) selectMap();
    const char* looks[] = {"Use global", "Clear", "Soft glow", "Volumetric"};
    if (ui_segmented(ui_id("levelLighting"), box(0, 133, 738, 42), looks, 4, &h.lighting) && app_writes_allowed()) {
        app.ini.set_int("mapLighting", maps[h.map], h.lighting);
        app_save_options();
    }
    line(186, "Applies on mission launch and matching autosaves. The look lasts until you exit the game.");
    label(box(0, 242, 738, 25), "PERFORMANCE OVERLAY   /   OPENQ4", th::accent, 15, FACE_MONO);
    const char* modes[] = {"Off", "FPS", "FPS + pacing + memory"};
    int overlay = rt_clamp(app.ini.get_int("hub", "overlay"), 0, 2);
    if (ui_segmented(ui_id("overlay"), box(0, 277, 738), modes, 3, &overlay) && app_writes_allowed()) {
        app.ini.set_int("hub", "overlay", overlay);
        app_save_options();
    }
    line(329,
         supported() ? "Detailed counters depend on the renderer. Changes take effect at next launch."
                     : "Connect openQ4 0.15.0 or newer for mission lighting and telemetry.",
         supported() ? th::textDim : th::warn);
    if (button("playmap", 0, 382, 297, "Start mission", IC_PLAY, BTN_PRIMARY,
               supported() && app.oq.active && !hub_busy()) &&
        ready()) {
        h.activeMap = maps[h.map];
        close_tool();
        app_launch();
        h.activeMap.clear();
    }
    if (button("mapEngine", 543, 382, 195, "Engines", IC_CHIP)) choose(ENGINES);
}
static void engines() {
    title("Engine library",
          "Install official Windows x64 builds side by side. Each download must pass SHA-256 verification.");
    Vec<Str> tags;
    for (auto& release : h.feed)
        tags.push("openQ4   " + release.tag);
    ui_dropdown(ui_id("release"), box(0, 70, 300), tags, &h.release);
    if (button("checkOpen", 314, 69, 191, "Refresh list", IC_REFRESH, BTN_SECONDARY, !hub_busy())) start(RELEASES);
    if (h.release >= h.feed.n) return;
    auto& rel = h.feed[h.release];
    Str dir = join(location("Engines"), rel.tag);
    bool installed = fs_dir_exists(dir.c());
    if (button("download", 518, 69, 220, installed ? "Use installed" : "Download", IC_PLUS, BTN_PRIMARY,
               !hub_busy() && !oq_unsupported())) {
        if (!installed)
            start(DOWNLOAD);
        else if (ready()) {
            auto test = oq_inspect(dir.c());
            if (!test.ok()) {
                notify(test.problem, true);
                return;
            }
            OqSettings next = app.oq;
            next.active = true;
            next.dir = dir;
            if (app_apply_engine(next)) {
                refresh();
                notify("openQ4 selected. Your previous engine folder is unchanged.");
            }
        }
    }
    label(box(0, 119, 738, 27), "SHA256  " + rel.hash, th::textDim, 14, FACE_MONO);
    Str current =
        h.engine.ok() ? "Connected    /    openQ4 " + h.engine.version : Str("No compatible client connected");
    if (h.engine.ok() && newer(h.feed[0].tag, h.engine.version)) current += "    /    Update available";
    noteBox(160, current,
            supported()     ? "Mission lighting and benchmark available. Engine setup can test individual settings."
            : h.engine.ok() ? "Limited support. Update to 0.15.0 or newer for mission lighting and benchmarking."
                            : "Use Engine setup to connect an existing installation or download a build above.");
    if (button("engineSetup", 0, 259, 249, "Engine setup", IC_SETTINGS, BTN_SECONDARY, !hub_busy())) {
        close_tool();
        open_oq_settings();
        return;
    }
    if (button("engineNotes", 266, 259, 234, "Release notes", IC_INFO) && app_writes_allowed())
        sys_shell_open(("https://github.com/themuffinator/openQ4/releases/tag/" + rel.tag).c());
    if (button("engineFolder", 514, 259, 224, "Client folder", IC_FOLDER, BTN_SECONDARY, installed) &&
        app_writes_allowed())
        sys_explore_select(dir.c());
    label(box(0, 326, 730, 26),
          h.newTag.empty() ? "LAUNCHER   /   REBORN " Q4R_VERSION_STR : "RELEASE AVAILABLE   /   " + h.newTag,
          th::accent, 15, FACE_MONO);
    change("updates", 0, 380, 433, "Check for launcher updates at startup");
    if (button("rebornCheck", 478, 378, 260, h.newTag.empty() ? "Check now" : "Get release", IC_REFRESH,
               BTN_SECONDARY, !hub_busy())) {
        if (h.newTag.empty())
            start(CHECK);
        else if (app_writes_allowed())
            sys_shell_open(Q4R_REPO_URL "/releases/latest");
    }
}
static void help() {
    title("Troubleshooting", "Search for a symptom, setting or feature.");
    if (ui_textbox(ui_id("help_filter"), box(0, 69, 738), &h.search, 56, false, "Try lighting, saves or mods"))
        h.scroll = 0;
    struct Tip {
        const char* topic;
        const char* answer;
    };
    static const Tip tips[] = {
        {"Game missing", "Choose the folder that contains Quake4.exe and q4base on Home."},
        {"Lighting looks foggy", "In Engine setup > Advanced, switch off volumetrics, bloom and reflections."},
        {"Poor frame pacing or low FPS", "Compare both benchmark passes. Try 85% scale and turn off bounced light."},
        {"Saves missing", "Select the same engine, install and mod folder. Backups are separate for each campaign."},
        {"Mods and conflicts",
         "Use Check conflicts in Mod library. A full retail mod takes priority over asset packs."},
        {"Mod ZIP rejected", "Use one folder of PK4s. Install multi-folder and native code releases manually."},
        {"Download failed", "Check disk space, internet access and TLS. Engine setup also accepts a local install."},
        {"Remaster interrupted", "Open Mods and resume the saved build. Existing packs stay available."},
        {"openQ4 fails to start",
         "Test the client in Engine setup. Try OpenGL and disable visual packs to isolate the issue."},
        {"Settings changed after play",
         "Review the session report. You can keep changes or restore your saved profile."},
        {"No sound or music",
         "These controls affect the launcher only. Music pauses in the background and during play."},
        {"Display and ultrawide",
         "Choose the screen resolution in Display. Check FOV under Gameplay for a wider view."}};
    Vec<int> hits;
    for (int i = 0; i < COUNTOF(tips); i++)
        if (h.search.empty() || (Str(tips[i].topic) + " " + tips[i].answer).lower().find(h.search.lower().c()) >= 0)
            hits.push(i);
    RectF r = box(0, 125, 738, 235);
    float y = ui_scroll_begin(ui_id("troubleshooting"), r, &h.scroll, S(69) * hits.n);
    if (!hits.n) line(144, "No matches. Try a shorter search.");
    for (int i : hits) {
        label(RectF(r.x, y, S(714), S(26)), tips[i].topic, th::accent, 17);
        label(RectF(r.x, y + S(25), S(714), S(27)), tips[i].answer, th::text, 16, FACE_BODY);
        y += S(69);
    }
    ui_scroll_end();
    change("sounds", 0, 385, 298, "Menu sounds");
    change("music", 320, 385, 414, "Ambient music");
}
} // namespace hub

using namespace hub;
void draw_hub(const RectF& r) {
    for (auto& e : ui.in.keys)
        if (e.down && e.vk == VK_ESCAPE && !ui.popupId) {
            close_tool();
            return;
        }
    body = RectF(r.x + S(228), r.y + S(83), S(738), S(430));
    app.canvas.fill_rect(RectF(r.x + S(204), r.y + S(65), 1, r.h - S(79)), th::line);
    static const char* tabs[] = {"Remaster", "Mod library", "Collections", "Play profiles", "Saves",
                                 "Gallery",  "Benchmark",   "Missions",    "Engines",       "Help & audio"};
    static const int icons[] = {IC_OPTIMIZE, IC_MODS,    IC_STAR,     IC_PRESETS, IC_SHIELD,
                                IC_GRAPHICS, IC_DISPLAY, IC_GAMEPLAY, IC_CHIP,    IC_AUDIO};
    for (int i = 0; i < COUNT; i++) {
        RectF b(r.x + S(15), r.y + S(81 + i * 47.0f), S(174), S(41));
        if (ui_button(ui_id("hubNav", i), b, tabs[i], i == h.tab ? BTN_SECONDARY : BTN_GHOST, true, icons[i])) {
            if (app_writes_allowed() && app.ini.get_bool("hub", "sounds")) MessageBeep(MB_OK);
            choose(i);
        }
        if (h.tab == i) app.canvas.fill_rect(RectF(b.x, b.y + S(7), S(3), b.h - S(14)), th::accent);
    }
    switch (h.tab) {
    case WIZARD:
        remaster();
        break;
    case MODS:
        modPage();
        break;
    case PACKS:
        packPage();
        break;
    case PROFILES:
        profiles();
        break;
    case SAVES:
        savePage();
        break;
    case SHOTS:
        gallery();
        break;
    case BENCH:
        benchPage();
        break;
    case LEVELS:
        levelPage();
        break;
    case ENGINES:
        engines();
        break;
    case HELP:
        help();
        break;
    }
    Str text = h.status.empty() ? Str("F3   /   PLAY HUB     •     ") + context().upper() + "     •     " + playtime()
                                : h.status;
    u32 color = h.status.empty() ? th::textDim : h.color;
    if (hub_busy()) {
        ui.request_frames();
        color = th::accent;
        if (h.test.process)
            text = Str::fmt("Capturing pass %d of 2    /    %d s", h.pass + 1, (int)h.test.seconds);
        else if (h.pending)
            text = Str::fmt("Downloading Real-ESRGAN   /   %d%%", (int)app.esrganDl.permille / 10);
        else if (work.job == DOWNLOAD)
            text = work.progress >= 1000 ? Str("Validating and extracting the engine...")
                                         : Str::fmt("Downloading openQ4    /    %d%%", (int)work.progress / 10);
        else
            text = work.job == INSTALL    ? "Installing mod..."
                   : work.job == OVERLAPS ? "Checking PK4 paths..."
                                          : "Checking GitHub releases...";
        if ((h.pending || work.job == DOWNLOAD) && !h.test.process &&
            ui_button(ui_id("cancelHub"), box(582, 433, 156, 36), "Cancel", BTN_GHOST)) {
            if (h.pending)
                app_esrgan_cancel();
            else
                InterlockedExchange(&work.cancel, 1);
        }
    }
    label(box(0, 434, hub_busy() ? 564.f : 738.f, 33), text, color, 15, FACE_BODY);
}
void hub_home(const RectF& r) {
    if (app.modal == MODAL_NONE && app_writes_allowed() && app.inst.ok && !app.session.process &&
        (h.key != scopeKey() || sys_time() > h.nextScan))
        scanSaves();
    float width = S(264);
    RectF b(r.r() - width, r.y, width, S(43));
    if (ui_button(ui_id("openHub"), b, "Play Hub    /    F3", BTN_SECONDARY, true, IC_STAR)) hub_open();
    if (!app.inst.ok) return;
    bool save = h.saves.n && !app.session.process;
    Str recent = app.ini.get("recent", folderKey().c());
    if (save && app.modal == MODAL_NONE && !app.oq.active && !recent.empty() && hub_mod().empty()) {
        RectF shortcut(b.x, b.b() + S(131), width, S(37));
        if (ui_button(ui_id("recent_mod"), shortcut, ("Last mod   /   " + recent.sub(0, 14)).c(), BTN_SECONDARY, true,
                      IC_MODS))
            hub_open(MODS);
    }
    if (!save && recent.empty() && hub_mod().empty() && h.newTag.empty()) return;
    RectF card(b.x, b.b() + S(10), width, S(save ? 110.f : 64.f));
    ui_panel(card, 8, rgba(9, 15, 14, 219), th::lineStrong);
    label(RectF(card.x + S(13), card.y + S(5), width - S(26), S(26)), context() + "   /   " + playtime(), th::accent,
          15, FACE_MONO);
    RectF sub(card.x + S(13), card.y + S(28), width - S(26), S(25));
    Str level = progress();
    label(sub,
          save                ? (level.empty() ? h.saves[0].name : level)
          : !h.newTag.empty() ? "Update available   /   " + h.newTag
                              : "Last mod   /   " + (recent.empty() ? hub_mod() : recent),
          th::text, 16);
    if (save && ui_button(ui_id("continue"), RectF(card.x + S(9), card.y + S(60), width - S(18), S(41)),
                          "Continue campaign", BTN_SECONDARY, !hub_busy(), IC_PLAY)) {
        Entry e = h.saves[0];
        if (plain(e.path))
            app_launch(hub_mod().c(), e.id.c());
        else
            scanSaves();
    }
    if (!save && ui.clicked(sub)) hub_open(!h.newTag.empty() ? ENGINES : MODS);
}
