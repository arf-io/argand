#ifndef ARGAND_INTERNAL_BLEND_H
#define ARGAND_INTERNAL_BLEND_H

#include <argand/blend.h>

bool argand_composite_options_valid(const ArgandCompositeOptions *options);
ArgandResult argand_composite_pixel(ArgandRgba backdrop, ArgandRgba source, const ArgandCompositeOptions *options,
                             ArgandRgba *out, double *source_weight, double *backdrop_weight);

#endif
