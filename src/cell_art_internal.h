#ifndef ARGAND_CELL_ART_INTERNAL_H
#define ARGAND_CELL_ART_INTERNAL_H

#include <argand/cell_art.h>

#include "allocator.h"

struct ArgandCellArt {
    ArgandAllocator allocator;
    ArgandDrawnCell *cells;
    ArgandCellSize size;
    size_t count;
};

/* An owned grid whose cells the caller fills before publishing it. */
ArgandResult argand_cell_art_allocate(const ArgandAllocator *allocator, ArgandCellSize size, ArgandCellArt **out);

#endif
