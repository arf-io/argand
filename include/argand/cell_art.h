#ifndef ARGAND_CELL_ART_H
#define ARGAND_CELL_ART_H

#include <argand/component.h>
#include <argand/mix.h>
#include <argand/paint.h>
#include <argand/surface.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Cell art: a rectangle of retained cells, each one Unicode scalar with
 * its own ink and background. Scalar zero is a transparent cell that
 * leaves whatever is beneath it. Any other scalar is 32 or above, at most
 * U+10FFFF and not a surrogate. Art is drawn one scalar per cell. */
typedef struct ArgandArtCell {
    uint32_t scalar;
    ArgandRgba foreground, background;
} ArgandArtCell;

/* Borrowed, row-major, size.columns * size.rows cells. */
typedef struct ArgandCellArtView {
    const ArgandArtCell *cells;
    ArgandCellSize size;
} ArgandCellArtView;

typedef struct ArgandCellArt ArgandCellArt;

/* An owned art grid of transparent cells. Each extent is at least one and
 * the cell count is bounded by memory. Errors leave *out unchanged. */
ArgandResult argand_cell_art_create(const ArgandAllocator *allocator, ArgandCellSize size, ArgandCellArt **out);
void argand_cell_art_destroy(ArgandCellArt *art);
/* Valid until the art is destroyed. */
ArgandCellArtView argand_cell_art_view(const ArgandCellArt *art);
ArgandResult argand_cell_art_set(ArgandCellArt *art, ArgandCellPoint at, ArgandArtCell cell);
bool argand_art_cell_valid(ArgandArtCell cell);

/* Decode ANSI art: UTF-8 text with SGR color (16 colors with bold
 * brightening, xterm 256 and 24-bit, foreground and background), CR and
 * LF. Other escape sequences and controls are discarded, and cursor
 * movement is not interpreted. Rows are padded to the widest with
 * transparent cells. Empty art is one transparent cell. Unstyled ink is
 * 0xdddddd on black.
 *
 * Zero options are unbounded columns and rows and a budget of 8 Mi
 * cells; the input itself is at most 8 MiB. Malformed UTF-8, an indexed
 * color outside 0..255 or an RGB channel above 255 is INVALID_ARGUMENT.
 * Exceeding a bound is OUT_OF_RANGE, and the cell budget is checked
 * before the grid is allocated. Errors leave *out unchanged. */
typedef struct ArgandAnsiArtOptions {
    uint32_t max_columns, max_rows;
    uint64_t max_cells;
} ArgandAnsiArtOptions;
ArgandResult argand_cell_art_decode_ansi(ArgandByteView utf8, const ArgandAnsiArtOptions *options,
                                         const ArgandAllocator *allocator, ArgandCellArt **out);

/* Cell-art command data: count is three words per
 * cell, row-major, each [scalar, foreground RGB24, background RGB24]. */
ArgandResult argand_cell_art_from_words(const uint32_t *words, size_t count, ArgandCellSize size,
                                        const ArgandAllocator *allocator, ArgandCellArt **out);

/* opacity 1 replaces the cells beneath. At a lower opacity both the ink
 * and the background of each art cell are mixed with the color the cell
 * beneath flattens to, by the rules of <argand/mix.h>, and written
 * opaque, so the art replaces the glyph beneath. Stock rules flatten by
 * COVERAGE and mix by ROUND_NEAREST; LINEAR_LIGHT
 * mixes in linear light. Over a cell with a transparent background the art
 * is composited by the surface instead. The scalar is written as one cell;
 * one the frame cannot hold as a single-cell glyph (a lone combining mark)
 * is drawn as U+FFFD. */
typedef struct ArgandCellArtOptions {
    ArgandCellArtView art;
    double opacity;
    ArgandMixRules mix;
} ArgandCellArtOptions;

/* Draw with the art's upper-left at a view-local cell, clipped to the
 * view. Art cells are validated before anything is written. */
ArgandResult argand_surface_cell_art(const ArgandSurfaceView *view, ArgandCellPoint at,
                                     const ArgandCellArtOptions *options, ArgandOwnerToken owner);
ArgandResult argand_paint_cell_art(ArgandPaintContext *paint, ArgandCellPoint at, const ArgandCellArtOptions *options);

/* A stock leaf that measures to its art and draws it at its origin. The
 * cells are copied. A paint hook's before and after run around it; its
 * glyph callback sees every art glyph. */
ArgandResult argand_cell_art_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                   const ArgandCellArtOptions *options, ArgandNodeId *out);
ArgandResult argand_cell_art_update(ArgandTree *tree, ArgandNodeId node, const ArgandCellArtOptions *options);

#ifdef __cplusplus
}
#endif
#endif
