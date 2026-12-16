#ifndef ASSET_LAB_H
#define ASSET_LAB_H

#include <stddef.h>

/* Font files built from the example's own glyph designs. */
size_t lab_tdf_font(unsigned char *out, size_t capacity);
size_t lab_ttf_font(unsigned char *out, size_t capacity);

#endif
