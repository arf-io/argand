/* CFF outlines (the 'CFF ' table of an OpenType font) for outline_font.c.
 * Every read is bounds-checked; charstrings run under fixed limits. */
#ifndef ARGAND_OUTLINE_CFF_H
#define ARGAND_OUTLINE_CFF_H

#include <argand/base.h>

#include "allocator.h"

typedef struct CffIndex { size_t offsets, data; uint32_t count; unsigned off_size; } CffIndex;

typedef struct Cff {
    const unsigned char *table;
    size_t length;
    CffIndex charstrings, global_subrs;
    CffIndex *local_subrs;          /* One per font dict; one for a non-CID font. */
    uint32_t local_count;
    size_t fd_select;               /* Offset of FDSelect, or zero. */
    uint32_t glyphs;
} Cff;

/* Receives a glyph's path in font units. */
typedef struct CffPath {
    ArgandResult (*move)(void *user, double x, double y);
    ArgandResult (*line)(void *user, double x, double y);
    ArgandResult (*cubic)(void *user, double x1, double y1, double x2, double y2, double x3, double y3);
    ArgandResult (*close)(void *user);
    void *user;
} CffPath;

/* Validate the table and its indexes; the local subroutine array is
 * allocated with the allocator. */
ArgandResult argand_cff_parse(const unsigned char *table, size_t length, uint32_t glyphs, const ArgandAllocator *allocator,
                              Cff *out);
void argand_cff_release(Cff *cff, const ArgandAllocator *allocator);
/* Run one glyph's Type 2 charstring. Arithmetic and storage operators,
 * which fonts no longer use, are UNSUPPORTED_CAPABILITY. */
ArgandResult argand_cff_glyph(const Cff *cff, uint32_t glyph, const CffPath *path);

#endif
