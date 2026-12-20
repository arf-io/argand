#ifndef ARGAND_GALLERY_H
#define ARGAND_GALLERY_H

#include "exhibit.h"
#include "look.h"
#include "kit.h"
#include "kit_sky.h"

enum { GALLERY_MAX_EXHIBITS = 32 };

typedef struct Gallery {
    ArgandTree *tree;
    ArgandNodeId hall;
    ArgandKitSky *sky;
    ArgandTimeUs now;
    ArgandCellSize size;
    void *hall_state;
    Exhibit exhibits[GALLERY_MAX_EXHIBITS];
    size_t count;
    int palette;            /* the page palette every exhibit is shown in; -1: each in those of its own look */
    LookSheet *sheet;
    bool looked;            /* what was kept of the looks is read, and every exhibit has its own */
} Gallery;

bool hall_mount(Gallery *gallery, ArgandNodeId parent);
void hall_update(Gallery *gallery, ArgandTimeUs now, ArgandCellSize size);
/* Walk to an exhibit and optionally step into it. */
void hall_goto(Gallery *gallery, int index, bool inside, ArgandTimeUs now);
/* Show every exhibit with the look it was left in. Once, when the program runs. */
void hall_looks(Gallery *gallery, ArgandTimeUs now);
/* Draw the hall and every exhibit in one page palette, or (-1) each
 * exhibit in its own colours again. */
void hall_palette(Gallery *gallery, int palette, ArgandTimeUs now);

#endif
