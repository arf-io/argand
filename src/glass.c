/* A pane of glass over a frame: what lies beneath, displaced, blurred and tinted (glass.h). */
#include "glass_internal.h"

#include "cell_blend_internal.h"
#include "color_internal.h"
#include "component_internal.h"
#include "glyphs_internal.h"
#include "heap_internal.h"
#include "shade_internal.h"
#include "surface_internal.h"

#include <argand/mix.h>

#include <math.h>

enum { ACROSS = 4, DOWN = 8, POINTS = ACROSS * DOWN, PASSES = 3, FARTHEST = 1 << 20 };

/* A point: linear light times alpha, and alpha. */
typedef struct Light { float at[4]; } Light;

typedef struct Glass {
    const ArgandGlass *glass;
    const ArgandSurfaceView *view;
    const ArgandFrame *frame;       /* As it was before the glass. */
    CellBlend tint, look;           /* `look` draws points: for every terminal where the tint is still to come. */
    ArgandShadeCell pane;
    bool tinted, seen;              /* Something lies over, and something is displaced or blurred. */
    int64_t across, down;           /* The refraction, in points. */
    /* The points of `area`, blurred. NULL where whole cells are shown as they are. */
    Light *points;
    ArgandCellRect area;
} Glass;

static bool within(double value, double limit) { return value >= -limit && value <= limit; }

/* What the options come to: SUBCELL and the defaults for new work, unless they are taken as they stand. */
static ArgandCompositeOptions composite_of(const ArgandGlass *glass)
{
    ArgandCompositeOptions out = glass->composite;
    if (glass->as_given) return out;
    out.method = ARGAND_COMPOSITE_METHOD_SUBCELL;
    if (out.space == ARGAND_COLOR_SRGB) out.space = ARGAND_COLOR_DEFAULT;
    if (out.gamut == ARGAND_GAMUT_CLIP) out.gamut = ARGAND_GAMUT_DEFAULT;
    return out;
}

bool argand_glass_valid(const ArgandGlass *glass)
{
    if (!glass || !(glass->frost >= 0 && glass->frost <= ARGAND_GLASS_FROST_MAX) || !within(glass->refraction.x, INT32_MAX) ||
        !within(glass->refraction.y, INT32_MAX)) return false;
    const ArgandCompositeOptions composite = composite_of(glass);
    return argand_cell_composite_valid(&composite);
}

static int64_t held(int64_t value, int64_t low, int64_t high) { return value < low ? low : value > high ? high : value; }

/* ---- the points beneath ---- */

static void lay_point(Light *out, ArgandRgba color)
{
    const float alpha = (float)color.alpha / 255;
    *out = (Light){{(float)argand_srgb_decode_byte(color.red) * alpha, (float)argand_srgb_decode_byte(color.green) * alpha,
                    (float)argand_srgb_decode_byte(color.blue) * alpha, alpha}};
}

static ArgandRgba seen_point(Light light)
{
    const double alpha = light.at[3];
    if (!(alpha > .5 / 255)) return (ArgandRgba){0};
    return (ArgandRgba){argand_srgb_encode_byte(light.at[0] / alpha), argand_srgb_encode_byte(light.at[1] / alpha),
                        argand_srgb_encode_byte(light.at[2] / alpha), (uint8_t)(alpha * 255 + .5)};
}

/* How much of a cell the strokes of a letter cover, about: what is left of a text that is blurred. */
#define LETTER_SHARE .2

/* The colors of a cell's points. A character that is no picture has its color everywhere, on both halves of a wide one. */
static void points_of(const ArgandFrame *frame, size_t index, ArgandRgba out[POINTS])
{
    const FrameCell *lead = &frame->cells[index - frame->cells[index].continuation];
    const ArgandRgba ground = frame->cells[index].background.color;
    const ArgandShadeCell cell = argand_shade_cell_at(frame, (size_t)(lead - frame->cells));
    double cover[POINTS];
    const bool picture = lead->columns != 2 && argand_cell_glyph_cover(cell.glyph, cover);
    const bool inked = cell.glyph.count && cell.style.foreground.alpha;
    ArgandRgba ink = cell.style.foreground;
    if (inked && picture && ink.alpha < 255 && ground.alpha) (void)argand_rgba_composite(ground, ink, NULL, &ink);
    const ArgandRgba flat = inked && !picture && !argand_glyph_ink(cell.glyph).decorative ? argand_ink_mixed(ink, ground, LETTER_SHARE) : ground;
    for (unsigned i = 0; i < POINTS; ++i) out[i] = inked && picture ? argand_ink_mixed(ink, ground, cover[i]) : flat;
}

/* A box blur along a line, three times over: as wide as `reach` on either side together, with a part of a point at the ends, so
 * that a frost that grows does so evenly. */
static void blur_line(Light *line, Light *other, size_t count, double reach)
{
    const double half = reach / PASSES;
    const int64_t whole = (int64_t)half, last = (int64_t)count - 1;
    const double part = half - (double)whole, scale = 1 / (2 * half + 1);
    for (unsigned pass = 0; pass < PASSES; ++pass) {
        const Light *from = pass & 1 ? other : line;
        Light *to = pass & 1 ? line : other;
        for (unsigned c = 0; c < 4; ++c) {
            double sum = 0;
            for (int64_t k = -whole; k <= whole; ++k) sum += from[held(k, 0, last)].at[c];
            for (int64_t i = 0; i <= last; ++i) {
                const double next = from[held(i + whole + 1, 0, last)].at[c];
                const double ends = (double)from[held(i - whole - 1, 0, last)].at[c] + next;
                to[i].at[c] = (float)(fmax(sum + part * ends, 0) * scale);
                sum += next - (double)from[held(i - whole, 0, last)].at[c];
            }
        }
    }
    for (size_t i = 0; i < count; ++i) line[i] = other[i];     /* The last of three passes wrote there. */
}

/* The part of the frame that is seen through `clip`, with as much around it as a frost takes from. */
static ArgandCellRect area_of(const Glass *g, ArgandCellRect clip)
{
    const int64_t wide = g->frame->size.columns, high = g->frame->size.rows, reach = (int64_t)ceil(g->glass->frost);
    const int64_t right = -g->across, bottom = -g->down;   /* Where the glass looks, in points from where it is. */
    const int64_t x0 = held(clip.origin.x + (int64_t)floor((double)right / ACROSS) - reach, 0, wide - 1);
    const int64_t y0 = held(clip.origin.y + (int64_t)floor((double)bottom / DOWN) - reach, 0, high - 1);
    const int64_t x1 = held(argand_shade_right(clip) + (int64_t)ceil((double)right / ACROSS) + reach, x0 + 1, wide);
    const int64_t y1 = held(argand_shade_bottom(clip) + (int64_t)ceil((double)bottom / DOWN) + reach, y0 + 1, high);
    return (ArgandCellRect){{(int32_t)x0, (int32_t)y0}, {(uint32_t)(x1 - x0), (uint32_t)(y1 - y0)}};
}

static ArgandResult look_beneath(Glass *g, ArgandCellRect clip)
{
    g->area = area_of(g, clip);
    const size_t wide = (size_t)g->area.size.columns * ACROSS, high = (size_t)g->area.size.rows * DOWN, longest = wide > high ? wide : high;
    /* The points, and two lines to blur in. */
    if (longest > SIZE_MAX / sizeof(Light) / (high + 2)) return ARGAND_RESULT_OUT_OF_RANGE;
    g->points = argand_heap_alloc(&g->frame->allocator, (wide * high + 2 * longest) * sizeof(Light));
    if (!g->points) return ARGAND_RESULT_ALLOCATION_FAILED;
    for (uint32_t row = 0; row < g->area.size.rows; ++row)
        for (uint32_t column = 0; column < g->area.size.columns; ++column) {
            ArgandRgba colors[POINTS];
            points_of(g->frame, argand_frame_index(g->frame, (ArgandCellPoint){g->area.origin.x + (int32_t)column, g->area.origin.y + (int32_t)row}), colors);
            Light *cell = g->points + (size_t)row * DOWN * wide + (size_t)column * ACROSS;
            for (unsigned i = 0; i < POINTS; ++i) lay_point(&cell[i / ACROSS * wide + i % ACROSS], colors[i]);
        }
    if (!(g->glass->frost > 0)) return ARGAND_RESULT_OK;
    /* The points are as wide as they are high. */
    Light *line = g->points + wide * high, *other = line + longest;
    const double reach = g->glass->frost * ACROSS;
    for (size_t y = 0; y < high; ++y) blur_line(g->points + y * wide, other, wide, reach);
    for (size_t x = 0; x < wide; ++x) {
        for (size_t y = 0; y < high; ++y) line[y] = g->points[y * wide + x];
        blur_line(line, other, high, reach);
        for (size_t y = 0; y < high; ++y) g->points[y * wide + x] = line[y];
    }
    return ARGAND_RESULT_OK;
}

/* ---- the cells ---- */

/* What is seen at a cell through glass without a tint. */
static ArgandResult beneath(const Glass *g, ArgandCellPoint at, ArgandShadeCell *out)
{
    if (!g->points) {
        const ArgandCellPoint from = {(int32_t)held(at.x - g->across / ACROSS, 0, (int64_t)g->frame->size.columns - 1),
                                      (int32_t)held(at.y - g->down / DOWN, 0, (int64_t)g->frame->size.rows - 1)};
        *out = argand_shade_cell_at(g->frame, argand_frame_index(g->frame, from));
        return ARGAND_RESULT_OK;
    }
    const int64_t wide = (int64_t)g->area.size.columns * ACROSS, high = (int64_t)g->area.size.rows * DOWN;
    const int64_t x0 = ((int64_t)at.x - g->area.origin.x) * ACROSS - g->across, y0 = ((int64_t)at.y - g->area.origin.y) * DOWN - g->down;
    ArgandRgba colors[POINTS];
    for (int64_t i = 0; i < POINTS; ++i)
        colors[i] = seen_point(g->points[held(y0 + i / ACROSS, 0, high - 1) * wide + held(x0 + i % ACROSS, 0, wide - 1)]);
    return argand_cell_blend_points(&g->look, colors, at, out);
}

/* Glass that a soft mask leaves only a part of: a mix of what is there with and without it. */
static ArgandResult worn(const Glass *g, const ArgandShadeCell *below, double weight, ArgandCellPoint at, ArgandShadeCell *cell)
{
    double cover[2][POINTS] = {{0}};
    if (below->columns != 2 && cell->columns != 2 && (!below->glyph.count || argand_cell_glyph_cover(below->glyph, cover[0])) &&
        (!cell->glyph.count || argand_cell_glyph_cover(cell->glyph, cover[1]))) {
        ArgandRgba colors[POINTS];
        for (unsigned i = 0; i < POINTS; ++i)
            colors[i] = argand_ink_mixed(argand_ink_mixed(cell->style.foreground, cell->style.background, cover[1][i]),
                                         argand_ink_mixed(below->style.foreground, below->style.background, cover[0][i]), weight);
        return argand_cell_blend_points(&g->tint, colors, at, cell);
    }
    /* A letter is there or not. */
    const ArgandRgba ground = argand_ink_mixed(cell->style.background, below->style.background, weight);
    const ArgandRgba ink = argand_shade_same_glyph(cell, below) ? argand_ink_mixed(cell->style.foreground, below->style.foreground, weight) : (weight >= .5 ? cell : below)->style.foreground;
    if (weight < .5) *cell = *below;
    cell->style = (ArgandCellStyle){.foreground = ink, .background = ground};
    return ARGAND_RESULT_OK;
}

static ArgandResult glaze(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    (void)keep;
    const Glass *g = context;
    const ArgandCellPoint at = {(int32_t)((int64_t)g->view->bounds.origin.x + sample->cell.x), (int32_t)((int64_t)g->view->bounds.origin.y + sample->cell.y)};
    ArgandShadeCell cell = sample->below;
    ArgandResult result = g->seen ? beneath(g, at, &cell) : ARGAND_RESULT_OK;
    if (result == ARGAND_RESULT_OK && g->tinted)
        result = argand_cell_blend_at(&g->tint, &cell, &g->pane, (const double[2]){1, 1},
                                      (uint64_t)sample->position.y * sample->size.columns + (uint64_t)sample->position.x, at, &cell);
    double weight = 1;
    if (result == ARGAND_RESULT_OK) result = argand_surface_coverage(g->view, sample->cell, &weight);
    if (result == ARGAND_RESULT_OK && weight < 1) result = worn(g, &sample->below, weight, at, &cell);
    if (result == ARGAND_RESULT_OK) *out = cell;
    return result;
}

ArgandResult argand_surface_glass(const ArgandSurfaceView *view, ArgandCellRect local, const ArgandGlass *glass, ArgandOwnerToken owner)
{
    if (!view || !view->frame || !argand_glass_valid(glass)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSurfaceView part;
    ArgandCellRect clip;
    const ArgandCompositeOptions composite = composite_of(glass);
    Glass g = {.glass = glass, .view = view, .frame = view->frame, .pane = {.style = {.background = glass->tint}},
               .tinted = glass->tint.alpha || composite.operation != ARGAND_COMPOSITE_SOURCE_OVER,
               .across = (int64_t)round(fmin(fmax(glass->refraction.x, -FARTHEST), FARTHEST) * ACROSS),
               .down = (int64_t)round(fmin(fmax(glass->refraction.y, -FARTHEST), FARTHEST) * DOWN)};
    g.seen = glass->frost > 0 || g.across || g.down;
    if ((!g.seen && !g.tinted) || !local.size.columns || !local.size.rows) return ARGAND_RESULT_OK;
    ArgandResult result = argand_surface_child(view, local, NULL, &part);
    if (result == ARGAND_RESULT_OK) result = argand_surface_clip(&part, &clip);
    if (result != ARGAND_RESULT_OK || !clip.size.columns || !clip.size.rows) return result;
    g.tint = g.look = argand_cell_blend_ready(&composite, view->frame->glyphs, view->frame->terminal);
    if (g.tinted) g.look.fit.terminal = NULL;
    if (glass->frost > 0 || g.across % ACROSS || g.down % DOWN) result = look_beneath(&g, clip);
    if (result == ARGAND_RESULT_OK) result = argand_surface_shade(view, local, 0, ARGAND_MOTION_REDUCED, glaze, &g, owner);
    argand_heap_free(&view->frame->allocator, g.points);
    return result;
}

ArgandResult argand_paint_glass(ArgandPaintContext *paint, ArgandCellRect local, const ArgandGlass *glass)
{
    return paint ? argand_surface_glass(paint->surface, local, glass, paint->owner) : ARGAND_RESULT_INVALID_ARGUMENT;
}
