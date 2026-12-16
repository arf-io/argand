#ifndef ARGAND_INTERNAL_SURFACE_H
#define ARGAND_INTERNAL_SURFACE_H

#include <argand/surface.h>

ArgandResult argand_surface_limit(ArgandSurfaceView *view, ArgandCellPoint parent_origin, ArgandCellRect clip);

/* The view is initialized. Mask bounds are in frame coordinates. */
ArgandResult argand_surface_attach_mask(ArgandSurfaceView *view, const ArgandSurfaceMask *mask);

bool argand_surface_contains_frame(const ArgandSurfaceView *view, ArgandCellPoint position);

/* Isolate mask and blend arithmetic when requested, restoring before allocator calls. */
/* argand_surface_fill for a color that is the mix already, whose painter sees to the character there by itself. */
ArgandResult argand_surface_ground(const ArgandSurfaceView *view, ArgandCellRect local, ArgandRgba background, ArgandOwnerToken owner);
ArgandResult argand_surface_write_glyph(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandByteView glyph,
                                        uint8_t columns, ArgandCellStyle style, ArgandOwnerToken owner, bool isolate_math);

#endif
