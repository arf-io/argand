#include "looks.h"

#define RGB(v) ((ArgandRgba){(uint8_t)((v) >> 16), (uint8_t)((v) >> 8), (uint8_t)(v), 255})

ArgandResult prompt_header_fill(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)user;
    return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, RGB(0x0b1118u), .9, NULL);
}
