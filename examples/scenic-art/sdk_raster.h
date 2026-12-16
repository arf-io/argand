#ifndef SCENIC_SDK_RASTER_H
#define SCENIC_SDK_RASTER_H

#include <argand/canvas.h>
#include <argand/frame.h>

#include "source/scenic_art.h"

/* Draw the landscape with argand_spatial_rasterize instead of the fixed-point
 * projection. Replaces *frame. Returns zero on failure. */
int scenic_sdk_render(const NrScenicArtConfig *config, uint64_t time_ms, ArgandSampleAverage average,
                      ArgandFrame **frame);

#endif
