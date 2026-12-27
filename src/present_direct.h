#ifndef ARGAND_INTERNAL_PRESENT_DIRECT_H
#define ARGAND_INTERNAL_PRESENT_DIRECT_H

#include "present_pictures.h"
#include "sixel.h"

/* Pictures for a terminal that keeps none: iTerm2's inline images, and sixels. What it is sent takes the place of characters, cell by
 * cell, and text written there ends it. So this side remembers what each cell shows, and sends rectangles of the cells
 * that should show something else. */
typedef enum DirectCell {
    DIRECT_CHARACTERS,             /* The cell is text, as any other. */
    DIRECT_STAYS,                  /* It shows the pixels it should, or those of an earlier frame of the same film. */
    DIRECT_PAINTS,                 /* It gets them with this present, after the text. */
    DIRECT_ERASES                  /* It does too, and is a space on its ground before: what is clear in them leaves that. */
} DirectCell;

/* What a cell of the terminal shows: which picture in which place, which cell of it, and on what. */
typedef struct DirectPixels {
    uint32_t place, frame;         /* The serial of a DirectPlace, never given out twice; zero: characters. */
    uint16_t column, row;
    ArgandRgba ground;             /* Also of a cell that still waits for its pixels. */
} DirectPixels;

typedef struct DirectPlace {
    SentPicture what;              /* `frame` is the one it is being given. */
    uint32_t serial;               /* Zero: free. */
    const FramePicture *shown;     /* In the frame at hand. */
    size_t cells, due;             /* Its cells there, and those that still show something else. */
    bool clear;                    /* Some of its pixels may be. */
    int64_t x, y;                  /* Where its first cell is, or would be. */
    ArgandRgba ground;             /* Of one of its cells. */
    uint64_t beneath;              /* If `clear`: a sum of what all of them stand on. */
} DirectPlace;

typedef struct DirectRect {
    uint32_t place;                /* Its index. */
    uint32_t x, y;
    ArgandCellSize size;
} DirectRect;

typedef struct DirectPainter {
    ArgandAllocator allocator;
    ArgandTerminalPictures how;
    bool known;                    /* `cells` is what the terminal shows. */
    bool any;                      /* Some of them are pixels. */
    bool changed;                  /* Some cell shows something else than before although its text may be the same. */
    bool waiting;                  /* There is more to send. */
    ArgandCellSize size;
    size_t capacity;               /* Of the three below. */
    DirectPixels *cells;
    uint32_t *due;                 /* The index of the place whose pixels a cell still wants, plus one. */
    uint32_t *grounds;             /* The code of the color beneath, as the terminal shows it: written by the presenter. */
    uint8_t *plan;                 /* DirectCell. */
    DirectPlace *places;
    size_t place_count, place_capacity;
    uint32_t *numbers;             /* For a number of the frame's table: the index of its place, plus one. */
    size_t number_capacity;
    DirectRect *rects;
    size_t rect_count, rect_capacity;
    uint32_t serials;
    uint64_t presents;
    size_t turn;                   /* The place to look at first. */
    /* A place is painted from the top down, in one pass with one frame, however many steps that takes. What comes to
     * want pixels above the point it has reached waits for the next pass: a fast film, or one whose cells are clear now
     * and then, would else never show its lower part. */
    uint32_t unfinished, unfinished_frame; /* The serial of the one that is under way, and its frame. */
    size_t reached;                /* The cell of the screen where it goes on. */
    uint32_t held_place, held_frame;
    ArgandImageView held;          /* The pixels of that frame, for a film keeps few. */
    ArgandRgba *copy;
    ArgandRgba *strip;
    size_t strip_capacity;
    ArgandAnsiBuffer file;
    SixelWriter *sixel;
    uint32_t colored_place, colored_frame; /* Its colors are chosen for these, on that ground. */
    uint64_t colored_beneath;
    uint64_t pictures, bytes;      /* For the statistics. */
} DirectPainter;

void argand_direct_init(DirectPainter *direct, const ArgandAllocator *allocator);
void argand_direct_release(DirectPainter *direct);
/* Whatever the terminal showed, take it for characters. `changed` is then set where there were pixels; the presenter
 * clears it for each frame. */
void argand_direct_forget(DirectPainter *direct);
/* Settle for each cell of the frame what it will be. */
ArgandResult argand_direct_plan(DirectPainter *direct, ArgandTerminalPictures how, const ArgandFrame *frame);
static inline DirectCell argand_direct_cell(const DirectPainter *direct, size_t index) { return direct->any ? (DirectCell)direct->plan[index] : DIRECT_CHARACTERS; }
/* The pixels of the cells that are painted, for after the text. The cursor is anywhere then. */
ArgandResult argand_direct_paint(DirectPainter *direct, const ArgandAnsiPresenter *presenter, ArgandAnsiBuffer *out);

#endif
