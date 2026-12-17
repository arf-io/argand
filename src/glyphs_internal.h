#ifndef ARGAND_INTERNAL_GLYPHS_H
#define ARGAND_INTERNAL_GLYPHS_H

#include <argand/base.h>
#include <argand/cell_fit.h>

#include <stdbool.h>

/* Kinds of glyph styles (base.h), by what they are and not by their place in the list. */

/* What a whole tree is drawn with (argand_tree_set_glyph_style): AS_DRAWN to SHAPES_SEXTANTS, which every part draws. */
static inline bool argand_glyphs_whole(ArgandGlyphStyle s)
{
    return s >= ARGAND_GLYPHS_AS_DRAWN && s <= ARGAND_GLYPHS_SHAPES_SEXTANTS;
}

/* Characters fitted to points of the cell (cell_fit.h): QUADRANT to SHAPES_SEXTANTS, braille aside. */
static inline bool argand_glyphs_fitted(ArgandGlyphStyle s)
{
    return s >= ARGAND_GLYPHS_QUADRANT && s <= ARGAND_GLYPHS_SHAPES_SEXTANTS && s != ARGAND_GLYPHS_BRAILLE;
}

/* Fitted, and looked at four times as closely where an edge goes through the cell. */
static inline bool argand_glyphs_fine(ArgandGlyphStyle s)
{
    return s == ARGAND_GLYPHS_WEDGE || (s >= ARGAND_GLYPHS_FINEST && s <= ARGAND_GLYPHS_SHAPES_SEXTANTS);
}

/* What a subcell shade draws (shade.h): AS_DRAWN to SHAPES_SEXTANTS, and HALF_COLUMNS. */
static inline bool argand_glyphs_subcell(ArgandGlyphStyle s)
{
    return (s >= ARGAND_GLYPHS_AS_DRAWN && s <= ARGAND_GLYPHS_SHAPES_SEXTANTS) || s == ARGAND_GLYPHS_HALF_COLUMNS;
}

/* The sets of characters a style fits a cell with (cell_fit.h); zero for those it does not fit. */
static inline uint32_t argand_glyphs_fit_set(ArgandGlyphStyle s)
{
    switch (s) {
    case ARGAND_GLYPHS_QUADRANT: return ARGAND_GLYPH_SET_QUADRANTS;
    case ARGAND_GLYPHS_SEXTANT: return ARGAND_GLYPH_SET_SEXTANTS;
    case ARGAND_GLYPHS_OCTANT: return ARGAND_GLYPH_SET_OCTANTS;
    case ARGAND_GLYPHS_WEDGE: return ARGAND_GLYPH_SET_WEDGES;
    case ARGAND_GLYPHS_FINEST: return ARGAND_GLYPH_SET_FINEST;
    case ARGAND_GLYPHS_SHAPES: return ARGAND_GLYPH_SET_SHAPES;
    case ARGAND_GLYPHS_GLOW: return ARGAND_GLYPH_SET_GLOW;
    case ARGAND_GLYPHS_SHADES: return ARGAND_GLYPH_SET_SHADES;
    case ARGAND_GLYPHS_SHAPES_SEXTANTS: return ARGAND_GLYPH_SET_SHAPES_SEXTANTS;
    default: return 0;
    }
}

#endif
