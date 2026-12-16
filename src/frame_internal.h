#ifndef ARGAND_INTERNAL_FRAME_H
#define ARGAND_INTERNAL_FRAME_H

#include <argand/frame.h>
#include "render_list.h"

/* A cell's glyph. Most are one scalar or a short cluster, held in the cell itself so that writing, staging and
 * releasing a frame allocate nothing for them; a longer one is allocated. Which of the two is decided by the
 * glyph's length alone (argand_frame_glyph_small). */
typedef union FrameGlyph {
    char *heap;
    char small[8];
} FrameGlyph;

typedef struct FrameCell {
    FrameGlyph glyph;
    size_t bytes;
    ArgandRgba foreground;
    ArgandOwnerToken glyph_owner;
    ArgandCellBackground background;
    uint8_t columns;
    bool continuation, attached_background;
} FrameCell;

struct ArgandFrame {
    ArgandAllocator allocator;
    ArgandCellSize size;
    FrameCell *cells;
    ArgandRenderCounters *render; /* Borrowed from a publishing tree, including in nested stages. */
    ArgandPaintWatch *watch;  /* Set by a publishing tree while one node paints, on the frame it paints into and the
                               * one the tree shows; NULL otherwise and in stages. */
    ArgandGlyphStyle glyphs;  /* The glyph style of the publishing tree; what is sampled into the frame is drawn in it. */
};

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

ArgandResult argand_frame_validate_glyph(ArgandByteView glyph);
ArgandResult argand_frame_copy_glyph(const ArgandFrame *frame, ArgandByteView glyph, FrameGlyph *out);
void argand_frame_release_glyph(const ArgandFrame *frame, FrameGlyph glyph, size_t bytes);
bool argand_frame_holds_glyph(const ArgandFrame *frame, size_t index, ArgandByteView glyph, uint8_t columns);
void argand_frame_remove_glyph(ArgandFrame *frame, size_t index, bool preserve_background);
void argand_frame_store_glyph(ArgandFrame *frame, size_t index, FrameGlyph glyph, size_t bytes,
                              uint8_t columns, ArgandRgba foreground, ArgandOwnerToken owner,
                              bool preserve_background);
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
