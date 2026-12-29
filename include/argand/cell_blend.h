#ifndef ARGAND_CELL_BLEND_H
#define ARGAND_CELL_BLEND_H

#include <argand/blend.h>
#include <argand/shade.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One cell laid over another. ArgandCompositeOptions says how: the blend, the operator, the space and, with its method,
 * what of the cells is mixed.
 *
 *   CHANNELS  Each color by itself. The ground above lies on the ground below. A character above takes the place of the one
 *             below, which leaves the share of the cell it covered in the ground; without one above, the ink below is seen
 *             through the ground above it.
 *   SUBCELL   The pictures. Both cells are taken apart into the 4 x 8 points their characters show, each point is mixed,
 *             and the result is drawn again with the character of `composite.glyphs` that comes closest (cell_fit.h). So a
 *             half block over a quadrant is the shape both make together, and a pane of tinted glass over dots leaves
 *             the dots.
 *
 * SUBCELL draws no character where one of the two cells has to stay what it is: a character that keeps its two colors
 * under the mix, or over it, is not fitted again, even when it is of another set. Letters, emoji, wide characters and
 * whatever else is no block character are no picture of points: with one of those in either cell the mix is CHANNELS.
 * Zero glyphs are ARGAND_GLYPH_SET_FINEST, or on a terminal of few colors all of its blocks, shades and dots.
 *
 * Ink with an alpha of zero is no character. Translucent ink lies on the ground of its own cell first. */
typedef struct ArgandCellBlendOptions {
    ArgandCompositeOptions composite;       /* DISSOLVE takes a sample of its own for each point: sample_index * 32 + point. */
    const ArgandTerminalColors *terminal;   /* What the terminal shows, for SUBCELL. NULL shows every color and character. */
    ArgandCellPoint cell;                   /* The cell's place on the screen, for the dither of few colors. */
} ArgandCellBlendOptions;

/* `above` over `below`. NULL options are CHANNELS as argand_color_composite has them without options: normal, source-over, in linear
 * light. The bytes of out->glyph stay, or are those of one of the two cells. Errors keep `out`, which may be one of the
 * cells. */
ArgandResult argand_cell_blend(const ArgandShadeCell *below, const ArgandShadeCell *above, const ArgandCellBlendOptions *options, ArgandShadeCell *out);

/* The same over cells of a surface, with what its terminal shows, its glyph style for zero glyphs, and masks that thin the alpha of
 * what comes above. `cells` are those of `local`, row by row; the cell after a two-column character gives only its ground. The
 * fill is one color for all of `local`: a pane of glass. A dissolve counts the cells of `local` row by row. Everything is published at once, and nothing on an error, such as a
 * color that ARGAND_GAMUT_REJECT refuses. What is drawn belongs to `owner`; an owner of zero leaves to each cell the one it has,
 * and a character that only changes its colors keeps its owner, its link and its letters. Beneath a picture made of pixels
 * and over one the mix is CHANNELS. A tap is not asked, as for argand_surface_shade. */
ArgandResult argand_surface_blend_cells(const ArgandSurfaceView *view, ArgandCellRect local, const ArgandShadeCell *cells,
                                        const ArgandCompositeOptions *options, ArgandOwnerToken owner);
ArgandResult argand_surface_blend_fill(const ArgandSurfaceView *view, ArgandCellRect local, ArgandRgba color,
                                       const ArgandCompositeOptions *options, ArgandOwnerToken owner);
/* For a component that paints: what is drawn belongs to its node. */
ArgandResult argand_paint_blend_cells(ArgandPaintContext *paint, ArgandCellRect local, const ArgandShadeCell *cells, const ArgandCompositeOptions *options);
ArgandResult argand_paint_blend_fill(ArgandPaintContext *paint, ArgandCellRect local, ArgandRgba color, const ArgandCompositeOptions *options);

#ifdef __cplusplus
}
#endif
#endif
