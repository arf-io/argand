#ifndef ARGAND_TEXT_INTERNAL_H
#define ARGAND_TEXT_INTERNAL_H

#include <argand/base.h>

static inline bool argand_text_hard_break(uint32_t scalar)
{
    return (scalar >= 0x0a && scalar <= 0x0d) || scalar == 0x85 ||
           scalar == 0x2028 || scalar == 0x2029;
}

/* Most text is made of a few blocks of scalars that never join with one another and fill one cell: printable ASCII, box
 * drawing and block elements (U+2500 to U+259F) and braille patterns (U+2800 to U+28FF). How many bytes the one at offset
 * has, 0 when another kind of scalar, or none, stands there. A mark after it may still join it: look at what follows.
 * tests/consumer/glyph_quick.c holds these answers against the Unicode rules for every such scalar. */
static inline size_t argand_plain_glyph(ArgandByteView text, size_t offset)
{
    const unsigned char *bytes = (const unsigned char *)text.data + offset;
    const size_t left = text.count - offset;
    if (!left) return 0;
    if (bytes[0] < 0x80) return bytes[0] >= 0x20 && bytes[0] <= 0x7e ? 1 : 0;
    if (bytes[0] != 0xe2 || left < 3 || (bytes[2] & 0xc0) != 0x80) return 0;
    if (bytes[1] == 0x94 || bytes[1] == 0x95) return 3;                    /* U+2500 to U+257F */
    if (bytes[1] == 0x96) return bytes[2] <= 0x9f ? 3 : 0;                 /* U+2580 to U+259F */
    return bytes[1] >= 0xa0 && bytes[1] <= 0xa3 ? 3 : 0;                   /* U+2800 to U+28FF */
}

#endif
