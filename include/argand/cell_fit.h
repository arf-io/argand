#ifndef ARGAND_CELL_FIT_H
#define ARGAND_CELL_FIT_H

#include <argand/canvas.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Cell fit: the character and the two colors that come closest to the
 * samples of a cell. A cell of a terminal shows one shape in one color on
 * another; given what a cell should look like at 4 to 32 points, the fit
 * chooses among the shapes of the sets it is allowed.
 *
 * The sets, to be combined with |. The half blocks belong to each of them.
 *   QUADRANTS  the cell in 2 x 2 parts, U+2596 to U+259F.
 *   SEXTANTS   in 2 x 3 parts, U+1FB00 to U+1FB3B (Unicode 13).
 *   OCTANTS    in 2 x 4 parts, U+1CD00 to U+1CDE5 and those that stand
 *              elsewhere (Unicode 16, 2024: many fonts lack them).
 *   EIGHTHS    an edge at one of eight heights, or a quarter from the
 *              left or the right.
 *   WEDGES     an edge at an angle, U+1FB3C to U+1FB6F (Unicode 13), and
 *              the EIGHTHS, for an edge that is level or upright.
 *   FINEST     all of these but OCTANTS.
 *   SHAPES     a way of its own, not to be combined: that of ShadyTerm
 *              (https://github.com/arf-io/shadyterm). It is made for
 *              moving pictures, several times as fast as the others: the
 *              samples are parted at the middle of the channel that varies
 *              most, each color is the mean in linear light, and the
 *              character is the closest of octants, wedges and eighths, or
 *              braille dots where one color barely appears.
 *   SHADES     SHAPES, and the shade blocks U+2591 to U+2593 where no
 *              shape comes near the samples: a mix of the two colors.
 *   SHAPES_SEXTANTS  SHAPES, with the sextants among its shapes too, for
 *              edges that lie at a third of a cell.
 *   GLOW       ShadyTerm's glow, which Pup Hedon suggested: braille dots,
 *              lit by ordered dithering, on a dim copy of the cell. Drawn
 *              a whole picture at once (a shader, a sky, a model view) the
 *              dots are sharpened against what is around them and the
 *              copy is blurred across the cells.
 * Each of the last three is a way of its own too, not to be combined. */
typedef enum ArgandCellGlyphs {
    ARGAND_CELL_GLYPHS_QUADRANTS = 1,
    ARGAND_CELL_GLYPHS_SEXTANTS = 2,
    ARGAND_CELL_GLYPHS_OCTANTS = 4,
    ARGAND_CELL_GLYPHS_EIGHTHS = 8,
    ARGAND_CELL_GLYPHS_WEDGES = 16,
    ARGAND_CELL_GLYPHS_FINEST = 27,
    ARGAND_CELL_GLYPHS_SHAPES = 32,
    ARGAND_CELL_GLYPHS_SHADES = 64,
    ARGAND_CELL_GLYPHS_SHAPES_SEXTANTS = 128,
    ARGAND_CELL_GLYPHS_GLOW = 256
} ArgandCellGlyphs;

/* Fit a cell to `samples`, row by row from the upper left, taken at the
 * centers of a grid of 2 x 2, 2 x 3, 2 x 4 or 4 x 8 equal parts. `glyphs`
 * is a combination of sets; zero is FINEST.
 *
 * The distance between two colors is measured in OKLab, and the colors of
 * the cell are the means there of the samples they stand for. Samples that
 * hardly differ give a space. A coarser grid is blended to 4 x 8 unless
 * the only set asked for has exactly its parts, so a smooth field needs no
 * more than eight samples for an edge at an angle. Alpha is averaged; the
 * clearer of the two colors is the background. The owner is zero. */
ArgandResult argand_cell_fit(const ArgandRgba *samples, ArgandCellSize grid, uint32_t glyphs, ArgandSampledCell *out);

#ifdef __cplusplus
}
#endif
#endif
