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
 *   SHAPES     a way of its own, not to be combined. It is made for
 *              moving pictures, several times as fast as the others: the
 *              samples are parted at the middle of the channel that varies
 *              most, each color is the mean in linear light, and the
 *              character is the closest of octants, wedges and eighths, or
 *              braille dots where one color barely appears.
 *   SHADES     SHAPES, and the shade blocks U+2591 to U+2593 where no
 *              shape comes near the samples: a mix of the two colors.
 *   SHAPES_SEXTANTS  SHAPES, with the sextants among its shapes too, for
 *              edges that lie at a third of a cell.
 *   GLOW       braille dots, which Pup Hedon suggested,
 *              lit by ordered dithering, on a dim copy of the cell. Drawn
 *              a whole picture at once (a shader, a sky, a model view) the
 *              dots are sharpened against what is around them and the
 *              copy is blurred across the cells.
 * Each of the last three is a way of its own too, not to be combined. */
/* The sets are the ARGAND_GLYPH_SET_ bits of ArgandGlyphSet (base.h); a fit
 * refuses HALF_BLOCKS and BRAILLE, which name what a terminal shows. */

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

/* A member that is taken as it stands: with SPACE a space of zero is sRGB. */
typedef enum ArgandCellFitSet { ARGAND_CELL_FIT_SET_SPACE = 1u << 0 } ArgandCellFitSet;

/* A fit for the terminal it will be shown on. */
typedef struct ArgandCellFitOptions {
    uint32_t glyphs;                /* As argand_cell_fit takes them, and HALF_BLOCKS, SHADES and BRAILLE with any of
                                     * QUADRANTS to WEDGES. */
    ArgandTerminalColors terminal;
    ArgandCellPoint cell;           /* PALETTE and MONO: where the cell is, so that the dots of neighbors do not line up. */
    uint32_t set;                   /* ARGAND_CELL_FIT_SET_ bits. */
    ArgandColorSpace space;         /* What the samples are parted, averaged and compared in: OKLAB, OKLCH, LINEAR_SRGB or
                                     * SRGB. ARGAND_COLOR_DEFAULT is OKLAB, and so is a space of zero without its bit in
                                     * `set`. */
    ArgandGamutPolicy gamut;        /* TRUECOLOR: what becomes of a mean that lies outside sRGB. Zero clips it, as
                                     * argand_cell_fit does; ARGAND_GAMUT_DEFAULT reduces its chroma. */
} ArgandCellFitOptions;

/* argand_cell_fit for a terminal. NULL and a zeroed record are argand_cell_fit with sets of zero.
 *
 * Under TRUECOLOR the bits SHADES, HALF_BLOCKS and BRAILLE beside others add nothing; HALF_BLOCKS or BRAILLE alone leave
 * the half blocks.
 *
 * Under PALETTE both colors come from the palette. The four entries that are nearest to the mean of the cell are tried
 * alone and in pairs: a shape divides the samples between two of them, or a ramp stands for the mix, as much ink as the
 * mix has of the one color. So a sweep between two entries becomes shades, dots or eighths and not one hard edge. The
 * ramps are the shade blocks (SHADES), dots in the order of a dither (BRAILLE, OCTANTS) and the eighths (EIGHTHS).
 * Sets of zero are QUADRANTS, SHADES and BRAILLE, which common fonts have. SHAPES, SHADES alone and SHAPES_SEXTANTS are
 * the sets they are made of, with their ramps; GLOW is BRAILLE alone.
 *
 * Under MONO the ink is white and the ground black, so that the light of the samples becomes how much of the cell is
 * filled. The sets are those of PALETTE.
 *
 * In OKLAB the colors are compared by their distance there. OKLCH is measured on the same axes, so that hue has no seam,
 * and gives the same cells. In LINEAR_SRGB and SRGB a difference in red, green and blue counts by the light it carries,
 * 0.2126, 0.7152 and 0.0722, and the light MONO fills a cell by is that sum. SHAPES, SHADES alone, SHAPES_SEXTANTS and
 * GLOW have a way of their own under TRUECOLOR, with means in linear light, which no space changes. Only in
 * OKLAB and OKLCH can the mean of colors in sRGB lie outside it: CLIP cuts each channel off, REDUCE_CHROMA keeps
 * lightness and hue, and REJECT gives OUT_OF_RANGE.
 *
 * Without UTF-8 the characters are " .:-=+*#%@", taken as filled by ninths, and under TRUECOLOR a space. A cell that is
 * clear throughout stays clear; other samples lie on the matte. INVALID_ARGUMENT: an unknown name or bit, another space, a
 * palette with a count and no entries, or an entry that is not opaque. OUT_OF_RANGE: more than 256 entries. */
ArgandResult argand_cell_fit_for(const ArgandRgba *samples, ArgandCellSize grid, const ArgandCellFitOptions *options, ArgandSampledCell *out);

#ifdef __cplusplus
}
#endif
#endif
