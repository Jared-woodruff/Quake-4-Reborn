// tools.h - profile history, Find and named presets.
#pragma once
#include "app/app.h"

struct Setup {
    Profile profile;
    bool borderless = false;
};

struct SavedPreset {
    int slot = 0;
    Str name;
    Setup setup;
};
Str encode_preset(const SavedPreset& p);
bool decode_preset(const Str& data, SavedPreset& p);

Setup current_setup();
Setup resolve_setup(const Setup& from, const Setup& saved, bool includeKeys);
void use_setup(const Setup& next, const char* description);
void history_reset();
void history_frame();
void history_record(const char* description, u32 edit);
void history_step(int delta);
bool history_visible();
RectF history_rect();
void draw_history();

void open_tool(int modal);
void close_tool();
void find_begin();
void presets_begin();
void draw_find(const RectF& r);
void draw_shortcuts(const RectF& r);
void draw_presets(const RectF& r);
void draw_tool_links(float top, float width, float height);
const char* mode_name(int mode);
Str rate_label(int hz);
