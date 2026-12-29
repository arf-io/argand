#ifndef ARGAND_INTERNAL_PICTURE_WRITE_H
#define ARGAND_INTERNAL_PICTURE_WRITE_H

#include "present_internal.h"

/* A PNG file, written some rows at a time: a picture on its way to a terminal is drawn, packed and sent in steps, so
 * that no frame waits for all of it. The file is right as soon as the last row went in. */
typedef struct PngWriter PngWriter;
ArgandResult argand_png_open(const ArgandAllocator *allocator, uint32_t width, uint32_t height, bool alpha, PngWriter **out);
/* The next rows, `width` straight RGBA pixels each; without alpha the fourth channel is left out. Bytes of the file come
 * now and then, not with every row. */
ArgandResult argand_png_rows(PngWriter *writer, const ArgandRgba *pixels, uint32_t rows, ArgandAnsiBuffer *out);
void argand_png_close(PngWriter *writer);

#endif
