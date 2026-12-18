#ifndef ARGAND_FRAME_H
#define ARGAND_FRAME_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandFrame ArgandFrame;
typedef uint64_t ArgandOwnerToken;
typedef struct ArgandCellStyle { ArgandRgba foreground, background; } ArgandCellStyle;

/* A glyph placed in a frame: a cell given to argand_content_frame
 * (content.h), a write offered to a surface's tap (surface.h). */
typedef struct ArgandPlacedGlyph {
    ArgandCellPoint position;
    ArgandByteView glyph;          /* For a tap: replacement bytes must outlive the callback. */
    uint8_t columns;
    ArgandCellStyle style;
    ArgandOwnerToken owner;
} ArgandPlacedGlyph;

/* One scalar in a cell with its colours: cell art (cell_art.h), a cell
 * layer (cell_layer.h). Each header says which scalars it takes. */
typedef struct ArgandDrawnCell {
    uint32_t scalar;
    ArgandRgba foreground, background;
} ArgandDrawnCell;
typedef struct ArgandCellBackground { ArgandRgba color; ArgandOwnerToken owner; } ArgandCellBackground;

typedef struct ArgandCellView {
    ArgandByteView glyph;
    ArgandCellPoint lead;
    uint8_t glyph_columns;
    ArgandCellStyle style;
    ArgandOwnerToken owner;
} ArgandCellView;

/* Create an empty frame. Coordinates are nonnegative and zero-based.
 * Each extent is at most INT32_MAX+1. Either extent may be zero. The
 * caller serializes access to each frame. Failed calls leave outputs,
 * frame contents and outstanding borrows unchanged. */
ArgandResult argand_frame_create(const ArgandAllocator *allocator, ArgandCellSize size, ArgandFrame **out);
void argand_frame_destroy(ArgandFrame *frame);
ArgandCellSize argand_frame_size(const ArgandFrame *frame);

/* Preserve complete glyphs at their existing coordinates. Drop any glyph
 * that would lose part of its footprint. New cells are empty. While a tree
 * paints a node into the frame another size is ARGAND_RESULT_WRONG_PHASE. */
ArgandResult argand_frame_resize(ArgandFrame *frame, ArgandCellSize size);

/* A continuation resolves the lead coordinates, glyph and foreground.
 * Background is sampled at the requested physical cell. A background-only
 * cell has no glyph, zero foreground, and its own coordinates and owner.
 * A visible foreground supplies the cell owner when both are present.
 * Glyph borrows are valid until a successful mutation or destruction. */
ArgandResult argand_frame_cell(const ArgandFrame *frame, ArgandCellPoint position, ArgandCellView *out);
ArgandResult argand_frame_background(const ArgandFrame *frame, ArgandCellPoint position, ArgandCellBackground *out);

/* Copy one renderable extended grapheme, with the caller's chosen one-
 * or two-cell footprint. A lone combining mark is renderable: the cell
 * holds the bytes given, and a presenter draws it on a dotted circle
 * (U+25CC) so a terminal keeps it in its own cell. Text layout adds that
 * base itself, so laid-out text never stores a bare mark unless its
 * component is asked to. Start on an empty cell or a glyph lead. A
 * starting continuation is invalid. Overlapping glyphs are removed in
 * full. Bounds, placement and allocation are checked before mutation.
 * The glyph may borrow from this frame. Owner zero means no owner. */
ArgandResult argand_frame_set_glyph(ArgandFrame *frame, ArgandCellPoint lead, ArgandByteView glyph,
                           uint8_t columns, ArgandCellStyle style, ArgandOwnerToken owner);

/* Clear the whole footprint at a lead or continuation, including styles
 * and owners. With no glyph, clear the background of the physical cell. */
ArgandResult argand_frame_clear_glyph(ArgandFrame *frame, ArgandCellPoint cell);

/* One colour of a finished frame, offered to a colour map. */
typedef struct ArgandFrameColor {
    ArgandCellPoint cell;
    bool foreground;               /* Otherwise the cell's background. */
    ArgandRgba color;
} ArgandFrameColor;
typedef ArgandResult (*ArgandFrameColorMap)(void *user, const ArgandFrameColor *color, ArgandRgba *out);
/* Rewrite the foreground of every glyph and the background of every cell
 * through a callback: palette reduction, tinting, dimming. Glyphs, owners
 * and geometry are untouched. A callback failure leaves the frame as it
 * was. */
ArgandResult argand_frame_map_colors(ArgandFrame *frame, ArgandFrameColorMap map, void *user);

#ifdef __cplusplus
}
#endif
#endif
