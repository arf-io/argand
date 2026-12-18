/* The warp background's starfield: the window background as a paint layer
 * and 420 stars flying toward the camera, as backdrop layers. */
#include <argand/window_background_warp.h>

#include <argand/numeric.h>
#include <argand/surface.h>

#include <math.h>

#include <string.h>

#include "window_background_internal.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#define PI 3.14159265358979323846

static double floor_of(double x)
{
    const int64_t i = (int64_t)x;
    return (double)(i - (x < (double)i));
}

static double random_at(uint32_t seed, uint32_t index) { return argand_hash32(seed ^ ((index + 1) * 0x9e3779b9u)) / 4294967296.0; }
static double wrap_box(double value) { const double f = value / 100 + .5; return (f - floor_of(f)) * 100 - 50; }

static ArgandResult warp_star(void *user, const ArgandBackdropView *view, int32_t cx, int32_t cy, int32_t cz, uint32_t i, ArgandStar *out)
{
    (void)user; (void)cx; (void)cy; (void)cz;
    const double ms = (double)(view->time / 1000), before = ms > 65 ? ms - 65 : 0;
    const double travel[3] = {0, 0, ms * 5 / 1000}, previous[3] = {0, 0, before * 5 / 1000};
    const ArgandVec3 c = view->camera.position;
    const double camera[3] = {c.x, c.y, -c.z};
    double world[3];
    for (int k = 0; k < 3; k++) world[k] = camera[k] + wrap_box((random_at(7331, i * 3 + (uint32_t)k) - .5) * 100 - travel[k] - camera[k]);
    *out = (ArgandStar){.position = {world[0], world[1], -world[2]},
                        .previous = {world[0] + travel[0] - previous[0], world[1] + travel[1] - previous[1], -(world[2] + travel[2] - previous[2])},
                        .has_previous = true, .hue = 170 + random_at(2941, i) * 160, .seed = i};
    return ARGAND_RESULT_OK;
}

static ArgandResult warp_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double z, ArgandStarLook *out,
                             ArgandStarMark *marks, size_t capacity)
{
    (void)view; (void)distance; (void)capacity;   /* one mark */
    const double v = 1 - z / 70, a = v < .18 ? .18 : v > 1 ? 1 : v;
    ArgandRgba ink;
    const ArgandResult r = argand_window_palette_ink(argand_window_background_palette(user), star->hue, &ink);
    if (r) return r;
    *out = (ArgandStarLook){.color = ink, .mark_count = 1, .trail_alpha = a};
    marks[0] = (ArgandStarMark){.alpha = a, .scalar = z < 8 ? '*' : z < 20 ? 0x2219 : 0xb7};
    return ARGAND_RESULT_OK;
}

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

typedef struct Vec { double x, y, z; } Vec;
static Vec vec(double x, double y, double z) { return (Vec){x, y, z}; }
static Vec add(Vec a, Vec b) { return vec(a.x + b.x, a.y + b.y, a.z + b.z); }
static Vec scale(Vec a, double b) { return vec(a.x * b, a.y * b, a.z * b); }
static double dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static ArgandResult warp_project(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world, bool *visible,
                                 double *x, double *y, double *depth)
{
    (void)user;
    const double rad = PI / 180;
    const double cy = argand_series_cos(camera->yaw * rad), sy = argand_series_sin(camera->yaw * rad);
    const double cp = argand_series_cos(camera->pitch * rad), sp = argand_series_sin(camera->pitch * rad);
    const double cr = argand_series_cos(camera->roll * rad), sr = argand_series_sin(camera->roll * rad);
    const Vec f = vec(sy * cp, sp, -cy * cp), a = vec(cy, 0, sy), bb = vec(-sy * sp, cp, cy * sp);
    const Vec r = add(scale(a, cr), scale(bb, sr)), u = add(scale(bb, cr), scale(a, -sr));
    const Vec d = vec(world.x - camera->position.x, world.y - camera->position.y, world.z - camera->position.z);
    const double z = dot(d, f);
    *visible = false;
    if (z < view->near_depth || z > view->far_depth) return ARGAND_RESULT_OK;
    const double focal = view->size.columns / (2 * series_tan(view->fov_degrees * PI / 180 / 2));
    *x = view->size.columns / 2.0 + dot(d, r) * focal / z;
    *y = view->size.rows / 2.0 - dot(d, u) * focal / (z * 2);
    *depth = z;
    *visible = true;
    return ARGAND_RESULT_OK;
}

/* The observatory flight: 420 stars in an 80-unit box carried toward +Z at
 * 5 units a second and wrapped, each reporting where it will be 65 ms on
 * as its trail, in the palette's inks at hues 190 to 320. */
static ArgandResult observatory_star(void *user, const ArgandBackdropView *view, int32_t cx, int32_t cy, int32_t cz, uint32_t i, ArgandStar *out)
{
    (void)user; (void)cx; (void)cy; (void)cz;
    const double ms = (double)(view->time / 1000) / 1000.0 * 1000, travel = 5 * ms / 1000;
    const double velocity[3] = {0, 0, 1}, exposure = 5 * 65.0 / 1000;
    const ArgandVec3 c = view->camera.position;
    const double position[3] = {c.x, c.y, -c.z};
    double point[3];
    for (int k = 0; k < 3; k++) {
        const double f = ((random_at(7331, i * 3 + (uint32_t)k) - .5) * 80 - velocity[k] * travel - position[k]) / 80 + .5;
        point[k] = (f - floor_of(f)) * 80 - 40;
    }
    *out = (ArgandStar){.position = {point[0], point[1], point[2]},
                        .previous = {point[0] + velocity[0] * exposure, point[1] + velocity[1] * exposure, point[2] + velocity[2] * exposure},
                        .has_previous = true, .hue = 190 + random_at(2941, i) * 130, .seed = i};
    return ARGAND_RESULT_OK;
}

/* A trail when its far end projects; otherwise one braille dot. */
static ArgandResult observatory_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance, double z, ArgandStarLook *out,
                                    ArgandStarMark *marks, size_t capacity)
{
    (void)view; (void)distance; (void)capacity;   /* one mark */
    const double v = 1 - z / 55, a = v < .15 ? .15 : v > 1 ? 1 : v;
    ArgandRgba ink;
    const ArgandResult r = argand_window_palette_ink(argand_window_background_palette(user), star->hue, &ink);
    if (r) return r;
    *out = (ArgandStarLook){.color = ink, .mark_count = 1, .trail_alpha = a};
    marks[0] = (ArgandStarMark){.alpha = a, .dot = true, .when = ARGAND_STAR_MARK_WITHOUT_TRAIL};
    return ARGAND_RESULT_OK;
}

/* The point turned by -yaw about Y, -pitch about X and -roll about Z with
 * the camera at the origin, depth 0.2 to 150, a horizontal field of view,
 * rows counted twice. */
static ArgandResult observatory_project(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 point, bool *visible,
                                        double *out_x, double *out_y, double *depth)
{
    (void)user;
    double x = point.x, y = point.y, z = point.z;
    const double yaw = -camera->yaw * PI / 180, pitch = -camera->pitch * PI / 180, roll = -camera->roll * PI / 180;
    double nx = x * argand_cos(yaw) + z * argand_sin(yaw), nz = -x * argand_sin(yaw) + z * argand_cos(yaw);
    x = nx; z = nz;
    double ny = y * argand_cos(pitch) - z * argand_sin(pitch);
    nz = y * argand_sin(pitch) + z * argand_cos(pitch);
    y = ny; z = nz;
    nx = x * argand_cos(roll) - y * argand_sin(roll);
    ny = x * argand_sin(roll) + y * argand_cos(roll);
    x = nx; y = ny;
    *visible = false;
    if (!isfinite(x + y + z) || z < .2 || z > 150) return ARGAND_RESULT_OK;
    const double f = view->size.columns / (2 * argand_tan(view->fov_degrees * PI / 360));
    *out_x = view->size.columns / 2.0 + x * f / z;
    *out_y = view->size.rows / 2.0 - y * f / z / 2;
    *depth = z;
    *visible = true;
    return ARGAND_RESULT_OK;
}

static ArgandResult field_paint(void *user, const ArgandBackdropView *view, ArgandCellLayer *cells)
{
    ArgandFrame *frame;
    ArgandResult result = argand_frame_create(NULL, view->size, &frame);
    if (result != ARGAND_RESULT_OK) return result;
    ArgandSurfaceView root;
    result = argand_surface_root(frame, &root);
    if (result == ARGAND_RESULT_OK)
        result = argand_surface_shade(&root, (ArgandCellRect){{0, 0}, view->size}, view->time, ARGAND_MOTION_FULL, argand_window_background_shade, user, 0);
    if (result == ARGAND_RESULT_OK) result = argand_cell_layer_read_frame(cells, frame);
    argand_frame_destroy(frame);
    return result;
}

ArgandResult argand_window_background_warp(ArgandWindowBackground *background, ArgandBackdropLayer layers[ARGAND_WINDOW_WARP_LAYERS])
{
    if (!background || !layers) return ARGAND_RESULT_INVALID_ARGUMENT;
    memset(layers, 0, ARGAND_WINDOW_WARP_LAYERS * sizeof *layers);
    layers[0].kind = ARGAND_BACKDROP_LAYER_PAINT;
    layers[0].paint = (ArgandBackdropPaint){.paint = field_paint, .user = background};
    layers[1].kind = ARGAND_BACKDROP_LAYER_STARS;
    const bool observatory = argand_window_background_variant_(background) == ARGAND_WINDOW_BACKGROUND_OBSERVATORY;
    layers[1].stars = (ArgandStarfield){.source = ARGAND_STARS_LIST, .count = 420, .star = observatory ? observatory_star : warp_star,
                                        .look = observatory ? observatory_look : warp_look,
                                        .project = observatory ? observatory_project : warp_project,
                                        .user = background, .paint = {.rounding = ARGAND_MIX_ROUND_WEIGHTED, .flatten = ARGAND_FLATTEN_HALF_BLOCKS}};
    return ARGAND_RESULT_OK;
}
