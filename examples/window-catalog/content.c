/* Windows with generated content: a texture of a palette-gradient face, a framed
 * title, the document, a waveform scope and a footer label, drawn by stock
 * components into frames of their own and laid together with the
 * stage blend; then the window is drawn as the SDK window transition's
 * panel mesh (SOURCE geometry, HORIZONTAL camera), on its own visibility
 * clock, with the maximize tween toward the camera, rolling, and the
 * reader. */
#include "content.h"
#include "look_math.h"
#include "palette.h"
#include "panel.h"
#include "ui.h"

#include <argand/canvas.h>
#include <argand/panel_mesh.h>
#include <argand/shade.h>
#include <argand/widgets.h>

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }

enum { W = 120, H = 40 };
static const char *const title = "PEARL / signal laboratory";
static const char *const text =
    "SIGNAL IS A MATERIAL\n\n128 samples / live source\nLayers retain their data\nwhile their surfaces move.";
static const char *const shape_names[10] = {"rectangle", "rounded", "ellipse", "hexagon", "diamond",
                                            "capsule", "ticket", "squircle", "petal", "wave"};

int content_shape(const char *name)
{
    for (int i = 0; i < 10; ++i) if (!strcmp(name, shape_names[i])) return i;
    return -1;
}

/* ---- The window's content clock ---- */

typedef struct Clock { double from, to, duration; ArgandTimeUs at; } Clock;

static double sample(const Clock *c, ArgandTimeUs now)
{
    const double t = c->duration ? look_clamp((double)(now >= c->at ? now - c->at : 0) / c->duration, 0, 1) : 1;
    double eased;
    (void)argand_ease(ARGAND_SMOOTH, t, &eased);
    return c->from + (c->to - c->from) * eased;
}

typedef struct Content {
    Clock visibility, maximize;
    const char *effect, *window_effect;
    bool maximized, reader;
} Content;

static const double duration_us = 850000;

/* Window actions applied to generated content. */
static void act(Content *c, ContentAction action, ArgandTimeUs now)
{
    const double vis = sample(&c->visibility, now), max = sample(&c->maximize, now);
    if (action == CONTENT_READ) {
        c->visibility = (Clock){1, 1, 0, now};
        c->reader = true;
        return;
    }
    if (action == CONTENT_MAXIMIZE) {
        if (vis < 1) { c->visibility = (Clock){vis, 1, duration_us * (1 - vis), now}; c->effect = c->window_effect; }
        c->maximize = (Clock){max, c->maximized ? 0 : 1, duration_us, now};
        c->maximized = !c->maximized;
        return;
    }
    if (action == CONTENT_RESTORE) {
        c->maximize = (Clock){max, 0, duration_us, now};
        c->maximized = false;
    }
    const double to = action == CONTENT_RESTORE || action == CONTENT_ROLL_DOWN ? 1 : action == CONTENT_ROLL_UP ? .16 : 0;
    const double span = fabs(to - vis) > .1 ? fabs(to - vis) : .1;
    c->visibility = (Clock){vis, to, duration_us * span, now};
    c->effect = action == CONTENT_ROLL_UP || action == CONTENT_ROLL_DOWN ? "scroll-up" : c->window_effect;
}

/* ---- The source camera: radian series basis, horizontal focal ---- */

static double series_tan(double r)
{
    const double square = r * r;
    double sine = r, cosine = 1, st = r, ct = 1;
    for (int i = 1; i <= 10; i++) {
        st *= -square / ((2 * i) * (2 * i + 1)); sine += st;
        ct *= -square / ((2 * i - 1) * (2 * i)); cosine += ct;
    }
    return sine / cosine;
}

typedef struct Camera { Vec3 position, right, up, forward; double fov, near_plane, far_plane; ArgandCellSize screen; bool scene; ArgandWeatherView view; } Camera;

/* The source basis: radian series of the angles, reflected across world Z. */
static Camera source_camera(const ContentCamera *from, ArgandCellSize screen)
{
    Camera c = {.position = from->position, .fov = from->fov, .near_plane = from->near_plane, .far_plane = from->far_plane,
                .screen = screen, .scene = from->scene || from->orthographic, .view = scene_camera_view(from, screen)};
    if (c.scene) {
        look_basis(from->yaw, from->pitch, from->roll, &c.right, &c.up, &c.forward);
        return c;
    }
    const double rad = LOOK_PI / 180;
    const double cy = look_source_cos(from->yaw * rad), sy = look_source_sin(from->yaw * rad);
    const double cp = look_source_cos(from->pitch * rad), sp = look_source_sin(from->pitch * rad);
    const double cr = look_source_cos(from->roll * rad), sr = look_source_sin(from->roll * rad);
    c.forward = v3(sy * cp, sp, -cy * cp);
    const Vec3 a = v3(cy, 0, sy), b = v3(-sy * sp, cp, cy * sp);
    c.right = v3_add(v3_scale(a, cr), v3_scale(b, sr));
    c.up = v3_add(v3_scale(b, cr), v3_scale(a, -sr));
    return c;
}

static bool project(const Camera *c, Vec3 point, double *x, double *y, double *z)
{
    if (c->scene) {
        bool visible = false;
        ArgandVec3 at;
        if (argand_weather_view_project(&c->view, ARGAND_WEATHER_TRIG_TABLE, (ArgandVec3){point.x, point.y, point.z}, &visible, &at) || !visible)
            return false;
        *x = at.x / 2;
        *y = at.y / 4;
        *z = at.z;
        return true;
    }
    const Vec3 d = v3_sub(point, c->position);
    *z = v3_dot(d, c->forward);
    if (*z < c->near_plane || *z > c->far_plane) return false;
    const double focal = c->screen.columns / (2 * series_tan(c->fov * LOOK_PI / 180 / 2));
    *x = c->screen.columns / 2.0 + v3_dot(d, c->right) * focal / *z;
    *y = c->screen.rows / 2.0 - v3_dot(d, c->up) * focal / (*z * 2);
    return true;
}

double content_depth(const ContentCamera *camera, Vec3 position)
{
    Vec3 right, up, forward;
    look_basis(camera->yaw, camera->pitch, camera->roll, &right, &up, &forward);
    return v3_dot(v3_sub(position, camera->position), forward);
}

/* ---- The generated texture ---- */

static uint32_t stage_mix(uint32_t a, uint32_t b, int32_t p)
{
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const int32_t av = (int32_t)(a >> shift & 255), bv = (int32_t)(b >> shift & 255);
        out |= (uint32_t)(av + (bv - av) * p / 1000) << shift;
    }
    return out;
}

/* A frame of stock ink laid at an offset with its own ink opacity. */
typedef struct Ink { ArgandFrame *frame; ArgandCellPoint at; int32_t opacity; } Ink;

typedef struct Texture {
    const Palette *palette;
    uint32_t background, ink;
    double clock_ms;
    Ink layers[5];
    size_t count;
    char glyph[4];
} Texture;

static uint32_t gradient(const Texture *t, uint32_t x, uint32_t y, ArgandCellSize size)
{
    const double phase = ((double)x / size.columns + (double)y / size.rows + t->clock_ms / 18000.0) / t->palette->stop_total;
    double fract = phase > 9.0e18 || phase < -9.0e18 ? 0.0 : phase - (double)(int64_t)phase;
    if (fract < 0.0) fract += 1.0;
    if (fract >= 1.0) fract = 0.0;
    const uint32_t color = palette_ramp(t->palette, (uint32_t)(fract * 2048));
    uint32_t out = 0;
    for (int shift = 16; shift >= 0; shift -= 8) {
        const double a = (t->background >> shift) & 255u, b = (color >> shift) & 255u;
        out |= (uint32_t)(a * (1.0 - .72) + b * .72 + 0.5) << shift;
    }
    return out;
}

static ArgandResult texture_shade(void *context, const ArgandShadeSample *s, ArgandShadeCell *out, bool *keep)
{
    Texture *t = context;
    (void)keep;
    uint32_t glyph = 32, fg = t->ink;
    const uint32_t bg = gradient(t, (uint32_t)s->position.x, (uint32_t)s->position.y, s->size);
    for (size_t i = 0; i < t->count; ++i) {
        const Ink *l = &t->layers[i];
        const ArgandCellSize size = argand_frame_size(l->frame);
        const int32_t x = s->position.x - l->at.x, y = s->position.y - l->at.y;
        if (x < 0 || y < 0 || x >= (int32_t)size.columns || y >= (int32_t)size.rows) continue;
        ArgandCellView v;
        const ArgandResult r = argand_frame_cell(l->frame, (ArgandCellPoint){x, y}, &v);
        if (r != ARGAND_RESULT_OK) return r;
        if (!v.glyph.count) continue;
        const uint32_t g = ui_decode(v.glyph);
        if (g >= 0x2800 && g <= 0x28ff) glyph = (glyph >= 0x2800 && glyph <= 0x28ff ? glyph : 0x2800) | g;
        else glyph = g;
        fg = stage_mix(bg, packed(v.style.foreground), l->opacity);
    }
    *out = (ArgandShadeCell){.glyph = {t->glyph, ui_encode(glyph, t->glyph)}, .columns = 1, .style = {.foreground = RGB(fg), .background = RGB(bg)}};
    return ARGAND_RESULT_OK;
}

static ArgandLabelStyle cluster_label(uint32_t color)
{
    return (ArgandLabelStyle){.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_CLUSTER, .tab_stop = 4,
                              .color = {.foreground = RGB(color), .background = {0}}};
}

/* A stock component published alone into a frame of the given size. */
static ArgandResult stock_frame(ArgandTree **tree, ArgandCellSize size, const ArgandLabelOptions *label, const ArgandPanelOptions *panel)
{
    ArgandNodeId node;
    ArgandResult r = argand_tree_create(NULL, tree);
    if (r != ARGAND_RESULT_OK) return r;
    const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};
    r = label ? argand_label_mount(*tree, (ArgandNodeId){0}, plain, label, &node) : argand_panel_mount(*tree, (ArgandNodeId){0}, plain, panel, &node);
    if (r == ARGAND_RESULT_OK) r = argand_tree_tick(*tree, 0, ARGAND_MOTION_FULL);
    if (r == ARGAND_RESULT_OK) r = argand_tree_publish(*tree, size);
    return r;
}

static ArgandResult build_texture(ArgandFrame *out, const ContentWindow *window, double clock_ms)
{
    const ArgandCellSize size = argand_frame_size(out);
    const int shape = window->window.shape;
    const double *waveform = window->waveform;
    const char *title = window->title, *text = window->text;
    const uint32_t w = size.columns, h = size.rows, accent = window->accent;
    const bool shaped = !(shape == 0 || shape == 1 || shape == 6 || shape == 9), tight = shape == 4 || shape == 8;
    const uint32_t px = shaped ? (uint32_t)ceil(w * (tight ? .25 : shape == 3 ? .15 : .2)) : 4;
    const uint32_t py = shaped ? (uint32_t)ceil(h * (tight ? .25 : .18)) : 3;
    uint32_t inner = w > px * 2 ? w - px * 2 : 4;
    if (inner < 4) inner = 4;
    int64_t scope_row = (int64_t)py + 3;
    if (scope_row < (int64_t)h - py - 3) scope_row = (int64_t)h - py - 3;
    const int64_t start = shaped ? (int64_t)py + 2 : 3;
    const uint32_t rows = scope_row > start + 1 ? (uint32_t)(scope_row - start - 1) : 1;
    const int64_t remaining = (int64_t)h - py - scope_row;
    const uint32_t line_rows = remaining < 1 ? 1 : remaining > 3 ? 3 : (uint32_t)remaining;
    char padded[192];
    snprintf(padded, sizeof padded, " %s ", title);
    const char *label = window->label;

    ArgandTree *trees[5] = {0};
    Texture t = {window->palette, window->background, window->ink, clock_ms, {{0}}, 0, {0}};
    ArgandResult r = ARGAND_RESULT_OK;
    /* The scope: the waveform's 128 points joined dot to dot on a braille canvas. */
    ArgandCanvas *canvas = NULL;
    ArgandFrame *scope = NULL;
    r = argand_canvas_create(NULL, (ArgandCellSize){inner * 2, line_rows * 4}, &canvas);
    if (r == ARGAND_RESULT_OK) r = argand_canvas_clear(canvas, (ArgandRgba){0});
    /* Samples as per-mille levels, then point to point. */
    ArgandCellPoint prior = {0, 0};
    for (int k = 0; k < 128 && r == ARGAND_RESULT_OK; ++k) {
        double value = .5 + waveform[k] * .4;
        value = value < 0 ? 0 : value > 1 ? 1 : value;
        int64_t level = (int64_t)(value * 1000.0 + .5);
        level = level < 0 ? 0 : level > 1000 ? 1000 : level;
        const ArgandCellPoint at = {(int32_t)((int64_t)k * ((int64_t)inner * 2 - 1) / 127),
                                    (int32_t)((1000 - level) * ((int64_t)line_rows * 4 - 1) / 1000)};
        const ArgandCanvasInk ink = {.color = RGB(accent), .owner = 0, .composite = NULL};
        r = k ? argand_canvas_line(canvas, prior, at, ink) : argand_canvas_point(canvas, at, ink);
        prior = at;
    }
    if (r == ARGAND_RESULT_OK) r = argand_canvas_render(canvas, ARGAND_SAMPLE_BRAILLE, NULL, &scope);
    if (!shaped) {
        const ArgandPanelOptions box = {.framed = true, .border = {.foreground = RGB(accent), .background = {0}}, .glyphs = argand_border_glyphs(ARGAND_BORDER_ROUNDED)};
        const ArgandLabelOptions heading = {.text = {padded, strlen(padded)}, .style = cluster_label(accent)};
        if (r == ARGAND_RESULT_OK) r = stock_frame(&trees[0], (ArgandCellSize){w - 2, h - 2}, NULL, &box);
        if (r == ARGAND_RESULT_OK) r = stock_frame(&trees[1], (ArgandCellSize){w - 4, h - 2}, &heading, NULL);
        if (r == ARGAND_RESULT_OK) {
            t.layers[t.count++] = (Ink){(ArgandFrame *)argand_tree_frame(trees[0]), {1, 1}, 900};
            t.layers[t.count++] = (Ink){(ArgandFrame *)argand_tree_frame(trees[1]), {3, 1}, 900};
        }
    } else {
        const ArgandLabelOptions heading = {.text = {title, strlen(title)}, .style = cluster_label(accent)};
        if (r == ARGAND_RESULT_OK) r = stock_frame(&trees[1], (ArgandCellSize){inner, 1}, &heading, NULL);
        if (r == ARGAND_RESULT_OK) t.layers[t.count++] = (Ink){(ArgandFrame *)argand_tree_frame(trees[1]), {(int32_t)px, (int32_t)py}, 1000};
    }
    const ArgandLabelOptions body = {.text = {text, strlen(text)}, .style = cluster_label(window->ink)};
    if (r == ARGAND_RESULT_OK) r = stock_frame(&trees[2], (ArgandCellSize){inner, rows}, &body, NULL);
    if (r == ARGAND_RESULT_OK) {
        t.layers[t.count++] = (Ink){(ArgandFrame *)argand_tree_frame(trees[2]), {(int32_t)px, (int32_t)start}, 1000};
        t.layers[t.count++] = (Ink){scope, {(int32_t)px, (int32_t)scope_row}, 900};
    }
    if (!shaped && label[0] && r == ARGAND_RESULT_OK) {
        const ArgandLabelOptions footer = {.text = {label, strlen(label)}, .style = cluster_label(accent)};
        r = stock_frame(&trees[3], (ArgandCellSize){w > 8 ? w - 8 : 1, 1}, &footer, NULL);
        if (r == ARGAND_RESULT_OK) t.layers[t.count++] = (Ink){(ArgandFrame *)argand_tree_frame(trees[3]), {4, (int32_t)h - 2}, 1000};
    }
    ArgandSurfaceView root;
    if (r == ARGAND_RESULT_OK) r = argand_surface_root(out, &root);
    if (r == ARGAND_RESULT_OK) r = argand_surface_shade(&root, (ArgandCellRect){{0, 0}, size}, 0, ARGAND_MOTION_FULL, texture_shade, &t, 0);
    for (int i = 0; i < 5; ++i) if (trees[i]) argand_tree_destroy(trees[i]);
    if (scope) argand_frame_destroy(scope);
    if (canvas) argand_canvas_destroy(canvas);
    return r;
}

/* ---- The window as the SDK's panel mesh ---- */

typedef struct Posed { Vec3 position; double width, height, yaw, pitch, roll; } Posed;

ArgandResult content_draw_window(const UiTarget *target, const ContentView *view, const ContentWindow *window)
{
    const double vis = window->visibility;
    if (vis < .001) return ARGAND_RESULT_OK;
    const ArgandCellSize screen = view->screen;
    const Camera camera_value = source_camera(&view->camera, screen), *camera = &camera_value;
    const ContentGeometry *geometry = &window->window;
    Posed pose = {window->position, geometry->width, geometry->height, window->yaw, window->pitch, window->roll};
    const double t = window->maximized;
    if (t > 0) {
        /* Maximized: toward a camera-facing rectangle 34 ahead, 90% of the view wide. */
        double width = 2 * 34 * series_tan(camera->fov * LOOK_PI / 360) * .9;
        if (view->camera.orthographic) width = view->camera.span * .9;
        else if (camera->scene) width *= screen.columns / (2.0 * camera->view.viewport_rows);
        const double height = width * ((double)screen.rows - 17) * 2 / screen.columns;
        const Vec3 target_point = v3_add(camera->position, v3_scale(camera->forward, 34));
        pose.position = v3_add(v3_scale(pose.position, 1 - t), v3_scale(target_point, t));
        pose.width = geometry->width * (1 - t) + width * t;
        pose.height = geometry->height * (1 - t) + height * t;
        pose.yaw = window->yaw * (1 - t);
        pose.pitch = window->pitch * (1 - t);
        pose.roll = window->roll * (1 - t);
    }
    /* The texture is as many cells as the window spans on screen. */
    double x0 = 0, y0 = 0, x1 = 60, y1 = 23, x, y, z;
    if (project(camera, v3_add(pose.position, v3(-pose.width / 2, -pose.height / 2, 0)), &x, &y, &z)) { x0 = x; y0 = y; }
    if (project(camera, v3_add(pose.position, v3(pose.width / 2, pose.height / 2, 0)), &x, &y, &z)) { x1 = x; y1 = y; }
    const uint32_t tw = (uint32_t)look_clamp(look_floor(look_abs(x1 - x0) + .5), 24, 100);
    const uint32_t th = (uint32_t)look_clamp(look_floor(look_abs(y1 - y0) + .5), 12, 40);
    if (tw * th > 4000) return ARGAND_RESULT_OK;
    /* Generated windows are clipped to rows 9 to rows - 11. */
    const uint32_t limit = screen.rows > 11 ? screen.rows - 11 : 0;
    if (limit <= 9) return ARGAND_RESULT_OK;
    /* The SDK draws shapes up to wave; a window of another shape shows nothing. */
    if (geometry->shape < 0 || geometry->shape > ARGAND_WINDOW_SHAPE_WAVE) return ARGAND_RESULT_OK;
    const ContentCamera *from = &view->camera;
    const ArgandWindowTransitionOptions options = {
        .set = ARGAND_WINDOW_TRANSITION_SET_OVERSHOOT | ARGAND_WINDOW_TRANSITION_SET_BEND | ARGAND_WINDOW_TRANSITION_SET_SCATTER |
               ARGAND_WINDOW_TRANSITION_SET_ANCHOR_X | ARGAND_WINDOW_TRANSITION_SET_ANCHOR_Y | ARGAND_WINDOW_TRANSITION_SET_ALPHA,
        .geometry = ARGAND_WINDOW_GEOMETRY_SOURCE, .shape = (ArgandWindowShape)geometry->shape, .width = pose.width, .height = pose.height,
        .overshoot = geometry->overshoot, .bend = geometry->bend, .scatter = geometry->scatter, .anchor_x = geometry->anchor_x,
        .anchor_y = geometry->anchor_y, .folds = (uint32_t)geometry->folds, .alpha = window->opacity,
        .position = {pose.position.x, pose.position.y, pose.position.z}, .yaw = pose.yaw, .pitch = pose.pitch, .roll = pose.roll,
        .camera = {.position = {from->position.x, from->position.y, from->position.z}, .yaw = from->yaw, .pitch = from->pitch,
                   .roll = from->roll, .fov_degrees = from->fov, .near_plane = from->near_plane, .far_plane = from->far_plane,
                   .projection = ARGAND_WINDOW_PROJECTION_HORIZONTAL, .screen = screen}};
    ArgandFrame *texture;
    ArgandResult r = argand_frame_create(NULL, (ArgandCellSize){tw, th}, &texture);
    if (r != ARGAND_RESULT_OK) return r;
    r = build_texture(texture, window, view->clock_ms);
    ArgandWindowTransition *transition = NULL;
    ArgandPanelMesh panel;
    if (r == ARGAND_RESULT_OK) r = argand_window_transition_create(NULL, geometry->effect, geometry->seed, &options, &transition);
    if (r == ARGAND_RESULT_OK)
        r = argand_window_transition_mesh(transition, vis, texture, (ArgandCellRect){{0, 0}, {tw, th}},
                                          (ArgandCellRect){{0, 9}, {screen.columns, limit - 9}}, &panel);
    ScenePlace place = {.transition = transition, .view = camera->view, .position = pose.position, .visibility = vis,
                        .alpha = window->opacity, .source = true};
    if (r == ARGAND_RESULT_OK && camera->scene) scene_place(&place, pose.yaw, pose.pitch, pose.roll, &panel);
    ArgandMeshDepth depth = {.values = view->depth, .count = (size_t)screen.columns * screen.rows, .tolerance = .001};
    if (r == ARGAND_RESULT_OK) r = ui_meshes(target, &panel, 1, &depth);
    argand_window_transition_destroy(transition);
    argand_frame_destroy(texture);
    return r;
}

/* ---- The reader: the whole document on a full-screen panel ---- */

static ArgandResult draw_reader(ArgandFrame *screen)
{
    const int width = W - 2, height = H - 2, inner = width - 2;
    const int title_rows = ui_text_lines(title, inner), page_rows = H - 4;
    const ArgandLabelOptions heading = {.text = {"Reader", 6}, .style = cluster_label(0xc6dace)};
    const ArgandPanelOptions frame = {.fill = RGB(0x101923u), .framed = true, .border = {.foreground = RGB(0xa3cabeu), .background = {0}},
                                      .glyphs = argand_border_glyphs(ARGAND_BORDER_ROUNDED), .title = heading, .title_inset = 2};
    const ArgandLabelOptions top = {.text = {title, strlen(title)}, .style = cluster_label(0xd7dcca)};
    const ArgandLabelOptions body = {.text = {text, strlen(text)}, .style = cluster_label(0xe0dcd0)};
    const char *help = "PgUp/PgDn: scroll | Esc: exit | F6: next window";
    const ArgandLabelOptions footer = {.text = {help, strlen(help)}, .style = cluster_label(0xa3cabe)};
    ArgandTree *trees[4] = {0};
    ArgandResult r = stock_frame(&trees[0], (ArgandCellSize){(uint32_t)width, (uint32_t)height}, NULL, &frame);
    if (r == ARGAND_RESULT_OK) r = stock_frame(&trees[1], (ArgandCellSize){(uint32_t)inner, (uint32_t)title_rows}, &top, NULL);
    if (r == ARGAND_RESULT_OK)
        r = stock_frame(&trees[2], (ArgandCellSize){(uint32_t)inner, (uint32_t)(page_rows - title_rows - 1)}, &body, NULL);
    if (r == ARGAND_RESULT_OK) r = stock_frame(&trees[3], (ArgandCellSize){(uint32_t)inner, 1}, &footer, NULL);
    ArgandSurfaceView root;
    const UiTarget target = {.view = &root};
    if (r == ARGAND_RESULT_OK) r = argand_surface_root(screen, &root);
    if (r == ARGAND_RESULT_OK)
        r = ui_overlay(&target, (ArgandCellRect){{1, 1}, {(uint32_t)width, (uint32_t)height}}, argand_tree_frame(trees[0]), NULL, 1, 1);
    if (r == ARGAND_RESULT_OK) r = ui_glyphs(screen, (ArgandCellPoint){2, 2}, argand_tree_frame(trees[1]), 1);
    if (r == ARGAND_RESULT_OK) r = ui_glyphs(screen, (ArgandCellPoint){2, (int32_t)(2 + title_rows + 1)}, argand_tree_frame(trees[2]), 1);
    if (r == ARGAND_RESULT_OK) r = ui_glyphs(screen, (ArgandCellPoint){2, height}, argand_tree_frame(trees[3]), 1);
    for (int i = 0; i < 4; ++i) if (trees[i]) argand_tree_destroy(trees[i]);
    return r;
}

int content_render(ArgandFrame *screen, const char *effect, const ContentStep *steps, size_t count, int shape,
                   const double waveform[128], ArgandTimeUs now)
{
    size_t index;
    if (argand_window_transition_find(effect, &index) != ARGAND_RESULT_OK || shape < 0 || shape > 9) return 2;
    static Palette palette;
    if (argand_window_palette_prepare(NULL, &palette) != ARGAND_RESULT_OK) return 1;
    Content c = {.visibility = {0, 1, 0, 0}, .maximize = {0, 0, 0, 0}, .effect = "glass-dissolve",
                 .window_effect = effect};
    for (size_t i = 0; i < count && steps[i].at <= now; ++i) act(&c, steps[i].action, steps[i].at);
    ArgandSurfaceView root;
    ArgandResult r = argand_surface_root(screen, &root);
    for (int32_t y = 0; y < H && r == ARGAND_RESULT_OK; ++y)
        for (int32_t x = 0; x < W && r == ARGAND_RESULT_OK; ++x)
            r = argand_frame_set_glyph(screen, (ArgandCellPoint){x, y}, (ArgandByteView){"\xe2\x96\x80", 3}, 1,
                                       (ArgandCellStyle){.foreground = RGB(0x101319u), .background = RGB(0x101319u)}, 0);
    if (r == ARGAND_RESULT_OK && !c.reader) {
        static double depth[W * H];
        for (size_t i = 0; i < W * H; ++i) depth[i] = DBL_MAX;
        char label[96];
        snprintf(label, sizeof label, "PEARL / %s", shape_names[shape]);
        const ContentView view = {.screen = {W, H}, .camera = {{0, 0, 62}, 0, 0, 0, 67, .1, 100000}, .clock_ms = (double)now / 1000.0,
                                  .depth = depth};
        const ContentWindow window = {
            .window = {.effect = c.effect, .width = 34, .height = 18, .overshoot = .18, .bend = 9, .scatter = 32, .anchor_x = .5,
                       .anchor_y = 1.15, .folds = 6, .shape = shape, .seed = 2030},
            .position = {-4, 0, 0}, .visibility = sample(&c.visibility, now), .maximized = sample(&c.maximize, now), .opacity = .8,
            .title = title, .text = text, .label = label, .palette = &palette, .background = 0x101319u, .ink = 0xdfd8ccu,
            .accent = palette_ink(&palette, 180), .waveform = waveform};
        const UiTarget target = {.view = &root, .now = now};
        r = content_draw_window(&target, &view, &window);
    }
    const char *titles[1] = {title};
    if (r == ARGAND_RESULT_OK) r = ui_dock(screen, titles, 1, H);
    if (r == ARGAND_RESULT_OK && c.reader) r = draw_reader(screen);
    return r != ARGAND_RESULT_OK;
}
