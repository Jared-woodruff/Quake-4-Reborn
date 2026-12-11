#include "game/oqpacks.h"
#include "game/openq4.h"
#include "core/fs.h"
#include "core/pk4.h"
#include "core/sys.h"

int OqPacks::index(const char* id) const {
    for (int i = 0; i < ids.n; ++i) if (ids[i].ieq(id)) return i;
    return -1;
}

void OqPacks::read(const Ini& ini) {
    ids.clear();
    enabled = ini.get_bool("openQ4","visualPacks",false);
    for (const auto& item : ini.items) {
        if (item.sec.ieq("openQ4Packs") && !item.val.empty() && ids.n < PACK_MAX_ORDER &&
            index(item.val.c()) < 0) ids.push(item.val);
    }
}

void OqPacks::write(Ini& ini) const {
    ini.set_bool("openQ4","visualPacks",enabled);
    ini.remove_section("openQ4Packs");
    for (int i = 0; i < ids.n; ++i) ini.set("openQ4Packs",Str::fmt("pack%d",i+1).c(),ids[i].c());
}

const char* oq_pack_problem(const PackInfo& p) {
    if (!p.readable || !p.problem.empty()) return "Check this pack in Mods.";
    if (p.irregularPath) return "Check the paths inside this pack.";
    if (p.addon || p.maps) return "Map and add-on packs stay in retail.";
    if (!p.files || p.files != p.ddsFiles + p.tgaFiles) return "Only DDS and TGA images can be linked.";
    return 0;
}

Str oq_check_selection(const OqPacks& selection, const PackLibrary& lib) {
    if (!selection.active()) return Str();
    if (selection.ids.n > PACK_MAX_ORDER) return "Too many visual packs selected.";
    for (const Str& id : selection.ids) {
        int i = pack_find_id(lib,id.c());
        if (i < 0) return Str::fmt("Missing pack: %s. Remove it from Visual packs or add it again in Mods.",id.c());
        const PackInfo& p = lib.packs[i];
        if (const char* issue = oq_pack_problem(p)) return p.name + ". " + issue;
        for (int j = i + 1; j < lib.packs.n; ++j) if (lib.packs[j].id.ieq(id.c()))
            return "Two packs have the same ID. Review your library in Mods.";
    }
    return Str();
}

// Count exact paths, not aliases between DDS, loose images and programs.
// Keep only the first example per pack. Scanning runs on a change in order,
// never during a frame that just repaints the list.
void oq_pack_conflicts(const OqPacks& selection, const PackLibrary& lib, OqOverlap& out) {
    out = OqOverlap();
    out.rows.resize(selection.ids.n);
    if (selection.ids.n < 2) return;
    StrMap first;
    Vec<int> last;
    u64 memory = 0;
    for (int i = 0; i < selection.ids.n; ++i) {
        int src = pack_find_id(lib,selection.ids[i].c());
        if (src < 0 || oq_pack_problem(lib.packs[src])) continue;
        Pk4 archive;
        if (!archive.open(lib.packs[src].path.c())) { out.partial = true; return; }
        for (const auto& e : archive.entries) {
            Str key = e.name.lower();
            if (!key.ends_with(".dds") && !key.ends_with(".tga")) continue;
            for (int j = 0; j < key.len(); ++j) if (key.p[j] == '\\') key.p[j] = '/';
            int k = first.find(key.c());
            if (k < 0) {
                // Keep the index small on the 32-bit launcher.
                memory += key.len() + 64;
                if (memory > (32u << 20)) { out.partial = true; return; }
                first.put(key.c(),i,false);
                last.push(i);
            } else if (last[k] != i) {
                if (last[k] == first.vals[k]) ++out.shared;
                last[k] = i;
                OqOverlap::Row& r = out.rows[i];
                if (!r.overridden) { r.path = key; r.winner = first.vals[k]; }
                ++r.overridden;
            }
        }
    }
}

// openQ4 0.15.0 searches <fs_cachepath>/baseoq4 above retail q4base.
// The engine owns its generated/ cache. We only manage our own links.
Str oq_cache(const char* dataDir) { return path_join(oq_home(dataDir).c(),"visuals"); }

namespace {
bool plain_dir(const Str& dir) {
    DWORD a = GetFileAttributesW(WBuf(dir));
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
}

// Include file identity in every name. A hand-placed file or a replacement
// at a previous link's path must never be removed, even on recovery.
Str identity(const Str& path, bool linked) {
    HANDLE f = CreateFileW(WBuf(path),FILE_READ_ATTRIBUTES,FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           0,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,0);
    if (f == INVALID_HANDLE_VALUE) return Str();
    BY_HANDLE_FILE_INFORMATION info = {};
    typedef BOOL (WINAPI *InfoFn)(HANDLE,LPBY_HANDLE_FILE_INFORMATION);
    InfoFn query = sys_fn<InfoFn>("kernel32.dll","GetFileInformationByHandle");
    bool ok = query && query(f,&info);
    CloseHandle(f);
    if (!ok || (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_READONLY)) ||
        (linked && info.nNumberOfLinks < 2)) return Str();
    return Str::fmt("_%08X%08X%08X.pk4",(unsigned)info.dwVolumeSerialNumber,
                    (unsigned)info.nFileIndexHigh,(unsigned)info.nFileIndexLow);
}

bool unlink_owned(const Str& dir, const Str& name) {
    if (!name.starts_with("q4r_") || name.len() != 36 ||
        !is_digit(name[4]) || !is_digit(name[5]) || !is_digit(name[6])) return false;
    Str path = path_join(dir.c(),name.c());
    Str suffix = identity(path,true);
    if (suffix.empty() || name.sub(7) != suffix) return false;
    // fs_delete can clear read-only on every name of the file. Never do that here.
    return DeleteFileW(WBuf(path)) != 0;
}

bool clear_links(const Str& dir) {
    if (!plain_dir(dir)) return false;
    Vec<Str> names;
    if (!fs_list(dir.c(),names,false)) return false;
    bool clean = true;
    for (const Str& name : names) if (!unlink_owned(dir,name)) clean = false;
    return clean;
}
} // namespace

bool oq_unmount(const char* dataDir) {
    Str cache = oq_cache(dataDir);
    return plain_dir(cache) && clear_links(path_join(cache.c(),"baseoq4"));
}

bool oq_mount(const OqPacks& selection, const char* dataDir, bool& dds, Str& err, const char* libraryDir, Vec<Str>* paths) {
    if (paths) paths->clear();
    err.clear();
    dds = false;
    if (!selection.active()) return true;
    PackLibrary lib;
    pack_library_init(lib,libraryDir ? libraryDir : dataDir);
    pack_scan(lib,false);
    err = oq_check_selection(selection,lib);
    if (!err.empty()) return false;

    Str cache = oq_cache(dataDir), dir = path_join(cache.c(),"baseoq4");
    if (dir.len() + 38 > MAX_PATH || !fs_mkdirs(cache.c()) || !plain_dir(cache) ||
        !fs_mkdirs(dir.c()) || !clear_links(dir)) {
        err = "Check openQ4\\visuals\\baseoq4 in your Reborn data. Move unrelated files out or turn off Visual packs.";
        return false;
    }
    typedef BOOL (WINAPI *LinkFn)(LPCWSTR,LPCWSTR,LPSECURITY_ATTRIBUTES);
    LinkFn link = sys_fn<LinkFn>("kernel32.dll","CreateHardLinkW");
    // Later archive names win. Reverse the player's top-first list.
    for (int i = 0; i < selection.ids.n; ++i) {
        const PackInfo& p = lib.packs[pack_find_id(lib,selection.ids[i].c())];
        Str suffix = identity(p.path,false);
        Str name = Str::fmt("q4r_%03d",selection.ids.n-i) + suffix;
        Str path = path_join(dir.c(),name.c());
        if (!link || suffix.empty() || !link(WBuf(path),WBuf(p.path),0)) {
            err = "Visual packs need writable files on the same NTFS volume. Turn them off to play without them.";
            break;
        }
        PackInfo actual;
        if (identity(path,true) != suffix || !pack_inspect(path.c(),actual) || oq_pack_problem(actual)) {
            err = "A pack changed while linking. Review your openQ4 visual packs.";
            break;
        }
        if (paths) paths->push(fs_full_path(path.c()));
        dds |= actual.dds;
    }
    if (err.empty()) return true;
    clear_links(dir);
    if (paths) paths->clear();
    return false;
}
