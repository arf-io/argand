#ifndef ARGAND_INTERNAL_FRAME_PICTURES_H
#define ARGAND_INTERNAL_FRAME_PICTURES_H

#include <argand/picture.h>

/* The pictures that a frame's cells show. As with a link (links_internal.h), a cell holds a small number and stays a
 * plain value, and the table says what it stands for: one for all the frames of a tree, one of its own for a frame
 * outside a tree. The table holds the pictures. Unlike a link's, a number is given out again once no cell has it. */
typedef struct FramePicture {
    ArgandPicture *picture;         /* NULL: the number is free. */
    ArgandPictureLook look;
    ArgandCellSize box, cell;       /* The box the picture was laid out in, and the shape of a cell then, in pixels. */
    uint32_t frame;
    bool kept;                      /* Found in a cell since the last sweep began. */
} FramePicture;

typedef struct ArgandPictureTable {
    ArgandAllocator allocator;
    FramePicture *entries;
    uint32_t count, capacity;       /* Entries up to the last that was in use. */
    uint32_t used;                  /* Those of them that are. */
    uint32_t next;                  /* Where to look first: pictures are drawn in the same order time after time. */
    uint32_t sweep_at;              /* With so many in use a frame of its own looks for those it no longer shows. */
} ArgandPictureTable;

/* What a cell is of a picture. */
typedef struct PicturePart {
    uint16_t picture;               /* Its number in the frame's table. */
    uint16_t column, row;           /* Which cell of the picture's box. */
    bool seen_through;              /* Some pixel of it lets through what is beneath. */
    bool faint;                     /* It has too few pixels here to make a character, and gives way to one. */
} PicturePart;

void argand_pictures_init(ArgandPictureTable *table, const ArgandAllocator *allocator);
void argand_pictures_release(ArgandPictureTable *table);
/* The number of a picture shown in this way, a new one or the one it has. Zero, which is no picture, when all 65,535
 * are in use. */
ArgandResult argand_pictures_number(ArgandPictureTable *table, const FramePicture *shown, uint16_t *out);
/* NULL for zero and for a number that is not in use. */
static inline const FramePicture *argand_pictures_find(const ArgandPictureTable *table, uint16_t number)
{
    return number && number <= table->count && table->entries[number - 1].picture ? &table->entries[number - 1] : NULL;
}
static inline void argand_pictures_keep(ArgandPictureTable *table, uint16_t number)
{
    if (number && number <= table->count) table->entries[number - 1].kept = true;
}
void argand_pictures_sweep(ArgandPictureTable *table);

#endif
