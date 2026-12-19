/* The work graph's formulas: the kernels, the kind hue, the
 * depth-faded and compact cards, the star field and the chrome's caret
 * and header. Shared by the example and the scene-json runner. */
#include "graph3d_art.h"

#include <argand/color.h>
#include <argand/numeric.h>
#include <argand/paint_mix.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})
#define TEXT(s) ((ArgandByteView){(s), strlen(s)})

enum { WORK_NODES = 8 };
static const ArgandVec3 eye = {0, 8, 162};
static const double field_degrees = 64;
static double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static char compact_labels[64][64];

double graph3d_table_sin(void *user, double degrees) { (void)user; return argand_table_sin(degrees); }
double graph3d_table_cos(void *user, double degrees) { (void)user; return argand_table_cos(degrees); }
double graph3d_newton_sqrt(void *user, double value) { (void)user; return argand_newton_sqrt(value); }
/* A hashed unit value: the example's per-node and per-star randomness. */
static double look_random(uint32_t seed, uint32_t index, uint32_t salt)
{
    return (argand_hash32(seed ^ (index * 0x9e3779b9u) ^ (salt * 0x85ebca6bu)) >> 8) / 16777216.0;
}

/* OKLCH in millionths and thousandths of a degree, through the table sine,
 * bisected into gamut in 16 steps and snapped in linear light. */
ArgandRgba graph3d_oklch(int32_t l, int32_t c, int32_t h)
{
    if (!l) return RGB(0);
    if (l == 1000000) return RGB(0xffffffu);
    const ArgandColor lab = {.space = ARGAND_COLOR_OKLAB, .channel = {l / 1e6, c / 1e6 * argand_table_cos(h / 1000.0), c / 1e6 * argand_table_sin(h / 1000.0), 0}, .alpha = 1};
    ArgandRgba out = {0, 0, 0, 255};
    argand_color_to_rgba_with(lab, (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 16}, &out);
    out.alpha = 255;
    return out;
}

/* Focal length in samples of a view rows tall with a vertical field in degrees. */
double graph3d_focal(double rows, double fov)
{
    return rows * 2 * argand_table_cos(fov * .5) / argand_table_sin(fov * .5);
}

/* The hue of a kind: OKLCH 0.73 / 0.08 at a hashed angle. */
ArgandRgba graph3d_kind_hue(const char *kind)
{
    return graph3d_oklch(730000, 80000, (int32_t)(argand_hash32((uint32_t)(uint8_t)kind[0] * 17 + (uint8_t)kind[1]) % 360000));
}

/* The compact card of a packed layout in perspective: a diamond (filled
 * when selected) and the label cut with an ellipsis, three rows high (five
 * when selected), its width scaled by depth. */
static void compact(const ArgandGraphSceneCardState *state, ArgandGraphSceneCard *card)
{
    const ArgandByteView label = card->rows[1].text;  /* The work card's label row. */
    const int length = (int)label.count;
    const double scale = clampd(65 / (state->depth < 12 ? 12 : state->depth), .5, 1.4);
    const uint32_t width = (uint32_t)floor(clampd((length + 5) * scale, 9, state->selected ? 30 : 23) + .5);
    const int limit = (int)width - 5, shown = length > limit ? limit - 1 : length;
    char *text = compact_labels[state->index];
    snprintf(text, sizeof compact_labels[0], "%s %.*s%s", state->selected ? "◆" : "◇", shown, label.data,
             shown < length ? "…" : "");
    static ArgandGraphSceneRow row;   /* The view reads it before the next call. */
    row = (ArgandGraphSceneRow){.text = TEXT(text), .color = RGB(0xe4dfd2u)};
    card->rows = &row;
    card->row_count = 1;
    card->padding = (ArgandBoxInsets){.left = 0, .top = 0, .right = 0, .bottom = 0};
    card->min_columns = card->max_columns = width;
    card->min_rows = state->selected ? 5 : 3;
}

/* Cards fade with depth, the panel slightly more than its ink, and sit on
 * the node's projection, rounded to a cell. */
ArgandResult graph3d_fade_card(void *user, const ArgandGraphSceneCardState *state, ArgandGraphSceneCard *card)
{
    if (*(const bool *)user) compact(state, card);
    if (state->selected) card->border = argand_border_glyphs(ARGAND_BORDER_DOUBLE);
    ArgandCellSize size;
    const ArgandResult result = argand_graph_scene_card_size(card, &size);
    const double fade = clampd(150 / (state->depth + 30), .25, 1);
    card->fill_opacity = .91 * fade;
    card->ink_opacity = fade;
    card->placed = true;
    card->origin = (ArgandCellPoint){(int32_t)floor(state->sample.x / 2 - size.columns / 2.0 + .5),
                                     (int32_t)floor(state->sample.y / 4 - size.rows / 2.0 + .5)};
    return result;
}

typedef struct Sky { uint32_t seed; double far; const ArgandLayerCamera *view; } Sky;

static ArgandResult star_cell(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, int32_t z, uint32_t k,
                              ArgandStar *out)
{
    (void)view;
    const Sky *s = user;
    const double side = 50;
    const uint32_t seed = argand_hash32(s->seed ^ (uint32_t)x * 0x9e3779b9u ^ (uint32_t)y * 0x85ebca6bu ^ (uint32_t)z * 0xc2b2ae35u);
    *out = (ArgandStar){.position = {(x + look_random(seed, k, 1)) * side, (y + look_random(seed, k, 2)) * side,
                                     (z + look_random(seed, k, 3)) * side},
                        .luminance = look_random(seed, k, 5), .hue = look_random(seed, k, 6),
                        .phase = look_random(seed, k, 4), .seed = seed};
    return ARGAND_RESULT_OK;
}

static double smooth(double p)
{
    double out = 0;
    argand_ease(ARGAND_SMOOTH, clampd(p, 0, 1), &out);
    return out;
}

/* Brightness falls with distance and fades at both ends of the range; the
 * brightest stars get a glint one sample to the right. */
static ArgandResult star_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance_ignored,
                              double depth, ArgandStarLook *out, ArgandStarMark *marks, size_t capacity)
{
    (void)distance_ignored;
    (void)depth;
    const Sky *s = user;
    const ArgandVec3 d = {star->position.x - view->camera.position.x, star->position.y - view->camera.position.y,
                          star->position.z - view->camera.position.z};
    const double distance = argand_newton_sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    *out = (ArgandStarLook){0};
    if (distance > s->far || distance < .4) return ARGAND_RESULT_OK;
    double exposure = clampd(1 / (.65 + distance * distance / 1800), .12, 1);
    exposure *= smooth((s->far - distance) / (s->far * .2)) * smooth((distance - .4) / 1.5);
    const double twinkle = .83 + .17 * argand_table_sin(view->time / 1e6 * 40 + star->phase * 360);
    out->color = graph3d_oklch((int32_t)((.73 + star->luminance * .16) * 1e6), 20000, (int32_t)((40 + star->hue * 270) * 1000));
    marks[out->mark_count++] = (ArgandStarMark){.alpha = exposure * twinkle};
    if (exposure > .7 && out->mark_count < capacity) marks[out->mark_count++] = (ArgandStarMark){.dx = 1, .alpha = exposure * .2};
    return ARGAND_RESULT_OK;
}

/* Stars land where the graph's raster puts world points, truncated to a sample. */
static ArgandResult star_project(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world,
                                 bool *visible, double *x, double *y, double *depth)
{
    (void)view;
    (void)camera;
    const ArgandLayerCamera *v = ((const Sky *)user)->view;
    const ArgandVec3 d = {world.x - v->position.x, world.y - v->position.y, world.z - v->position.z};
    const double z = d.x * v->forward.x + d.y * v->forward.y + d.z * v->forward.z;
    *visible = false;
    if (z < v->near_plane || z > v->far_plane) return ARGAND_RESULT_OK;
    const double f = v->focal / z;
    const double px = v->center.x + (d.x * v->right.x + d.y * v->right.y + d.z * v->right.z) * f;
    const double py = v->center.y - (d.x * v->up.x + d.y * v->up.y + d.z * v->up.z) * f;
    if (!(fabs(px) < 1e9 && fabs(py) < 1e9)) return ARGAND_RESULT_OK;
    *x = (double)(int)px;
    *y = (double)(int)py;
    *depth = z;
    *visible = true;
    return ARGAND_RESULT_OK;
}

static Sky sky = {2030, 150, NULL};
static const ArgandMath table_math = {.sine = graph3d_table_sin, .cosine = graph3d_table_cos, .arc_tangent = NULL, .square_root = graph3d_newton_sqrt, .user = NULL};

/* Seventy stars (one per lattice cell) within 150 units of the camera. */
ArgandResult graph3d_draw_sky(void *user, ArgandLayerRaster *raster, const ArgandLayerCamera *view, ArgandTimeUs now)
{
    (void)user;
    sky.view = view;
    const ArgandStarfield stars = {.source = ARGAND_STARS_LATTICE, .cell_size = 50, .radius = sky.far, .per_cell = 1 + 70 / 125,
                                   .max_extent = 8, .cull = ARGAND_STARS_CUBE, .output = ARGAND_STARS_DOTS, .star = star_cell,
                                   .look = star_look, .project = star_project, .user = &sky};
    const ArgandCellSize samples = argand_layer_raster_samples(raster);
    const ArgandBackdropView backdrop = {.size = {samples.columns / 2, samples.rows / 4}, .time = now,
                                         .camera = {.position = eye, .yaw = 0, .pitch = 0, .roll = 0}, .fov_degrees = field_degrees,
                                         .near_depth = view->near_plane, .far_depth = view->far_plane, .math = &table_math,
                                         .target = raster,
                                         .star_tag = {.owner = 0x10000000u, .role = ARGAND_LAYER_DETAIL, .priority = 2, .sampling = ARGAND_GLYPHS_BRAILLE}};
    const ArgandBackdropLayer layer = {.kind = ARGAND_BACKDROP_LAYER_STARS, .stars = stars};
    return argand_backdrop_render(&layer, 1, &backdrop, NULL);
}

ArgandResult graph3d_header_fill(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)user;
    const ArgandMixOptions tint = {.ink = ARGAND_MIX_INK_TINTED};
    return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, RGB(0x0b1118u), .9, &tint);
}

/* The compact prompt's caret breathes: 0.25 + 0.15 sin(t / 12 ms) of a warm grey. */
ArgandResult graph3d_breathe(void *user, ArgandCaretState *caret)
{
    (void)user;
    caret->tint_alpha = caret->motion == ARGAND_MOTION_FULL ? .25 + .15 * argand_table_sin((double)caret->now / 12000.0) : .4;
    return ARGAND_RESULT_OK;
}
