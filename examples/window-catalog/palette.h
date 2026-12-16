/* The window palette is the SDK's (<argand/window_background.h>); these
 * read it as the example's packed 0xRRGGBB colors. */
#ifndef WINDOW_CATALOG_PALETTE_H
#define WINDOW_CATALOG_PALETTE_H

#include <argand/window_background.h>

typedef ArgandWindowPalette Palette;

/* The palette's text ink at a hue in degrees. */
uint32_t palette_ink(const Palette *palette, double hue);
/* Ramp entry index (below ARGAND_WINDOW_PALETTE_RAMP). */
uint32_t palette_ramp(const Palette *palette, uint32_t index);

#endif
