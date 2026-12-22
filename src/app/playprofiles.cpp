// Play profiles contain portable settings and pack IDs, never commands, executable paths or bindings.
#include "app/hub.h"
#include "core/fs.h"
#include "core/sha256.h"

namespace hub {
static Str encode(const Str& s) {
    static const char* digits = "0123456789abcdef";
    Str out;
    for (int i = 0; i < s.len(); i++) {
        u8 b = s[i];
        out.append_char(digits[b >> 4]);
        out.append_char(digits[b & 15]);
    }
    return out;
}
static Str decode(const Str& s) {
    if (s.len() % 2 || s.len() > 512 * 1024) return Str();
    Str out, digits = "0123456789abcdef";
    for (int i = 0; i < s.len(); i += 2) {
        int a = digits.find_char(s[i]), b = digits.find_char(s[i + 1]);
        if (a < 0 || b < 0 || !(a | b)) return Str();
        out.append_char((char)((a << 4) | b));
    }
    return out;
}
static Str fingerprint(const Ini& i) {
    Sha256 sha;
    u8 hash[32];
    // Ini::save emits all keys in a section together.
    StrMap seen;
    for (const auto& first : i.items) {
        if (first.sec == "integrity" || seen.get(first.sec.c()) >= 0) continue;
        seen.put(first.sec.c(), 1, false);
        for (const auto& kv : i.items) {
            if (kv.sec != first.sec) continue;
            Str line = kv.sec + "\n" + kv.key + "\n" + kv.val + "\n";
            sha.update(line.c(), line.len());
        }
    }
    sha.finish(hash);
    return sha256_hex(hash);
}
// What belongs to the player and their PC. A file for someone else leaves it out, and loading keeps the reader's own.
static const char* const OWN[] = { "ui_name", "sensitivity", "m_pitch", "s_volume", "s_musicVolume", "s_radioChatterFraction",
                                   "s_voiceVolume", "r_mode", "r_customWidth", "r_customHeight", "r_aspectRatio", "r_fullscreen",
                                   "r_displayRefresh" };
void profileStrip(Ini& ini) {
    SavedPreset p;
    if (!decode_preset(decode(ini.get("play", "preset")), p)) return;
    for (const char* id : OWN) p.setup.profile.unset(id);
    ini.set("play", "preset", encode(encode_preset(p)).c());
    ini.set("integrity", "sha256", fingerprint(ini).c());
}
void profileWrite(Ini& ini, const Str& name, const Str& mod, bool share) {
    ini.items.clear();
    SavedPreset p;
    p.name = name;
    p.setup = resolve_setup(Setup(), current_setup(), false);
    ini.set_int("play", "format", 1);
    ini.set("play", "mod", mod.c());
    ini.set("play", "preset", encode(encode_preset(p)).c());
    OqSettings settings = app.oq;
    settings.dir.clear();
    oq_write(ini, settings);
    for (int i = 0; i < app.packs.packs.n; i++) {
        const auto& pack = app.packs.packs[i];
        ini.set("retail", Str::fmt("pack%d", i + 1).c(), (Str(pack.enabled ? "1" : "0") + pack.id).c());
    }
    ini.set("integrity", "sha256", fingerprint(ini).c());
    if (share) profileStrip(ini);
}
bool profileRead(const Ini& ini, SavedPreset& p, Str& mod, OqSettings& engine, Vec<Str>& order, Str& err) {
    err = "This play profile is damaged or uses a different format.";
    // a real one has a few hundred keys, 2000 at most; fingerprint() takes minutes for 100,000 sections
    if (ini.items.n > 4096 || ini.get_int("play", "format") != 1 || fingerprint(ini) != ini.get("integrity", "sha256") ||
        !decode_preset(decode(ini.get("play", "preset")), p) || !slot(p.name))
        return false;
    mod = ini.get("play", "mod");
    oq_read(ini, engine);
    engine.dir = app.oq.dir;
    if (!mod.empty() && (!modId(mod) || engine.active)) return false;
    order.clear();
    StrMap seen;
    for (const auto& kv : ini.items)
        if (kv.sec.ieq("retail")) {
            Str id = kv.val.sub(1);
            if (!component(id) || order.n >= PACK_MAX_ORDER || (kv.val[0] != '1' && kv.val[0] != '0') ||
                seen.get(id.lower().c()) >= 0)
                return false;
            seen.put(id.lower().c(), 1, false);
            order.push(kv.val);
        }
    for (const auto& id : engine.packs.ids)
        if (!component(id)) return false;
    err.clear();
    return true;
}
static bool readFile(const Str& path, SavedPreset& preset, Str& mod, OqSettings& engine, Vec<Str>& order, Str& err) {
    Ini ini;
    u32 bytes = 0;
    err = "Choose a valid .q4r play profile under 1 MB.";
    return plain(path) && fs_file_info(path.c(), 0, &bytes) && bytes <= 1024 * 1024 && ini.load(path.c()) &&
           profileRead(ini, preset, mod, engine, order, err);
}
static bool loadFile(const Str& path, SavedPreset& preset, Str& mod, OqSettings& engine, Vec<Str>& order) {
    Str err;
    if (readFile(path, preset, mod, engine, order, err)) return true;
    notify(err, true);
    return false;
}
static Str profilePath(const Str& name) {
    return join(location("PlayProfiles"), name + ".q4r");
}
Str profileNote(const Str& name) {
    static const char DOT[] = "  \xC2\xB7  ";
    SavedPreset p;
    Str mod, err;
    OqSettings engine;
    Vec<Str> order;
    if (!readFile(profilePath(name), p, mod, engine, order, err)) return "Damaged, or from another version";
    Str note;
    int packs = 0;
    if (engine.active) {
        note = Str("openQ4") + DOT + oq_look_name(engine);
        if (engine.values[OQ_API]) note += Str(DOT) + OQ_OPTIONS[OQ_API].choices[engine.values[OQ_API]];
        packs = engine.packs.active() ? engine.packs.ids.n : 0;
    } else {
        const Profile& set = p.setup.profile;
        note = mod.empty() ? Str("Quake 4") : mod;
        if (set.get("r_mode")) {                // one made to share leaves the resolution out
            DisplaySel d;
            q4_display_get(set, p.setup.borderless, d);
            note += DOT + Str::fmt("%d \xC3\x97 %d", d.w, d.h);
        }
        int aa = set.ivalue("r_multiSamples");
        note += Str(DOT) + (aa > 1 ? Str::fmt("%dx AA", aa) : Str("No AA"));
        for (const Str& o : order) packs += o[0] == '1';
    }
    return packs ? note + DOT + Str::fmt("%d pack%s", packs, packs == 1 ? "" : "s") : note;
}
void profileSave(bool share) {
    if (!ready()) return;
    if (!h.mod.empty() && !modId(h.mod)) {
        notify("Choose a mod with a simple folder name for a portable profile.", true);
        return;
    }
    Str name = h.name.trim();
    if (!slot(name) || name.len() > 42) {
        notify("Enter a profile name using letters, numbers, spaces, - or _.", true);
        return;
    }
    Str file = share ? join(location("Exports"), name + ".q4r") : profilePath(name);
    if (fs_exists(file.c()) && !h.confirm) {
        h.confirm = true;
        h.task = file;
        notify("That name exists. Select the same action again to replace it.", true);
        return;
    }
    if (h.confirm && h.task != file) {
        h.confirm = false;
        notify("Name changed. Select Save or Export again.");
        return;
    }
    h.confirm = false;
    Ini ini;
    profileWrite(ini, name, app.oq.active ? Str() : h.mod, share);
    if (!fs_mkdirs(path_dir(file.c()).c()) || !ini.save(file.c())) {
        notify("Could not write the profile.", true);
        return;
    }
    refresh();
    for (int i = 0; i < h.profiles.n; i++)
        if (h.profiles[i].ieq(name.c())) h.selected = i;
    if (share) sys_explore_select(file.c());
    notify(share ? "Export complete. Share this file with someone who owns the same packs." : "Play profile saved.");
}
void profileImport() {
    Vec<Str> files;
    if (!ready() || !sys_open_files(app.hwnd, "Import a play profile", "Reborn play profile", "*.q4r", files) ||
        !files.n)
        return;
    SavedPreset p;
    Str mod;
    OqSettings engine;
    Vec<Str> order;
    if (!loadFile(files[0], p, mod, engine, order)) return;
    Str name = p.name;
    for (int i = 2; i < 999 && fs_exists(profilePath(name).c()); i++)
        name = p.name.sub(0, 38) + Str::fmt(" %d", i);
    Ini copy;
    if (!copy.load(files[0].c())) return;
    profileStrip(copy);                         // files from before 1.6 still have the sender's name and resolution
    if (!fs_mkdirs(location("PlayProfiles").c()) || !copy.save(profilePath(name).c())) {
        notify("Could not import that play profile.", true);
        return;
    }
    refresh();
    h.name = name;
    for (int i = 0; i < h.profiles.n; i++)
        if (h.profiles[i] == name) h.selected = i;
    notify("Imported. Load checks installed mods and packs before changing anything.");
}
static Vec<Str> snapshot() {
    Vec<Str> order;
    for (const auto& p : app.packs.packs)
        order.push(Str(p.enabled ? "1" : "0") + p.id);
    return order;
}
// Apply the requested order first. Packs installed after the profile was saved stay available, switched off.
static bool arrange(const Vec<Str>& order, Str& err) {
    for (int i = 0; i < order.n; i++) {
        int j = pack_find_id(app.packs, order[i].sub(1).c());
        if (j < 0 || (j != i && !pack_move(app.packs, j, i - j, err))) return false;
    }
    for (int i = 0; i < app.packs.packs.n; i++) {
        bool on = i < order.n && order[i][0] == '1';
        if (app.packs.packs[i].enabled != on && !pack_set_enabled(app.packs, i, on, err)) return false;
    }
    return true;
}
// Undo after a profile was loaded brings back the engine, mod and packs as well as the settings.
struct Around { OqSettings engine; Str mod; Vec<Str> packs; };
static Vec<Around> around;      // before and after each one loaded
static bool switchAround(int delta, int pair) {
    if (!ready()) return false;
    const Around& to = around[pair * 2 + (delta > 0)];
    app_packs_refresh();
    Vec<Str> order;             // packs removed since are left out
    for (const Str& p : to.packs)
        if (pack_find_id(app.packs, p.sub(1).c()) >= 0) order.push(p);
    Str err;
    if (!arrange(order, err) || !app_apply_engine(to.engine)) {
        notify(err.empty() ? Str("Could not switch back. Check the launcher's data folder.") : err, true);
        return false;
    }
    setMod(to.mod);
    refresh();
    return true;
}
static void rollback(const Vec<Str>& old, const Str& error) {
    Str why;
    bool ok = arrange(old, why);
    notify(ok ? (error.empty() ? Str("Could not apply the pack selection.") : error)
              : Str("Rollback incomplete. Check the pack library in Mods."),
           true);
}
void profileLoad() {
    if (!ready() || h.selected >= h.profiles.n) return;
    SavedPreset p;
    Str mod;
    OqSettings engine;
    Vec<Str> order;
    if (!loadFile(profilePath(h.profiles[h.selected]), p, mod, engine, order)) return;
    ModFolder folder;
    if (!mod.empty() && (!mod_folder_read(app.inst, mod.c(), folder) || !folder.problem.empty())) {
        notify("Check the required mod folder   /   " + mod, true);
        return;
    }
    if (engine.active && !oq_inspect(engine.dir.c()).ok()) {
        notify("Connect openQ4 in Engines first.", true);
        return;
    }
    app_packs_refresh();
    for (int i = order.n - 1; i >= 0; i--) {
        Str id = order[i].sub(1);
        int index = pack_find_id(app.packs, id.c());
        if (index < 0 && order[i][0] == '0') {
            order.remove(i);
            continue;
        }
        if (index < 0 || (order[i][0] == '1' && !app.packs.packs[index].problem.empty())) {
            notify("Required pack unavailable   /   " + id, true);
            return;
        }
    }
    Str err;
    if (engine.packs.active()) err = oq_check_selection(engine.packs, app.packs);
    if (!err.empty()) {
        notify(err, true);
        return;
    }
    auto old = snapshot();
    Setup previous = current_setup();
    OqSettings before = app.oq;
    Str oldMod = hub_mod();
    if (!arrange(order, err) || !app_apply_engine(engine)) {
        rollback(old, err);
        return;
    }
    setMod(mod);
    Setup next = resolve_setup(previous, p.setup, false);
    for (const char* id : OWN)
        if (!p.setup.profile.get(id))
            if (const char* mine = previous.profile.get(id)) next.profile.set(id, mine);
    if (!p.setup.profile.get("r_fullscreen")) next.borderless = previous.borderless;
    int mark = history_mark();
    use_setup(next, "Play profile");
    if (!app_save_now()) {
        app_apply_engine(before);
        setMod(oldMod);
        use_setup(previous, "Restore previous profile");
        app_save_now();
        rollback(old, "Settings could not be saved. Check your game folder.");
        return;
    }
    around.push({ before, oldMod, old });
    around.push({ engine, mod, snapshot() });
    history_also(mark, "Play profile", switchAround, around.n / 2 - 1);
    Str loaded = h.profiles[h.selected];
    refresh();
    for (int i = 0; i < h.profiles.n; i++)
        if (h.profiles[i] == loaded) h.selected = i;
    app_toast("Profile loaded. Play and Continue now use this setup.", th::good, true);
}
void groupSwitch(const Group& group, bool enable) {
    if (!ready()) return;
    Str err;
    if (enable && group.preset >= 0 && !complete(group)) {
        notify("This collection is missing parts. Rebuild or add the missing packs.", true);
        return;
    }
    if (app.oq.active) {
        OqSettings s = app.oq;
        if (enable && !s.packs.enabled) s.packs.ids.clear();   // a suspended selection shows as off
        for (const Str& id : group.ids) {
            int i = s.packs.index(id.c());
            if (i >= 0 && !enable) s.packs.ids.remove(i);
            if (i < 0 && enable) s.packs.ids.push(id);
        }
        s.packs.enabled = s.packs.ids.n > 0;
        if (s.packs.enabled) err = oq_check_selection(s.packs, app.packs);
        if (!err.empty()) {
            notify(err, true);
            return;
        }
        if (!app_apply_engine(s)) return;
    } else {
        auto old = snapshot();
        for (const Str& id : group.ids) {
            int j = pack_find_id(app.packs, id.c());
            if (j < 0 || (app.packs.packs[j].enabled != enable && !pack_set_enabled(app.packs, j, enable, err))) {
                rollback(old, err);
                return;
            }
        }
    }
    notify(enable ? "Pack selection enabled." : "Pack selection disabled.");
}
bool original() {
    auto old = snapshot();
    Str err;
    for (int i = 0; i < app.packs.packs.n; i++)
        if (app.packs.packs[i].enabled && !pack_set_enabled(app.packs, i, false, err)) {
            rollback(old, err);
            return false;
        }
    OqSettings s = app.oq;
    s.active = false;
    if (!app_apply_engine(s)) {
        rollback(old, "Could not save engine settings.");
        return false;
    }
    setMod("");
    notify("Retail campaign ready. All installed packs are still in your library.");
    return true;
}
} // namespace hub
