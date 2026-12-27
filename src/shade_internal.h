#ifndef ARGAND_INTERNAL_SHADE_H
#define ARGAND_INTERNAL_SHADE_H

#include <argand/shade.h>

#include "frame_internal.h"

#include <string.h>

static inline int64_t argand_shade_right(ArgandCellRect rect) { return (int64_t)rect.origin.x + rect.size.columns; }
static inline int64_t argand_shade_bottom(ArgandCellRect rect) { return (int64_t)rect.origin.y + rect.size.rows; }

static inline ArgandCellRect argand_shade_intersect(ArgandCellRect a, ArgandCellRect b)
{
    const int64_t x0 = a.origin.x > b.origin.x ? a.origin.x : b.origin.x;
    const int64_t y0 = a.origin.y > b.origin.y ? a.origin.y : b.origin.y;
    const int64_t x1 = argand_shade_right(a) < argand_shade_right(b) ? argand_shade_right(a) : argand_shade_right(b);
    const int64_t y1 = argand_shade_bottom(a) < argand_shade_bottom(b) ? argand_shade_bottom(a) : argand_shade_bottom(b);
    if (x1 <= x0 || y1 <= y0) return (ArgandCellRect){{(int32_t)x0,(int32_t)y0},{0,0}};
    return (ArgandCellRect){{(int32_t)x0,(int32_t)y0},{(uint32_t)(x1-x0),(uint32_t)(y1-y0)}};
}

/* A continuation reports its own background and no glyph. */
ArgandShadeCell argand_shade_cell_at(const ArgandFrame *frame, size_t index);
/* Write at a frame position. A two-column glyph reaching frame column
 * limit or beyond is written as its background only. The glyph carries what it is given: where it leads, as a
 * number of the stage's table, and how its letters look. */
ArgandResult argand_shade_write(ArgandFrame *stage, ArgandCellPoint at, int64_t limit, const ArgandShadeCell *cell,
                                FrameCarry carried, ArgandOwnerToken owner);
/* What a shade leaves of a link and of letters: the glyph it was given, in whatever colors, leads where it did and
 * looks as it did. */
static inline bool argand_shade_same_glyph(const ArgandShadeCell *a, const ArgandShadeCell *b)
{
    return a->glyph.count && a->glyph.count == b->glyph.count && !memcmp(a->glyph.data,b->glyph.data,a->glyph.count);
}

#endif
