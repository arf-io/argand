/* The atlas `window` scene: three windows in 3D over the plasma
 * environment and its starfield (the "windows" screen). The sky, stars and glass meshes go through argand_backdrop_render;
 * each window's readable panel is panel.c's, drawn over the glass; the dock is a translucent shade. Formulas are the example's art. */
#include "atlas.h"
#include "look_math.h"
#include "panel.h"

#include <argand/backdrop.h>
#include <argand/shade.h>
#include <argand/window_transition.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})

enum { W = 160, H = 52, VIEW_ROWS = 48, PROMPT_TOP = 49 };
static const uint32_t seed = 2030, environment_background = 0x111018;
static const double fov = 65, near_plane = .15, far_plane = 500, star_far = 150;
static const Vec3 camera_position = {0, 12, 48};
static const double camera_pitch = -9;

typedef struct AtlasWindow {
    const char *title, *text;
    Vec3 position;
    double width, height, yaw;
    int material;
    const char *effect;
} AtlasWindow;

static const AtlasWindow windows[3] = {
    {"ATLAS / orchestration", "Requests keep their identity.\nProgress is authoritative.\nPerspective never shreds text",
     {-17, 9, 0}, 25, 20, -15, 2, "ribbon-genie"},
    {"IRIS / evidence", "Source: explicit record\nState: waiting for review\nHash: full value in metadata",
     {13, 10, -8}, 26, 19, 18, 3, "orbital-bloom"},
    {"PEARL / signal", "Native status and geometry.\nAll channels share time.\n[foreground / background]",
     {1, -7, 5}, 24, 18, 0, 1, "petal-bloom"},
};

/* The default materials: OKLab lightness .76 and chroma .08 at hue 55, 190 or 290. */
static uint32_t material_color(int material)
{
    const double hue = material == 1 ? 55 : material == 2 ? 190 : 290;
    return look_lab_color(.76, .08 * look_cos(hue), .08 * look_sin(hue));
}

/* ---- The workbench camera ---- */

typedef struct Camera3 { Vec3 position, right, up, forward; double cx, cy, focal; } Camera3;

static Camera3 scene_camera(void)
{
    Camera3 c = {.position = camera_position};
    look_basis(0, camera_pitch, 0, &c.right, &c.up, &c.forward);
    c.cx = W;
    c.cy = VIEW_ROWS * 2;
    c.focal = VIEW_ROWS * 2 * look_cos(fov * .5) / look_sin(fov * .5);
    return c;
}

/* Sample coordinates: two per column and four per row. */
static ArgandResult project_samples(const void *user, ArgandVec3 world, bool *visible, double *x, double *y, double *depth)
{
    const Camera3 *c = user;
    const Vec3 d = v3_sub(v3(world.x, world.y, world.z), c->position);
    const double z = v3_dot(d, c->forward);
    *visible = false;
    if (z < near_plane || z > far_plane) return ARGAND_RESULT_OK;
    const double f = c->focal / z;
    *x = c->cx + v3_dot(d, c->right) * f;
    *y = c->cy - v3_dot(d, c->up) * f;
    *depth = z;
    *visible = true;
    return ARGAND_RESULT_OK;
}

/* ---- Environment: plasma field and the default starfield ---- */

typedef struct Sky { uint32_t palette[256]; ArgandTimeUs time; bool ready; Camera3 camera; } Sky;

static ArgandResult env_scalar(void *user, const ArgandBackdropView *view, ArgandBackdropSample at, double *out)
{
    (void)user;
    const double x = at.x * 2, y = at.y * 4, t = view->time / 1e6;
    *out = .25 * (look_sin(x * .9 + t * 24) + look_sin(y * 1.7 - t * 18) + look_sin((x + y) * .55 + t * 11) +
                  look_sin(look_sqrt((x - 180.0) * (x - 180) + (y - 80.0) * (y - 80)) * 1.4 - t * 14));
    return ARGAND_RESULT_OK;
}

static ArgandResult env_color(void *user, const ArgandBackdropView *view, double p, ArgandRgba *out)
{
    Sky *sky = user;
    if (!sky->ready || sky->time != view->time) {
        const double t = view->time / 1e6;
        for (int i = 0; i < 256; i++) {
            const uint32_t c = look_oklch((int32_t)((.32 + .13 * look_sin(i * 360.0 / 256)) * 1e6), 50000,
                                         (int32_t)((220 + i * 1.1 + t * 4) * 1000));
            sky->palette[i] = look_lerp(environment_background, c, .42);
        }
        sky->time = view->time;
        sky->ready = true;
    }
    int ix = (int)(p * 63 + 128);
    ix = ((ix % 256) + 256) % 256;
    *out = RGB(sky->palette[ix]);
    return ARGAND_RESULT_OK;
}

/* A cell with no geometry: a braille dot over mean + 1 luminance when the
 * absolute deviation exceeds 12. */
static ArgandResult env_contrast(void *user, const ArgandRgba pixels[8], unsigned *dots)
{
    (void)user;
    double lum[8], mean = 0, variance = 0;
    unsigned mask = 0;
    for (int i = 0; i < 8; i++) {
        lum[i] = pixels[i].red * .3 + pixels[i].green * .59 + pixels[i].blue * .11;
        mean += lum[i] / 8;
    }
    for (int i = 0; i < 8; i++) {
        variance += fabs(lum[i] - mean);
        if (lum[i] > mean + 1) mask |= 1u << i;
    }
    *dots = variance > 12 && mask && mask != 255 ? mask : 0;
    return ARGAND_RESULT_OK;
}

static ArgandResult star_cell(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, int32_t z, uint32_t k, ArgandStar *out)
{
    (void)user; (void)view;
    const double side = 50;
    const uint32_t s = look_hash(seed ^ (uint32_t)x * 0x9e3779b9u ^ (uint32_t)y * 0x85ebca6bu ^ (uint32_t)z * 0xc2b2ae35u);
    *out = (ArgandStar){.position = {(x + look_random(s, k, 1)) * side, (y + look_random(s, k, 2)) * side,
                                     (z + look_random(s, k, 3)) * side},
                        .luminance = look_random(s, k, 5), .hue = look_random(s, k, 6), .phase = look_random(s, k, 4), .seed = s};
    return ARGAND_RESULT_OK;
}

static ArgandResult star_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance_ignored,
                              double depth, ArgandStarLook *out, ArgandStarMark *marks, size_t capacity)
{
    (void)user; (void)distance_ignored; (void)depth;
    const Vec3 d = v3_sub(v3(star->position.x, star->position.y, star->position.z),
                          v3(view->camera.position.x, view->camera.position.y, view->camera.position.z));
    const double distance = look_sqrt(v3_dot(d, d));
    *out = (ArgandStarLook){0};
    if (distance > star_far || distance < .4) return ARGAND_RESULT_OK;
    double exposure = look_clamp(1 / (.65 + distance * distance / 1800), .12, 1);
    exposure *= look_ease((star_far - distance) / (star_far * .2), 3) * look_ease((distance - .4) / 1.5, 3);
    const double twinkle = .83 + .17 * look_sin(view->time / 1e6 * 40 + star->phase * 360);
    out->color = RGB(look_oklch((int32_t)((.73 + star->luminance * .16) * 1e6), 20000,
                               (int32_t)((40 + star->hue * 270) * 1000)));
    marks[out->mark_count++] = (ArgandStarMark){.alpha = exposure * twinkle};
    if (exposure > .7 && out->mark_count < capacity) marks[out->mark_count++] = (ArgandStarMark){.dx = 1, .alpha = exposure * .2};
    return ARGAND_RESULT_OK;
}

static ArgandResult star_project(void *user, const ArgandBackdropView *view, const ArgandCameraPose *pose, ArgandVec3 world,
                                 bool *visible, double *x, double *y, double *depth)
{
    (void)view; (void)pose;
    Sky *sky = user;
    double px, py;
    const ArgandResult r = project_samples(&sky->camera, world, visible, &px, &py, depth);
    if (r != ARGAND_RESULT_OK || !*visible) return r;
    if (!(fabs(px) < 1e9 && fabs(py) < 1e9)) { *visible = false; return ARGAND_RESULT_OK; }
    *x = (double)(int)px;
    *y = (double)(int)py;
    return ARGAND_RESULT_OK;
}

/* ---- Glass: each window's mesh, translucent faces and its outline ---- */

static double visibility(ArgandTimeUs now)
{
    return look_ease(look_clamp((double)now / 600000.0, 0, 1), 3);
}

/* The window's stock NATIVE transition at its size. */
static ArgandResult posed(const AtlasWindow *w, ArgandWindowTransition **out)
{
    const ArgandWindowTransitionOptions o = {.width = w->width, .height = w->height};
    return argand_window_transition_create(NULL, w->effect, seed, &o, out);
}

static ArgandVec3 window_point(const AtlasWindow *w, const ArgandWindowTransition *t, double u, double v, double vis, double *alpha)
{
    Vec3 r, up, f;
    look_basis(w->yaw, 0, 0, &r, &up, &f);
    ArgandVec3 p = {0, 0, 0};
    bool visible;
    *alpha = 0;
    (void)argand_window_transition_point(t, (ArgandPoint){u, v}, vis, (ArgandCellSize){0, 0}, &p, alpha, &visible);
    const Vec3 local = v3(p.x, p.y, p.z);
    const Vec3 world = v3_add(w->position, v3_add(v3_scale(r, local.x), v3_add(v3_scale(up, local.y), v3_scale(f, -local.z))));
    return (ArgandVec3){world.x, world.y, world.z};
}

/* The glass of each window into the layer raster: faces at 28% and the
 * mesh outline at 80%, owned as half-block surfaces beneath the stars. */
static ArgandResult draw_glass(ArgandLayerRaster *raster, const Camera3 *c, ArgandTimeUs now)
{
    const ArgandLayerCamera view = {.position = {c->position.x, c->position.y, c->position.z},
                              .right = {c->right.x, c->right.y, c->right.z}, .up = {c->up.x, c->up.y, c->up.z},
                              .forward = {c->forward.x, c->forward.y, c->forward.z}, .center = {c->cx, c->cy},
                              .focal = c->focal, .near_plane = near_plane, .far_plane = far_plane};
    const ArgandLayerTag glass = {.owner = 4, .role = ARGAND_LAYER_FILL, .priority = 0, .sampling = ARGAND_GLYPHS_HALF_BLOCK};
    const double vis = visibility(now);
    if (vis < .001) return ARGAND_RESULT_OK;
    for (int i = 0; i < 3; ++i) {
        const AtlasWindow *w = &windows[i];
        ArgandWindowTransition *t;
        ArgandResult made = posed(w, &t);
        if (made != ARGAND_RESULT_OK) return made;
        const ArgandRgba color = RGB(material_color(w->material));
        const int columns = 12, rows = 8;
        for (int row = 0; row < rows; ++row) for (int col = 0; col < columns; ++col) {
            const double u0 = col / (double)columns, u1 = (col + 1) / (double)columns;
            const double v0 = row / (double)rows, v1 = (row + 1) / (double)rows;
            double a[4];
            const ArgandVec3 p[4] = {window_point(w, t, u0, v0, vis, &a[0]), window_point(w, t, u1, v0, vis, &a[1]),
                                     window_point(w, t, u1, v1, vis, &a[2]), window_point(w, t, u0, v1, vis, &a[3])};
            const double opacity = (a[0] + a[1] + a[2] + a[3]) * .25 * .8 * 1;
            if (opacity < .001) continue;
            const ArgandLayerInk face = {.color = color, .alpha = opacity * .28, .tag = glass}, edge = {.color = color, .alpha = opacity * .8, .tag = glass};
            const ArgandVec3 first[3] = {p[0], p[1], p[2]}, second[3] = {p[0], p[2], p[3]};
            ArgandResult r = argand_layer_raster_triangle(raster, &view, first, face);
            if (r == ARGAND_RESULT_OK) r = argand_layer_raster_triangle(raster, &view, second, face);
            if (r == ARGAND_RESULT_OK && row == 0) r = argand_layer_raster_line(raster, &view, p[0], p[1], edge);
            if (r == ARGAND_RESULT_OK && col == 0) r = argand_layer_raster_line(raster, &view, p[0], p[3], edge);
            if (r == ARGAND_RESULT_OK && row == rows - 1) r = argand_layer_raster_line(raster, &view, p[3], p[2], edge);
            if (r == ARGAND_RESULT_OK && col == columns - 1) r = argand_layer_raster_line(raster, &view, p[1], p[2], edge);
            if (r != ARGAND_RESULT_OK) { argand_window_transition_destroy(t); return r; }
        }
        argand_window_transition_destroy(t);
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_panel(ArgandFrame *screen, const AtlasWindow *w, const Camera3 *camera, double vis)
{
    const ArgandVec3 center = {w->position.x, w->position.y, w->position.z};
    bool visible;
    double x, y, z;
    project_samples((void *)camera, center, &visible, &x, &y, &z);
    if (!visible) return ARGAND_RESULT_OK;
    const ReadablePanel panel = {.title = w->title, .text = w->text, .ink = material_color(w->material), .framed = true,
                                 .border = ARGAND_BORDER_ROUNDED, .padding = 1, .tool_columns = 3, .min_columns = 30, .max_columns = 78,
                                 .opacity = .8, .whole = 1, .gone = .22};
    ArgandSurfaceView root;
    const UiTarget target = {.view = &root};
    const ArgandResult r = argand_surface_root(screen, &root);
    return r ? r : panel_draw(&target, &panel, (ArgandCellSize){W, H}, PROMPT_TOP, (ArgandPoint){x / 2, y / 4},
                              w->width * (camera->focal / z) / 2, w->height * (camera->focal / z) / 4, vis);
}

int atlas_render(ArgandFrame *screen, ArgandTimeUs now)
{
    Sky *sky = calloc(1, sizeof(*sky));
    if (!sky) return 1;
    sky->camera = scene_camera();
    /* One layer raster holds the sky's samples, the stars and the glass;
     * the raster's resolve decides every cell. */
    ArgandLayerRaster *raster = NULL;
    const ArgandLayerRasterOptions options = {.cells = {W, H}, .sampling = ARGAND_GLYPHS_HYBRID};
    ArgandResult r = argand_layer_raster_create(NULL, &options, &raster);
    ArgandBackdropLayer layers[2] = {{0}, {0}};
    layers[0].kind = ARGAND_BACKDROP_LAYER_FIELD;
    layers[0].field = (ArgandBackdropField){.scalar = env_scalar, .color = env_color, .contrast = env_contrast, .user = sky,
                                            .grid = ARGAND_GLYPHS_SAMPLES, .sampling = ARGAND_GLYPHS_HYBRID,
                                            .average = ARGAND_AVERAGE_SRGB};
    layers[1].kind = ARGAND_BACKDROP_LAYER_STARS;
    layers[1].stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 50, .radius = star_far,
                                        .per_cell = 1 + 250 / 125, .max_extent = 8, .cull = ARGAND_STARS_CUBE,
                                        .output = ARGAND_STARS_DOTS, .star = star_cell, .look = star_look,
                                        .project = star_project, .user = sky,
                                        .tag = {.owner = 0x10000000u, .role = ARGAND_LAYER_DETAIL, .priority = 2, .sampling = ARGAND_GLYPHS_BRAILLE}};
    const ArgandBackdropView view = {.size = {W, H}, .time = now, .background = RGB(environment_background),
                                     .camera = {.position = {camera_position.x, camera_position.y, camera_position.z}, .yaw = 0, .pitch = camera_pitch, .roll = 0},
                                     .fov_degrees = fov, .near_depth = near_plane, .far_depth = far_plane, .target = raster};
    if (r == ARGAND_RESULT_OK) r = argand_backdrop_render(layers, 2, &view, NULL);
    if (r == ARGAND_RESULT_OK) r = draw_glass(raster, &sky->camera, now);
    ArgandFrame *scene = NULL;
    if (r == ARGAND_RESULT_OK) r = argand_layer_raster_frame(raster, NULL, &scene);
    if (r == ARGAND_RESULT_OK) {
        ArgandSurfaceView root;
        const ArgandSurfaceLayer copy = {.source = scene, .region = {{0, 0}, {W, H}}, .opacity = 1};
        r = argand_surface_root(screen, &root);
        if (r == ARGAND_RESULT_OK) r = argand_surface_compose(&root, &copy, 1);
    }
    if (scene) argand_frame_destroy(scene);
    if (raster) argand_layer_raster_destroy(raster);
    const double vis = visibility(now);
    for (int i = 0; i < 3 && r == ARGAND_RESULT_OK; ++i) r = draw_panel(screen, &windows[i], &sky->camera, vis);
    const char *titles[3] = {windows[0].title, windows[1].title, windows[2].title};
    if (r == ARGAND_RESULT_OK) r = ui_dock(screen, titles, 3, PROMPT_TOP);
    free(sky);
    return r != ARGAND_RESULT_OK;
}
