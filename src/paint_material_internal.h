#ifndef ARGAND_PAINT_MATERIAL_INTERNAL_H
#define ARGAND_PAINT_MATERIAL_INTERNAL_H

#include <argand/paint_sample.h>

/* The color of a sampler paint, checked; any callback failure is
 * CALLBACK_FAILED. */
ArgandResult argand_paint_sampler_sample(const ArgandPaintSampler *sampler, ArgandPaintSample sample, double index,
                                         ArgandColor *out);

#endif
