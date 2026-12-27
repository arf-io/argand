#ifndef ARGAND_INTERNAL_TABLE_CELLS_H
#define ARGAND_INTERNAL_TABLE_CELLS_H

#include <argand/component.h>
#include <argand/surface.h>

/* What small pictures and times in a line of cells are made of, for the components that show data in rows. */

/* A bar from the left over `columns` cells, full at share 1. Eighths of a cell, or # for a terminal without them. */
ArgandResult argand_cells_bar(ArgandPaintContext *paint, uint32_t x, uint32_t y, uint32_t columns, double share, bool ascii,
                              ArgandCellStyle colors);
/* One cell that is filled from below: level 0 to 7. */
ArgandResult argand_cells_column(ArgandPaintContext *paint, uint32_t x, uint32_t y, uint32_t level, bool ascii, ArgandCellStyle colors);

enum { ARGAND_TIME_BYTES = 48 };
/* A count of seconds as 0:42, 3:07, 2:14:09 or 5d 02:14:09, in at most `room` cells: fraction and seconds go first, as in
 * 2h 14m, 2h. Bytes written, all of them ASCII, or zero when not even the largest unit has room. */
uint32_t argand_time_text(double seconds, uint32_t decimals, uint32_t room, char out[ARGAND_TIME_BYTES]);

#endif
