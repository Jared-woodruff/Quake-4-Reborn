#include "game/q4data.h"

// ============================================================ video modes
// r_mode table from Quake4.exe 1.4.3 ("Mode 17: 1920x1080" ...).
const Q4VidMode Q4_VIDMODES[] = {
    { 0, 320, 240 },   { 1, 400, 300 },   { 2, 512, 384 },   { 3, 640, 480 },
    { 4, 800, 600 },   { 5, 1024, 768 },  { 6, 1152, 864 },  { 7, 1280, 1024 },
    { 8, 1600, 1200 }, { 9, 2048, 1536 }, { 10, 640, 360 },  { 11, 800, 450 },
    { 12, 852, 480 },  { 13, 1024, 576 }, { 14, 1280, 720 }, { 15, 1280, 768 },
    { 16, 1600, 900 }, { 17, 1920, 1080 },{ 18, 640, 400 },  { 19, 800, 500 },
    { 20, 1024, 640 }, { 21, 1280, 800 }, { 22, 1440, 900 }, { 23, 1600, 1000 },
    { 24, 1680, 1050 },{ 25, 1920, 1200 },
};
const int Q4_VIDMODE_COUNT = COUNTOF(Q4_VIDMODES);

int q4_mode_for_size(int w, int h) {
    for (int i = 0; i < Q4_VIDMODE_COUNT; i++)
        if (Q4_VIDMODES[i].w == w && Q4_VIDMODES[i].h == h) return Q4_VIDMODES[i].mode;
    return -1;
}

bool q4_mode_size(int mode, int& w, int& h) {
    for (int i = 0; i < Q4_VIDMODE_COUNT; i++)
        if (Q4_VIDMODES[i].mode == mode) { w = Q4_VIDMODES[i].w; h = Q4_VIDMODES[i].h; return true; }
    return false;
}

int q4_aspect_for_size(int w, int h) {
    if (h <= 0) return 0;
    float r = (float)w / (float)h;
    if (r < 1.47f) return 0;          // 4:3, 5:4
    if (r < 1.69f) return 2;          // 16:10 (1.6), 15:9 (1.667)
    return 1;                          // 16:9 and wider (Quake 4 has no 21:9 mode)
}

const char* q4_aspect_label(int a) {
    switch (a) {
    case 1: return "16:9";
    case 2: return "16:10";
    default: return "4:3";
    }
}

// ============================================================ keys
// Key names accepted by Quake 4's bind command (from the engine's key table).
static const char* const KEY_NAMES[] = {
    "TAB", "ENTER", "ESCAPE", "SPACE", "BACKSPACE", "UPARROW", "DOWNARROW", "LEFTARROW", "RIGHTARROW",
    "LEFTALT", "RIGHTALT", "LEFTCTRL", "RIGHTCTRL", "LEFTSHIFT", "RIGHTSHIFT", "LWIN", "RWIN", "MENU",
    "CAPSLOCK", "SCROLL", "PRINTSCREEN", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10",
    "F11", "F12", "INS", "DEL", "PGDN", "PGUP", "HOME", "END", "MOUSE1", "MOUSE2", "MOUSE3", "MOUSE4",
    "MOUSE5", "MOUSE6", "MOUSE7", "MOUSE8", "MWHEELDOWN", "MWHEELUP", "KP_HOME", "KP_UPARROW", "KP_PGUP",
    "KP_LEFTARROW", "KP_5", "KP_RIGHTARROW", "KP_END", "KP_DOWNARROW", "KP_PGDN", "KP_ENTER", "KP_INS",
    "KP_DEL", "KP_SLASH", "KP_MINUS", "KP_PLUS", "KP_NUMLOCK", "KP_STAR", "KP_EQUALS", "PAUSE",
    "SEMICOLON", "APOSTROPHE", "BACKSLASH",
    "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o", "p", "q", "r", "s", "t",
    "u", "v", "w", "x", "y", "z", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
    "*", ",", "-", "=", ".", "/", "[", "]", "`", "~",
};

const char* q4_key_canonical(const char* key) {
    if (!key || !*key) return 0;
    for (int i = 0; i < COUNTOF(KEY_NAMES); i++)
        if (str_ieq(KEY_NAMES[i], key)) return KEY_NAMES[i];
    // the engine also accepts JOYn / AUXn / gamepad names; keep them verbatim
    if (str_istarts(key, "JOY") || str_istarts(key, "AUX") || str_istarts(key, "BUTTON_")) return key;
    return 0;
}

// Quake 4 names letters and digits by their virtual key and other keys by the character they
// type without Shift, so by the player's keyboard layout (its MapKey asks MapVirtualKeyEx too).
static const char* char_key(UINT vk) {
    static char name[2];
    UINT ch = (vk >= 'A' && vk <= 'Z') ? vk + 32 : (vk >= '0' && vk <= '9') ? vk
            : (MapVirtualKeyExA(vk, 2 /* MAPVK_VK_TO_CHAR */, GetKeyboardLayout(0)) & 0xFF);
    if (ch == ';') return "SEMICOLON";
    if (ch == '\'') return "APOSTROPHE";
    if (ch == '\\') return "BACKSLASH";
    if (ch <= ' ' || ch == '"' || ch == 127) return 0;
    name[0] = (char)ch;
    return name;
}

const char* q4_key_from_vk(UINT vk, LPARAM lp) {
    int sc = (int)((lp >> 16) & 0xFF);
    bool ext = (lp & (1 << 24)) != 0;
    switch (vk) {
    case VK_TAB: return "TAB";
    case VK_RETURN: return ext ? "KP_ENTER" : "ENTER";
    case VK_ESCAPE: return "ESCAPE";
    case VK_SPACE: return "SPACE";
    case VK_BACK: return "BACKSPACE";
    case VK_UP: return ext ? "UPARROW" : "KP_UPARROW";
    case VK_DOWN: return ext ? "DOWNARROW" : "KP_DOWNARROW";
    case VK_LEFT: return ext ? "LEFTARROW" : "KP_LEFTARROW";
    case VK_RIGHT: return ext ? "RIGHTARROW" : "KP_RIGHTARROW";
    case VK_MENU: return ext ? "RIGHTALT" : "LEFTALT";
    case VK_CONTROL: return ext ? "RIGHTCTRL" : "LEFTCTRL";
    case VK_SHIFT: return sc == 0x36 ? "RIGHTSHIFT" : "LEFTSHIFT";
    case VK_LMENU: return "LEFTALT";
    case VK_RMENU: return "RIGHTALT";
    case VK_LCONTROL: return "LEFTCTRL";
    case VK_RCONTROL: return "RIGHTCTRL";
    case VK_LSHIFT: return "LEFTSHIFT";
    case VK_RSHIFT: return "RIGHTSHIFT";
    case VK_LWIN: return "LWIN";
    case VK_RWIN: return "RWIN";
    case VK_APPS: return "MENU";
    case VK_CAPITAL: return "CAPSLOCK";
    case VK_SCROLL: return "SCROLL";
    case VK_SNAPSHOT: return "PRINTSCREEN";
    case VK_INSERT: return ext ? "INS" : "KP_INS";
    case VK_DELETE: return ext ? "DEL" : "KP_DEL";
    case VK_HOME: return ext ? "HOME" : "KP_HOME";
    case VK_END: return ext ? "END" : "KP_END";
    case VK_PRIOR: return ext ? "PGUP" : "KP_PGUP";
    case VK_NEXT: return ext ? "PGDN" : "KP_PGDN";
    case VK_CLEAR: return "KP_5";
    case VK_NUMPAD0: return "KP_INS";
    case VK_NUMPAD1: return "KP_END";
    case VK_NUMPAD2: return "KP_DOWNARROW";
    case VK_NUMPAD3: return "KP_PGDN";
    case VK_NUMPAD4: return "KP_LEFTARROW";
    case VK_NUMPAD5: return "KP_5";
    case VK_NUMPAD6: return "KP_RIGHTARROW";
    case VK_NUMPAD7: return "KP_HOME";
    case VK_NUMPAD8: return "KP_UPARROW";
    case VK_NUMPAD9: return "KP_PGUP";
    case VK_DECIMAL: return "KP_DEL";
    case VK_DIVIDE: return "KP_SLASH";
    case VK_MULTIPLY: return "KP_STAR";
    case VK_SUBTRACT: return "KP_MINUS";
    case VK_ADD: return "KP_PLUS";
    case VK_NUMLOCK: return "KP_NUMLOCK";
    case VK_PAUSE: return "PAUSE";
    }
    if (vk >= VK_F1 && vk <= VK_F12) {
        static const char* const fk[] = { "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12" };
        return fk[vk - VK_F1];
    }
    if (sc == 0x29) return 0;   // the key left of 1 is always the console's: a binding on it never runs
    return char_key(vk);
}

const char* q4_key_from_scan(int scan) {
    UINT vk = MapVirtualKeyExA(scan, 1 /* MAPVK_VSC_TO_VK */, GetKeyboardLayout(0));
    return vk ? q4_key_from_vk(vk, (LPARAM)scan << 16) : 0;
}

const char* q4_key_from_mouse(int button) {
    static const char* const mb[] = { "MOUSE1", "MOUSE2", "MOUSE3", "MOUSE4", "MOUSE5" };
    return (button >= 0 && button < 5) ? mb[button] : 0;
}

Str q4_key_display(const char* key) {
    static const char* const map[][2] = {
        { "MOUSE1", "Mouse 1" }, { "MOUSE2", "Mouse 2" }, { "MOUSE3", "Mouse 3" }, { "MOUSE4", "Mouse 4" },
        { "MOUSE5", "Mouse 5" }, { "MOUSE6", "Mouse 6" }, { "MOUSE7", "Mouse 7" }, { "MOUSE8", "Mouse 8" },
        { "MWHEELUP", "Wheel Up" }, { "MWHEELDOWN", "Wheel Down" }, { "LEFTCTRL", "L Ctrl" },
        { "RIGHTCTRL", "R Ctrl" }, { "LEFTALT", "L Alt" }, { "RIGHTALT", "R Alt" }, { "LEFTSHIFT", "L Shift" },
        { "RIGHTSHIFT", "R Shift" }, { "UPARROW", "Up" }, { "DOWNARROW", "Down" }, { "LEFTARROW", "Left" },
        { "RIGHTARROW", "Right" }, { "SPACE", "Space" }, { "ENTER", "Enter" }, { "ESCAPE", "Esc" },
        { "BACKSPACE", "Backspace" }, { "TAB", "Tab" }, { "CAPSLOCK", "Caps Lock" }, { "SCROLL", "Scroll Lock" },
        { "PRINTSCREEN", "Print Scr" }, { "INS", "Insert" }, { "DEL", "Delete" }, { "PGUP", "Page Up" },
        { "PGDN", "Page Down" }, { "HOME", "Home" }, { "END", "End" }, { "PAUSE", "Pause" },
        { "SEMICOLON", ";" }, { "APOSTROPHE", "'" }, { "BACKSLASH", "\\" }, { "LWIN", "L Win" },
        { "RWIN", "R Win" }, { "MENU", "Menu" }, { "KP_ENTER", "Num Enter" }, { "KP_INS", "Num 0" },
        { "KP_END", "Num 1" }, { "KP_DOWNARROW", "Num 2" }, { "KP_PGDN", "Num 3" }, { "KP_LEFTARROW", "Num 4" },
        { "KP_5", "Num 5" }, { "KP_RIGHTARROW", "Num 6" }, { "KP_HOME", "Num 7" }, { "KP_UPARROW", "Num 8" },
        { "KP_PGUP", "Num 9" }, { "KP_DEL", "Num ." }, { "KP_SLASH", "Num /" }, { "KP_STAR", "Num *" },
        { "KP_MINUS", "Num -" }, { "KP_PLUS", "Num +" }, { "KP_NUMLOCK", "Num Lock" }, { "KP_EQUALS", "Num =" },
    };
    for (int i = 0; i < COUNTOF(map); i++)
        if (str_ieq(map[i][0], key)) return Str(map[i][1]);
    if (str_len(key) == 1) return str_from_acp(key).upper();   // a letter such as \xD6 is an ANSI byte
    return Str(key);
}

// ============================================================ actions
const char* const Q4_ACTION_GROUPS[AG_COUNT] = { "Movement", "Combat", "Weapons", "Interface", "Multiplayer" };

// Commands as used by the Quake 4 controls menu (guis/mainmenu.gui) and
// default.cfg. Note _impulse14 is NEXT weapon and _impulse15 PREVIOUS weapon.
const Q4Action Q4_ACTIONS[] = {
    { "_forward", "Move Forward", AG_MOVE },
    { "_back", "Move Backward", AG_MOVE },
    { "_moveleft", "Strafe Left", AG_MOVE },
    { "_moveright", "Strafe Right", AG_MOVE },
    { "_moveup", "Jump", AG_MOVE },
    { "_movedown", "Crouch", AG_MOVE },
    { "_speed", "Walk / Run Toggle", AG_MOVE },
    { "_strafe", "Strafe Modifier", AG_MOVE },
    { "_left", "Turn Left", AG_MOVE },
    { "_right", "Turn Right", AG_MOVE },
    { "_lookup", "Look Up", AG_MOVE },
    { "_lookdown", "Look Down", AG_MOVE },
    { "_mlook", "Mouse Look (hold)", AG_MOVE },
    { "_impulse18", "Center View", AG_MOVE },
    { "_attack", "Attack", AG_COMBAT },
    { "_zoom", "Zoom / Weapon Special", AG_COMBAT },
    { "_impulse13", "Reload", AG_COMBAT },
    { "_impulse14", "Next Weapon", AG_COMBAT },
    { "_impulse15", "Previous Weapon", AG_COMBAT },
    { "_impulse50", "Flashlight", AG_COMBAT },
    { "_impulse0", "Blaster / Gauntlet", AG_WEAPONS },
    { "_impulse1", "Machinegun", AG_WEAPONS },
    { "_impulse2", "Shotgun", AG_WEAPONS },
    { "_impulse3", "Hyperblaster", AG_WEAPONS },
    { "_impulse4", "Grenade Launcher", AG_WEAPONS },
    { "_impulse5", "Nailgun", AG_WEAPONS },
    { "_impulse6", "Rocket Launcher", AG_WEAPONS },
    { "_impulse7", "Railgun", AG_WEAPONS },
    { "_impulse8", "Lightning Gun", AG_WEAPONS },
    { "_impulse9", "Dark Matter Gun", AG_WEAPONS },
    { "_impulse10", "Napalm Launcher", AG_WEAPONS },
    { "_impulse19", "Objectives / Scores", AG_INTERFACE },
    { "savegame quick", "Quick Save", AG_INTERFACE },
    { "loadgame quick", "Quick Load", AG_INTERFACE },
    { "screenshot", "Screenshot", AG_INTERFACE },
    { "toggleconsole", "Console", AG_INTERFACE },
    { "pause", "Pause", AG_INTERFACE },
    { "clientmessagemode", "Chat", AG_MULTIPLAYER },
    { "clientmessagemode 1", "Team Chat", AG_MULTIPLAYER },
    { "_voicechat", "Voice Chat (hold)", AG_MULTIPLAYER },
    { "_ingamestats", "Match Statistics", AG_MULTIPLAYER },
    { "_impulse17", "Toggle Ready", AG_MULTIPLAYER },
    { "_impulse20", "Toggle Team", AG_MULTIPLAYER },
    { "_impulse22", "Spectate", AG_MULTIPLAYER },
    { "_impulse21", "Tourney Waiting Room", AG_MULTIPLAYER },
    { "_impulse28", "Vote Yes", AG_MULTIPLAYER },
    { "_impulse29", "Vote No", AG_MULTIPLAYER },
    { "buymenu", "Buy Menu", AG_MULTIPLAYER },
    { "emote salute", "Emote: Salute", AG_MULTIPLAYER },
    { "emote cheer", "Emote: Cheer", AG_MULTIPLAYER },
    { "emote taunt", "Emote: Taunt", AG_MULTIPLAYER },
    { "emote grab_a", "Emote: Grab", AG_MULTIPLAYER },
};
const int Q4_ACTION_COUNT = COUNTOF(Q4_ACTIONS);

const Q4Action* q4_action_for(const char* cmd) {
    for (int i = 0; i < Q4_ACTION_COUNT; i++)
        if (str_ieq(Q4_ACTIONS[i].cmd, cmd)) return &Q4_ACTIONS[i];
    return 0;
}

// ============================================================ presets
// Values decoded from Quake4.exe's execMachineSpec, with the launcher's fixes:
// presets never touch resolution or anti-aliasing (the game's do), and no
// preset downsizes textures because of the misdetected video memory.
static const CvarPair TEX_LOW[] = {
    { "image_useCompression", "1" }, { "image_usePrecompressedTextures", "1" },
    { "image_useNormalCompression", "2" }, { "image_ignoreHighQuality", "1" },
    { "image_downSize", "1" }, { "image_downSizeLimit", "256" },
    { "image_downSizeSpecular", "1" }, { "image_downSizeSpecularLimit", "64" },
    { "image_downSizeBump", "1" }, { "image_downSizeBumpLimit", "256" }, { 0, 0 } };
static const CvarPair TEX_MED[] = {
    { "image_useCompression", "1" }, { "image_usePrecompressedTextures", "1" },
    { "image_useNormalCompression", "2" }, { "image_ignoreHighQuality", "1" },
    { "image_downSize", "0" }, { "image_downSizeSpecular", "0" }, { "image_downSizeBump", "0" }, { 0, 0 } };
static const CvarPair TEX_HIGH[] = {
    { "image_useCompression", "1" }, { "image_usePrecompressedTextures", "1" },
    { "image_useNormalCompression", "0" }, { "image_ignoreHighQuality", "0" },
    { "image_downSize", "0" }, { "image_downSizeSpecular", "0" }, { "image_downSizeBump", "0" }, { 0, 0 } };
static const CvarPair TEX_ULTRA[] = {
    { "image_useCompression", "0" }, { "image_usePrecompressedTextures", "0" },
    { "image_useNormalCompression", "0" }, { "image_ignoreHighQuality", "0" },
    { "image_downSize", "0" }, { "image_downSizeSpecular", "0" }, { "image_downSizeBump", "0" }, { 0, 0 } };

const BundleOpt Q4_TEXTURE_LEVELS[] = {
    { "Low", "Compressed and downsized textures. For very old graphics cards only.", TEX_LOW },
    { "Medium", "Compressed textures and normal maps, full size.", TEX_MED },
    { "High", "Compressed colour textures with uncompressed normal maps: sharp lighting detail, fast loading.", TEX_HIGH },
    { "Ultra", "Every texture uncompressed at full resolution, as the artists made them, weapons and monsters included. Longer level loads.", TEX_ULTRA },
    { 0, 0, 0 },
};

static const CvarPair PRE_LOW[] = {
    { "com_machineSpec", "0" }, { "image_anisotropy", "1" }, { "r_skipNewAmbient", "1" },
    { "bse_scale", "0.33" }, { "g_brassTime", "0" }, { "g_projectileLights", "0" },
    { "image_useCompression", "1" }, { "image_usePrecompressedTextures", "1" },
    { "image_useNormalCompression", "2" }, { "image_ignoreHighQuality", "1" },
    { "image_downSize", "1" }, { "image_downSizeLimit", "256" },
    { "image_downSizeSpecular", "1" }, { "image_downSizeSpecularLimit", "64" },
    { "image_downSizeBump", "1" }, { "image_downSizeBumpLimit", "256" }, { 0, 0 } };
static const CvarPair PRE_MED[] = {
    { "com_machineSpec", "1" }, { "image_anisotropy", "4" }, { "r_skipNewAmbient", "1" },
    { "bse_scale", "0.66" }, { "g_brassTime", "1" }, { "g_projectileLights", "1" },
    { "image_useCompression", "1" }, { "image_usePrecompressedTextures", "1" },
    { "image_useNormalCompression", "2" }, { "image_ignoreHighQuality", "1" },
    { "image_downSize", "0" }, { "image_downSizeSpecular", "0" }, { "image_downSizeBump", "0" }, { 0, 0 } };
static const CvarPair PRE_HIGH[] = {
    { "com_machineSpec", "2" }, { "image_anisotropy", "8" }, { "r_skipNewAmbient", "0" },
    { "bse_scale", "1" }, { "g_brassTime", "2" }, { "g_projectileLights", "1" },
    { "image_useCompression", "1" }, { "image_usePrecompressedTextures", "1" },
    { "image_useNormalCompression", "0" }, { "image_ignoreHighQuality", "0" },
    { "image_downSize", "0" }, { "image_downSizeSpecular", "0" }, { "image_downSizeBump", "0" }, { 0, 0 } };
static const CvarPair PRE_ULTRA[] = {
    { "com_machineSpec", "3" }, { "image_anisotropy", "16" }, { "r_skipNewAmbient", "0" },
    { "bse_scale", "1.2" }, { "g_brassTime", "2" }, { "g_projectileLights", "1" },
    { "image_useCompression", "0" }, { "image_usePrecompressedTextures", "0" },
    { "image_useNormalCompression", "0" }, { "image_ignoreHighQuality", "0" },
    { "image_downSize", "0" }, { "image_downSizeSpecular", "0" }, { "image_downSizeBump", "0" }, { 0, 0 } };

const BundleOpt Q4_PRESETS[] = {
    { "Low", "For XP-era hardware with 128 MB graphics cards.", PRE_LOW },
    { "Medium", "Balanced for mid-2000s hardware.", PRE_MED },
    { "High", "Full-size textures, 8x anisotropic filtering, all effects.", PRE_HIGH },
    { "Ultra", "Quake 4's Ultra quality, fixed: uncompressed full-size textures, 16x filtering and no forced resolution or AA reset.", PRE_ULTRA },
    { 0, 0, 0 },
};

// ============================================================ settings catalog
static const Choice CH_MSAA[] = { { "0", "Off" }, { "2", "2x" }, { "4", "4x" }, { "8", "8x" }, { "16", "16x" }, { 0, 0 } };
static const Choice CH_ANISO[] = { { "1", "Off" }, { "2", "2x" }, { "4", "4x" }, { "8", "8x" }, { "16", "16x" }, { 0, 0 } };
static const Choice CH_BRASS[] = { { "0", "Off" }, { "1", "1 sec" }, { "2", "2 sec" }, { "5", "5 sec" }, { "10", "10 sec" }, { 0, 0 } };
static const Choice CH_SPEAKERS[] = { { "2", "Stereo" }, { "6", "5.1 Surround" }, { 0, 0 } };
static const Choice CH_SMOOTH[] = { { "1", "Off (raw)" }, { "2", "2 samples" }, { "3", "3 samples" }, { "4", "4 samples" }, { "8", "8 samples" }, { 0, 0 } };
static const Choice CH_GUNSTYLE[] = { { "0", "Quake 3 style" }, { "1", "Shouldered" }, { 0, 0 } };
static const Choice CH_XHAIRSIZE[] = { { "16", "16" }, { "24", "24" }, { "32", "32" }, { "40", "40" }, { "48", "48" }, { 0, 0 } };
static const Choice CH_CONSOLE[] = { { "0", "Ctrl+Alt+~" }, { "1", "~ key" }, { "-1", "Disabled" }, { 0, 0 } };
static const Choice CH_DOWNLOAD[] = { { "0", "Never" }, { "1", "Ask" }, { "2", "Always" }, { 0, 0 } };
static const Choice CH_SPEC[] = { { "0", "Low" }, { "1", "Medium" }, { "2", "High" }, { "3", "Ultra" }, { 0, 0 } };
static const Choice CH_NORMALCOMP[] = { { "0", "Uncompressed" }, { "1", "Palettized" }, { "2", "RXGB (DXT5)" }, { 0, 0 } };
static const Choice CH_EARSEP[] = { { "0", "Automatic" }, { "1", "Legacy" }, { "2", "New" }, { 0, 0 } };
static const Choice CH_LIMIT[] = { { "64", "64" }, { "128", "128" }, { "256", "256" }, { "512", "512" }, { "1024", "1024" }, { "2048", "2048" }, { 0, 0 } };

#define S_TOGGLE SK_TOGGLE
const Setting Q4_SETTINGS[] = {
    // ------------------------------------------------------------ DISPLAY
    { .id = "r_swapInterval", .label = "Vertical Sync",
      .desc = "Locks frames to the monitor refresh to stop tearing. Quake 4 simulates at 60 Hz, so v-sync on a 60 or 120 Hz display gives perfectly even motion.",
      .page = PG_DISPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Image", .def = "0", .rec = "1", .perf = 0 },
    { .id = "r_multiSamples", .label = "Anti-Aliasing (MSAA)",
      .desc = "Multisample anti-aliasing smooths jagged edges. Modern GPUs run Quake 4 at 8x with no measurable cost. The game's own Video Quality menu resets this to Off; the launcher restores it.",
      .page = PG_DISPLAY, .kind = SK_CHOICE, .flags = SF_CMDLINE | SF_ATLEAST, .group = "Image", .def = "0", .rec = "8", .choices = CH_MSAA, .perf = 2 },
    { .id = "r_alphaToCoverage", .label = "Alpha to Coverage",
      .desc = "With MSAA on, also smooths the cut-out edges of grates, fences and cables.",
      .page = PG_DISPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Image", .def = "1", .rec = "1", .perf = 1 },
    { .id = "g_fov", .label = "Field of View",
      .desc = "Horizontal field of view in degrees, measured for a 4:3 screen; widescreen modes widen it automatically. Quake 4 never saves this setting, so it resets to 90 every launch. The launcher passes it on the command line instead.",
      .page = PG_DISPLAY, .kind = SK_SLIDER, .flags = SF_NOARCHIVE | SF_CMDLINE | SF_INT, .group = "View", .def = "90", .rec = "", .minv = 70, .maxv = 130, .step = 1, .perf = 1 },
    { .id = "r_brightness", .label = "Brightness",
      .desc = "Overall brightness multiplier. Quake 4 starts at 1.2.",
      .page = PG_DISPLAY, .kind = SK_SLIDER, .flags = 0, .group = "View", .def = "1.2", .rec = "", .minv = 0.5f, .maxv = 2.0f, .step = 0.05f },
    { .id = "r_gamma", .label = "Gamma",
      .desc = "Gamma curve applied through the display's gamma ramp. Raise it to see into Quake 4's very dark corridors without washing out the highlights.",
      .page = PG_DISPLAY, .kind = SK_SLIDER, .flags = 0, .group = "View", .def = "1", .rec = "", .minv = 0.5f, .maxv = 2.5f, .step = 0.05f },
    { .id = "com_showFPS", .label = "Show FPS Counter",
      .desc = "Shows frames per second in the corner of the screen.",
      .page = PG_DISPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "View", .def = "0", .rec = "" },
    { .id = "r_ignoreHWGamma", .label = "Ignore Hardware Gamma",
      .desc = "Added in patch 1.4.0: overrides the detected hardware gamma support. If the brightness and gamma sliders do nothing in-game, switch this.",
      .page = PG_DISPLAY, .kind = SK_TOGGLE, .flags = SF_ADVANCED, .group = "View", .def = "0", .rec = "" },

    // ------------------------------------------------------------ GRAPHICS
    { .id = "preset", .label = "Quality Preset",
      .desc = "Sets textures, filtering and effects in one go. Unlike the in-game Video Quality option, these presets never reset your resolution or anti-aliasing, and only Low shrinks textures.",
      .page = PG_GRAPHICS, .kind = SK_BUNDLE, .flags = 0, .group = "Quality", .def = "", .rec = "Ultra", .bundle = Q4_PRESETS, .perf = 3 },
    { .id = "textures", .label = "Texture Quality",
      .desc = "How textures are stored on the graphics card. Ultra loads every texture uncompressed at full size, including the weapons and monsters Quake 4 otherwise halves. It can take 1.2 GB of video memory, so Max out picks it on cards with 2 GB or more.",
      .page = PG_GRAPHICS, .kind = SK_BUNDLE, .flags = 0, .group = "Quality", .def = "", .rec = "Ultra", .bundle = Q4_TEXTURE_LEVELS, .perf = 2 },
    { .id = "image_anisotropy", .label = "Anisotropic Filtering",
      .desc = "Keeps floor and wall textures sharp at glancing angles. 16x costs nothing on modern hardware.",
      .page = PG_GRAPHICS, .kind = SK_CHOICE, .flags = SF_ATLEAST, .group = "Quality", .def = "1", .rec = "16", .choices = CH_ANISO, .perf = 1 },
    { .id = "r_shadows", .label = "Shadows",
      .desc = "Dynamic stencil shadows from every light: the heart of the id Tech 4 look.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = 0, .group = "Lighting", .def = "1", .rec = "1", .perf = 3 },
    { .id = "r_skipSpecular", .label = "Specular Highlights",
      .desc = "Glossy reflections of light on metal and skin.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_INVERT, .group = "Lighting", .def = "0", .rec = "0", .perf = 1 },
    { .id = "r_skipBump", .label = "Normal Mapping",
      .desc = "Per-pixel surface detail from normal maps. Turning it off makes every wall look flat.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_INVERT, .group = "Lighting", .def = "0", .rec = "0", .perf = 1 },
    { .id = "r_skipNewAmbient", .label = "Enhanced Ambient Light",
      .desc = "Quake 4's improved ambient lighting pass. The game's Low and Medium presets disable it.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_INVERT, .group = "Lighting", .def = "0", .rec = "0", .perf = 1 },
    { .id = "g_projectileLights", .label = "Projectile Lights",
      .desc = "Rockets, plasma and other projectiles light up their surroundings.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = 0, .group = "Lighting", .def = "1", .rec = "1", .perf = 1 },
    { .id = "g_muzzleFlash", .label = "Muzzle Flash Lights",
      .desc = "Weapon fire briefly lights the scene.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = 0, .group = "Lighting", .def = "1", .rec = "1", .perf = 1 },
    { .id = "bse_scale", .label = "Effects Detail",
      .desc = "Particle density of Quake 4's effects system (sparks, smoke, debris). The game's Ultra uses 1.2.",
      .page = PG_GRAPHICS, .kind = SK_SLIDER, .flags = 0, .group = "Effects", .def = "1", .rec = "1.2", .minv = 0.3f, .maxv = 2.0f, .step = 0.05f, .perf = 2 },
    { .id = "bse_rateLimit", .label = "Effects Rate Limit",
      .desc = "Limits how many effects may spawn at once. Patch 1.4.2 raised the default to 3 so every shotgun pellet impact shows; older configs still carry 1.",
      .page = PG_GRAPHICS, .kind = SK_SLIDER, .flags = 0, .group = "Effects", .def = "3", .rec = "3", .minv = 0.5f, .maxv = 5.0f, .step = 0.5f, .perf = 1 },
    { .id = "g_decals", .label = "Decals",
      .desc = "Bullet holes, scorch marks and blood splats on surfaces.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = 0, .group = "Effects", .def = "1", .rec = "1", .perf = 1 },
    { .id = "g_brassTime", .label = "Shell Casings",
      .desc = "How long ejected shell casings stay in the world.",
      .page = PG_GRAPHICS, .kind = SK_CHOICE, .flags = 0, .group = "Effects", .def = "1", .rec = "2", .choices = CH_BRASS, .perf = 1 },
    { .id = "g_doubleVision", .label = "Damage Blur",
      .desc = "Double-vision effect when you take heavy damage.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = 0, .group = "Effects", .def = "1", .rec = "" },
    { .id = "g_showPlayerShadow", .label = "Player Shadow",
      .desc = "Your own character casts a shadow in single player.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = 0, .group = "Effects", .def = "0", .rec = "", .perf = 1 },
    { .id = "r_useSMP", .label = "Multi-Core Renderer",
      .desc = "Runs the renderer on a second CPU core. It helped old dual-core PCs; on a modern PC the gain is small, and some drivers show flicker or crashes with it. Turn it off if you see either.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = 0, .group = "Performance", .def = "0", .rec = "" },
    { .id = "com_purgeAll", .label = "Purge Memory Between Levels",
      .desc = "Unloads everything between levels. Slightly longer loads, but keeps the 32-bit game well inside its memory limit with Ultra textures.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = 0, .group = "Performance", .def = "0", .rec = "1" },
    { .id = "com_videoRam", .label = "Video Memory Hint (MB)",
      .desc = "Video memory size the game remembers. Quake 4 misreads cards with 2 GB or more as having almost none; it only uses this value when its hardware detection runs, which the launcher prevents.",
      .page = PG_GRAPHICS, .kind = SK_SLIDER, .flags = SF_ADVANCED | SF_INT, .group = "Performance", .def = "64", .rec = "", .minv = 64, .maxv = 2048, .step = 64 },
    { .id = "com_machineSpec", .label = "Machine Spec",
      .desc = "The quality tier the in-game menu shows. Set automatically by the launcher's presets.",
      .page = PG_GRAPHICS, .kind = SK_CHOICE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "-1", .rec = "", .choices = CH_SPEC },
    { .id = "image_useCompression", .label = "Compress Textures",
      .desc = "Store colour textures as DXT. Off = uncompressed (Ultra).",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "1", .rec = "" },
    { .id = "image_usePrecompressedTextures", .label = "Use Precompressed DDS",
      .desc = "Load the shipped .dds versions instead of the source .tga files. Faster loading, slightly lower quality. With this off, the launcher also keeps the weapons and monsters Quake 4 halves at full size.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "1", .rec = "" },
    { .id = "image_useNormalCompression", .label = "Normal Map Compression",
      .desc = "Compression for normal maps. Uncompressed gives the cleanest lighting.",
      .page = PG_GRAPHICS, .kind = SK_CHOICE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "2", .rec = "", .choices = CH_NORMALCOMP },
    { .id = "image_ignoreHighQuality", .label = "Ignore High-Quality Flags",
      .desc = "Ignores the 'highquality' keyword on materials. The game turns this on whenever it misdetects your video memory.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "0", .rec = "0" },
    { .id = "image_downSize", .label = "Downsize Textures",
      .desc = "Shrinks colour textures to the limit below. Quake 4 forces this on (limit 128) on any modern GPU: the main cause of blurry textures.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "0", .rec = "0" },
    { .id = "image_downSizeLimit", .label = "Downsize Limit",
      .desc = "Maximum texture size when downsizing is on.",
      .page = PG_GRAPHICS, .kind = SK_CHOICE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "64", .rec = "", .choices = CH_LIMIT },
    { .id = "image_downSizeSpecular", .label = "Downsize Specular Maps",
      .desc = "Shrinks specular maps.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "0", .rec = "0" },
    { .id = "image_downSizeBump", .label = "Downsize Normal Maps",
      .desc = "Shrinks normal maps.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "0", .rec = "0" },
    { .id = "image_lodbias", .label = "Texture LOD Bias",
      .desc = "Negative values sharpen distant textures, positive values blur them. 0 is correct with anisotropic filtering.",
      .page = PG_GRAPHICS, .kind = SK_SLIDER, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "0", .rec = "0", .minv = -2, .maxv = 2, .step = 0.25f },
    { .id = "r_forceAmbient", .label = "Forced Ambient Light",
      .desc = "Adds a flat ambient light everywhere (0 = off). Popular in multiplayer for visibility; ruins single-player atmosphere.",
      .page = PG_GRAPHICS, .kind = SK_SLIDER, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "0", .rec = "", .minv = 0, .maxv = 1, .step = 0.05f },
    { .id = "r_skipSky", .label = "Black Sky",
      .desc = "Patch 1.4.2 option that replaces the sky with black for performance.",
      .page = PG_GRAPHICS, .kind = SK_TOGGLE, .flags = SF_ADVANCED, .group = "Advanced Texture Control", .def = "0", .rec = "0" },

    // ------------------------------------------------------------ AUDIO
    { .id = "s_volume", .label = "Master Volume",
      .desc = "Overall game volume.",
      .page = PG_AUDIO, .kind = SK_SLIDER, .flags = SF_PERCENT, .group = "Volume", .def = "0.5", .rec = "", .minv = 0, .maxv = 2, .step = 0.05f },
    { .id = "s_musicVolume", .label = "Music Volume",
      .desc = "Volume of the soundtrack.",
      .page = PG_AUDIO, .kind = SK_SLIDER, .flags = SF_PERCENT, .group = "Volume", .def = "0.5", .rec = "", .minv = 0, .maxv = 1, .step = 0.05f },
    { .id = "s_radioChatterFraction", .label = "Radio Chatter",
      .desc = "Volume of squad radio chatter relative to other sounds.",
      .page = PG_AUDIO, .kind = SK_SLIDER, .flags = SF_PERCENT, .group = "Volume", .def = "0.9", .rec = "", .minv = 0, .maxv = 1, .step = 0.05f },
    { .id = "s_useOpenAL", .label = "OpenAL 3D Audio",
      .desc = "Uses OpenAL for positional audio, EAX reverb and 5.1 output. Needs OpenAL installed (OpenAL32.dll); without it the game falls back to silence or software sound.",
      .page = PG_AUDIO, .kind = SK_TOGGLE, .flags = 0, .group = "Sound System", .def = "0", .rec = "" },
    { .id = "s_useEAXReverb", .label = "EAX Reverb",
      .desc = "Environmental reverb through OpenAL. Needs an EAX-capable OpenAL driver (Creative hardware or ALchemy).",
      .page = PG_AUDIO, .kind = SK_TOGGLE, .flags = 0, .group = "Sound System", .def = "0", .rec = "" },
    { .id = "s_numberOfSpeakers", .label = "Speaker Setup",
      .desc = "Stereo or 5.1 surround output.",
      .page = PG_AUDIO, .kind = SK_CHOICE, .flags = 0, .group = "Sound System", .def = "2", .rec = "", .choices = CH_SPEAKERS },
    { .id = "s_useOcclusion", .label = "Sound Occlusion",
      .desc = "Walls and doors muffle the sounds behind them.",
      .page = PG_AUDIO, .kind = SK_TOGGLE, .flags = 0, .group = "Sound System", .def = "1", .rec = "1" },
    { .id = "s_reverse", .label = "Swap Left / Right",
      .desc = "Reverses the stereo channels.",
      .page = PG_AUDIO, .kind = SK_TOGGLE, .flags = 0, .group = "Sound System", .def = "0", .rec = "" },
    { .id = "s_useEAXOcclusion", .label = "EAX Occlusion",
      .desc = "Hardware EAX occlusion filtering.",
      .page = PG_AUDIO, .kind = SK_TOGGLE, .flags = SF_ADVANCED, .group = "Sound System", .def = "0", .rec = "" },
    { .id = "s_maxChannelsMixed", .label = "Mixed Channels",
      .desc = "Maximum number of sounds mixed at once.",
      .page = PG_AUDIO, .kind = SK_SLIDER, .flags = SF_ADVANCED | SF_INT, .group = "Sound System", .def = "24", .rec = "", .minv = 8, .maxv = 64, .step = 1 },
    { .id = "s_earSeperationAlgo", .label = "Stereo Separation",
      .desc = "Stereo panning algorithm for software sound (1.4.0).",
      .page = PG_AUDIO, .kind = SK_CHOICE, .flags = SF_ADVANCED, .group = "Sound System", .def = "0", .rec = "", .choices = CH_EARSEP },
    { .id = "s_subFraction", .label = "Subwoofer Level",
      .desc = "Volume sent to the subwoofer in 5.1 mode.",
      .page = PG_AUDIO, .kind = SK_SLIDER, .flags = SF_ADVANCED | SF_PERCENT, .group = "Sound System", .def = "0.5", .rec = "", .minv = 0, .maxv = 1, .step = 0.05f },
    { .id = "s_voiceVolume", .label = "Voice Chat Volume",
      .desc = "Volume of other players' voice chat.",
      .page = PG_AUDIO, .kind = SK_SLIDER, .flags = SF_MP | SF_PERCENT, .group = "Voice Chat", .def = "1", .rec = "", .minv = 0, .maxv = 1, .step = 0.05f },
    { .id = "s_voiceChatSend", .label = "Send Voice",
      .desc = "Transmit your microphone in multiplayer.",
      .page = PG_AUDIO, .kind = SK_TOGGLE, .flags = SF_MP, .group = "Voice Chat", .def = "1", .rec = "" },
    { .id = "s_voiceChatReceive", .label = "Receive Voice",
      .desc = "Play other players' voice chat.",
      .page = PG_AUDIO, .kind = SK_TOGGLE, .flags = SF_MP, .group = "Voice Chat", .def = "1", .rec = "" },

    // ------------------------------------------------------------ CONTROLS (mouse)
    { .id = "sensitivity", .label = "Mouse Sensitivity",
      .desc = "How far the view turns when the mouse moves. Quake 4 is known for losing this one; Settings Guard puts it back at every start.",
      .page = PG_CONTROLS, .kind = SK_SLIDER, .flags = 0, .group = "Mouse", .def = "5", .rec = "", .minv = 0.5f, .maxv = 30, .step = 0.1f },
    { .id = "m_smooth", .label = "Mouse Smoothing",
      .desc = "Averages mouse movement over several frames. Off gives the most direct, lag-free aim.",
      .page = PG_CONTROLS, .kind = SK_CHOICE, .flags = 0, .group = "Mouse", .def = "1", .rec = "1", .choices = CH_SMOOTH },
    { .id = "m_accel", .label = "Mouse Acceleration",
      .desc = "Speeds the cursor up on fast movements. 0 keeps aim consistent.",
      .page = PG_CONTROLS, .kind = SK_SLIDER, .flags = 0, .group = "Mouse", .def = "0", .rec = "0", .minv = 0, .maxv = 1, .step = 0.05f },
    { .id = "in_freeLook", .label = "Free Look",
      .desc = "Look around with the mouse at all times.",
      .page = PG_CONTROLS, .kind = SK_TOGGLE, .flags = 0, .group = "Mouse", .def = "1", .rec = "1" },
    { .id = "pm_zoomedSlow", .label = "Zoomed Look Speed",
      .desc = "Mouse speed while zoomed, as a percentage of normal.",
      .page = PG_CONTROLS, .kind = SK_SLIDER, .flags = SF_INT, .group = "Mouse", .def = "100", .rec = "", .minv = 10, .maxv = 100, .step = 5 },
    { .id = "in_alwaysRun", .label = "Always Run",
      .desc = "Run by default; the Walk key slows you down instead.",
      .page = PG_CONTROLS, .kind = SK_TOGGLE, .flags = 0, .group = "Movement", .def = "1", .rec = "" },
    { .id = "in_toggleCrouch", .label = "Toggle Crouch",
      .desc = "Press crouch once to stay crouched.",
      .page = PG_CONTROLS, .kind = SK_TOGGLE, .flags = 0, .group = "Movement", .def = "0", .rec = "" },
    { .id = "in_toggleZoom", .label = "Toggle Zoom",
      .desc = "Press zoom once instead of holding it.",
      .page = PG_CONTROLS, .kind = SK_TOGGLE, .flags = 0, .group = "Movement", .def = "0", .rec = "" },
    { .id = "in_toggleRun", .label = "Toggle Run (MP)",
      .desc = "Press the run key once to toggle running (multiplayer only).",
      .page = PG_CONTROLS, .kind = SK_TOGGLE, .flags = SF_MP, .group = "Movement", .def = "0", .rec = "" },
    { .id = "in_yawspeed", .label = "Keyboard Turn Speed",
      .desc = "Turning speed for the Turn Left / Right keys.",
      .page = PG_CONTROLS, .kind = SK_SLIDER, .flags = SF_ADVANCED | SF_INT, .group = "Movement", .def = "140", .rec = "", .minv = 40, .maxv = 400, .step = 10 },

    // ------------------------------------------------------------ GAMEPLAY
    { .id = "ui_showGun", .label = "Show Weapon",
      .desc = "Draw the weapon model on screen.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Interface", .def = "1", .rec = "" },
    { .id = "g_gunViewStyle", .label = "Weapon Position",
      .desc = "Where the weapon sits on screen.",
      .page = PG_GAMEPLAY, .kind = SK_CHOICE, .flags = 0, .group = "Interface", .def = "0", .rec = "", .choices = CH_GUNSTYLE },
    { .id = "g_showHud", .label = "Show HUD",
      .desc = "Health, armour and ammo display.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Interface", .def = "1", .rec = "" },
    { .id = "g_showHudPopups", .label = "Objective Pop-ups",
      .desc = "Show objective and database update pop-ups on the HUD.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Interface", .def = "0", .rec = "" },
    { .id = "g_crosshairCustom", .label = "Custom Crosshair",
      .desc = "Use one crosshair for every weapon instead of the per-weapon crosshairs.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Crosshair", .def = "0", .rec = "" },
    { .id = "g_crosshairSize", .label = "Crosshair Size",
      .desc = "Crosshair size in pixels (at 640x480 scale).",
      .page = PG_GAMEPLAY, .kind = SK_CHOICE, .flags = 0, .group = "Crosshair", .def = "32", .rec = "", .choices = CH_XHAIRSIZE },
    { .id = "g_crosshairColor", .label = "Crosshair Colour",
      .desc = "Colour of the combat crosshair.",
      .page = PG_GAMEPLAY, .kind = SK_COLOR, .flags = 0, .group = "Crosshair", .def = "1 1 1 1", .rec = "" },
    { .id = "ui_autoSwitch", .label = "Auto-Switch Weapons",
      .desc = "Switch to a weapon when you pick it up.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Play", .def = "1", .rec = "" },
    { .id = "ui_autoReload", .label = "Auto-Reload",
      .desc = "Reload automatically when the clip is empty.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Play", .def = "1", .rec = "" },
    { .id = "com_skipLevelLoadPause", .label = "Skip Post-Load Pause",
      .desc = "Start playing as soon as a level has loaded, without waiting for a key press.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Play", .def = "0", .rec = "" },
    { .id = "g_useDynamicProtection", .label = "Dynamic Protection",
      .desc = "Single player: the game quietly scales damage to keep you alive more often.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = 0, .group = "Play", .def = "1", .rec = "" },
    { .id = "com_allowConsole", .label = "Console Access",
      .desc = "How the developer console opens. '~ key' lets the tilde key open it on its own.",
      .page = PG_GAMEPLAY, .kind = SK_CHOICE, .flags = 0, .group = "Play", .def = "0", .rec = "", .choices = CH_CONSOLE },
    { .id = "ui_name", .label = "Player Name",
      .desc = "Your name in multiplayer. Quake colour codes (^1 red, ^2 green ...) are allowed.",
      .page = PG_GAMEPLAY, .kind = SK_TEXT, .flags = SF_MP, .group = "Multiplayer", .def = "Player", .rec = "" },
    { .id = "g_simpleItems", .label = "Simple Items",
      .desc = "Draw pickups as flat icons (competitive visibility).",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = SF_MP, .group = "Multiplayer", .def = "0", .rec = "" },
    { .id = "net_clientDownload", .label = "Server Downloads",
      .desc = "Whether to download missing pk4 files from servers.",
      .page = PG_GAMEPLAY, .kind = SK_CHOICE, .flags = SF_MP, .group = "Multiplayer", .def = "1", .rec = "", .choices = CH_DOWNLOAD },
    { .id = "net_clientLagOMeter", .label = "Lag-o-Meter",
      .desc = "Draws the network prediction graph.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = SF_MP, .group = "Multiplayer", .def = "0", .rec = "" },
    { .id = "g_showProjectilePct", .label = "Show Accuracy",
      .desc = "Shows your hit percentage.",
      .page = PG_GAMEPLAY, .kind = SK_TOGGLE, .flags = SF_MP, .group = "Multiplayer", .def = "0", .rec = "" },

    // ------------------------------------------------------------ display cvars (custom UI)
    { .id = "r_mode", .label = "Video Mode", .desc = "", .page = PG_DISPLAY, .kind = SK_TEXT, .flags = SF_HIDDEN | SF_CMDLINE, .group = "", .def = "3", .rec = "" },
    { .id = "r_customWidth", .label = "Custom Width", .desc = "", .page = PG_DISPLAY, .kind = SK_TEXT, .flags = SF_HIDDEN | SF_CMDLINE, .group = "", .def = "720", .rec = "" },
    { .id = "r_customHeight", .label = "Custom Height", .desc = "", .page = PG_DISPLAY, .kind = SK_TEXT, .flags = SF_HIDDEN | SF_CMDLINE, .group = "", .def = "486", .rec = "" },
    { .id = "r_aspectRatio", .label = "Aspect Ratio", .desc = "", .page = PG_DISPLAY, .kind = SK_TEXT, .flags = SF_HIDDEN | SF_CMDLINE, .group = "", .def = "0", .rec = "" },
    { .id = "r_fullscreen", .label = "Fullscreen", .desc = "", .page = PG_DISPLAY, .kind = SK_TEXT, .flags = SF_HIDDEN | SF_CMDLINE, .group = "", .def = "1", .rec = "" },
    { .id = "r_displayRefresh", .label = "Refresh Rate", .desc = "", .page = PG_DISPLAY, .kind = SK_TEXT, .flags = SF_HIDDEN | SF_CMDLINE, .group = "", .def = "0", .rec = "" },
    { .id = "m_pitch", .label = "Mouse Pitch", .desc = "", .page = PG_CONTROLS, .kind = SK_TEXT, .flags = SF_HIDDEN, .group = "", .def = "0.022", .rec = "" },
    { .id = "image_downSizeSpecularLimit", .label = "", .desc = "", .page = PG_GRAPHICS, .kind = SK_TEXT, .flags = SF_HIDDEN, .group = "", .def = "64", .rec = "" },
    { .id = "image_downSizeBumpLimit", .label = "", .desc = "", .page = PG_GRAPHICS, .kind = SK_TEXT, .flags = SF_HIDDEN, .group = "", .def = "64", .rec = "" },
    { .id = "g_crosshairCustomFile", .label = "", .desc = "", .page = PG_GAMEPLAY, .kind = SK_TEXT, .flags = SF_HIDDEN, .group = "", .def = "", .rec = "" },
};
const int Q4_SETTING_COUNT = COUNTOF(Q4_SETTINGS);

const char* const Q4_DISPLAY_CVARS[] = { "r_mode", "r_customWidth", "r_customHeight", "r_aspectRatio", "r_fullscreen", "r_displayRefresh" };
const int Q4_DISPLAY_CVAR_COUNT = COUNTOF(Q4_DISPLAY_CVARS);

const Setting* q4_setting(const char* id) {
    for (int i = 0; i < Q4_SETTING_COUNT; i++)
        if (str_ieq(Q4_SETTINGS[i].id, id)) return &Q4_SETTINGS[i];
    return 0;
}

static void add_unique(Vec<const char*>& out, const char* c) {
    for (int i = 0; i < out.n; i++) if (str_ieq(out[i], c)) return;
    out.push(c);
}

void q4_managed_cvars(Vec<const char*>& out) {
    out.clear();
    for (int i = 0; i < Q4_SETTING_COUNT; i++) {
        const Setting& s = Q4_SETTINGS[i];
        if (s.kind == SK_BUNDLE) {
            for (const BundleOpt* b = s.bundle; b && b->label; b++)
                for (const CvarPair* p = b->pairs; p && p->cvar; p++) add_unique(out, p->cvar);
        } else {
            add_unique(out, s.id);
        }
    }
}
