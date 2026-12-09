// q4badge.h - the in-game badge: a pack the launcher writes before each
// launch with copies of the game's main menu and loading screens that show
// QUAKE 4 REBORN and what the launcher enhances. It loads through fs_devpath
// like an asset pack, so nothing in the install changes. See
// docs/quake4-notes.md, "The in-game badge".
#pragma once
#include "rt/rt.h"
#include "core/image.h"

// What the badge says. The text is made here, in the Latin-1 the game's GUI
// files use.
struct BadgeInfo {
    Str version;             // the launcher's, "1.0.0"
    int packs = 0;           // asset packs that are on
    bool hdTextures = false; // one of them has .dds images
    int width = 0, height = 0;   // the game's resolution; the emblem is kept square on screen
    int hz = 0;              // fullscreen refresh rate, 0 when the game picks it
    int msaa = 0;            // anti-aliasing samples
};

// The files the badge replaces, as the game names them.
static const char* const BADGE_MENU_GUI = "guis/mainmenu.gui";
static const char* const BADGE_LOADING_GUIS[] = { "guis/loading/generic.gui", "guis/loading/intro.gui" };
static const char* const BADGE_EMBLEM = "gfx/guis/q4reborn/emblem.tga";

// "ENHANCED  ·  HD TEXTURES  ·  1920×1080 ..." in Latin-1. maxChars > 0 keeps
// the line that short, dropping the least important items first.
Str badge_status_text(const BadgeInfo& b, int maxChars = 0);
// Latin-1 text from the badge as UTF-8, for the launcher's log.
Str badge_utf8(const Str& latin1);

// Adds the badge to the text of a GUI file. False (text unchanged) when the
// file doesn't have the window the badge goes in: the main menu's front page
// (p_main), or the Desktop of a loading screen.
bool badge_patch_menu(Str& gui, const BadgeInfo& b);
bool badge_patch_loading(Str& gui, const BadgeInfo& b);

// Writes the badge pack to path (replacing it). sources: .pk4 files, and
// folders of loose files, in the order the game searches them, first wins:
// the asset packs that are on, then the install's q4base folder, then its
// paks. The GUIs are read from there, so the badge goes on the menu the game
// would show. emblem: square, a power of two. False with err when no file
// could be patched or the pack can't be written; *patched gets how many GUIs
// were.
bool badge_write(const char* path, const Vec<Str>& sources, const BadgeInfo& b, const Image& emblem, Str& err, int* patched = 0);

struct PackLibrary;
struct Q4Install;
struct Profile;
// What badge_write reads: the asset packs that are on (add-on packs load
// only with their own maps), the install's q4base for loose files (its
// VirtualStore copy first, as the game's reads), then the install's paks
// (sysLang picks the language pak).
void badge_sources(const PackLibrary& lib, const Q4Install& in, const char* sysLang, Vec<Str>& sources);
// What the badge says when the game starts with this profile and these packs.
void badge_info_for(const Profile& p, bool borderless, const PackLibrary& lib, const char* version, BadgeInfo& b);
