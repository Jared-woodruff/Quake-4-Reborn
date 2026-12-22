// fs.h - file system helpers. Paths are UTF-8 and converted to UTF-16 at the
// Win32 boundary, so non-ASCII install folders work on every Windows version.
#pragma once
#include "rt/rt.h"

bool fs_read(const char* path, Vec<u8>& out);
bool fs_read_text(const char* path, Str& out);              // raw bytes
bool fs_write(const char* path, const void* data, int n);   // atomic (temp + rename)
bool fs_write_text(const char* path, const Str& s);
bool fs_exists(const char* path);                           // regular file
bool fs_dir_exists(const char* path);
bool fs_mkdirs(const char* path);
bool fs_copy(const char* src, const char* dst, bool overwrite);
bool fs_delete(const char* path);
bool fs_list(const char* dir, Vec<Str>& names, bool wantDirs);
bool fs_file_info(const char* path, u64* writeTime, u32* size);   // FILETIME as u64
bool fs_is_readonly(const char* path);
bool fs_clear_readonly(const char* path);
bool fs_dir_writable(const char* dir);
bool fs_move(const char* src, const char* dst);              // rename (same volume); fails if dst exists
bool fs_file_size(const char* path, u64* size);
bool fs_free_space(const char* dir, u64* bytes);             // free bytes this user may use
bool fs_fixed_drive(const char* path);                       // on a local hard disk (has a Recycle Bin)
// To the Recycle Bin. Windows warns the user before a file that does not fit
// in the bin would be deleted for good, and the user can still say no.
bool fs_recycle(const char* path, HWND owner);
// CopyFileEx: *permille goes 0..1000 while copying; a nonzero *cancel stops it
// (dst is then removed). Never replaces dst.
bool fs_copy_progress(const char* src, const char* dst, volatile LONG* permille, volatile LONG* cancel);

Str path_join(const char* a, const char* b);
Str path_dir(const char* p);
Str path_file(const char* p);
Str path_ext(const char* p);                 // ".pk4" (lowercase)
Str path_normalize(const char* p);           // backslashes, no trailing slash
bool path_ieq(const char* a, const char* b);
bool path_is_under(const char* path, const char* root);
// The path as an ANSI program (Quake 4) can open it: unchanged when the
// system code page has every character, else its 8.3 short form.
Str path_for_ansi(const char* p);
bool path_ansi_safe(const char* p);   // every character exists in the system code page
bool path_is_ascii(const char* p);
// The path in ASCII letters only: unchanged when it is, else its 8.3 short form
// (an existing folder on a volume that keeps short names), else unchanged.
Str path_for_ascii(const char* p);

Str fs_exe_path();
Str fs_exe_dir();
Str fs_known_folder(int csidl);              // SHGetFolderPathW (XP-safe)
Str fs_full_path(const char* p);
