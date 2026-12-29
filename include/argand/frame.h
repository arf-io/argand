#ifndef ARGAND_FRAME_H
#define ARGAND_FRAME_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandFrame ArgandFrame;
typedef uint64_t ArgandOwnerToken;
typedef struct ArgandCellStyle { ArgandRgba foreground, background; } ArgandCellStyle;

/* How a glyph's letters look, beside its two colours: any of these together, and zero is plain. A terminal shows
 * the ones its capabilities name (present.h); a window and a page draw them. */
typedef enum ArgandLetters {
    ARGAND_LETTERS_BOLD = 1, ARGAND_LETTERS_ITALIC = 2, ARGAND_LETTERS_UNDERLINE = 4, ARGAND_LETTERS_STRIKE = 8
} ArgandLetters;
enum { ARGAND_LETTERS_ALL = 15 };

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
    ArgandByteView link;        /* The address the glyph leads to, empty for none (argand_frame_link). */
    uint32_t letters;           /* How its letters look, ARGAND_LETTERS_ bits; zero for plain (argand_frame_letters). */
} ArgandCellView;

/* Create an empty frame. Coordinates are nonnegative and zero-based.
 * Each extent is at most INT32_MAX+1. Either extent may be zero. The
 * caller serializes access to each frame. Failed calls leave outputs,
 * frame contents and outstanding borrows unchanged. */
ArgandResult argand_frame_create(const ArgandAllocator *allocator, ArgandCellSize size, ArgandFrame **out);
void argand_frame_destroy(ArgandFrame *frame);
/* A copy of a frame that is its own and stays when the first one changes or its tree goes: the glyphs, colors and owners,
 * where they lead and which pictures they are a part of. It holds the pictures, which are for one thread (picture.h). */
ArgandResult argand_frame_copy(const ArgandAllocator *allocator, const ArgandFrame *frame, ArgandFrame **out);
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

/* What is written from here on leads to an address, until the next call; an empty address ends it. An address is
 * printable ASCII without spaces, such as https://example.org/a%20b; anything else is INVALID_ARGUMENT, because it is
 * sent to terminals as it is. A link belongs to its glyph: it stays with it when the glyph gets other colors, goes
 * with it into other frames and trees, and goes away with it. A glyph that comes with a link of its own keeps that
 * one. A terminal shows links when its capabilities.links is on (present.h); ArgandCellView.link reads them back.
 * The frame keeps a copy of the address for as long as a glyph leads there. */
ArgandResult argand_frame_link(ArgandFrame *frame, ArgandByteView address);
/* What is written from here on has these letters, ARGAND_LETTERS_ bits together, until the next call; zero is plain
 * again. Any other bit is INVALID_ARGUMENT and changes nothing. Like a link the marks belong to the glyph: they stay
 * when it gets other colours, go with it into other frames and trees, and go away with it. A glyph that is brought
 * from another frame keeps its own and takes these as well. ArgandCellView.letters reads them back. */
ArgandResult argand_frame_letters(ArgandFrame *frame, uint32_t letters);
/* Cells side by side that lead to one address. */
typedef struct ArgandLinkRun {
    ArgandCellPoint at;
    uint32_t columns;
    ArgandByteView address;     /* Borrowed until the frame changes. */
} ArgandLinkRun;
/* The next run after *run, in reading order; a zeroed run gives the first. False, with *run zeroed, after the last.
 * For a host that opens links itself, or a list of them for somebody who does not use a pointer. A host that opens
 * an address should take only the kinds it knows, such as https: a program may link what somebody else wrote. */
bool argand_frame_next_link(const ArgandFrame *frame, ArgandLinkRun *run);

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
