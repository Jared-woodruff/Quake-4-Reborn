// ui.h - immediate-mode widgets drawn with the software canvas.
//
// The application lays out rectangles itself and calls a widget function per
// control every frame; widgets return true when the user changed something.
// Popups (dropdown lists) are drawn at the end of the frame on top of
// everything, and block input to the widgets underneath them. A modal layer
// (dialogs) blocks input to the whole base layer.
//
// The keyboard reaches every control too: widgets register a stop as they are
// drawn, and end_frame moves between the stops with Tab and the arrow keys.
#pragma once
#include "rt/rt.h"
#include "gfx/canvas.h"
#include "gfx/font.h"

// ---------------------------------------------------------------- theme
namespace th {
extern u32 bg, panel, panel2, panelHi, line, lineStrong;
extern u32 text, textDim, textFaint, accent, accentHi, accentLo, good, warn, bad, info;
extern u32 olive;
}

// ---------------------------------------------------------------- input
struct KeyEvent { UINT vk; LPARAM lp; bool down; bool ctrl = false, shift = false; };
struct Input {
    float mx = -1, my = -1;
    bool down[5] = {}, pressed[5] = {}, released[5] = {};
    bool dbl = false;               // double click this frame (left)
    float wheel = 0;                // notches, positive = up
    Vec<u32> chars;                 // WM_CHAR code points
    Vec<KeyEvent> keys;             // key presses this frame
};

enum BtnStyle { BTN_PRIMARY, BTN_SECONDARY, BTN_GHOST, BTN_DANGER };

struct UI {
    Canvas* c = 0;
    Input in;
    float s = 1;                    // DPI scale
    float dt = 1.0f / 60, time = 0;
    u32 hot = 0, active = 0, focus = 0;
    u32 hotNext = 0;
    u32 visibleFocus = 0, visibleCapture = 0;
    int cursor = 0;                 // 0 arrow, 1 hand, 2 ibeam, 3 size-we
    bool modal = false;             // a modal dialog is open (base layer blocked)
    int layer = 0;                  // current drawing layer: 0 base, 1 modal
    bool animating = false;         // something wants another frame soon
    bool motion = true;             // slow transitions can be turned off in Launcher
    // popup (dropdown) state
    u32 popupId = 0;
    int popupLayer = 0;             // where it was opened: a dialog's list belongs to the dialog
    float popupT = 0;               // unfolds from 0 to 1
    Vec<KeyEvent> popupKeys;        // an open list has the keyboard to itself
    Vec<u32> popupChars;
    RectF popupAnchor, popupRect;
    Vec<Str> popupItems;
    int popupSel = -1, popupResult = -1;
    u32 popupResultId = 0;
    float popupScroll = 0;
    int popupHighlight = -1;
    bool popupVisible = false;
    // key capture
    u32 capturing = 0;
    Str captured;                   // key name captured this frame
    bool captureDone = false;
    // text editing
    int caret = 0, anchor = 0;
    u32 editing = 0;
    HWND clipboardOwner = 0;
    float caretTime = 0;
    // scroll regions
    struct Scroll { u32 id; RectF view; float* pos; float content; };
    Vec<Scroll> scrollStack;
    Vec<RectF> over;                // where last frame's notices lay: nothing beneath them is pointed at
    // keyboard focus
    struct Stop { u32 id; RectF r; int layer, region; };
    struct Region { u32 id; RectF view; float pos, content; };
    Vec<Stop> stops;                // the controls drawn this frame, in order
    Vec<Region> regions;            // and the scroll regions they are in
    int firstStop[2] = {};          // where each layer's own controls begin
    u32 key = 0;                    // the control Enter, Space and the arrows act on
    RectF keyRect;                  // where it is
    bool keySeen = false;
    bool keyNav = false;            // the keyboard was used last: the focus shows, hovering rests
    bool mouseOnly = false;         // what is drawn meanwhile isn't a stop
    u32 tabbed = 0;                 // just reached: a text field starts to type
    KeyEvent keyStep;               // a step that waits for a list to scroll
    int keyWait = 0;
    float lastX = -1, lastY = -1;
    // tooltip
    u32 tipId = 0, tipNext = 0;
    float tipT = 0;
    RectF tipRect;
    Str tipText;
    // animation values: an open-addressing table
    Vec<u32> animKeys;
    Vec<float> animVals;
    int animCount = 0;

    float px(float v) const { return v * s; }
    void begin_frame(Canvas* canvas, float dt);
    void end_frame();               // draws popups

    bool mouse_in(const RectF& r) const;
    bool hover(const RectF& r);     // respects layers, popups and scroll clipping
    bool clicked(const RectF& r, int btn = 0);
    bool press(UINT vk, bool repeat = false);   // takes a key press nobody has used yet
    bool has_key(const RectF& r) const { return keyNav && key && r.contains(keyRect.cx(), keyRect.cy()); }
    void begin_stops() { firstStop[layer ? 1 : 0] = stops.n; }   // the first Tab lands on what is drawn next
    void tip(u32 id, const RectF& r, const char* text);          // while the pointer rests on r
    void move_focus(const KeyEvent& k);
    float& anim(u32 id, int slot = 0, float init = 0);
    float approach(u32 id, int slot, float target, float speed);
    void request_frames() { animating = true; }
};
extern UI ui;

// Key names for the key-capture slot (set by the application).
extern const char* (*ui_key_name_fn)(UINT vk, LPARAM lp);
extern const char* (*ui_mouse_name_fn)(int button);

u32 ui_id(const char* s, int n = 0);
inline u32 ui_id2(u32 a, int n) { return (a ^ (u32)(n + 1) * 0x9E3779B1u) * 16777619u; }

// ---------------------------------------------------------------- widgets
// Makes a control reachable with the keyboard and draws the focus around it.
// True while it has the focus; the caller then takes the keys it wants.
void ui_split(u32 id, const RectF& r, float* at);        // the line between two pictures, for the arrow keys
bool ui_stop(u32 id, const RectF& r, float cut = 6);
// The click logic of a button, for things that draw themselves: hand cursor,
// press and release inside, Enter and Space. *hot: under the pointer or focused.
bool ui_hit(u32 id, const RectF& r, bool* hot = 0, bool enabled = true, float cut = 6);
bool ui_button(u32 id, const RectF& r, const char* label, int style = BTN_SECONDARY, bool enabled = true, int icon = 0);
bool ui_toggle(u32 id, const RectF& r, bool* v);
bool ui_slider(u32 id, const RectF& r, float* v, float minv, float maxv, float step, const char* valueText);
bool ui_segmented(u32 id, const RectF& r, const char* const* labels, int n, int* sel);
bool ui_dropdown(u32 id, const RectF& r, const Vec<Str>& items, int* sel, const char* placeholder = 0);
bool ui_textbox(u32 id, const RectF& r, Str* s, int maxLen, bool q4colors = false, const char* placeholder = 0, bool allowQuotes = false, int icon = 0);
// Key capture slot. Returns true when a key was captured (out) or cleared (out = "").
bool ui_keyslot(u32 id, const RectF& r, const char* key, Str& out);
bool ui_icon_button(u32 id, const RectF& r, int icon, const char* tip = 0);
bool ui_link(u32 id, float x, float y, const char* text, Font* f, u32 col);
bool ui_checkbox(u32 id, const RectF& r, bool* v, const char* label);
// Tabs along the top of r, over a line; the light under them slides to sel.
// Returns the one that was clicked, or -1.
int ui_tabs(u32 id, const RectF& r, const char* const* labels, int n, int sel);

// ---------------------------------------------------------------- scroll
// Content drawn between begin/end is clipped to view and offset by -*pos.
// Returns the content origin y.
float ui_scroll_begin(u32 id, const RectF& view, float* pos, float contentH);
void  ui_scroll_end();

// ---------------------------------------------------------------- drawing helpers
void ui_panel(const RectF& r, float cut = 10, u32 fill = 0, u32 stroke = 0);
void ui_section(float x, float y, float w, const char* title);    // group heading on a tab, like the game's
// Quake 4's menu chrome, drawn in code
void ui_stripes(const RectF& r, u32 col);                       // diagonal paint or vent slots
void ui_brackets(const RectF& r, float len, u32 col);             // L-shaped corner brackets
void ui_grid(const RectF& r, float step, u32 col);                // a small cross every step
void ui_badge(float x, float y, const char* text, u32 col, bool filled = false);  // returns nothing; small pill
float ui_badge_width(const char* text);
void ui_spinner(float x, float y, float r, u32 col);
void ui_icon(int icon, const RectF& r, u32 col);

enum Icon {
    IC_NONE, IC_PLAY, IC_OPTIMIZE, IC_DISPLAY, IC_GRAPHICS, IC_AUDIO, IC_CONTROLS, IC_GAMEPLAY, IC_MODS,
    IC_SETTINGS, IC_CLOSE, IC_MINIMIZE, IC_CHECK, IC_WARN, IC_ERROR, IC_INFO, IC_FOLDER, IC_CHEVRON_DOWN,
    IC_SHIELD, IC_CHIP, IC_MONITOR, IC_REFRESH, IC_ARROW_RIGHT, IC_UNDO, IC_DOT, IC_MAX,
    IC_CHEVRON_UP, IC_PLUS, IC_TRASH, IC_MAXIMIZE, IC_RESTORE, IC_HOME, IC_SEARCH, IC_PRESETS, IC_STAR, IC_REDO,
};
