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
bool tool_modal();
void engine_begin();
enum OqPage { OQ_MAIN_PAGE, OQ_ADVANCED_PAGE, OQ_PACK_PAGE };
void open_oq_settings(OqPage page = OQ_MAIN_PAGE);
void engine_tick();
void engine_end();
void engine_show_packs();
void draw_engine(const RectF& r);
void atmosphere_begin();
void atmosphere_end();
void draw_atmosphere(const RectF& r);
void studio_begin();
void studio_end();
void studio_reap(bool shutdown);
bool studio_stopping();
void draw_studio(const RectF& r);
void draw_find(const RectF& r);
void draw_shortcuts(const RectF& r);
void draw_presets(const RectF& r);
void draw_tool_links(float top, float width, float height);
const char* mode_name(int mode);
Str rate_label(int hz);
void docs_materials(Vec<RmEntry>& list);
void docs_material_preview(const RmEntry& entry, int index, int style, RmComparison& sample);
