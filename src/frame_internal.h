#ifndef ARGAND_INTERNAL_FRAME_H
#define ARGAND_INTERNAL_FRAME_H

#include <argand/frame.h>
#include "links_internal.h"
#include "frame_pictures.h"
#include "render_list.h"

#include <string.h>

/* A cell's glyph. Most are one scalar or a short cluster, held in the cell itself so that writing, staging and
 * releasing a frame allocate nothing for them; a longer one is allocated. Which of the two is decided by the
 * glyph's length alone (argand_frame_glyph_small). A picture's are of four bytes at most, and share the room with the
 * seal of the cell (argand_frame_seal). */
typedef union FrameGlyph {
    char *heap;
    char small[8];
    struct { char small[4]; uint32_t seal; } picture;
} FrameGlyph;

typedef struct FrameCell {
    FrameGlyph glyph;
    uint32_t bytes;
    ArgandRgba foreground;
    ArgandOwnerToken glyph_owner;
    ArgandCellBackground background;
    uint8_t columns;
    bool continuation : 1, attached_background : 1;
    bool seen_through : 1, faint : 1; /* A picture's, see PicturePart. */
    uint8_t letters : 4;      /* How the glyph's letters look, ARGAND_LETTERS_ bits: the four the byte had left. */
    uint16_t picture;         /* The number in the frame's table of the picture the glyph is a part of, or zero. */
    uint16_t tile_column, tile_row; /* Which cell of the picture's box this is. */
    ArgandRgba ground;        /* What is seen through the picture. */
    uint32_t link;            /* The glyph's number in the frame's table. */
} FrameCell;

struct ArgandFrame {
    ArgandAllocator allocator;
    ArgandCellSize size;
    FrameCell *cells;
    ArgandRenderCounters *render; /* Borrowed from a publishing tree, including in nested stages. */
    ArgandPaintWatch *watch;  /* Set by a publishing tree while one node paints, on the frame it paints into and the
                               * one the tree shows; NULL otherwise and in stages. */
    ArgandGlyphStyle glyphs;  /* The glyph style of the publishing tree; what is sampled into the frame is drawn in it. */
    ArgandCellSize cell_pixels; /* The shape of a cell the publishing tree was told; zero when it was not. */
    const struct ArgandFitTerminal *terminal; /* The publishing tree's: what the terminal shows. NULL is true color. */
    uint32_t terminal_turn;    /* Which of the tree's it was painted for. */
    ArgandLinkTable own_links; /* Of a frame outside a tree. */
    ArgandPictureTable own_pictures;
    ArgandPictureTable *pictures; /* Those, or the tree's, as with links. */
    ArgandLinkTable *links;    /* Those, or the tree's. A stage uses the ones of the frame it was made from. */
    uint32_t link;             /* Where glyphs that are written now lead. */
    uint8_t letters;           /* How the letters of glyphs that are written now look. */
};

/* What a glyph carries besides its bytes and colours: where it leads, as its number in the frame's table, and how
 * its letters look. One value, so that every way a glyph is written, kept or brought from another frame treats both
 * alike, and a third thing to carry has one place to go. */
typedef struct FrameCarry { uint32_t link; uint8_t letters; } FrameCarry;
/* What glyphs that are written to the frame now carry. */
static inline FrameCarry argand_frame_pen(const ArgandFrame *frame) { return (FrameCarry){frame->link, frame->letters}; }
/* What the glyph of a lead cell carries. */
static inline FrameCarry argand_frame_carried(const FrameCell *lead) { return (FrameCarry){lead->link, lead->letters}; }
static inline void argand_frame_carry(FrameCell *lead, FrameCarry carried) { lead->link = carried.link; lead->letters = carried.letters & 15u; }

/* For the node painting now: a cell is about to be written for owner. */
static inline void argand_frame_watch_write(const ArgandFrame *frame, size_t index, uint64_t owner)
{
    ArgandPaintWatch *watch = frame->watch;
    if (!watch) return;
    const uint32_t x = (uint32_t)(index % frame->size.columns), y = (uint32_t)(index / frame->size.columns);
    const ArgandCellRect clip = watch->clip;
    if (owner != watch->owner) watch->marks |= ARGAND_PAINT_ENTANGLED;
    /* Beyond its clip the node changes what others painted before it, wherever they lie. */
    if (x < (uint32_t)clip.origin.x || x - (uint32_t)clip.origin.x >= clip.size.columns ||
        y < (uint32_t)clip.origin.y || y - (uint32_t)clip.origin.y >= clip.size.rows)
        watch->marks |= ARGAND_PAINT_READ_FRAME | ARGAND_PAINT_ENTANGLED;
}

/* For the node painting now: cells of the frame are about to be read, by any route. What the node paints then
 * follows from them, and they are not all there while it is painted alone. */
static inline void argand_frame_watch_read(const ArgandFrame *frame)
{
    if (frame->watch) frame->watch->marks |= ARGAND_PAINT_READ_FRAME | ARGAND_PAINT_ENTANGLED;
}

/* For a call that can change cells outside the painting node's clip: true when it must not be made, because the node
 * is painted alone and such a cell could not be put back. The mark has the tree painted instead, and the call is
 * made then. */
static inline bool argand_frame_watch_beyond(const ArgandFrame *frame, size_t index, size_t count)
{
    const ArgandPaintWatch *watch = frame->watch;
    if (!watch || !watch->alone) return false;
    const uint32_t x = (uint32_t)(index % frame->size.columns), y = (uint32_t)(index / frame->size.columns);
    const ArgandCellRect clip = watch->clip;
    if (x >= (uint32_t)clip.origin.x && y >= (uint32_t)clip.origin.y && y - (uint32_t)clip.origin.y < clip.size.rows &&
        x - (uint32_t)clip.origin.x < clip.size.columns && count <= clip.size.columns - (x - (uint32_t)clip.origin.x))
        return false;
    argand_frame_watch_read(frame);
    return true;
}

static inline bool argand_frame_glyph_small(size_t bytes)
{
    return bytes <= sizeof(((FrameGlyph *)0)->small);
}

/* The glyph's bytes, or NULL for a cell without one. Valid until the cell changes or its frame is mutated. */
static inline const char *argand_frame_glyph_data(const FrameCell *cell)
{
    return !cell->bytes ? NULL : argand_frame_glyph_small(cell->bytes) ? cell->glyph.small : cell->glyph.heap;
}

static inline ArgandByteView argand_frame_glyph_view(const FrameCell *cell)
{
    return (ArgandByteView){argand_frame_glyph_data(cell), cell->bytes};
}

static inline size_t argand_frame_index(const ArgandFrame *frame, ArgandCellPoint cell)
{
    return (size_t)cell.y * frame->size.columns + (uint32_t)cell.x;
}

static inline size_t argand_frame_lead(const ArgandFrame *frame, size_t index)
{
    return index - frame->cells[index].continuation;
}

/* What a picture's cell showed when it was drawn, in short. Whatever writes to the cell afterwards changes its glyph, its
 * ink or its paper, and with that the cell is the picture's no more: nobody who writes to cells has to know of pictures.
 * Each step can be undone, so a change of one of the three is always seen. */
static inline uint32_t argand_frame_seal(const FrameCell *cell)
{
    uint32_t ink, paper, glyph, seal;
    memcpy(&ink, &cell->foreground, sizeof ink);
    memcpy(&paper, &cell->background.color, sizeof paper);
    memcpy(&glyph, cell->glyph.picture.small, sizeof glyph);
    seal = ink * UINT32_C(0x9e3779b1);
    seal = ((seal ^ seal >> 15) + paper) * UINT32_C(0x85ebca77);
    seal = ((seal ^ seal >> 13) + glyph) * UINT32_C(0xc2b2ae3d);
    return seal ^ seal >> 16;
}

/* The picture a cell is still a part of, or NULL. */
static inline const FramePicture *argand_frame_picture_of(const ArgandFrame *frame, const FrameCell *cell)
{
    return cell->picture && cell->glyph.picture.seal == argand_frame_seal(cell) ? argand_pictures_find(frame->pictures, cell->picture) : NULL;
}

/* The cell at index, which holds a glyph of at most four bytes, as a part of a picture. `ground` is what is seen through
 * it, for one that is `seen_through`. */
static inline void argand_frame_mark_picture(ArgandFrame *frame, size_t index, const PicturePart *part, ArgandRgba ground)
{
    FrameCell *cell = &frame->cells[index];
    cell->picture = part->picture;
    cell->tile_column = part->column;
    cell->tile_row = part->row;
    cell->seen_through = part->seen_through;
    cell->faint = part->faint;
    cell->ground = ground;
    cell->glyph.picture.seal = argand_frame_seal(cell);
}

/* Whether a faint part of a picture may have the cell: nothing is written there, and no other picture is there but for
 * a faint part of its own. */
static inline bool argand_frame_vacant(const ArgandFrame *frame, size_t index)
{
    const FrameCell *cell = &frame->cells[index];
    const bool blank = !cell->bytes || (cell->bytes == 1 && cell->glyph.small[0] == ' ');
    return blank && !cell->continuation && (cell->faint || !argand_frame_picture_of(frame, cell));
}

/* The cell at index was drawn from `source`, a cell of `from`. Where it shows the same, it is the same part of the same
 * picture. */
ArgandResult argand_frame_carry_picture(ArgandFrame *frame, size_t index, const ArgandFrame *from, const FrameCell *source);
/* The same for a cell that was laid down whole, over what is seen through it now: its ink may be mixed with that. */
ArgandResult argand_frame_lay_picture(ArgandFrame *frame, size_t index, const ArgandFrame *from, const FrameCell *source, ArgandRgba ground);
/* Mark the pictures of every cell, before argand_pictures_sweep. */
void argand_frame_keep_pictures(const ArgandFrame *frame);
ArgandResult argand_frame_validate_glyph(ArgandByteView glyph);
ArgandResult argand_frame_copy_glyph(const ArgandFrame *frame, ArgandByteView glyph, FrameGlyph *out);
void argand_frame_release_glyph(const ArgandFrame *frame, FrameGlyph glyph, size_t bytes);
bool argand_frame_holds_glyph(const ArgandFrame *frame, size_t index, ArgandByteView glyph, uint8_t columns);
void argand_frame_remove_glyph(ArgandFrame *frame, size_t index, bool preserve_background);
void argand_frame_store_glyph(ArgandFrame *frame, size_t index, FrameGlyph glyph, size_t bytes,
                              uint8_t columns, ArgandRgba foreground, FrameCarry carried, ArgandOwnerToken owner,
                              bool preserve_background);
/* Mark the links of every cell, before argand_links_sweep. */
void argand_frame_keep_links(const ArgandFrame *frame);
/* The number in `frame` of a link of `from`, which may be a frame with a table of its own. A glyph without one leads
 * where glyphs written to `frame` lead now. */
ArgandResult argand_frame_take(const ArgandFrame *frame, const ArgandFrame *from, FrameCarry carried, FrameCarry *out);
ArgandResult argand_frame_stage(const ArgandFrame *frame, ArgandFrame *out);
void argand_frame_discard(ArgandFrame *frame);
/* Every cell back to empty, as argand_frame_create makes them, without allocating. */
void argand_frame_empty(ArgandFrame *frame);
void argand_frame_publish(ArgandFrame *frame, ArgandFrame *stage);
/* A cell set aside and put back, for a paint that may have to be undone. argand_frame_save_cell copies the cell at
 * index, with a copy of its own of a glyph too long to be held in the cell. argand_frame_restore_cell puts a saved
 * cell back in place of whatever the cell holds now; argand_frame_drop_cell releases a saved cell that is not needed. */
ArgandResult argand_frame_save_cell(const ArgandFrame *frame, size_t index, FrameCell *out);
void argand_frame_restore_cell(ArgandFrame *frame, size_t index, const FrameCell *saved);
void argand_frame_drop_cell(const ArgandFrame *frame, const FrameCell *saved);

#endif
