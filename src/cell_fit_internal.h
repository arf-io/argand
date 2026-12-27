#ifndef ARGAND_INTERNAL_CELL_FIT_H
#define ARGAND_INTERNAL_CELL_FIT_H

#include <argand/cell_fit.h>
#include <argand/cell_layer.h>
#include <argand/shade.h>

/* argand_cell_fit with the bytes of the glyph in storage that stays. */
ArgandResult argand_cell_fit_glyph(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, ArgandByteView *glyph, ArgandCellStyle *style);

/* The axes a fit measures on. Zero is what a fit takes that is told nothing: OKLab, clipped. OKLCH is measured on OKLab's. */
typedef enum ArgandFitAxes { ARGAND_FIT_OKLAB, ARGAND_FIT_LINEAR, ARGAND_FIT_SRGB } ArgandFitAxes;
typedef struct ArgandFitSpace { ArgandFitAxes axes; ArgandGamutPolicy gamut; } ArgandFitSpace;

/* A terminal's colors made ready for many fits: the palette without the entries that repeat, and each on the axes. */
typedef struct ArgandFitTerminal {
    ArgandWidthPolicy width;
    ArgandColorDepth depth;
    ArgandFitAxes axes;
    bool ascii, wide;
    uint32_t lacks;
    ArgandRgba matte;
    unsigned count;
    ArgandRgba color[256];
    double tone[256][4];
} ArgandFitTerminal;
ArgandResult argand_fit_terminal(const ArgandTerminalColors *colors, ArgandFitAxes axes, ArgandFitTerminal *out);
/* Whether a fit for a terminal takes these sets. */
bool argand_fit_sets_valid(uint32_t glyphs);
/* argand_cell_fit_for with a terminal that is ready and the bytes of the glyph in storage that stays. The axes are the
 * terminal's; `gamut` is for true color. */
ArgandResult argand_cell_fit_shown(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, const ArgandFitTerminal *terminal,
                                   ArgandGamutPolicy gamut, ArgandCellPoint cell, ArgandByteView *glyph, ArgandCellStyle *style);

/* The character and the colors of 4 x 8 samples, as ARGAND_GLYPH_SET_SHAPES has them. */
ArgandResult argand_cell_shapes(const ArgandRgba samples[32], ArgandByteView *glyph, ArgandCellStyle *style);
/* The sets argand_cell_shapes_in chooses from: those of ShadyTerm; with the shade blocks where no shape comes near; with the
 * sextants too. */
typedef enum ArgandShapeSet { ARGAND_SHAPE_SET_SHAPES, ARGAND_SHAPE_SET_SHADES, ARGAND_SHAPE_SET_SEXTANTS } ArgandShapeSet;
ArgandResult argand_cell_shapes_in(const ArgandRgba samples[32], ArgandShapeSet set, ArgandByteView *glyph, ArgandCellStyle *style);
/* The same for a cell of a picture that moves. held is what the call before left there, zeroed for a cell without one: its
 * character is kept, in the new colors, while it fits nearly as well as the best, and dots stay dots. */
typedef struct ArgandHeldShape { const char *glyph; uint32_t mask; bool dots; } ArgandHeldShape;
ArgandResult argand_cell_shapes_held(const ArgandRgba samples[32], ArgandShapeSet set, ArgandHeldShape *held, ArgandByteView *glyph, ArgandCellStyle *style);
/* A cell that a marked surface is in: its character follows the line between the marks, and not the colors, so it stays
 * while they change. Where there is one mark it is a half block. The characters are those of the layout, from
 * ARGAND_GLYPHS_QUADRANT on; braille and glow have no shapes and are not for this. */
ArgandResult argand_cell_shapes_marked(const ArgandRgba samples[32], const uint8_t marks[32], ArgandGlyphStyle layout, ArgandByteView *glyph, ArgandCellStyle *style);
/* The glow of one cell by itself: its dots are sharpened against the cell, and the copy beneath is the cell's own. */
ArgandResult argand_cell_glow(const ArgandRgba samples[32], ArgandByteView *glyph, ArgandCellStyle *style);
/* ShadyTerm's glow, for a whole picture of columns x rows cells at 4 x 8 points each (row by row from the top): dithered
 * braille, sharpened, on a dim and blurred copy of the picture. Each cell's glyph and style go to the arrays given. The
 * allocator is one as the SDK holds it: NULL or no functions is the C library's. */
ArgandResult argand_cells_glow(const ArgandAllocator *allocator, const ArgandRgba *points, uint32_t columns, uint32_t rows, ArgandByteView *glyphs, ArgandCellStyle *styles);
/* The braille characters by their dots, as Unicode numbers them. */
extern const char argand_braille_glyphs[256][4];

/* The share of its cell a block character fills: half and eighth blocks, shades, quadrants, braille, sextants, octants
 * and wedges. False for any other character. */
bool argand_cell_glyph_share(uint32_t scalar, double *share);
/* How much of each of a cell's 4 x 8 points a block character covers, row by row from the top: the same characters, a
 * shade its share everywhere, a braille dot its eighth of the cell. A space covers none. False for any other character. */
bool argand_cell_glyph_cover(ArgandByteView glyph, double cover[32]);
/* How a glyph takes part in a mix by these rules: their own classification, SHAPES, or the stock. NULL is the stock. */
ArgandGlyphInk argand_glyph_ink_by(ArgandByteView glyph, const ArgandMixRules *rules);
/* The rules of a mix over a target with a glyph style: under any but AS_DRAWN the stock, and the rule that knows half
 * blocks alone, read every block character by its share. The result is rules or *storage. */
const ArgandMixRules *argand_styled_rules(ArgandGlyphStyle style, const ArgandMixRules *rules, ArgandMixRules *storage);

/* A layer whose cells will be drawn in a style: its mixes read them as a frame's under that style do. */
void argand_cell_layer_follow(ArgandCellLayer *layer, ArgandGlyphStyle style);
/* A sampled cell as a layer keeps it. */
ArgandDrawnCell argand_cell_layer_sampled(const ArgandSampledCell *cell);

#endif
