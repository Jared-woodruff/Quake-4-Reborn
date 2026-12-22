// studio.cpp - compare one actual pack texture with the original before building.
#include "app/tools.h"
#include "core/fs.h"
#include "core/log.h"

static float S(float x) { return app.s * x; }
static Font* F(int face, float px) { return font_get(face, f_iround(S(px))); }

struct Studio {
    Vec<RmEntry> list;
    Vec<int> matches;
    Vec<Str> excluded;
    Str query, error;
    RmBrowser* browser = 0;
    bool busy = false, scanning = true, pending = false, skippedOnly = false;
    int selected = -1, style = 0, zoom = 1;
    int included = 0;
    u64 bytes = 0;
    float scroll = 0, split = 0.5f, after = 0;
    float panX = 0, panY = 0, anchorX = 0, anchorY = 0;
    float lightX = -0.55f, lightY = 0.55f;
    bool lit = true, sphere = false;
    float angle = 0, startAngle = 0;
    RmComparison sample;
    Vec<bool> skip;
};
static Studio st;
static RmBrowser* closing = 0;

bool studio_stopping() { return closing != 0; }

void studio_end() {
    if (st.busy && st.browser) {
        rm_cancel(st.browser);
        closing = st.browser;
    } else rm_close(st.browser);
    st = Studio();
}

void studio_reap(bool shutdown) {
    if (shutdown && st.browser) studio_end();
    if (!closing) return;
    Vec<RmEntry> list;
    RmComparison sample;
    Str error;
    if (!shutdown && !rm_poll(closing, list, sample, error)) return;
    rm_close(closing);
    closing = 0;
}

static int current() {
    return st.selected >= 0 && st.selected < st.matches.n ? st.matches[st.selected] : -1;
}

static void request(int pos) {
    if (st.busy && !st.scanning) rm_cancel(st.browser);
    if (pos != st.selected) st.panX = st.panY = 0;
    st.selected = pos;
    st.error.clear();
    st.sample = RmComparison();
    st.pending = current() >= 0;
    st.after = ui.time + (app.docs ? 0.0f : 0.16f);
    ui.request_frames();
}

static void filter() {
    st.matches.clear();
    Str query = st.query.lower().trim();
    for (int i = 0; i < st.list.n; ++i) {
        if (st.skippedOnly && !st.skip[i]) continue;
        const RmEntry& e = st.list[i];
        if (query.empty() || e.path.find(query.c()) >= 0 || str_ifind(rm_kind(e.kind), query.c())) st.matches.push(i);
    }
    st.scroll = ui.anim(ui_id("studio_list"), 1) = 0;
    st.panX = st.panY = 0;
    if (st.list.n) request(st.matches.n ? 0 : -1);
}

static void recount() {
    st.included = 0;
    st.bytes = 0;
    StrMap skip;
    for (int i = 0; i < st.excluded.n; ++i) skip.put(st.excluded[i].c(), i, false);
    st.skip.resize(st.list.n);
    for (int i = 0; i < st.list.n; ++i) {
        st.skip[i] = skip.find(st.list[i].path.c()) >= 0;
        if (!st.skip[i]) { st.included++; st.bytes += st.list[i].bytes; }
    }
}

static void toggle_skip(int i) {
    if (!st.skip[i]) st.excluded.push(st.list[i].path);
    else for (int k = st.excluded.n - 1; k >= 0; --k)
        if (st.excluded[k] == st.list[i].path) st.excluded.remove(k);
    recount();
    if (st.skippedOnly) filter();
}

void studio_begin() {
    st = Studio();
    st.style = app.rmStyle;
    st.excluded = app.rmExcluded;
    ui.focus = ui_id("studio_search");
    ui.caret = 0;
    ui.caretTime = ui.time;
    if (app.docs) {
        docs_materials(st.list);
        st.scanning = false;
        recount();
        filter();
        return;
    }
    if (const char* why = app_remaster_blocked()) { st.scanning = false; st.error = why; return; }
    RemasterOptions o = app_remaster_options(false);
    o.workDir = q4r_paths().dir;
    st.browser = rm_browse(o);
    if (!st.browser) { st.scanning = false; st.error = "Could not start the texture scan."; }
    else st.busy = true;
}

static void update_preview() {
    if (st.busy) {
        RmComparison next;
        Str error;
        if (rm_poll(st.browser, st.list, next, error)) {
            st.busy = false;
            if (st.scanning) {
                st.scanning = false;
                st.error = error;
                recount();
                filter();
            } else if (!st.pending && current() == next.index && st.style == next.style) {
                st.error = error;
                if (!error.empty()) log_write("Material Studio: %s", error.c());
                else st.sample = mv(next);
            }
        }
    }
    if (st.pending && !st.busy && ui.time >= st.after && current() >= 0) {
        st.pending = false;
        if (app.docs) docs_material_preview(st.list[current()], current(), st.style, st.sample);
        else if (rm_preview(st.browser, current(), st.style)) st.busy = true;
        else st.error = "Could not start this preview.";
    }
    if (st.busy || st.pending) ui.request_frames();
}

static void list_view(const RectF& v) {
    Canvas& c = app.canvas;
    float rh = S(48);
    if (!st.matches.n) {
        const char* msg = st.scanning ? "Reading the archives..." : !st.list.n ? "No textures available" :
                          st.skippedOnly ? "No skipped matches" : "No matching textures";
        draw_text_in(c, F(FACE_BODY, 17), v, msg, th::textDim, ALIGN_CENTER);
        return;
    }
    for (int i = 0; i < ui.in.keys.n; i++) {
        const KeyEvent& k = ui.in.keys[i];
        if (!k.down) continue;
        int d = k.vk == VK_UP ? -1 : k.vk == VK_DOWN ? 1 : k.vk == VK_PRIOR ? -6 : k.vk == VK_NEXT ? 6 : 0;
        if (d) {
            ui.in.keys[i].down = false;
            int pos = rt_clamp(st.selected + d, 0, st.matches.n - 1);
            if (pos != st.selected) request(pos);
            st.scroll = ui.anim(ui_id("studio_list"), 1) = rt_clamp(st.scroll, rh * (pos - 5), rh * pos);
        }
    }
    float start = ui_scroll_begin(ui_id("studio_list"), v, &st.scroll, rh * st.matches.n);
    int first = rt_max(0, f_ifloor((v.y - start) / rh));
    for (int i = first; i < st.matches.n; i++) {
        float y = start + rh * i;
        if (y >= v.b()) break;
        int idx = st.matches[i];
        const RmEntry& e = st.list[idx];
        RectF row(v.x, y, v.w - S(11), rh);
        bool hot = ui.hover(row), sel = i == st.selected;
        if (hot) {
            ui.cursor = 1;
            if (ui.in.pressed[0] && !sel) request(i);
        }
        if (hot || sel) c.fill_chamfer(row.inset(0,S(1)), S(6), col_alpha(th::accent, sel ? 0.13f : 0.06f));
        if (sel) c.fill_rect(RectF(row.x, y + S(6), S(3), rh - S(12)), th::accent);
        Font* f = F(FACE_BOLD, 16);
        Str name = e.path.sub(e.path.rfind_char('/') + 1);
        draw_text_in(c, f, RectF(row.x + S(12), y + S(2), row.w - S(21), S(24)),
                     text_ellipsize(f, name.c(), row.w - S(21)).c(), sel ? th::accentHi : th::text);
        RectF meta(row.x + S(12), y + S(24), row.w - S(22), S(20));
        draw_text_in(c, F(FACE_BODY, 14), meta, rm_kind(e.kind), th::textDim);
        Str size = st.skip[idx] ? Str("SKIPPED") : Str::fmt("%d \xC3\x97 %d", e.w, e.h);
        draw_text_in(c, F(FACE_MONO, 12), meta, size.c(), st.skip[idx] ? th::warn : th::textFaint, ALIGN_RIGHT);
        c.fill_rect(RectF(meta.x, row.b() - 1, meta.w, 1), th::line);
    }
    ui_scroll_end();
}

// Relight the visible pixels of a tangent-space normal map. Only the viewer
// receives this neutral grey material. The pack still holds XYZ normals.
static void light_surface(Canvas& c, const RectF& dst) {
    RectF r = rect_intersect(dst, c.clip_rect());
    float x = st.lightX, y = st.lightY, z = 0.56f;
    float inv = 1 / f_sqrt(x*x + y*y + z*z);
    x *= inv; y *= inv; z *= inv;
    float hz = z + 1;
    float hi = 1 / f_sqrt(x*x + y*y + hz*hz);
    int x0 = f_iround(r.x), x1 = f_iround(r.r()), y0 = f_iround(r.y), y1 = f_iround(r.b());
    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
        u32& p = c.px[j*c.w+i];
        float nx = (col_r(p) - 128) / 127.0f, ny = (col_g(p) - 128) / 127.0f, nz = (col_b(p) - 128) / 127.0f;
        float diffuse = rt_max(0.0f, x*nx + y*ny + z*nz);
        float spec = f_clamp01((x*nx + y*ny + hz*nz)*hi);
        spec *= spec; spec *= spec; spec *= spec; spec *= spec; spec *= spec;
        int v = rt_min(255, f_iround(25 + diffuse*148 + spec*75));
        p = rgba(v, v, v);
    }
}

// Two identical orthographic spheres make slope changes visible under the same
// moving key light. Longitude rotates around Y. X and Y of the normal map
// follow the tangent and bitangent rather than the screen axes.
static void spheres(Canvas& c, const RectF& view, int kind) {
    u32 turn = ui_id("studio_turn");
    if (ui.hover(view)) {
        ui.cursor = 3;
        if (ui.in.pressed[0]) {
            ui.active = turn;
            st.anchorX = ui.in.mx;
            st.startAngle = st.angle;
        } else if (ui.active != turn) {
            st.lightX = (ui.in.mx - view.cx())*2/view.w;
            st.lightY = (view.cy() - ui.in.my)*2/view.h;
        }
    }
    if (ui.active == turn) {
        st.angle = st.startAngle + (ui.in.mx - st.anchorX) / view.w;
        st.angle -= f_floor(st.angle);
        if (!ui.in.down[0]) ui.active = 0;
    }
    if (ui.hover(view) && ui.in.dbl) { st.angle = 0; st.lightX = -0.55f; st.lightY = 0.55f; ui.active = 0; }
    if (ui_stop(turn, view, 0)) {                  // the arrow keys turn them as well
        if (ui.press(VK_LEFT, true)) st.angle -= 0.02f;
        if (ui.press(VK_RIGHT, true)) st.angle += 0.02f;
        st.angle -= f_floor(st.angle);
    }

    float lx = st.lightX, ly = st.lightY, lz = 0.62f;
    float inv = 1 / f_sqrt(lx*lx + ly*ly + lz*lz);
    lx *= inv; ly *= inv; lz *= inv;
    float hlen = 1 / f_sqrt(2 + 2*lz);
    // Limit software rasterisation on high-DPI displays.
    int radius = rt_clamp(f_iround(view.h * 0.39f), 32, 180);
    float scale = 1.0f / radius;
    Image ball;
    ball.alloc(radius*2, radius*2);
    float d = view.h * 0.78f;
    c.push_clip(view);
    c.fill_rect(RectF(view.cx(),view.y,1,view.h),th::line);
    for (int side = 0; side < 2; ++side) {
        const Image& tex = side ? st.sample.result : st.sample.original;
        for (int j = 0; j < ball.h; j++) {
            float y = (radius - j - 0.5f)*scale;
            float radial = f_sqrt(rt_max(0.0f, 1-y*y));
            float v = 0.5f - f_atan2(y,radial) / PI_F;
            const u32* row = tex.row(rt_clamp(f_itrunc(v*tex.h),0,tex.h-1));
            for (int i = 0; i < ball.w; i++) {
                u32& pixel = ball.row(j)[i];
                float x = (i-radius+0.5f)*scale, q = 1-x*x-y*y;
                if (q <= 0) { pixel = 0; continue; }
                float z = f_sqrt(q);
                float u = 0.5f + f_atan2(x,z) / (2*PI_F) - st.angle;
                u -= f_floor(u);
                u32 p = row[rt_min(tex.w-1,f_itrunc(u*tex.w))];
                float nx = x, ny = y, nz = z;
                if (kind == MAT_NORMAL) {
                    float a = (col_r(p)-128)/127.0f, b = (col_g(p)-128)/127.0f, t = (col_b(p)-128)/127.0f;
                    nx = (a*z - b*x*y) / radial + t*x;
                    ny = b*radial + t*y;
                    nz = (-a*x - b*z*y) / radial + t*z;
                    p = rgba(156,162,158);
                }
                float dot = nx*lx + ny*ly + nz*lz;
                float spec = f_clamp01((dot+nz)*hlen);
                spec *= spec; spec *= spec; spec *= spec; spec *= spec; spec *= spec;
                float gloss = kind == MAT_SPECULAR ? col_g(p)*0.92f : kind == MAT_NORMAL ? 98.0f : 32.0f;
                if (kind == MAT_SPECULAR) p = rgba(85,94,100);
                float k = 0.18f + 0.92f*f_clamp01(dot);
                float highlight = gloss*spec + 18*(1-z)*(1-z);
                pixel = rgba(rt_min(255,f_iround(col_r(p)*k + highlight)),
                             rt_min(255,f_iround(col_g(p)*k + highlight)),
                             rt_min(255,f_iround(col_b(p)*k + highlight)), col_a(p));
            }
        }
        float cx = view.x + (side ? 0.75f : 0.25f)*view.w;
        float cy = view.cy()+S(10);
        c.stroke_circle(cx,cy,d/2+S(5),1,col_alpha(side ? th::accent : th::textDim,0.36f));
        c.blit_scaled(ball,RectF(cx-d/2,cy-d/2,d,d));
    }
    c.pop_clip();
}

static void compare(const RectF& v) {
    Canvas& c = app.canvas;
    c.fill_rect(v, rgba(8, 11, 10));
    ui_grid(v, S(22), col_alpha(th::textDim, 0.16f));
    c.stroke_rect(v, 1, th::lineStrong);
    int idx = current();
    if (!st.error.empty()) {
        Font* f = F(FACE_BODY, 16);
        Vec<Str> lines;
        text_wrap(f, st.error.c(), v.w - S(52), lines);
        int n = rt_min(5, lines.n);
        for (int i = 0; i < n; i++)
            draw_text_in(c, f, v.offset(0,S(24)*(i - (n-1)*0.5f) - S(14)), text_ellipsize(f, lines[i].c(), v.w-S(42)).c(), th::warn, ALIGN_CENTER);
        if (idx >= 0 && ui_button(ui_id("studio_retry"), RectF(v.cx()-S(60), v.b()-S(62), S(120), S(35)), "Retry", BTN_SECONDARY, true, IC_REFRESH))
            request(st.selected);
        return;
    }
    if (idx < 0 || !st.sample.result.ok()) {
        if (st.busy || st.pending) ui_spinner(v.cx(), v.cy()-S(20), S(14), th::accent);
        const char* text = st.scanning ? "Reading Quake 4 textures" : idx < 0 ? "Choose a texture to compare" :
                            app.rmAI ? "Building the AI preview" : "Encoding the preview";
        draw_text_in(c, F(FACE_BODY,17), v.offset(0,S(18)), text, th::textDim, ALIGN_CENTER);
        return;
    }
    const Image& im = st.sample.result;
    if (st.sphere) {
        spheres(c,v,st.list[idx].kind);
        draw_text_in(c,F(FACE_MONO,14),RectF(v.x,v.y+S(5),v.w/2,S(22)),"ORIGINAL",th::textDim,ALIGN_CENTER);
        draw_text_in(c,F(FACE_MONO,14),RectF(v.cx(),v.y+S(5),v.w/2,S(22)),"REMASTER",th::accentHi,ALIGN_CENTER);
        return;
    }
    bool light = st.list[idx].kind == MAT_NORMAL && st.lit;
    bool hover = ui.hover(v);
    if (hover && ui.in.wheel) {
        st.zoom = rt_clamp(st.zoom + (ui.in.wheel > 0 ? 1 : -1), 0, 3);
        ui.in.wheel = 0;
    }
    float k = rt_min(v.w/im.w, v.h/im.h) * (1 << st.zoom);
    float w = im.w*k, h = im.h*k;
    float ax = rt_max(0.0f,(w-v.w)*0.5f), ay = rt_max(0.0f,(h-v.h)*0.5f);
    u32 split = ui_id("studio_split"), pan = ui_id("studio_pan");
    if (hover && ui.in.pressed[1]) {
        ui.active = pan;
        st.anchorX = ui.in.mx - st.panX;
        st.anchorY = ui.in.my - st.panY;
    }
    if (ui.active == pan) {
        if (ui.in.down[1]) { st.panX = ui.in.mx - st.anchorX; st.panY = ui.in.my - st.anchorY; }
        else ui.active = 0;
    }
    st.panX = rt_clamp(st.panX, -ax, ax);
    st.panY = rt_clamp(st.panY, -ay, ay);
    RectF dst(v.cx()-w/2+st.panX, v.cy()-h/2+st.panY, w, h);
    if (hover && ui.in.pressed[0]) ui.active = split;
    if (hover || ui.active == split) ui.cursor = 3;
    if (ui.active == split) {
        st.split = f_clamp01((ui.in.mx-v.x)/v.w);
        if (!ui.in.down[0]) ui.active = 0;
    }
    if (hover && ui.in.dbl) { st.split = 0.5f; st.panX = st.panY = 0; st.zoom = 0; ui.active = 0; }
    ui_split(split, v, &st.split);
    if (light && hover && ui.active != pan && ui.active != split) {
        st.lightX = (ui.in.mx-v.cx())*2/v.w;
        st.lightY = (v.cy()-ui.in.my)*2/v.h;
    }
    float sx = f_floor(v.x+st.split*v.w);
    c.push_clip(v);
    for (int side = 0; side < 2; side++) {
        RectF half = side ? RectF(sx,v.y,v.r()-sx,v.h) : RectF(v.x,v.y,sx-v.x,v.h);
        if (half.w <= 0) continue;
        c.push_clip(half);
        const Image& src = side ? im : st.sample.original;
        c.blit_scaled(src, dst);
        if (light) light_surface(c,dst);
        c.pop_clip();
    }
    c.fill_grad_v(RectF(v.x, v.y, v.w, S(62)), rgba(3,6,5,205), rgba(3,6,5,0));
    for (int side = 0; side < 2; ++side) {
        const Image& src = side ? im : st.sample.original;
        Str text = Str::fmt("%s   %d x %d", side ? "REMASTER" : "ORIGINAL",src.w,src.h);
        draw_text_in(c,F(FACE_MONO,14),RectF(v.x+S(16),v.y+S(8),v.w-S(32),S(22)),text.c(),side ? th::accentHi : th::text,side ? ALIGN_RIGHT : ALIGN_LEFT);
    }
    c.fill_rect(RectF(sx, v.y, S(2), v.h), th::accent);
    c.fill_circle(sx, v.cy(), S(15), th::accent);
    for (int d = -1; d <= 1; d += 2) for (int j = -1; j <= 1; j += 2)
        c.line(sx+S(8)*d,v.cy(),sx+S(4)*d,v.cy()+j*S(4),S(2),th::bg);
    c.pop_clip();
    ui_brackets(v, S(12), col_alpha(th::accent, 0.65f));
}

void draw_studio(const RectF& r) {
    for (int i = 0; i < ui.in.keys.n; ++i) if (ui.in.keys[i].down && ui.in.keys[i].vk == VK_ESCAPE) { close_tool(); return; }
    update_preview();
    Canvas& c = app.canvas;
    float x = r.x + S(28), y = r.y + S(82), w = S(282);
    float x2 = x + w + S(22), w2 = r.r()-S(28)-x2;
    Str group = Str::fmt("%s   /   %dx   /   %s", rm_preset(app.rmPreset).label, app.rmScale, app.rmAI ? "Real-ESRGAN" : "Local");
    draw_text_in(c,F(FACE_MONO,14),RectF(x,r.y+S(5),r.w-S(180),S(58)),group.upper().c(),th::textDim,ALIGN_RIGHT);

    RectF bar(x,y,w,S(36));
    if (!st.query.empty()) {
        RectF clear = bar.cut_right(S(34));
        if (ui_icon_button(ui_id("studio_clear"), clear, IC_CLOSE)) { st.query.clear(); ui.caret = ui.anchor = 0; filter(); }
    }
    u32 search = ui_id("studio_search");       // typing always searches, unless Tab has moved on
    bool typing = !ui.keyNav || !ui.key || ui.key == search;
    if (typing) ui.focus = search;
    if (ui_textbox(search, bar, &st.query, 100, false, "Search by name or type...", false, IC_SEARCH)) filter();
    if (typing && ui.key != search) ui.focus = search;
    RectF view(x, y+S(45),w,S(288));
    list_view(view);
    int idx = current();
    RectF counts(x,view.b()+S(6),w,S(36));
    Str skipped = Str::fmt("Skipped  %d",st.list.n-st.included);
    if (ui_button(ui_id("studio_skipped"),counts.cut_right(S(122)),skipped.c(),st.skippedOnly?BTN_PRIMARY:BTN_GHOST)) {
        st.skippedOnly = !st.skippedOnly;
        filter();
        idx = current();
    }
    Str count = Str::fmt("%d %s",st.matches.n,st.matches.n == 1 ? "match" : "matches");
    draw_text_in(c,F(FACE_BODY,16),counts,count.c(),th::textDim);

    RectF v(x2,y,w2,S(288));
    compare(v);
    RectF controls(x2,v.b()+S(10),w2,S(34));
    bool normal = idx >= 0 && st.list[idx].kind == MAT_NORMAL;
    const char* views[] = {"Flat", "Lit", "Sphere"};
    const char* basic[] = {"Flat", "Sphere"};
    int mode = st.sphere ? (normal ? 2 : 1) : (normal && st.lit ? 1 : 0);
    if (ui_segmented(ui_id("studio_view"),controls.cut_left(S(202)),normal ? views : basic, normal ? 3 : 2,&mode)) {
        st.sphere = mode == (normal ? 2 : 1);
        if (normal && !st.sphere) st.lit = mode == 1;
    }
    if (idx >= 0) {
        RectF skip = controls.cut_right(S(164));
        if (ui_button(ui_id("studio_skip"),skip,st.skip[idx]?"Include texture":"Skip texture",BTN_SECONDARY,true,st.skip[idx]?IC_PLUS:IC_CLOSE)) {
            toggle_skip(idx);
            idx = current();
        }
    }
    if (st.sphere) {
        if (ui_button(ui_id("studio_reset"),controls.inset(S(16),0),"Reset view",BTN_GHOST,true,IC_REFRESH)) {
            st.angle = 0;
            st.lightX = -0.55f;
            st.lightY = 0.55f;
        }
    } else {
        const char* zoom[] = {"Fit", "2x", "4x", "8x"};
        ui_segmented(ui_id("studio_zoom"),controls.inset(S(12),0),zoom,4,&st.zoom);
    }
    RectF path(x2,controls.b()+S(6),w2,S(24));
    Font* pf = F(FACE_MONO,13);
    if (idx >= 0) {
        RectF file = path;
        if (st.sample.memory) {
            RectF estimate = file.cut_right(S(136));
            Str memory = Str("~") + pack_size_text(st.sample.memory) + " VRAM";
            draw_text_in(c,pf,estimate,memory.c(),th::textDim,ALIGN_RIGHT);
        }
        draw_text_in(c,pf,file,text_ellipsize(pf,st.list[idx].path.c(),file.w).c(),th::textDim);
    }
    draw_text_in(c,F(FACE_BODY,15),path.offset(0,S(22)),
        st.sphere ? "Drag to rotate both samples. Move the mouse to change the light." :
        normal && st.lit ? "Move to light the surface. Drag to compare. Right-drag to pan." :
        "Drag to compare. Scroll to zoom. Right-drag to pan. Double-click to reset.",th::textFaint);

    float fy = r.b()-S(68);
    c.fill_rect(RectF(x,fy-S(16),r.w-S(56),1),th::line);
    RectF foot(x,fy,r.w-S(56),S(40));
    const char* looks[] = {rm_style(0),rm_style(1),rm_style(2)};
    if (ui_segmented(ui_id("studio_look"),foot.cut_left(S(288)),looks,3,&st.style) && idx >= 0) request(st.selected);
    RectF apply = foot.cut_right(S(143));
    foot.w -= S(10);
    if (ui_button(ui_id("studio_cancel"),foot.cut_right(S(96)),"Cancel",BTN_GHOST)) { close_tool(); return; }
    if (ui_button(ui_id("studio_apply"),apply,"Apply",BTN_PRIMARY,st.included>0,IC_CHECK)) {
        app.rmStyle = st.style;
        app.rmExcluded = st.excluded;
        close_tool();
        if (app_save_options()) app_toast("Remaster options saved", th::good);
        return;
    }
    RectF stats = foot.inset(S(24),0);
    unsigned kb = (unsigned)((st.bytes+1023)>>10);
    Str size = kb >= 1024*1024 ? pack_size_text(st.bytes) :
               kb >= 1024 ? Str::fmt("%.1f MB", (double)kb/1024.0) : Str::fmt("%u KB",kb);
    Str estimate = Str::fmt("%d textures   /   ~%s", st.included, size.c());
    draw_text_in(c,F(FACE_BOLD,16),stats.offset(0,-S(10)),st.scanning ? "Scanning..." : estimate.c(),th::text);
    draw_text_in(c,F(FACE_BODY,14),stats.offset(0,S(11)),app.docs ? "Illustrative sample" : "Estimated pack size",th::textFaint);
}
