#include "game/library.h"
#include "core/fs.h"
#include "core/pk4.h"
#include "core/sha256.h"
#include "core/sys.h"
namespace library {
Str join(const Str& a, const Str& b) {
    return path_join(a.c(), b.c());
}
static bool fail(Str& why, const char* msg) {
    why = msg;
    return false;
}
bool plain(const Str& path) {
    DWORD a = GetFileAttributesW(WBuf(path));
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
}
bool component(const Str& s) {
    if (s.empty() || s.len() > 160 || s[0] == '.' || s[s.len() - 1] == '.' || s.trim() != s) return false;
    for (int i = 0; i < s.len(); i++) {
        unsigned char c = s[i];
        if (c < 32 || c == 127 || Str(":<>|?*\"/\\").find_char(c) >= 0) return false;
    }
    int dot = s.find_char('.');
    Str key = (dot < 0 ? s : s.sub(0, dot)).trim().lower();
    return !(
        key == "con" || key == "prn" || key == "aux" || key == "nul" || key == "conin$" || key == "conout$" ||
        ((key.starts_with("com") || key.starts_with("lpt")) && key.len() == 4 && key[3] >= '0' && key[3] <= '9'));
}
bool slot(const Str& s) {
    if (!component(s) || s.len() > 96 || s[0] == '-' || s[0] == ' ') return false;
    for (int i = 0; i < s.len(); i++) {
        char c = to_lower(s[i]);
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '_' || c == '-' || c == ' ' || c == '(' ||
              c == ')'))
            return false;
    }
    return true;
}
bool validPath(const Str& name) {
    if (name.empty() || name.len() > 220 || name.len() != str_len(name.c())) return false;
    for (int i = 0; i < name.len();) {
        int j = name.find_char('/', i);
        if (j < 0) j = name.len();
        if (!component(name.sub(i, j - i))) return false;
        i = j + 1;
    }
    return true;
}
static Str canonical(Str path) {
    for (int i = 0; i < path.len(); i++)
        if (path[i] == '\\') path.p[i] = '/';
    return path;
}
bool modId(const Str& id) {
    // Release numbers are common in fs_game folders. Keep slot and console validation strict.
    if (!component(id) || id.len() > 48 || id.find("..") >= 0) return false;
    Str simple = id;
    for (int i = 0; i < simple.len(); ++i)
        if (simple[i] == '.') simple.p[i] = '_';
    if (!slot(simple)) return false;
    static const char* names[] = {"q4base", "q4mp", "baseoq4",      "base",           "quake4",
                                  "docs",   "pb",   "crashreports", "reborn-archive", "reborn-stage"};
    for (const char* key : names)
        if (id.ieq(key)) return false;
    return true;
}
static bool safeRoot(const Str& root, const Str& child) {
    return plain(root) && path_is_under(child.c(), root.c()) && path_ieq(path_dir(child.c()).c(), root.c());
}
static Str marker(const Str& dir) {
    return join(dir, "reborn-managed.ini");
}
static bool managed(const Str& dir, const Str& id) {
    Ini m;
    return plain(dir) && plain(marker(dir)) && m.load(marker(dir).c()) && id.ieq(m.get("install", "folder"));
}
static bool modFile(const Str& file) {
    Str lower = file.lower();
    return lower == "description.txt" || lower == "version.txt" || lower == "cover.png" || lower == "cover.tga" ||
           lower == "readme.txt" || lower == "readme.md" || lower == "license.txt" || lower.ends_with(".pk4");
}
// A Mac adds these to its ZIPs: "__MACOSX/Mod/._pak001.pk4" and ".DS_Store".
static bool macJunk(const Str& name) {
    Str leaf = path_file(name.c());
    return name.istarts_with("__MACOSX/") || leaf.starts_with("._") || leaf == ".DS_Store";
}
static bool readEntry(Pk4& zip, int i, Vec<u8>& b) {
    return zip.read(i, b) && crc32_update(0, b.d, b.n) == zip.entries[i].crc;
}
Bundle inspect(const Q4Install& game, const Str& path) {
    Bundle m;
    m.source = path;
    Pk4 z;
    if (!z.open(path.c())) {
        m.reason = "Unreadable ZIP. Choose a standard ZIP containing a mod folder.";
        return m;
    }
    bool first = true;
    for (const auto& e : z.entries) {
        Str n = canonical(e.name);
        if (!n.lower().ends_with(".pk4") || macJunk(n)) continue;
        m.full = true;
        Str pre = n.sub(0, n.rfind_char('/') + 1);
        if (!first && pre != m.prefix) {
            m.reason = "Choose a ZIP with just one mod folder.";
            return m;
        }
        first = false;
        m.prefix = pre;
        m.packs++;
    }
    if (!m.full) return m;
    Str leaf = path_file(path.c());
    m.folder = m.prefix.empty() ? leaf.sub(0, leaf.len() - 4) : path_file(m.prefix.sub(0, m.prefix.len() - 1).c());
    m.title = m.folder;
    if (!game.ok || !modId(m.folder) || !safeRoot(game.dir, join(game.dir, m.folder))) {
        m.reason = "Choose a game and a distinct mod folder with a simple name.";
        return m;
    }
    StrMap paths;
    for (int i = 0; i < z.entries.n; i++) {
        const auto& e = z.entries[i];
        Str n = canonical(e.name);
        if (macJunk(n)) continue;
        if (!validPath(n) || (e.flags & 1) || (e.method != 0 && e.method != 8) || e.usize > (1024u << 20)) {
            m.reason = "Unsupported ZIP entry. Use standard, unencrypted files up to 1 GB each.";
            return m;
        }
        if (n.ends_with("/")) continue;
        if (!n.starts_with(m.prefix.c())) {
            Str l = n.lower();
            if (l == "readme.txt" || l == "readme.md" || l == "license.txt") continue;
            m.reason = "Files outside the mod folder. Check the ZIP layout.";
            return m;
        }
        Str file = n.sub(m.prefix.len()), key = file.lower();
        if (!component(file) || !modFile(file) || paths.get(key.c()) >= 0) {
            m.reason = "Use a single folder of PK4s, description, cover, version and readme files. Install code mods "
                       "manually.";
            return m;
        }
        paths.put(key.c(), i, false);
        m.size += e.usize;
        if (m.size > (3u << 30) || m.packs > 256) {
            m.reason = "Mod exceeds 3 GB or 256 packs.";
            return m;
        }
        if ((key == "version.txt" || key == "description.txt") && e.usize < 8192) {
            Vec<u8> b;
            if (readEntry(z, i, b) && b.n) {
                Str v((const char*)b.d, b.n);
                int at = v.find_char('\n');
                v = (at >= 0 ? v.sub(0, at) : v).trim().sub(0, 64);
                if (key == "version.txt")
                    m.version = v;
                else if (!v.empty())
                    m.title = v;
            }
        }
    }
    Str dir = join(game.dir, m.folder);
    m.update = managed(dir, m.folder);
    if (!m.update && GetFileAttributesW(WBuf(dir)) != INVALID_FILE_ATTRIBUTES)
        m.reason = "A folder with that name already exists outside Reborn. It will be left alone.";
    return m;
}
// Staging and archives are siblings of the mod so publication is a same-volume rename.
static Str temporary(const Str& root, const Str& prefix) {
    return join(root, prefix + Str::fmt("-%u-%u", GetCurrentProcessId(), GetTickCount()));
}
static bool archiveRoot(const Q4Install& game, Str& dest, const Str& key) {
    Str parent = join(game.dir, "Reborn-archive");
    if (!safeRoot(game.dir, parent) || !fs_mkdirs(parent.c()) || !plain(parent)) return false;
    dest = temporary(parent, key + "-" + sys_timestamp_file());
    return true;
}
bool retire(const Q4Install& game, const Str& id, Str& where) {
    Str src = join(game.dir, id);
    return game.ok && modId(id) && safeRoot(game.dir, src) && managed(src, id) && archiveRoot(game, where, id) &&
           fs_move(src.c(), where.c());
}
void archives(const Q4Install& game, Vec<Archived>& out) {
    out.clear();
    Str parent = join(game.dir, "Reborn-archive");
    Vec<Str> dirs;
    if (!game.ok || !safeRoot(game.dir, parent) || !plain(parent) || !fs_list(parent.c(), dirs, true)) return;
    for (const auto& name : dirs) {
        if (!component(name)) continue;
        Str path = join(parent, name);
        Ini meta;
        if (!plain(path) || !plain(marker(path)) || !meta.load(marker(path).c())) continue;
        Str id = meta.get("install", "folder");
        if (!modId(id) || !name.istarts_with((id + "-").c())) continue;
        Archived a;
        a.folder = id;
        a.path = path;
        fs_file_info(marker(path).c(), &a.time, 0);
        out.push(a);
    }
    // by when each was archived, the stamp after "<folder>-"; the marker's date is the install's
    auto stamp = [](const Archived& a) { return path_file(a.path.c()).sub(a.folder.len() + 1); };
    vec_sort(out, [&](const Archived& a, const Archived& b) { return str_cmp(stamp(a).c(), stamp(b).c()) > 0; });
}
bool restore(const Q4Install& game, const Archived& row, Str& err) {
    Str parent = join(game.dir, "Reborn-archive"), dir = join(game.dir, row.folder);
    if (!game.ok || !modId(row.folder) || !safeRoot(game.dir, parent) || !safeRoot(parent, row.path) ||
        !safeRoot(game.dir, dir) || !managed(row.path, row.folder))
        return fail(err, "Archive is no longer available.");
    if (GetFileAttributesW(WBuf(dir)) != INVALID_FILE_ATTRIBUTES)
        return fail(err, "Archive the installed version first. Restore never replaces a folder.");
    if (!fs_move(row.path.c(), dir.c()))
        return fail(err, "Could not move the archived folder back. Check permissions.");
    return true;
}
// Used only for a private, newly created stage. Never traverse reparse points.
static void discardStage(const Str& dir, int depth) {
    if (depth > 64 || !plain(dir)) return;
    Vec<Str> entries;
    if (fs_list(dir.c(), entries, false))
        for (auto& name : entries) {
            if (!component(name)) continue;
            Str file = join(dir, name);
            if (plain(file) && path_is_under(file.c(), dir.c())) fs_delete(file.c());
        }
    entries.clear();
    if (fs_list(dir.c(), entries, true))
        for (auto& name : entries) {
            if (!component(name)) continue;
            Str child = join(dir, name);
            if (path_is_under(child.c(), dir.c())) discardStage(child, depth + 1);
        }
    RemoveDirectoryW(WBuf(dir));
}
// Stages a crash or a power cut left behind: "<prefix>-<pid>-<tick>" and nothing else.
// One launcher and one hub job run at a time, so none of them is in use.
static void sweepStages(const Str& root, const Str& prefix) {
    Vec<Str> names;
    if (!plain(root) || !fs_list(root.c(), names, true)) return;
    for (const auto& n : names) {
        if (!n.starts_with((prefix + "-").c())) continue;
        int dashes = 0, digits = 0, other = 0;
        for (int i = prefix.len() + 1; i < n.len(); i++) (is_digit(n[i]) ? digits : n[i] == '-' ? dashes : other)++;
        if (digits && dashes == 1 && !other) discardStage(join(root, n), 0);
    }
}
struct Stage {
    Str dir;
    ~Stage() {
        if (!dir.empty()) discardStage(dir, 0);
    }
};
static bool carryUserFiles(const Str& old, const Str& stage) {
    // Only copy config and save data. The complete previous folder stays in the archive.
    for (int i = 0; i < 3; i++) {
        const char* sub = i == 0 ? "" : i == 1 ? "savegames" : "screenshots";
        Str src = i ? join(old, sub) : old, dst = i ? join(stage, sub) : stage;
        if (!fs_dir_exists(src.c())) continue;
        Vec<Str> names;
        if (!plain(src) || !fs_list(src.c(), names, false) || !fs_mkdirs(dst.c())) return false;
        for (const auto& n : names) {
            if (!i && path_ext(n.c()) != ".cfg" && !n.ieq("config.spec")) continue;
            if (!component(n) || !plain(join(src, n)) || !fs_copy(join(src, n).c(), join(dst, n).c(), false))
                return false;
        }
    }
    return true;
}
bool install(const Q4Install& game, const Bundle& plan, Str& err) {
    Bundle m = inspect(game, plan.source);
    if (!m.full || !m.reason.empty() || m.update != plan.update || m.folder != plan.folder || m.size != plan.size ||
        m.version != plan.version)
        return fail(err, "This archive or destination changed. Review the ZIP again.");
    Str target = join(game.dir, m.folder), archive;
    if (!archiveRoot(game, archive, m.folder))
        return fail(err, "Cannot write to that game folder. Check its permissions.");
    sweepStages(path_dir(archive.c()), "Reborn-stage");
    Str staging = temporary(path_dir(archive.c()), "Reborn-stage");
    Pk4 z;
    if (!z.open(m.source.c()) || !CreateDirectoryW(WBuf(staging), 0))
        return fail(err, "Could not stage the mod in Reborn-archive.");
    Stage cleanup{staging};
    int count = 0;
    StrMap seen;
    for (int i = 0; i < z.entries.n; i++) {
        Str n = canonical(z.entries[i].name);
        if (n.ends_with("/") || macJunk(n) || !n.starts_with(m.prefix.c())) continue;
        Str leaf = n.sub(m.prefix.len());
        if (!component(leaf) || !modFile(leaf) || seen.get(leaf.lower().c()) >= 0)
            return fail(err, "Unexpected file in mod ZIP.");
        seen.put(leaf.lower().c(), i, false);
        Str file = join(staging, leaf);
        if (!z.extract(i, file.c())) return fail(err, "ZIP integrity or write error. Original mod kept.");
        if (path_ext(leaf.c()) == ".pk4") {
            PackInfo info;
            if (!pack_inspect(file.c(), info) || !info.problem.empty() || info.irregularPath)
                return fail(
                    err,
                    "The mod contains a broken or unsupported PK4. Use the author's installer for native code mods.");
            count++;
        }
    }
    Ini meta;
    meta.set("install", "folder", m.folder.c());
    if (count != m.packs || !meta.save(marker(staging).c())) return fail(err, "The mod could not be verified.");
    z.close();   // it may lie in the folder that is about to be renamed
    if (q4_game_running() || q4_game_running(0, OQ_CLIENT))
        return fail(err, "Close the game before installing a mod.");
    if (m.update &&
        (!managed(target, m.folder) || !carryUserFiles(target, staging) || !fs_move(target.c(), archive.c())))
        return fail(err, "Could not preserve the installed mod. Close the game and retry.");
    if (!fs_move(staging.c(), target.c())) {
        if (m.update && !fs_move(archive.c(), target.c())) {
            err = "Previous mod kept at " + archive;
            return false;
        }
        return fail(err, "Could not publish the staged files. Original mod kept.");
    }
    cleanup.dir.clear();
    return true;
}

// Engine archives come only from the official release feed and must pass SHA-256 first.
bool clientZip(const Str& zip, const Str& target, Str& err, volatile LONG* stop) {
    Pk4 z;
    if (!z.open(zip.c())) return fail(err, "Cannot open the downloaded engine ZIP.");
    Str prefix;
    int clients = 0;
    for (const auto& e : z.entries) {
        Str name = canonical(e.name);
        if (path_file(name.c()).ieq(OQ_CLIENT)) {
            prefix = name.sub(0, name.rfind_char('/') + 1);
            clients++;
        }
    }
    if (clients != 1 || !validPath(prefix + OQ_CLIENT)) return fail(err, "Missing or ambiguous Windows client.");
    Str parent = path_dir(target.c()), stage = temporary(parent, "engine");
    sweepStages(parent, "engine");
    if (!fs_mkdirs(parent.c()) || !plain(parent) || !CreateDirectoryW(WBuf(stage), 0))
        return fail(err, "Cannot create staging folder.");
    Stage cleanup{stage};
    u64 total = 0;
    for (int i = 0; i < z.entries.n; i++) {
        if (*stop) return fail(err, "Cancelled. No engine was switched.");
        Str n = canonical(z.entries[i].name);
        if (n.ends_with("/")) continue;
        if (!n.starts_with(prefix.c())) return fail(err, "Unexpected package structure.");
        Str rel = n.sub(prefix.len());
        if (rel.istarts_with("docs/")) continue; // Offline website contains very deep paths.
        Str file = join(stage, rel);
        total += z.entries[i].usize;
        if (!validPath(rel) || !path_is_under(file.c(), stage.c()) || total > 4000000000u || fs_exists(file.c()))
            return fail(err, "Unexpected engine package entry.");
        if (!fs_mkdirs(path_dir(file.c()).c()) || !z.extract(i, file.c()))
            return fail(err, "Engine extraction failed. Check available storage and the archive.");
    }
    OqInstall check = oq_inspect(stage.c());
    if (!check.ok()) {
        err = check.problem;
        return false;
    }
    if (*stop || !fs_move(stage.c(), target.c()))
        return fail(err, "Installation cancelled or destination already exists.");
    cleanup.dir.clear();
    return true;
}

Conflict conflicts(const Q4Install& game, const Str& mod, const PackLibrary& lib) {
    Conflict result;
    StrMap seen;
    Vec<Str> owners;
    Vec<u8> counted;   // one per key of seen
    int n = 0;
    auto add = [&](const Str& file, const Str& owner) {
        Pk4 z;
        if (result.partial || !z.open(file.c())) {
            result.partial = true;
            return;
        }
        int pos = owners.n;
        owners.push(owner);
        for (const auto& e : z.entries) {
            Str k = canonical(e.name).lower();
            if (k == "q4reborn/pack.ini" || k.ends_with("/")) continue;
            if (++n > 140000 || k.len() > 512) {
                result.partial = true;
                break;
            }
            int slot = seen.find(k.c());
            if (slot < 0) {
                seen.put(k.c(), pos, false);
                counted.push(0);
            } else if (!counted[slot] && owners[seen.vals[slot]] != owner) {
                if (!result.count) {
                    result.path = k;
                    result.winner = owners[seen.vals[slot]];
                }
                counted[slot] = 1;
                result.count++;
            }
        }
    };
    if (!mod.empty() && modId(mod)) {
        Str dir = join(game.dir, mod);
        Vec<Str> names;
        if (!plain(dir) || !fs_list(dir.c(), names, false)) result.partial = true;
        for (const auto& name : names)
            if (path_ext(name.c()) == ".pk4") add(join(dir, name), mod);
    }
    for (const auto& p : lib.packs)
        if (p.enabled && !p.addon) add(p.path, p.file);   // add-ons load only with their own maps
    return result;
}
bool picture(const Str& path, Image& im) {
    im = Image();
    u64 size = 0;
    Vec<u8> bytes;
    if (path.empty() || !plain(path) || !fs_file_size(path.c(), &size) || size > 96u << 20 ||
        !fs_read(path.c(), bytes) || bytes.n < 24)
        return false;
    bool png = path_ext(path.c()) == ".png";
    const u8* b = bytes.d;
    if (png) {
        if (b[16] || b[17] || b[20] || b[21] || b[18] > 32 || b[22] > 32) return false;
    } else if (b[13] > 32 || b[15] > 32)
        return false;
    return png ? png_decode(bytes.d, bytes.n, im) : tga_decode(bytes.d, bytes.n, im);
}
Str scope(const Q4Install& game, bool oq, const Str& mod) {
    Str path = game.dir.lower();
    Str suffix = oq ? Str("openQ4") : mod.empty() ? Str("q4base") : "mod-" + mod;
    return Str::fmt("%08x-", crc32_update(0, (const u8*)path.c(), path.len())) + suffix;
}
void scan(const Q4Install& game, const Str& data, bool oq, const Str& mod, bool shots, Vec<Entry>& out) {
    out.clear();
    if (!game.ok || (!mod.empty() && !modId(mod))) return;
    const char* sub = shots ? "screenshots" : "savegames";
    Vec<Str> roots;
    if (oq)
        roots.push(join(join(oq_home(data.c()), "baseoq4"), sub));
    else {
        Str actual = q4_real_file(game, sub, mod.c());
        if (game.protectedDir && !game.runAsAdmin && actual.len() > 3) {
            Str local = fs_known_folder(0x1c);
            if (!local.empty()) roots.push(join(join(local, "VirtualStore"), actual.sub(3)));
        }
        roots.push(actual);
    }
    StrMap seen;
    for (const Str& root : roots) {
        Vec<Str> names;
        if (!plain(root) || !fs_list(root.c(), names, false)) continue;
        for (const Str& name : names) {
            Str ext = path_ext(name.c()), id = name.sub(0, name.len() - ext.len());
            if ((shots ? (ext != ".tga" && ext != ".png") : ext != ".save") ||
                (shots ? !component(name) : !slot(id)) || seen.get(name.lower().c()) >= 0)
                continue;
            Entry e;
            e.folder = root;
            e.path = join(root, name);
            e.id = id;
            e.name = id;
            u32 size = 0;
            if (!plain(e.path) || !fs_file_info(e.path.c(), &e.time, &size) || !size) continue;
            seen.put(name.lower().c(), 1, false);
            if (shots)
                e.image = e.path;
            else {
                e.image = join(root, id + ".tga");
                if (!fs_exists(e.image.c())) e.image = join(root, id + ".png");
                Str txt = join(root, id + ".txt"), s;
                if (plain(txt) && fs_file_info(txt.c(), 0, &size) && size < 4096 && fs_read_text(txt.c(), s)) {
                    int end = s.find_char('\n');
                    Str title = (end < 0 ? s : s.sub(0, end)).trim();
                    if (title.len() > 2 && title[0] == '"' && title[title.len() - 1] == '"')
                        title = title.sub(1, title.len() - 2);
                    if (!title.empty() && title.len() <= 96) e.name = title;
                }
            }
            out.push(mv(e));
        }
    }
    vec_sort(out, [](const Entry& a, const Entry& b) { return a.time > b.time; });
}
// Backups retain their exact bytes. New playable copies also need the in-game
// label changed, since both engines read the first line of the TXT sidecar.
static bool namedInfo(const Str& src, const Str& dst, const Str& name) {
    Str text;
    u32 size = 0;
    if (!fs_file_info(src.c(), 0, &size) || size > 16384 || !fs_read_text(src.c(), text)) return false;
    int end = text.find_char('\n');
    Str rest = end < 0 ? Str() : text.sub(end + 1);
    if (rest.starts_with("\"^:")) {
        int split = rest.find_char('\t');
        if (split > 0 && split < rest.find_char('"', 1)) rest = "\"^:" + name + rest.sub(split);
    }
    Str body = "\"" + name + "\"\r\n" + rest;
    HANDLE f = CreateFileW(WBuf(dst), GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    bool ok = WriteFile(f, body.c(), body.len(), &n, 0) && n == (DWORD)body.len() && FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok) DeleteFileW(WBuf(dst));
    return ok;
}
bool copySave(const Entry& src, const Str& folder, const Str& id, Str& err, bool named) {
    if (!slot(id) || !slot(src.id) || !plain(src.folder) || !plain(src.path) || !fs_mkdirs(folder.c()) ||
        !plain(folder))
        return fail(err, "Use a new save name with letters, numbers, spaces or underscores.");
    static const char* files[] = {".tga", ".png", ".txt", ".save"};
    Vec<Str> made;
    for (const char* ext : files)
        if (GetFileAttributesW(WBuf(join(folder, id + ext))) != INVALID_FILE_ATTRIBUTES)
            return fail(err, "That name is in use. Choose another to keep all existing save files.");
    for (const char* ext : files) {
        Str from = join(src.folder, src.id + ext), to = join(folder, id + ext);
        if (!fs_exists(from.c()) && !str_eq(ext, ".save")) continue;
        if (!plain(from) ||
            !(named && str_eq(ext, ".txt") ? namedInfo(from, to, id) : fs_copy(from.c(), to.c(), false))) {
            for (const Str& f : made)
                DeleteFileW(WBuf(f));
            return fail(err, "Could not copy save. Check permissions and choose an unused name.");
        }
        made.push(to);
    }
    return true;
}
static bool version(Str name, int* parts) {
    if (name.starts_with("v")) name = name.sub(1);
    for (int i = 0; i < 3; i++) {
        int j = name.find_char('.');
        Str token = j < 0 ? name : name.sub(0, j);
        if (token.empty() || token.len() > 5 || (i == 2) != (j < 0)) return false;
        for (int k = 0; k < token.len(); k++)
            if (token[k] < '0' || token[k] > '9') return false;
        parts[i] = token.to_int();
        name = name.sub(j + 1);
    }
    return true;
}
bool newer(const Str& tag, const Str& current) {
    int a[3], b[3];
    if (!version(tag, a) || !version(current, b)) return false;
    for (int i = 0; i < 3; i++)
        if (a[i] != b[i]) return a[i] > b[i];
    return false;
}
static Str field(const Str& s, const char* key) {
    int pos = s.find((Str("\"") + key + "\"").c());
    if (pos < 0) return Str();
    int colon = s.find_char(':', pos);
    if (colon < 0) return Str();
    pos = colon + 1;
    while (pos < s.len() && (unsigned char)s[pos] <= 32)
        pos++;
    if (pos >= s.len() || s[pos] != '"') return Str();
    int end = s.find_char('"', pos + 1);
    return end > pos ? s.sub(pos + 1, end - pos - 1) : Str();
}
void releases(const Str& json, Vec<Release>& items) {
    items.clear();
    int start = 0;
    while ((start = json.find("\"tag_name\"", start)) >= 0 && items.n < 10) {
        int next = json.find("\"tag_name\"", start + 10);
        Str row = json.sub(start, next < 0 ? json.len() - start : next - start);
        start += 10;
        Str tag = field(row, "tag_name");
        int parts[3], early = row.find("\"prerelease\"");
        if (!tag.starts_with("v") || !version(tag, parts)) continue;
        if (early >= 0 && row.sub(early + 12, 6).find("t") >= 0) continue;      // : true
        Str file = "openq4-" + tag.sub(1) + "-windows-x64.zip";
        Str url = "https://github.com/themuffinator/openQ4/releases/download/" + tag + "/" + file;
        int pos = row.find(("\"" + url + "\"").c());
        if (pos < 0) continue;
        int begin = pos;
        while (begin > 0 && row[begin] != '}')
            --begin;
        int end = row.find_char('}', pos);
        if (end < 0) continue;
        Str digest = field(row.sub(begin, end - begin), "digest").lower();
        if (!digest.starts_with("sha256:") || digest.len() != 71) continue;
        bool valid = true;
        for (int j = 7; j < 71; j++)
            if (Str("0123456789abcdef").find_char(digest[j]) < 0) valid = false;
        if (valid) items.push({tag, digest.sub(7), url});
    }
}
Sample timings(const Str& log) {
    Vec<int> ms;
    int i = log.find("Q4R_START"), end = log.find("Q4R_END");
    Sample s;
    if (i < 0 || end <= i) return s;
    double sum = 0;
    int skip = 8;
    while ((i = log.find(" all:", i)) >= 0 && i < end && ms.n < 2000) {
        i += 5;
        if (skip > 0) {
            skip--;
            continue;
        }
        int dt = log.sub(i, 9).trim().to_int();
        if (dt < 0 || dt > 60000) continue;
        ms.push(dt);
        sum += dt;
    }
    if (ms.n < 90 || sum <= 0) return s;
    vec_sort(ms, [](int a, int b) { return a < b; });
    s.frames = ms.n;
    s.fps = (int)(ms.n * 1000.0 / sum + .5);
    s.average10 = (int)(sum * 10.0 / ms.n + .5);
    s.slow10 = ms[(ms.n * 95 - 1) / 100] * 10;
    return s;
}
} // namespace library
