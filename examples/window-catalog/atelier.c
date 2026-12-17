/* Atelier windows: a window
 * painted into its own texture of cells (tool strip, title, rule, a live
 * scope or a table, footer) by stock components laid together with the
 * Atelier painter, then moved texel by texel by the SDK's window transition
 * (TEXEL geometry) as a splat panel. Visibility, maximize, fade and the
 * rolled body run on their own tweens. */
#include "atelier.h"
#include "look_math.h"
#include "palette.h"
#include "ui.h"

#include <argand/canvas.h>
#include <argand/numeric.h>
#include <argand/panel_mesh.h>
#include <argand/paint.h>
#include <argand/shade.h>
#include <argand/widgets.h>
#include <argand/window_chrome.h>
#include <argand/window_transition.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

enum { W = 120, H = 40 };
static const char *const shape_names[12] = {"rectangle", "rounded", "ellipse", "hexagon", "diamond", "capsule",
                                            "ticket", "squircle", "petal", "wave", "cloud", "polygon"};
static const double polygon[6][2] = {{.05, .2}, {.35, 0}, {.9, .12}, {1, .8}, {.65, 1}, {0, .85}};

int atelier_shape(const char *name)
{
    for (int i = 0; i < 12; ++i) if (!strcmp(name, shape_names[i])) return i;
    return -1;
}

/* ---- Tweens and actions ---- */

typedef struct Tween { double from, to; ArgandTimeUs at, duration; } Tween;

static double tween(const Tween *t, ArgandTimeUs now)
{
    const double p = t->duration ? look_clamp((double)(now >= t->at ? now - t->at : 0) / t->duration, 0, 1) : 1;
    return t->from + (t->to - t->from) * p * p * (3 - 2 * p);
}

static void set(Tween *t, double to, ArgandTimeUs now)
{
    *t = (Tween){tween(t, now), to, now, 850000};
}

typedef struct Atelier {
    int id, source_index;
    const char *title;
    Vec3 position;
    double width, height, yaw;
    Tween visibility, maximize, fade, body;
    bool maximized;
} Atelier;

static void act(Atelier *a, AtelierAction action, ArgandTimeUs now, double fade_floor)
{
    switch (action) {
    case ATELIER_RESTORE: set(&a->visibility, 1, now); set(&a->fade, 1, now); set(&a->body, 1, now); break;
    case ATELIER_MINIMIZE: case ATELIER_CLOSE: set(&a->visibility, 0, now); break;
    case ATELIER_MAXIMIZE: set(&a->maximize, a->maximized ? 0 : 1, now); a->maximized = !a->maximized; set(&a->visibility, 1, now); break;
    case ATELIER_ROLL_UP: set(&a->body, 0, now); break;
    case ATELIER_ROLL_DOWN: set(&a->body, 1, now); break;
    case ATELIER_FADE: set(&a->fade, a->fade.to > .5 ? fade_floor : 1, now); break;
    }
}

static double maximum(double a, double b) { return a > b ? a : b; }

/* ---- The texture: stock components and the Atelier painter ---- */

static uint32_t atelier_mix(uint32_t a, uint32_t b, double t)
{
    t = look_clamp(t, 0, 1);
    uint32_t out = 0;
    for (int k = 0; k < 24; k += 8) {
        const double av = (a >> k) & 255, bv = (b >> k) & 255;
        out |= (uint32_t)look_floor(av * (1 - t) + bv * t + .5) << k;
    }
    return out;
}

static uint32_t atelier_flat(uint32_t glyph, uint32_t fg, uint32_t bg)
{
    return glyph == 0x2580 || glyph == 0x2584 || glyph == 0x258c || glyph == 0x2590 ? atelier_mix(fg, bg, .5) : bg;
}

typedef enum InkOp { INK_PUT, INK_DOT, INK_TOOLS } InkOp;
typedef struct Layer { ArgandFrame *frame; ArgandCellPoint at; InkOp op; double alpha; } Layer;
typedef struct Paint {
    const Palette *palette;
    int id;
    uint32_t height, background, ink;
    Layer layers[8];
    size_t count;
    char glyph[4];
} Paint;

static ArgandResult texture_shade(void *context, const ArgandShadeSample *s, ArgandShadeCell *out, bool *keep)
{
    Paint *p = context;
    (void)keep;
    UiCell c = {32, p->ink, atelier_mix(p->background, palette_ink(p->palette, 235 + p->id * 35),
                                          .07 + s->position.y / (double)p->height * .035)};
    for (size_t i = 0; i < p->count; ++i) {
        const Layer *l = &p->layers[i];
        const ArgandCellSize size = argand_frame_size(l->frame);
        const int32_t x = s->position.x - l->at.x, y = s->position.y - l->at.y;
        if (x < 0 || y < 0 || x >= (int32_t)size.columns || y >= (int32_t)size.rows) continue;
        ArgandCellView v;
        const ArgandResult r = argand_frame_cell(l->frame, (ArgandCellPoint){x, y}, &v);
        if (r != ARGAND_RESULT_OK) return r;
        const uint32_t g = v.glyph.count ? ui_decode(v.glyph) : 0, color = packed(v.style.foreground);
        if (l->op == INK_TOOLS && v.style.background.alpha) {
            c.glyph = 32;
            c.fg = packed(v.style.background);
            c.bg = atelier_mix(c.bg, packed(v.style.background), .22);
        }
        if (!g || (g == 32 && l->op != INK_PUT)) continue;
        if (l->op == INK_DOT && g >= 0x2800 && g <= 0x28ff) {
            if (c.glyph < 0x2800 || c.glyph > 0x28ff) { c.bg = atelier_flat(c.glyph, c.fg, c.bg); c.glyph = 0x2800; }
            c.glyph |= g - 0x2800;
            c.fg = atelier_mix(c.bg, color, l->alpha);
            continue;
        }
        const uint32_t b = atelier_flat(c.glyph, c.fg, c.bg);
        c = (UiCell){g, atelier_mix(b, color, l->alpha), b};
    }
    *out = (ArgandShadeCell){.glyph = {p->glyph, ui_encode(c.glyph, p->glyph)}, .columns = 1, .style = {.foreground = RGB(c.fg), .background = RGB(c.bg)}};
    return ARGAND_RESULT_OK;
}

static ArgandResult publish(ArgandTree *tree, ArgandCellSize size)
{
    const ArgandResult r = argand_tree_tick(tree, 0, ARGAND_MOTION_FULL);
    return r != ARGAND_RESULT_OK ? r : argand_tree_publish(tree, size);
}

static ArgandLabelStyle plain_label(uint32_t color)
{
    return (ArgandLabelStyle){.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_CLUSTER, .tab_stop = 4, .color = {.foreground = RGB(color), .background = {0}}};
}

static ArgandResult label_frame(ArgandTree **tree, const char *text, size_t n, uint32_t color, ArgandCellSize size)
{
    ArgandNodeId node;
    const ArgandLabelOptions label = {.text = {text, n}, .style = plain_label(color)};
    ArgandResult r = argand_tree_create(NULL, tree);
    if (r == ARGAND_RESULT_OK) r = argand_label_mount(*tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &label, &node);
    return r == ARGAND_RESULT_OK ? publish(*tree, size) : r;
}

/* The rule's ink walks the text hue wheel along its length. */
typedef struct RuleInk { const Palette *palette; } RuleInk;
static ArgandResult rule_ink(void *user, ArgandPaintCell *cell, bool *keep)
{
    const RuleInk *ink = user;
    (void)keep;
    cell->style.foreground = RGB(palette_ink(ink->palette, 230 + (cell->lead.x + 2) * 2));
    return ARGAND_RESULT_OK;
}

typedef struct Look { const AtelierChrome *chrome; } Look;

static ArgandResult build_texture(ArgandFrame *out, const AtelierWindow *a, ArgandTimeUs now)
{
    const Palette *palette = a->palette;
    const AtelierChrome *chrome = a->chrome;
    const bool selected = a->selected;
    const ArgandCellSize size = argand_frame_size(out);
    const uint32_t width = size.columns, height = size.rows, th = chrome->tool_height;
    ArgandTree *trees[8] = {0};
    ArgandCanvas *canvas = NULL;
    ArgandFrame *dots = NULL;
    Paint p = {palette, a->id, height, a->background, a->ink, {{0}}, 0, {0}};
    ArgandResult r = ARGAND_RESULT_OK;
    /* Four tools: the profile's order, glyphs and side. */
    const uint32_t *colors = a->tool_colors;
    static const ArgandWindowAction actions[4] = {ARGAND_WINDOW_ACTION_MINIMIZE, ARGAND_WINDOW_ACTION_MAXIMIZE,
                                                  ARGAND_WINDOW_ACTION_CUSTOM, ARGAND_WINDOW_ACTION_CLOSE};
    uint32_t glyphs[4] = {0x2013, 0x2197, 0x25cc, 0xd7};
    if (chrome->profile == 1) { glyphs[0] = '_'; glyphs[1] = 0x25a1; }
    if (chrome->profile == 2) { glyphs[0] = 0x2014; glyphs[1] = 0x25a1; glyphs[2] = 0x25d0; }
    if (chrome->profile == 3) memcpy(glyphs, chrome->glyphs, sizeof(glyphs));
    const bool left = chrome->profile == 0 || (chrome->profile == 3 && chrome->left);
    ArgandWindowControl controls[4];
    const ArgandWindowChrome tools = {.controls = controls, .count = 4, .side = left ? ARGAND_WINDOW_CHROME_LEFT : ARGAND_WINDOW_CHROME_RIGHT,
                                      .control = {chrome->tool_width, th}, .inset = 1, .placement = ARGAND_WINDOW_CHROME_TEXT_MIDDLE};
    for (int i = 0; i < 4; ++i) {
        const int act = chrome->profile == 3 ? chrome->order[i] : chrome->profile == 0 ? (i + 3) % 4 : i;
        controls[i] = (ArgandWindowControl){.action = actions[act], .glyph = argand_glyph_scalar(glyphs[act]),
                                                  .ink = {.foreground = RGB(colors[act]), .background = RGB(colors[act])}};
    }
    ArgandNodeId node;
    r = argand_tree_create(NULL, &trees[0]);
    if (r == ARGAND_RESULT_OK) r = argand_window_chrome_mount(trees[0], (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &tools, &node);
    if (r == ARGAND_RESULT_OK) r = publish(trees[0], (ArgandCellSize){width, th});
    if (r == ARGAND_RESULT_OK) p.layers[p.count++] = (Layer){(ArgandFrame *)argand_tree_frame(trees[0]), {0, 0}, INK_TOOLS, 1};
    /* Title, cut to two thirds of the width. */
    char title[192];
    snprintf(title, sizeof title, "%s%s", a->title, selected ? " / FOCUSED" : "");
    size_t n = strlen(title);
    if (n > (size_t)floor(width * .68)) n = (size_t)floor(width * .68);
    const int32_t tx = (int32_t)maximum(2, look_floor(width * .16));
    if (r == ARGAND_RESULT_OK) r = label_frame(&trees[1], title, n, palette_ink(palette, 190), (ArgandCellSize){width - (uint32_t)tx, 1});
    if (r == ARGAND_RESULT_OK) p.layers[p.count++] = (Layer){(ArgandFrame *)argand_tree_frame(trees[1]), {tx, (int32_t)th + 1}, INK_PUT, 1};
    /* A rule under the title. */
    RuleInk rule_colors = {palette};
    const ArgandRuleOptions rule = {.color = {.foreground = RGB(0xffffff), .background = {0}}};
    const ArgandPaintHook hook = {.glyph = rule_ink, .user = &rule_colors};
    if (r == ARGAND_RESULT_OK) r = argand_tree_create(NULL, &trees[2]);
    if (r == ARGAND_RESULT_OK) r = argand_rule_mount(trees[2], (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, rule, &node);
    if (r == ARGAND_RESULT_OK) r = argand_tree_set_paint_hook(trees[2], node, &hook);
    if (r == ARGAND_RESULT_OK) r = publish(trees[2], (ArgandCellSize){width - 4, 1});
    if (r == ARGAND_RESULT_OK) p.layers[p.count++] = (Layer){(ArgandFrame *)argand_tree_frame(trees[2]), {2, (int32_t)th + 3}, INK_PUT, .5};
    if (a->id == 1) {
        /* A live scope: one dot per column on a braille canvas. */
        r = r == ARGAND_RESULT_OK ? argand_canvas_create(NULL, (ArgandCellSize){width * 2, height * 4}, &canvas) : r;
        if (r == ARGAND_RESULT_OK) r = argand_canvas_clear(canvas, (ArgandRgba){0});
        for (uint32_t k = 0; r == ARGAND_RESULT_OK && k + 8 < width; ++k) {
            const double phase = k * .22 + (double)now / 1000.0 * .0013;
            const double row = th + 8 + argand_sin(phase) * 2 + argand_sin(k * .67 - phase * .6);
            const int32_t x = (int32_t)look_floor((4.0 + k) * 2 + .5), y = (int32_t)look_floor(row * 4 + .5);
            r = argand_canvas_point(canvas, (ArgandCellPoint){x, y}, (ArgandCanvasInk){.color = RGB(palette_ink(palette, 170 + k * 2)), .owner = 0, .composite = NULL});
        }
        if (r == ARGAND_RESULT_OK)
            r = argand_canvas_render_with(canvas, (ArgandCanvasRender){.sample = {.mode = ARGAND_GLYPHS_BRAILLE, .average = ARGAND_AVERAGE_LAST}, .coverage = ARGAND_COVERAGE_GEOMETRIC},
                                          NULL, &dots);
        if (r == ARGAND_RESULT_OK) p.layers[p.count++] = (Layer){dots, {0, 0}, INK_DOT, .88};
        const char *footer = "PEARL / 60 Hz PRESENTATION";
        if (r == ARGAND_RESULT_OK) r = label_frame(&trees[3], footer, strlen(footer), palette_ink(palette, 180), (ArgandCellSize){width > 4 ? width - 4 : 1, 1});
        if (r == ARGAND_RESULT_OK) p.layers[p.count++] = (Layer){(ArgandFrame *)argand_tree_frame(trees[3]), {4, (int32_t)height - 4}, INK_PUT, .9};
    } else {
        static const char *const lines[5] = {"SOURCE     STATE        RATE", "atlas      running      67/s",
                                             "iris       evidence     12/s", "pearl      synthesis    49/s",
                                             " Shared parents / one identity"};
        for (int k = 0; k < 5 && k < (int)height - 9 && r == ARGAND_RESULT_OK; ++k) {
            const size_t len = strlen(lines[k]) < width - 6 ? strlen(lines[k]) : width - 6;
            r = label_frame(&trees[3 + k], lines[k], len, palette_ink(palette, 190 + k * 17), (ArgandCellSize){width - 3, 1});
            if (r == ARGAND_RESULT_OK) p.layers[p.count++] = (Layer){(ArgandFrame *)argand_tree_frame(trees[3 + k]), {3, (int32_t)th + 6 + k}, INK_PUT, .85};
        }
    }
    ArgandSurfaceView root;
    if (r == ARGAND_RESULT_OK) r = argand_surface_root(out, &root);
    if (r == ARGAND_RESULT_OK) r = argand_surface_shade(&root, (ArgandCellRect){{0, 0}, size}, 0, ARGAND_MOTION_FULL, texture_shade, &p, 0);
    for (int i = 0; i < 8; ++i) if (trees[i]) argand_tree_destroy(trees[i]);
    if (dots) argand_frame_destroy(dots);
    if (canvas) argand_canvas_destroy(canvas);
    return r;
}

/* ---- The window: the SDK's TEXEL transition as a splat panel ---- */

ArgandResult atelier_draw_window(const UiTarget *target, const AtelierView *view, const AtelierWindow *a)
{
    const double visibility = a->visibility;
    if (visibility <= 0) return ARGAND_RESULT_OK;
    const double W = view->screen.columns, H = view->screen.rows;
    const double p = a->maximize, fade = a->fade, body = a->body;
    const double base_h = a->height / 2, base_x = a->position.x - a->width / 2 + W / 2.0;
    const double base_y = H / 2.0 - a->position.y / 2 - base_h / 2;
    const double x = base_x + (3 - base_x) * p, y = base_y + (6 - base_y) * p;
    const int width = (int)maximum(30, look_floor(a->width + (W - 6 - a->width) * p + .5));
    const int height = (int)maximum(8, look_floor(base_h + (H - 15 - base_h) * p + .5));
    if ((size_t)width * height > 7200 && (size_t)width * height > (size_t)W * H * 2) return ARGAND_RESULT_OK;
    if (H <= 11) return ARGAND_RESULT_OK;
    /* The polygon's points; fewer than three hide the body as an empty outline. */
    ArgandPoint points[ARGAND_WINDOW_POLYGON_MAX] = {{0, 0}, {0, 0}, {0, 0}};
    size_t count = a->polygon_count > ARGAND_WINDOW_POLYGON_MAX ? ARGAND_WINDOW_POLYGON_MAX : a->polygon_count;
    for (size_t i = 0; count >= 3 && i < count; ++i) points[i] = (ArgandPoint){a->polygon[i][0], a->polygon[i][1]};
    if (count < 3) count = 3;
    const ContentCamera *from = &view->camera;
    /* The window lies on the screen at (x, y), maximize pulling it to the
     * corner and turning it square, and the genie pulls it toward its dock
     * slot. The header strip is the tool strip; the body rolls up into it. */
    const ArgandWindowTransitionOptions options = {
        .set = ARGAND_WINDOW_TRANSITION_SET_OVERSHOOT | ARGAND_WINDOW_TRANSITION_SET_BEND | ARGAND_WINDOW_TRANSITION_SET_SCATTER |
               ARGAND_WINDOW_TRANSITION_SET_ALPHA | ARGAND_WINDOW_TRANSITION_SET_FADE | ARGAND_WINDOW_TRANSITION_SET_BODY,
        .geometry = ARGAND_WINDOW_GEOMETRY_TEXEL, .shape = (ArgandShape)a->shape, .overshoot = a->overshoot, .bend = a->bend,
        .scatter = a->scatter, .alpha = a->alpha, .position = {x, y, a->position.z * (1 - p)}, .yaw = a->yaw * (1 - p),
        .pitch = a->pitch * (1 - p), .roll = a->roll * (1 - p),
        .camera = {.position = {from->position.x, from->position.y, from->position.z}, .yaw = from->yaw, .pitch = from->pitch,
                   .roll = from->roll, .fov_degrees = from->fov, .near_plane = from->near_plane, .far_plane = from->far_plane,
                   .projection = ARGAND_WINDOW_PROJECTION_HORIZONTAL, .exact = view->exact, .screen = view->screen},
        .polygon = points, .polygon_count = count, .header_rows = a->chrome->tool_height, .body = body, .fade = fade,
        .clip = {{-3, 4}, {(uint32_t)W + 6, (uint32_t)H - 11}}, .anchored = a->windows > 0,
        .anchor = {a->windows > 0 ? 3 + (a->index + .5) * (W - 6) / a->windows : 0, H - 6}};
    ArgandFrame *texture;
    ArgandResult r = argand_frame_create(NULL, (ArgandCellSize){(uint32_t)width, (uint32_t)height}, &texture);
    if (r != ARGAND_RESULT_OK) return r;
    r = build_texture(texture, a, view->now);
    ArgandWindowTransition *transition = NULL;
    ArgandPanelSplat splat;
    if (r == ARGAND_RESULT_OK) r = argand_window_transition_create(NULL, a->effect, a->seed, &options, &transition);
    if (r == ARGAND_RESULT_OK)
        r = argand_window_transition_splat(transition, visibility, texture, (ArgandCellRect){{0, 0}, {(uint32_t)width, (uint32_t)height}},
                                           (ArgandCellRect){{0, 4}, {(uint32_t)W, (uint32_t)H - 7 - 4}}, &splat);
    if (r == ARGAND_RESULT_OK) r = ui_splats(target, &splat, 1);
    argand_window_transition_destroy(transition);
    argand_frame_destroy(texture);
    return r;
}

int atelier_render(ArgandFrame *screen, const char *effect_name, const AtelierChrome *chrome, int shape,
                   const AtelierStep *steps, size_t count, ArgandTimeUs now)
{
    size_t index;
    if (argand_window_transition_find(effect_name, &index) != ARGAND_RESULT_OK || shape < 0 || shape > 11) return 2;
    static Palette palette;
    if (argand_window_palette_prepare(NULL, &palette) != ARGAND_RESULT_OK) return 1;
    Atelier windows[2] = {
        {1, 0, "PEARL / signal", {-22, 4, 0}, 44, 22, 12, {1, 1, 0, 0}, {0, 0, 0, 0}, {1, 1, 0, 0}, {1, 1, 0, 0}, false},
        {2, 1, "ATLAS / flight", {24, -6, -10}, 44, 22, -15, {1, 1, 0, 0}, {0, 0, 0, 0}, {1, 1, 0, 0}, {1, 1, 0, 0}, false},
    };
    int selected = 2;
    for (size_t i = 0; i < count && steps[i].at <= now; ++i) {
        act(&windows[0], steps[i].action, steps[i].at, .16);
        if (steps[i].action == ATELIER_RESTORE || steps[i].action == ATELIER_MAXIMIZE) selected = 1;
    }
    ArgandResult r = ARGAND_RESULT_OK;
    for (int32_t y = 0; y < H && r == ARGAND_RESULT_OK; ++y)
        for (int32_t x = 0; x < W && r == ARGAND_RESULT_OK; ++x)
            r = argand_frame_set_glyph(screen, (ArgandCellPoint){x, y}, (ArgandByteView){"\xe2\x96\x80", 3}, 1,
                                       (ArgandCellStyle){.foreground = RGB(0x101319u), .background = RGB(0x101319u)}, 0);
    /* Farther windows first. */
    static const uint32_t colors[4] = {0xe9bf65, 0x7fd3ab, 0xbb9ae5, 0xef8b99};
    ArgandSurfaceView root;
    if (r == ARGAND_RESULT_OK) r = argand_surface_root(screen, &root);
    const UiTarget target = {.view = &root, .now = now};
    const AtelierView view = {.screen = {W, H}, .camera = {{0, 0, 62}, 0, 0, 0, 67, .1, 100000}, .exact = false, .now = now};
    for (int k = 1; k >= 0 && r == ARGAND_RESULT_OK; --k) {
        const Atelier *a = &windows[k];
        AtelierWindow w = {.id = a->id, .effect = effect_name, .shape = shape, .title = a->title, .selected = selected == a->id,
                           .position = a->position, .width = a->width, .height = a->height, .yaw = a->yaw, .alpha = .8,
                           .overshoot = .18, .bend = 9, .scatter = 32, .seed = 2030, .visibility = tween(&a->visibility, now),
                           .maximize = tween(&a->maximize, now), .fade = tween(&a->fade, now), .body = tween(&a->body, now),
                           .chrome = chrome, .palette = &palette, .background = 0x101319, .ink = 0xdfd8cc,
                           .polygon = polygon, .polygon_count = 6, .windows = 2, .index = a->source_index};
        memcpy(w.tool_colors, colors, sizeof colors);
        r = atelier_draw_window(&target, &view, &w);
    }
    const char *titles[2] = {windows[0].title, windows[1].title};
    if (r == ARGAND_RESULT_OK) r = ui_dock(screen, titles, 2, H);
    return r != ARGAND_RESULT_OK;
}
