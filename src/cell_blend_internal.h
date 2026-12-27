#ifndef ARGAND_INTERNAL_CELL_BLEND_H
#define ARGAND_INTERNAL_CELL_BLEND_H

#include <argand/cell_blend.h>

#include "cell_fit_internal.h"

/* What a fit inside a cell needs to know, once for all cells: the characters, how finely it looks, and the terminal. */
typedef struct FitChoice {
    uint32_t glyphs;
    unsigned columns, rows;             /* Of the 4 x 8 points: 1 x 1 and 1 x 2 for the styles that see no more. */
    const ArgandFitTerminal *terminal;  /* NULL is one that shows every color and character. */
} FitChoice;

/* `glyphs` as they are, or for zero those of a frame's style. The terminal is borrowed, and may be NULL. */
FitChoice argand_fit_choice(uint32_t glyphs, ArgandGlyphStyle style, const ArgandFitTerminal *terminal);
/* argand_cell_fit_shown for 4 x 8 points of a choice. */
ArgandResult argand_fit_points(const FitChoice *choice, const ArgandRgba points[32], ArgandCellPoint cell, ArgandByteView *glyph, ArgandCellStyle *style);
/* A point of a cell that ink covers by a share: the mix of light. */
ArgandRgba argand_ink_mixed(ArgandRgba ink, ArgandRgba paper, double share);

/* argand_composite_options_valid for a mix of cells: SUBCELL too, with sets that a fit takes. */
bool argand_cell_composite_valid(const ArgandCompositeOptions *options);

/* A mix of cells made ready. */
typedef struct CellBlend {
    ArgandCompositeOptions composite;
    FitChoice fit;
} CellBlend;

/* The options are valid. */
CellBlend argand_cell_blend_ready(const ArgandCompositeOptions *options, ArgandGlyphStyle style, const ArgandFitTerminal *terminal);
/* The cell that shows 4 x 8 points, as SUBCELL draws its mixes. The points are used up. */
ArgandResult argand_cell_blend_points(const CellBlend *how, ArgandRgba points[32], ArgandCellPoint cell, ArgandShadeCell *out);
/* argand_cell_blend at a place of the frame. The shares thin the alpha of what comes above, on the ground and on a character: they
 * differ where a wide one is half beneath a mask. `index` is added to the sample of a dissolve. */
ArgandResult argand_cell_blend_at(const CellBlend *how, const ArgandShadeCell *below, const ArgandShadeCell *above, const double shares[2],
                                  uint64_t index, ArgandCellPoint cell, ArgandShadeCell *out);

#endif
