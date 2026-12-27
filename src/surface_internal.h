#ifndef ARGAND_INTERNAL_SURFACE_H
#define ARGAND_INTERNAL_SURFACE_H

#include <argand/shade.h>
#include <argand/surface.h>
#include "frame_pictures.h"

ArgandResult argand_surface_limit(ArgandSurfaceView *view, ArgandCellPoint parent_origin, ArgandCellRect clip);

/* The view is initialized. Mask bounds are in frame coordinates. */
ArgandResult argand_surface_attach_mask(ArgandSurfaceView *view, const ArgandSurfaceMask *mask);

bool argand_surface_contains_frame(const ArgandSurfaceView *view, ArgandCellPoint position);

/* Isolate mask and blend arithmetic when requested, restoring before allocator calls. */
/* argand_surface_fill for a color that is the mix already, whose painter sees to the character there by itself. */
ArgandResult argand_surface_ground(const ArgandSurfaceView *view, ArgandCellRect local, ArgandRgba background, ArgandOwnerToken owner);
/* A ground, and the ink of a character, that are what the cell shall hold, masks and blending done: the view's tap is offered them,
 * and what comes back is stored as it is. A character the cell holds already keeps its owner; another one takes over its link and its
 * letters. */
ArgandResult argand_surface_store_ground(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandRgba color, ArgandOwnerToken owner);
ArgandResult argand_surface_store_glyph(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandByteView glyph, uint8_t columns,
                                        ArgandRgba ink, ArgandOwnerToken owner);
ArgandResult argand_surface_write_glyph(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandByteView glyph,
                                        uint8_t columns, ArgandCellStyle style, ArgandOwnerToken owner, bool isolate_math);
/* argand_surface_glyph for a cell of a picture. */
ArgandResult argand_surface_picture_cell(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandByteView glyph, ArgandCellStyle style,
                                         ArgandOwnerToken owner, const PicturePart *part);
/* The same for a part that is faint: nothing is to be seen of it but where pixels are, and what is written there stays. */
ArgandResult argand_surface_picture_trace(const ArgandSurfaceView *view, ArgandCellPoint local, ArgandOwnerToken owner, const PicturePart *part);

/* argand_surface_blend_cells for cells that are made one by one, at their place in `local`; `out` begins empty. */
typedef ArgandResult (*SurfaceBlendSource)(void *user, ArgandCellPoint at, ArgandShadeCell *out);
ArgandResult argand_surface_blend_each(const ArgandSurfaceView *view, ArgandCellRect local, SurfaceBlendSource source, void *user,
                                       const ArgandCompositeOptions *options, ArgandOwnerToken owner);

/* The one color a cell shows, its ink spread over it: what a character that takes another's place stands on. */
ArgandRgba argand_cell_flattened(ArgandByteView glyph, ArgandRgba ink, ArgandRgba ground);

#endif
