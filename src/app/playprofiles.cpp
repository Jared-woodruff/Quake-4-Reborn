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
void profileWrite(Ini& ini, const Str& name, const Str& mod) {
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
}
bool profileRead(const Ini& ini, SavedPreset& p, Str& mod, OqSettings& engine, Vec<Str>& order, Str& err) {
    err = "This play profile is damaged or uses a different format.";
    if (ini.get_int("play", "format") != 1 || fingerprint(ini) != ini.get("integrity", "sha256") ||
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
static bool loadFile(const Str& path, SavedPreset& preset, Str& mod, OqSettings& engine, Vec<Str>& order) {
    Ini ini;
    u32 bytes = 0;
    Str err = "Choose a valid .q4r play profile under 1 MB.";
    if (!plain(path) || !fs_file_info(path.c(), 0, &bytes) || bytes > 1024 * 1024 || !ini.load(path.c()) ||
        !profileRead(ini, preset, mod, engine, order, err)) {
        notify(err, true);
        return false;
    }
    return true;
}
static Str profilePath(const Str& name) {
    return join(location("PlayProfiles"), name + ".q4r");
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
    profileWrite(ini, name, app.oq.active ? Str() : h.mod);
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
    if (!fs_mkdirs(location("PlayProfiles").c()) || !fs_copy(files[0].c(), profilePath(name).c(), false)) {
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
    use_setup(resolve_setup(previous, p.setup, false), "Play profile");
    if (!app_save_now()) {
        app_apply_engine(before);
        setMod(oldMod);
        use_setup(previous, "Restore previous profile");
        app_save_now();
        rollback(old, "Settings could not be saved. Check your game folder.");
        return;
    }
    refresh();
    notify("Profile loaded. Play and Continue now use this setup.");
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
