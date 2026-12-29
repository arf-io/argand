#ifndef ARGAND_CELL_SHAPE_H
#define ARGAND_CELL_SHAPE_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Cell shapes: the characters that are geometry and no letters, as pixels,
 * for a host that draws its own cells (an egui panel, a Mac view, a game).
 * Fonts leave seams between them or lack them; drawn from here they meet at
 * every size, and look the same in every window. They are
 *   lines      U+2500 to U+257F, light, heavy, double, dashed, rounded and
 *              slanted,
 *   blocks     U+2580 to U+259F, with the shades at a quarter, a half and
 *              three quarters,
 *   corners    U+25E2 to U+25E5,
 *   dots       U+2800 to U+28FF, braille,
 *   sextants   U+1FB00 to U+1FB3B,
 *   wedges     U+1FB3C to U+1FB6F,
 *   octants    U+1CD00 to U+1CDE5 and the eight that stand elsewhere.
 *
 * `coverage` takes width * height bytes, row by row from the upper left: how
 * much of each pixel is the character's color, 0 for none and 255 for all.
 * Give a character that is two columns wide the width of both. `drawn` says
 * whether the scalar is such a shape; for any other nothing is written, and
 * the host draws it from a font. With `coverage` NULL and `capacity` zero
 * only `drawn` is answered.
 *
 * A line under a letter is `max(1, round(height / 16))` pixels thick and
 * begins at `round(height * 0.86)`, one through it at `round(height * 0.52)`.
 *
 * INVALID_ARGUMENT for a side of zero or above ARGAND_CELL_SHAPE_SIDE, for
 * less room than width * height, and without `drawn`. */
enum { ARGAND_CELL_SHAPE_SIDE = 1024 };

ArgandResult argand_cell_shape(uint32_t scalar, uint32_t width, uint32_t height, uint8_t *coverage, size_t capacity, bool *drawn);

#ifdef __cplusplus
}
#endif

#endif
