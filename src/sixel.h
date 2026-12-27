#ifndef ARGAND_INTERNAL_SIXEL_H
#define ARGAND_INTERNAL_SIXEL_H

#include "present_internal.h"

/* Pixels as sixels: at most 255 colors, chosen for one picture, and rows that come six at a time. */
typedef struct SixelWriter SixelWriter;
ArgandResult argand_sixel_open(const ArgandAllocator *allocator, SixelWriter **out);
void argand_sixel_close(SixelWriter *writer);
/* Choose at most `most` colors from samples of what will be drawn; where there are few, exactly those. A color of the
 * picture that no sample has gets one of a few that are set aside. Clear samples do not count. They are reordered. */
void argand_sixel_colors(SixelWriter *writer, ArgandRgba *samples, size_t count, unsigned most);
/* One image. A clear pixel leaves what is on the screen, and every other one counts as opaque. `at` is where its first one lies in the picture: the grain of the mixing goes by that, so
 * that images side by side show no seam. */
ArgandResult argand_sixel_begin(SixelWriter *writer, uint32_t width, uint32_t height, ArgandCellPoint at, ArgandAnsiBuffer *out);
ArgandResult argand_sixel_rows(SixelWriter *writer, const ArgandRgba *pixels, uint32_t rows, ArgandAnsiBuffer *out);

#endif
