#ifndef ARGAND_INTERNAL_PAINT_H
#define ARGAND_INTERNAL_PAINT_H

#include <argand/paint_sample.h>

#include "color_internal.h"

ArgandResult argand_palette_validate(const ArgandPaletteRamp *ramp);

static inline bool argand_address_valid(ArgandPaintAddress mode)
{
    return mode >= ARGAND_PAINT_PAD && mode <= ARGAND_PAINT_REFLECT;
}

static inline double argand_address_coordinate(double coordinate, ArgandPaintAddress mode)
{
    if (mode == ARGAND_PAINT_PAD) return fmin(fmax(coordinate, 0.0), 1.0);
    if (mode == ARGAND_PAINT_REPEAT) return argand_wrap_positive(coordinate, 1.0);
    const double position = fabs(fmod(coordinate, 2.0));
    return position <= 1.0 ? position : 2.0 - position;
}

static inline size_t argand_sample_interval(double t, size_t segments)
{
    const double intervals = (double)segments;
    size_t index = (size_t)(t * intervals);
    /* Test the representable boundary if multiplication rounds across it. */
    if (t < (double)index / intervals)
        --index;
    else if (index < segments && t >= (double)(index + 1) / intervals)
        ++index;
    return index;
}

#endif
