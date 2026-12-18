#ifndef ARGAND_LAYER_RASTER_INTERNAL_H
#define ARGAND_LAYER_RASTER_INTERNAL_H

#include <argand/layer_raster.h>

/* The allocator the raster was created with, for work storage of the
 * functions that draw into it. */
const ArgandAllocator *argand_layer_raster_allocator_(const ArgandLayerRaster *raster);

#endif
