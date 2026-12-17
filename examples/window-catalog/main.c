/* Window Catalog: window transitions, backdrops, chrome and modal layers,
 * drawn with the stock SDK. The transitions, backgrounds, palette and glass
 * are the SDK's (<argand/window_transition.h>,
 * <argand/window_background.h>); the screens, scripts and chrome glyphs
 * are this example's.
 *
 *   window_catalog transition <name> <native|source> <enter|exit> <time_us> [axis|posed|pair] [--dump PATH]
 *   window_catalog background <style> <time_us> [half|vertical|braille|cell] [--dump PATH]
 *   window_catalog chrome <mac|windows|gnome|custom> <width> <height> [left|right ORDER GLYPHS] [--dump PATH]
 *   window_catalog modal <time_us> [--dump PATH]
 *   window_catalog atelier <transition> <script> <time_us> [mac|windows|gnome|custom] [shape]
 *                          [tool_width tool_height left|right ORDER GLYPHS] [--dump PATH]
 *   window_catalog atlas <time_us> [--dump PATH]
 *   window_catalog content <transition> <minimize-restore|maximize|roll|read> <time_us> [shape [flat|sine]] [--dump PATH]
 *
 * A transition draws one 30 x 14 window carrying a 24 x 10 texture, seen
 * from 40 units by a 60 degree camera on an 80 x 30 screen, entering or
 * leaving over one second: the SDK's stock window transition by name, drawn
 * as the panel mesh it fills (formula, camera, pose and blend).
 */
#include "look_math.h"
#include "atlas.h"
#include "content.h"
#include "atelier.h"
#include "ui.h"

#include <argand/panel_mesh.h>
#include <argand/modal.h>
#include <argand/present.h>
#include <argand/widgets.h>
#include <argand/window.h>
#include <argand/window_chrome.h>
#include <argand/window_transition.h>
#include <argand/window_background.h>
#include <argand/window_background_warp.h>
#include <argand/shade.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Every operation rounds separately. */
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})

static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 32;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}

static size_t encode(uint32_t c, char out[4])
{
    if (c < 0x80) { out[0] = (char)c; return 1; }
    if (c < 0x800) { out[0] = (char)(0xc0 | (c >> 6)); out[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) {
        out[0] = (char)(0xe0 | (c >> 12)); out[1] = (char)(0x80 | ((c >> 6) & 63)); out[2] = (char)(0x80 | (c & 63));
        return 3;
    }
    out[0] = (char)(0xf0 | (c >> 18)); out[1] = (char)(0x80 | ((c >> 12) & 63));
    out[2] = (char)(0x80 | ((c >> 6) & 63)); out[3] = (char)(0x80 | (c & 63));
    return 4;
}

static ArgandResult put(ArgandFrame *frame, int32_t x, int32_t y, uint32_t scalar, uint32_t fg, uint32_t bg)
{
    char bytes[4];
    const size_t n = encode(scalar, bytes);
    return argand_frame_set_glyph(frame, (ArgandCellPoint){x, y}, (ArgandByteView){bytes, n}, 1,
                                  (ArgandCellStyle){.foreground = RGB(fg), .background = RGB(bg)}, 0);
}

static int failed(ArgandResult result, const char *what)
{
    if (result != ARGAND_RESULT_OK) fprintf(stderr, "window_catalog: %s failed (%d)\n", what, (int)result);
    return result != ARGAND_RESULT_OK;
}

/* ---- The screen: half-block backdrop, window dock. ---- */

enum { SCREEN_W = 80, SCREEN_H = 30 };
static const uint32_t backdrop = 0x101319u;

static ArgandResult paint_backdrop(ArgandFrame *frame)
{
    const ArgandCellSize size = argand_frame_size(frame);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            const ArgandResult result = put(frame, x, y, 0x2580, backdrop, backdrop);
            if (result != ARGAND_RESULT_OK) return result;
        }
    return ARGAND_RESULT_OK;
}

/* One dock slot per untitled window: 18 x 2 tabs two rows above the bottom. */
static ArgandResult paint_dock(const ArgandSurfaceView *root, int slot)
{
    static const ArgandByteView lines[] = {{"", 0}, {"F6: full reader", 15}};
    static const ArgandRgba ink[] = {RGB(0xbad9cdu), RGB(0x8ba5b0u)};
    const ArgandWindowGlass tab = {.color = RGB(0x1b2830u), .alpha = .95, .lines = lines, .ink = ink, .line_count = 2, .indent = 1};
    return argand_surface_shade(root, (ArgandCellRect){{2 + slot * 19, SCREEN_H - 2}, {18, 2}}, 0, ARGAND_MOTION_FULL,
                                argand_window_glass_shade, (void *)&tab, 0);
}

/* ---- Transitions ---- */

enum { TEXTURE_W = 24, TEXTURE_H = 10 };

/* The texture every transition carries: varied glyphs, colors and blank texels. */
static ArgandResult paint_texture(ArgandFrame *frame)
{
    for (int32_t y = 0; y < TEXTURE_H; ++y)
        for (int32_t x = 0; x < TEXTURE_W; ++x) {
            uint32_t g;
            const bool top = y == 0, low = y == TEXTURE_H - 1, left = x == 0, right = x == TEXTURE_W - 1;
            if ((top || low) && (left || right)) g = top ? (left ? 0x250c : 0x2510) : (left ? 0x2514 : 0x2518);
            else if (top || low) g = 0x2500;
            else if (left || right) g = 0x2502;
            else if ((x + 2 * y) % 7 == 0) g = 32;
            else g = 65 + (uint32_t)(x * 7 + y * 3) % 26;
            const uint32_t fg = ((200u + (uint32_t)(x * 5 % 56)) << 16) | ((180u + (uint32_t)(y * 9 % 76)) << 8) |
                                (150u + (uint32_t)(x * y % 100));
            const uint32_t bg = ((32u + (uint32_t)x * 4) << 16) | ((48u + (uint32_t)y * 6) << 8) |
                                (64u + (uint32_t)(x + y) * 3);
            const ArgandResult result = put(frame, x, y, g, fg, bg);
            if (result != ARGAND_RESULT_OK) return result;
        }
    return ARGAND_RESULT_OK;
}

/* Where the windows sit: on the camera axis, or posed in 3D under a
 * pitched camera, optionally with a second still window farther back. */
typedef struct Scene {
    const char *name;
    Vec3 camera;
    double camera_pitch;
    Vec3 window;
    double yaw, pitch, roll;
    bool second;
    Vec3 second_window;
    double second_yaw, second_pitch, second_roll;
} Scene;

static const Scene scenes[] = {
    {"axis", {0, 0, 40}, 0, {0, 0, 0}, 0, 0, 0, false, {0, 0, 0}, 0, 0, 0},
    {"posed", {0, 12, 48}, -9, {6, 2, -4}, 25, -10, 5, false, {0, 0, 0}, 0, 0, 0},
    {"pair", {0, 12, 48}, -9, {6, 2, -4}, 25, -10, 5, true, {-6, 6, -14}, -30, 8, -4},
};

/* A stock 30 x 14 window posed in the scene, under the scene's camera:
 * 60 degrees across the screen's height. */
static ArgandResult scene_window(const char *name, bool source, const Scene *scene, bool second, ArgandWindowTransition **out)
{
    const ArgandWindowTransitionOptions o = {
        .geometry = source ? ARGAND_WINDOW_GEOMETRY_SOURCE : ARGAND_WINDOW_GEOMETRY_NATIVE,
        .position = second ? (ArgandVec3){scene->second_window.x, scene->second_window.y, scene->second_window.z}
                           : (ArgandVec3){scene->window.x, scene->window.y, scene->window.z},
        .yaw = second ? scene->second_yaw : scene->yaw, .pitch = second ? scene->second_pitch : scene->pitch,
        .roll = second ? scene->second_roll : scene->roll,
        .camera = {.position = {scene->camera.x, scene->camera.y, scene->camera.z}, .pitch = scene->camera_pitch,
                   .fov_degrees = 60, .projection = ARGAND_WINDOW_PROJECTION_VERTICAL}};
    return argand_window_transition_create(NULL, name, 2030, &o, out);
}

static int run_transition(ArgandFrame *screen, int argc, char **argv)
{
    if (argc < 6) return 2;
    size_t index;
    const bool known = argand_window_transition_find(argv[2], &index) == ARGAND_RESULT_OK;
    const bool source = !strcmp(argv[3], "source"), enter = !strcmp(argv[4], "enter");
    const Scene *scene = &scenes[0];
    if (argc >= 7) {
        scene = NULL;
        for (size_t i = 0; i < sizeof(scenes) / sizeof(*scenes); ++i)
            if (!strcmp(argv[6], scenes[i].name)) scene = &scenes[i];
    }
    if (!known || !scene || (!source && strcmp(argv[3], "native")) || (!enter && strcmp(argv[4], "exit"))) return 2;
    const double t = look_clamp(strtod(argv[5], NULL) / 1e6, 0, 1), eased = t * t * (3 - 2 * t);
    const double visibility = enter ? eased : 1 - eased;

    ArgandWindowTransition *moving = NULL, *still = NULL;
    ArgandFrame *texture = NULL;
    ArgandSurfaceView root;
    if (failed(paint_backdrop(screen), "backdrop") ||
        failed(scene_window(argv[2], source, scene, false, &moving), "transition") ||
        failed(scene_window("glass-dissolve", source, scene, true, &still), "transition") ||
        failed(argand_frame_create(NULL, (ArgandCellSize){TEXTURE_W, TEXTURE_H}, &texture), "texture")) {
        argand_window_transition_destroy(moving);
        argand_window_transition_destroy(still);
        return 1;
    }
    int status = failed(paint_texture(texture), "texture") || failed(argand_surface_root(screen, &root), "root");
    /* Windows draw far to near along the camera's view, sharing one depth buffer. */
    Vec3 right, up, forward;
    look_basis(0, scene->camera_pitch, 0, &right, &up, &forward);
    const double near_depth = v3_dot(v3_sub(scene->window, scene->camera), forward);
    const double far_depth = v3_dot(v3_sub(scene->second_window, scene->camera), forward);
    const ArgandCellRect region = {{0, 0}, {TEXTURE_W, TEXTURE_H}}, viewport = {{0, 0}, {SCREEN_W, SCREEN_H}};
    ArgandPanelMesh meshes[2];
    size_t count = 0;
    if (!status && scene->second && far_depth > near_depth)
        status = failed(argand_window_transition_mesh(still, 1, texture, region, viewport, &meshes[count++]), "mesh");
    if (!status && visibility >= .001)
        status = failed(argand_window_transition_mesh(moving, visibility, texture, region, viewport, &meshes[count++]), "mesh");
    if (!status && scene->second && far_depth <= near_depth)
        status = failed(argand_window_transition_mesh(still, 1, texture, region, viewport, &meshes[count++]), "mesh");
    if (!status && count) {
        static double depth_values[SCREEN_W * SCREEN_H];
        for (size_t i = 0; i < SCREEN_W * SCREEN_H; ++i) depth_values[i] = INFINITY;
        ArgandMeshDepth depth = {.values = depth_values, .count = SCREEN_W * SCREEN_H, .tolerance = .001};
        status = failed(argand_surface_project_meshes(&root, meshes, count, &depth), "mesh");
    }
    for (int tab = 0; !status && tab < (scene->second ? 2 : 1); ++tab) status = failed(paint_dock(&root, tab), "dock");
    argand_frame_destroy(texture);
    argand_window_transition_destroy(moving);
    argand_window_transition_destroy(still);
    return status;
}

/* ---- Backdrops ---- */

static int copy_frame(const ArgandFrame *frame, ArgandFrame **screen)
{
    ArgandSurfaceView root;
    const ArgandSurfaceLayer copy = {.source = frame, .region = {{0, 0}, argand_frame_size(frame)}, .opacity = 1};
    return failed(argand_frame_create(NULL, argand_frame_size(frame), screen), "screen") ||
           failed(argand_surface_root(*screen, &root), "root") || failed(argand_surface_compose(&root, &copy, 1), "copy");
}

static int run_background(ArgandFrame **screen, int argc, char **argv)
{
    if (argc < 4) return 2;
    size_t style;
    static const char *const layouts[] = {"half", "vertical", "braille", "cell"};
    int layout = 0;
    if (argc >= 5) for (layout = 0; layout < 4 && strcmp(layouts[layout], argv[4]); ++layout) {}
    if (argand_window_background_find(argv[2], &style) != ARGAND_RESULT_OK || layout > 3) return 2;
    /* The SDK's stock background in the chosen sampling, on the stock palette. */
    const ArgandWindowBackgroundOptions options = {.sampling = (ArgandGlyphStyle)layout};
    ArgandWindowBackground *background;
    if (failed(argand_window_background_create(NULL, argv[2], &options, &background), "background")) return 1;
    const ArgandTimeUs now = strtoull(argv[3], NULL, 10);
    int status;
    if (!strcmp(argv[2], "warp")) {
        /* Warp flies the SDK's starfield over the field: the scene's stock
         * camera at (0, 10, 48) pitched -8, 65 degrees. */
        ArgandBackdropLayer layers[ARGAND_WINDOW_WARP_LAYERS];
        const ArgandBackdropView view = {.size = {100, 40}, .time = now, .background = argand_window_background_palette(background)->background,
                                         .camera = {.position = {0, 10, 48}, .yaw = 0, .pitch = -8, .roll = 0},
                                         .fov_degrees = 65, .near_depth = .15, .far_depth = 500};
        status = failed(argand_frame_create(NULL, (ArgandCellSize){100, 40}, screen), "screen") ||
                 failed(argand_window_background_warp(background, layers), "warp") ||
                 failed(argand_backdrop_render(layers, ARGAND_WINDOW_WARP_LAYERS, &view, *screen), "warp");
        argand_window_background_destroy(background);
        return status;
    }
    /* A stock panel whose background is the animated backdrop, on tree time. */
    const ArgandPanelOptions panel = {.background = {.shade = argand_window_background_shade, .context = background}};
    ArgandTree *tree;
    ArgandNodeId node;
    if (failed(argand_tree_create(NULL, &tree), "tree")) { argand_window_background_destroy(background); return 1; }
    status = failed(argand_panel_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = false}, &panel, &node), "panel") ||
             failed(argand_tree_tick(tree, now, ARGAND_MOTION_FULL), "tick") ||
             failed(argand_tree_publish(tree, (ArgandCellSize){100, 40}), "publish") ||
             copy_frame(argand_tree_frame(tree), screen);
    argand_tree_destroy(tree);
    argand_window_background_destroy(background);
    return status;
}

/* ---- Modal ---- */

/* The stage painter: integer per-mille mixing, a translucent fill
 * that keeps half-block backdrops (their two halves converge at different
 * rates, which reads as faint scanlines), and ink that flattens what it
 * covers. */
static uint32_t stage_mix(uint32_t a, uint32_t b, int32_t p)
{
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const int32_t av = (int32_t)(a >> shift & 255), bv = (int32_t)(b >> shift & 255);
        out |= (uint32_t)(av + (bv - av) * p / 1000) << shift;
    }
    return out;
}

typedef struct StageCell { uint32_t glyph, fg, bg; } StageCell;

static uint32_t stage_flat(const StageCell *c)
{
    return c->glyph == 0x2580 || c->glyph == 0x2584 || c->glyph == 0x258c ? stage_mix(c->bg, c->fg, 500) : c->bg;
}

static void stage_fill(StageCell *c, uint32_t color, int32_t opacity)
{
    const uint32_t next = stage_mix(stage_flat(c), color, opacity);
    c->fg = stage_mix(c->fg, next, opacity);
    c->bg = next;
    if (opacity == 1000) c->glyph = 32;
}

/* The stage draws only the glyphs its fonts were known to carry. */
static uint32_t stage_glyph(uint32_t g)
{
    const bool permitted = (g >= 0x2190 && g <= 0x22ff) || (g >= 0x2500 && g <= 0x25ff) || g == 0x2726 ||
        g == 0x2727 || g == 0x203a || g == 0x2039 || g == 0xd7 || g == 0xb0 || (g >= 32 && g <= 126) ||
        (g >= 0x2800 && g <= 0x28ff) || g == 0xb7 || g == 0x2022 || g == 0x2219 || g == 0x22c5 || g == 0x22c6 ||
        g == 0x207a || g == 0x2217;
    return permitted ? g : '?';
}

static void stage_put(StageCell *c, uint32_t glyph, uint32_t color)
{
    glyph = stage_glyph(glyph);
    c->bg = stage_flat(c);
    c->glyph = glyph;
    c->fg = color;
}

/* A stage layer: a frame of stock components plus the opacity of its fill.
 * Cells the frame left without a glyph keep the fill only. */
typedef struct StageLayer { const ArgandFrame *frame; ArgandCellPoint at; int32_t fill_opacity; } StageLayer;
typedef struct Stage { StageLayer layers[2]; size_t count; char glyph[4]; } Stage;

static ArgandResult stage_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    Stage *stage = context;
    (void)keep;
    StageCell c = {decode(sample->below.glyph), packed(sample->below.style.foreground),
                   packed(sample->below.style.background)};
    for (size_t i = 0; i < stage->count; ++i) {
        const StageLayer *layer = &stage->layers[i];
        const ArgandCellSize size = argand_frame_size(layer->frame);
        const int32_t x = sample->position.x - layer->at.x, y = sample->position.y - layer->at.y;
        if (x < 0 || y < 0 || x >= (int32_t)size.columns || y >= (int32_t)size.rows) continue;
        ArgandCellView view;
        const ArgandResult result = argand_frame_cell(layer->frame, (ArgandCellPoint){x, y}, &view);
        if (result != ARGAND_RESULT_OK) return result;
        if (layer->fill_opacity && view.style.background.alpha)
            stage_fill(&c, packed(view.style.background), layer->fill_opacity);
        if (view.glyph.count) stage_put(&c, decode(view.glyph), packed(view.style.foreground));
    }
    *out = (ArgandShadeCell){.glyph = {stage->glyph, encode(c.glyph, stage->glyph)}, .columns = 1, .style = {.foreground = RGB(c.fg), .background = RGB(c.bg)}};
    return ARGAND_RESULT_OK;
}

static ArgandResult paint_stage(const void *context, ArgandPaintContext *paint, ArgandCellSize assigned)
{
    return argand_paint_shade(paint, (ArgandCellRect){{0, 0}, assigned}, stage_shade, (void *)context);
}

static ArgandResult backdrop_cell(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)sample; (void)keep;
    const ArgandRgba color = RGB(*(const uint32_t *)context);
    *out = (ArgandShadeCell){.glyph = {"\xe2\x96\x80", 3}, .columns = 1, .style = {.foreground = color, .background = color}};
    return ARGAND_RESULT_OK;
}

static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};

static ArgandLabelStyle label_style(uint32_t color)
{
    return (ArgandLabelStyle){.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_WORD, .tab_stop = 4,
                              .color = {.foreground = RGB(color), .background = {0}}};
}

/* The modal's box: a rounded frame with its title two columns in and the
 * body below, drawn by stock components into a frame of their own. */
static ArgandResult modal_box(ArgandTree **out, const char *title, const char *body)
{
    ArgandTree *tree;
    ArgandNodeId panel, label;
    const ArgandPanelOptions box = {.fill = RGB(0x101721u), .framed = true, .border = {.foreground = RGB(0x9cccffu), .background = {0}},
                                    .padding = {.left = 2, .top = 2, .right = 2, .bottom = 2}, .glyphs = argand_border_glyphs(ARGAND_BORDER_ROUNDED),
                                    .title = {.text = {title, strlen(title)}, .style = label_style(0x9cccffu)}, .title_inset = 2};
    const ArgandLabelOptions text = {.text = {body, strlen(body)}, .style = label_style(0xdfd8ccu)};
    ArgandResult result = argand_tree_create(NULL, &tree);
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_panel_mount(tree, (ArgandNodeId){0}, plain, &box, &panel);
    if (result == ARGAND_RESULT_OK) result = argand_label_mount(tree, panel, plain, &text, &label);
    if (result == ARGAND_RESULT_OK) result = argand_tree_tick(tree, 0, ARGAND_MOTION_FULL);
    if (result == ARGAND_RESULT_OK) result = argand_tree_publish(tree, (ArgandCellSize){76, 28});
    if (result != ARGAND_RESULT_OK) argand_tree_destroy(tree);
    else *out = tree;
    return result;
}

static int run_modal(ArgandFrame **screen, int argc, char **argv)
{
    if (argc < 3) return 2;
    const ArgandTimeUs now = strtoull(argv[2], NULL, 10);
    ArgandTree *box = NULL, *tree = NULL;
    ArgandFrame *item = NULL;
    ArgandNodeId stack, base, layer, content;
    static uint32_t environment = 0x214365u;
    const ArgandPanelOptions backdrop = {.background = {.shade = backdrop_cell, .context = &environment}};
    int status = failed(modal_box(&box, " INTERFACE / CENTER ",
                                  "Every action also has a visible control. Escape dismisses one layer."), "box") ||
                 failed(argand_frame_create(NULL, (ArgandCellSize){72, 1}, &item), "item");
    /* The selected action row: a fill, a marker, a gap, then the label. */
    ArgandSurfaceView row;
    if (!status) status = failed(argand_surface_root(item, &row), "item") ||
                          failed(argand_surface_fill(&row, (ArgandCellRect){{0, 0}, {72, 1}}, RGB(0x223845u), 0), "item");
    const char *label = "\xe2\x96\xb6 \xc3\x97 Close / Escape";
    for (int32_t x = 0, at = 0; !status && label[at]; ++x) {
        const size_t n = (unsigned char)label[at] >= 0xe0 ? 3 : (unsigned char)label[at] >= 0xc0 ? 2 : 1;
        if (x != 1) status = failed(argand_surface_glyph(&row, (ArgandCellPoint){x, 0}, (ArgandByteView){label + at, n}, 1,
                                                         (ArgandCellStyle){.foreground = RGB(0x77ddcau), .background = {0}}, 0), "item");
        at += (int)n;
    }
    Stage stage = {{{box ? argand_tree_frame(box) : NULL, {0, 0}, 900}, {item, {2, 26}, 900}}, 2, {0}};
    const ArgandPanelContentProvider provider = {.context = &stage, .preferred = {76, 28}, .paint = paint_stage};
    const ArgandModalLayerOptions options = {.bounds = {{12, 6}, {76, 28}}, .dismissible = true};
    if (!status) status = failed(argand_tree_create(NULL, &tree), "tree") ||
        failed(argand_modal_stack_mount(tree, (ArgandNodeId){0}, plain, &stack), "stack") ||
        failed(argand_panel_mount(tree, stack, plain, &backdrop, &base), "backdrop") ||
        failed(argand_modal_push(tree, stack, &options, &layer), "push") ||
        failed(argand_panel_content_mount(tree, layer, plain, &provider, &content), "content") ||
        failed(argand_tree_tick(tree, now, ARGAND_MOTION_FULL), "tick") ||
        failed(argand_tree_publish(tree, (ArgandCellSize){100, 40}), "publish") ||
        failed(argand_modal_settle(tree, stack), "settle");
    if (!status) status = copy_frame(argand_tree_frame(tree), screen);
    if (tree) argand_tree_destroy(tree);
    if (box) argand_tree_destroy(box);
    if (item) argand_frame_destroy(item);
    return status;
}

/* ---- Chrome ---- */

enum { CLOSE, MINIMIZE, MAXIMIZE, BACKGROUND };
static const char *const action_names[4] = {"close", "minimize", "maximize", "background"};
static const char *const action_labels[4] = {"Close", "Min", "Max", "Back"};
static const uint32_t action_colors[4] = {0xf18c8cu, 0xd7be7au, 0x8bcdb5u, 0xb7a8e0u};
static const ArgandWindowAction actions[4] = {ARGAND_WINDOW_ACTION_CLOSE, ARGAND_WINDOW_ACTION_MINIMIZE,
                                              ARGAND_WINDOW_ACTION_MAXIMIZE, ARGAND_WINDOW_ACTION_BACKGROUND};

/* The chrome profiles: order, side and glyphs of the four controls. */
typedef struct Profile { const char *name; int order[4]; uint32_t glyphs[4]; bool left; } Profile;
static const Profile profiles[3] = {
    {"mac", {CLOSE, MINIMIZE, MAXIMIZE, BACKGROUND}, {0x25cf, 0x2212, '+', 0x25c7}, true},
    {"windows", {MINIMIZE, MAXIMIZE, BACKGROUND, CLOSE}, {0xd7, '_', 0x25a1, 0x25c7}, false},
    {"gnome", {BACKGROUND, MINIMIZE, MAXIMIZE, CLOSE}, {0xd7, 0x2304, 0x25a1, 0x25b1}, false},
};

static bool parse_order(const char *text, int order[4])
{
    int count = 0;
    while (*text && count < 4) {
        int found = -1;
        for (int a = 0; a < 4; ++a) {
            const size_t n = strlen(action_names[a]);
            if (!strncmp(text, action_names[a], n) && (text[n] == ',' || !text[n])) { found = a; text += n; }
        }
        if (found < 0) return false;
        order[count++] = found;
        if (*text == ',') ++text;
    }
    return count == 4 && !*text;
}

static bool parse_glyphs(const char *text, uint32_t glyphs[4])
{
    int count = 0;
    const unsigned char *b = (const unsigned char *)text;
    while (*b && count < 4) {
        const size_t n = *b >= 0xf0 ? 4 : *b >= 0xe0 ? 3 : *b >= 0xc0 ? 2 : 1;
        glyphs[count++] = decode((ArgandByteView){(const char *)b, n});
        b += n;
        if (*b == ',') ++b;
    }
    return count == 4 && !*b;
}

/* The theatre toolbar of a source presentation: stock chrome controls in
 * a frame of their own (columns wide, six rows above them), custom glyphs
 * by position, profile glyphs by action. */
static ArgandResult toolbar_tree(const Profile *p, bool custom, uint32_t width, uint32_t height, uint32_t columns, ArgandTree **out)
{
    ArgandWindowControl controls[4];
    const ArgandWindowChrome chrome = {.controls = controls, .count = 4, .side = p->left ? ARGAND_WINDOW_CHROME_LEFT : ARGAND_WINDOW_CHROME_RIGHT,
                                       .control = {width, height}, .inset = p->left ? 3 : 4, .gap = 1, .top = 6};
    for (int i = 0; i < 4; ++i) {
        const int a = p->order[i];
        const uint32_t glyph = custom ? p->glyphs[i] : p->glyphs[a];
        controls[i] = (ArgandWindowControl){.action = actions[a], .glyph = argand_glyph_scalar(glyph),
                                                   .label = {action_labels[a], strlen(action_labels[a])},
                                                   .ink = {.foreground = RGB(action_colors[a]), .background = RGB(0x1e2938u)}, .framed = true,
                                                   .border = argand_border_glyphs(ARGAND_BORDER_ROUNDED)};
    }
    ArgandTree *bar = NULL;
    ArgandNodeId node;
    ArgandResult r = argand_tree_create(NULL, &bar);
    if (!r) r = argand_window_chrome_mount(bar, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true, .focusable = false, .hit_testable = true}, &chrome, &node);
    if (!r) r = argand_tree_tick(bar, 0, ARGAND_MOTION_FULL);
    if (!r) r = argand_tree_publish(bar, (ArgandCellSize){columns, 6 + height});
    if (r && bar) argand_tree_destroy(bar);
    else *out = bar;
    return r;
}

/* The toolbar laid over the screen with the stage blend. */
static ArgandResult toolbar_draw(const UiTarget *target, ArgandTree *bar)
{
    Stage stage = {{{argand_tree_frame(bar), {0, 0}, 880}}, 1, {0}};
    return ui_shade(target, (ArgandCellRect){{0, 0}, argand_frame_size(argand_tree_frame(bar))}, stage_shade, &stage);
}

static int run_chrome(ArgandFrame **screen, int argc, char **argv)
{
    if (argc < 5) return 2;
    const uint32_t width = (uint32_t)strtoul(argv[3], NULL, 10), height = (uint32_t)strtoul(argv[4], NULL, 10);
    Profile p = {"custom", {MINIMIZE, MAXIMIZE, BACKGROUND, CLOSE}, {0x2212, 0x25a1, 0x25c7, 0xd7}, false};
    bool custom = true;
    for (int i = 0; i < 3; ++i) if (!strcmp(argv[2], profiles[i].name)) { p = profiles[i]; custom = false; }
    if (custom && strcmp(argv[2], "custom")) return 2;
    if (custom && argc >= 6) p.left = !strcmp(argv[5], "left");
    if (custom && argc >= 7 && !parse_order(argv[6], p.order)) return 2;
    if (custom && argc >= 8 && !parse_glyphs(argv[7], p.glyphs)) return 2;
    if (!width || !height) return 2;

    /* The backdrop the toolbar sits on: the SDK's double-axis background. */
    ArgandWindowBackground *background = NULL;
    ArgandSurfaceView root;
    int status = failed(argand_window_background_create(NULL, "double-axis", NULL, &background), "background") ||
                 failed(argand_frame_create(NULL, (ArgandCellSize){100, 40}, screen), "screen") ||
                 failed(argand_surface_root(*screen, &root), "root") ||
                 failed(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, {100, 40}}, 0, ARGAND_MOTION_FULL,
                                             argand_window_background_shade, background, 0), "backdrop");
    argand_window_background_destroy(background);
    ArgandTree *bar = NULL;
    if (!status) status = failed(toolbar_tree(&p, custom, width, height, 100, &bar), "chrome");
    const UiTarget target = {.view = &root};
    if (!status) status = failed(toolbar_draw(&target, bar), "stage");
    if (bar) argand_tree_destroy(bar);
    return status;
}

static int dump(const ArgandFrame *frame, const char *path)
{
    FILE *out = fopen(path, "w");
    if (!out) return 1;
    const ArgandCellSize size = argand_frame_size(frame);
    int ok = 1;
    for (int32_t y = 0; ok && y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; ok && x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            ok = argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell) == ARGAND_RESULT_OK;
            if (ok) fprintf(out, "%d\t%d\t%u\t%u\t%u\n", x, y, decode(cell.glyph),
                            packed(cell.style.foreground), packed(cell.style.background));
        }
    return fclose(out) || !ok;
}

static ArgandResult file_write(void *stream, ArgandByteView bytes)
{
    return fwrite(bytes.data, 1, bytes.count, stream) == bytes.count ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

int main(int argc, char **argv)
{
    look_math_init();
    const char *dump_path = NULL;
    if (argc >= 3 && !strcmp(argv[argc - 2], "--dump")) {
        dump_path = argv[argc - 1];
        argc -= 2;
    }
    if (argc < 2) {
        fputs("usage: window_catalog transition <name> <native|source> <enter|exit> <time_us> [--dump PATH]\n"
              "       window_catalog background <style> <time_us> [half|vertical|braille|cell] [--dump PATH]\n", stderr);
        return 2;
    }
    ArgandFrame *screen = NULL;
    int status = 2;
    if (!strcmp(argv[1], "transition")) {
        if (failed(argand_frame_create(NULL, (ArgandCellSize){SCREEN_W, SCREEN_H}, &screen), "screen")) return 1;
        status = run_transition(screen, argc, argv);
    } else if (!strcmp(argv[1], "background")) {
        status = run_background(&screen, argc, argv);
    } else if (!strcmp(argv[1], "chrome")) {
        status = run_chrome(&screen, argc, argv);
    } else if (!strcmp(argv[1], "atlas") && argc >= 3) {
        status = failed(argand_frame_create(NULL, (ArgandCellSize){160, 52}, &screen), "screen") ||
                 atlas_render(screen, strtoull(argv[2], NULL, 10));
    } else if (!strcmp(argv[1], "content") && argc >= 5) {
        /* Window action scripts. */
        static const struct { const char *name; ContentStep steps[2]; size_t count; } scripts[] = {
            {"minimize-restore", {{1000000, CONTENT_MINIMIZE}, {3000000, CONTENT_RESTORE}}, 2},
            {"maximize", {{1000000, CONTENT_MAXIMIZE}, {3000000, CONTENT_MAXIMIZE}}, 2},
            {"roll", {{1000000, CONTENT_ROLL_UP}, {3000000, CONTENT_ROLL_DOWN}}, 2},
            {"read", {{1000000, CONTENT_READ}, {0, CONTENT_READ}}, 1},
        };
        const int shape = argc >= 6 ? content_shape(argv[5]) : 0;
        /* Scope data: flat, or a sine when the sixth argument is "sine". */
        double waveform[128] = {0};
        if (argc >= 7 && !strcmp(argv[6], "sine"))
            for (int i = 0; i < 128; ++i) waveform[i] = sin(i * 0.2) * 0.9;
        for (size_t i = 0; i < sizeof(scripts) / sizeof(*scripts); ++i)
            if (!strcmp(argv[3], scripts[i].name)) {
                status = failed(argand_frame_create(NULL, (ArgandCellSize){120, 40}, &screen), "screen") ||
                         content_render(screen, argv[2], scripts[i].steps, scripts[i].count, shape, waveform,
                                        strtoull(argv[4], NULL, 10));
            }
    } else if (!strcmp(argv[1], "atelier") && argc >= 5) {
        /* Atelier action scripts. */
        static const struct { const char *name; AtelierStep steps[2]; } scripts[] = {
            {"minimize-restore", {{1000000, ATELIER_MINIMIZE}, {3000000, ATELIER_RESTORE}}},
            {"maximize", {{1000000, ATELIER_MAXIMIZE}, {3000000, ATELIER_MAXIMIZE}}},
            {"roll", {{1000000, ATELIER_ROLL_UP}, {3000000, ATELIER_ROLL_DOWN}}},
            {"fade", {{1000000, ATELIER_FADE}, {3000000, ATELIER_FADE}}},
            {"close-restore", {{1000000, ATELIER_CLOSE}, {3000000, ATELIER_RESTORE}}},
        };
        static const char *const profiles[4] = {"mac", "windows", "gnome", "custom"};
        AtelierChrome chrome = {.order = {0, 1, 2, 3}, .glyphs = {0x2013, 0x25a1, 0x25cc, 0xd7}, .tool_width = 6, .tool_height = 2};
        if (argc >= 6) for (chrome.profile = 0; chrome.profile < 4 && strcmp(argv[5], profiles[chrome.profile]); ++chrome.profile) {}
        const int shape = argc >= 7 ? atelier_shape(argv[6]) : 0;
        if (argc >= 12) {
            /* tool width, tool height, side, order "minimize,maximize,fade,close", glyphs "a,b,c,d" */
            static const char *const actions[4] = {"minimize", "maximize", "fade", "close"};
            chrome.tool_width = (uint32_t)strtoul(argv[7], NULL, 10);
            chrome.tool_height = (uint32_t)strtoul(argv[8], NULL, 10);
            chrome.left = !strcmp(argv[9], "left");
            const char *at = argv[10];
            for (int i = 0; i < 4; ++i) {
                for (int k = 0; k < 4; ++k)
                    if (!strncmp(at, actions[k], strlen(actions[k]))) { chrome.order[i] = k; at += strlen(actions[k]); break; }
                if (*at == ',') ++at;
            }
            uint32_t glyphs[4];
            if (parse_glyphs(argv[11], glyphs)) memcpy(chrome.glyphs, glyphs, sizeof(glyphs));
        }
        for (size_t i = 0; chrome.profile < 4 && shape >= 0 && i < sizeof(scripts) / sizeof(*scripts); ++i)
            if (!strcmp(argv[3], scripts[i].name)) {
                status = failed(argand_frame_create(NULL, (ArgandCellSize){120, 40}, &screen), "screen") ||
                         atelier_render(screen, argv[2], &chrome, shape, scripts[i].steps, 2, strtoull(argv[4], NULL, 10));
            }
    } else if (!strcmp(argv[1], "modal")) {
        status = run_modal(&screen, argc, argv);
    }
    if (status == 2) fputs("window_catalog: unknown item or arguments\n", stderr);
    if (!status) {
        if (dump_path) status = dump(screen, dump_path);
        else {
            ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .interactive = false,
                                                              .utf8 = true, .glyphs = ARGAND_GLYPH_SET_HALF_BLOCKS | ARGAND_GLYPH_SET_BRAILLE,
                                                              .width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}},
                                             .matte = RGB(backdrop), .write = file_write, .write_context = stdout};
            const ArgandFrameSink sink = {.context = &presenter, .present = argand_ansi_present};
            status = argand_frame_present(&sink, screen, NULL, 0) != ARGAND_RESULT_OK;
        }
    }
    if (screen) argand_frame_destroy(screen);
    return status;
}
