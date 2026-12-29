#ifndef ARGAND_CELL_LAYER_H
#define ARGAND_CELL_LAYER_H

#include <argand/frame.h>
#include <argand/mix.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A cell layer is a grid of resolved terminal cells (one scalar, a
 * foreground and a background) for painting after sample resolution:
 * glyph stamps, braille dot accumulation, background tints, and local
 * layers composited onto a host. Colors are opaque RGB; alpha channels
 * are ignored on input and written as 255. */
/* A cell is an ArgandDrawnCell (frame.h): its scalar is a Unicode scalar, 32 a space. */

/* Painting mixes and flattens by the rules of <argand/mix.h>, glyphs
 * classified as single scalars. The layer's stock rules mix by
 * ROUND_WEIGHTED and flatten by HALF_BLOCKS; pass those explicitly to
 * argand_rgba_mix and argand_glyph_flatten to agree with a layer painted with zero
 * rules. Results are opaque. */

typedef struct ArgandCellLayer ArgandCellLayer;

ArgandResult argand_cell_layer_create(const ArgandAllocator *allocator, ArgandCellSize size, ArgandCellLayer **out);
void argand_cell_layer_destroy(ArgandCellLayer *layer);
ArgandCellSize argand_cell_layer_size(const ArgandCellLayer *layer);
ArgandResult argand_cell_layer_fill(ArgandCellLayer *layer, ArgandDrawnCell cell);
ArgandResult argand_cell_layer_get(const ArgandCellLayer *layer, ArgandCellPoint at, ArgandDrawnCell *out);
ArgandResult argand_cell_layer_set(ArgandCellLayer *layer, ArgandCellPoint at, ArgandDrawnCell cell);

/* Copy a frame's lead cells (continuations become spaces with their
 * styles) into a layer of the same size, or a layer into a frame. Writing
 * a frame stores each scalar as one column with owner zero. A layer's cell
 * has no room for a link (argand_frame_link): what is read from a frame loses
 * its links, and what is written leads where the frame's writing does. */
ArgandResult argand_cell_layer_read_frame(ArgandCellLayer *layer, const ArgandFrame *frame);
ArgandResult argand_cell_layer_write_frame(const ArgandCellLayer *layer, ArgandFrame *frame);

/* Painting. Positions outside the layer are ignored, not errors. */

/* Stamp a glyph: the background becomes the flattened cell and the
 * foreground mixes from it toward color by alpha. */
ArgandResult argand_cell_layer_glyph(ArgandCellLayer *layer, ArgandCellPoint at, uint32_t scalar, ArgandRgba color,
                                     double alpha, ArgandMixRules rules);
/* Mix the background toward color by alpha. With flatten, start from the
 * flattened cell rather than the stored background. */
ArgandResult argand_cell_layer_tint(ArgandCellLayer *layer, ArgandCellPoint at, ArgandRgba color, double alpha,
                                    bool flatten, ArgandMixRules rules);
/* Light one braille dot at a sample of the 2 by 4 grid (sample x / 2,
 * y / 4 is the cell). A cell that is not braille becomes an empty braille
 * cell over its flattened color first. The foreground mixes from the
 * background toward color by alpha, so the last dot sets the cell's ink. */
ArgandResult argand_cell_layer_dot(ArgandCellLayer *layer, ArgandCellPoint sample, ArgandRgba color, double alpha,
                                   ArgandMixRules rules);
/* A braille line between cell-unit points: clip to the sample grid, round
 * each clipped end to the nearest sample, then light max(|dx|, |dy|, 1)+1
 * evenly spaced samples, each rounded to nearest. */
ArgandResult argand_cell_layer_line(ArgandCellLayer *layer, double x0, double y0, double x1, double y1,
                                    ArgandRgba color, double alpha, ArgandMixRules rules);

/* Place a local layer onto a host. Each source cell maps through place
 * (NULL: floor(origin + source - pivot + 0.5) per axis). A source cell
 * whose background equals key contributes no background; one whose scalar
 * is a space or whose foreground equals key contributes no glyph. A
 * background mixes the flattened host toward it by background_weight; a
 * glyph is then stamped with foreground_weight. Cells run in row order. */
typedef struct ArgandCellPlacement {
    bool (*place)(void *context, ArgandCellPoint source, ArgandCellPoint *destination);
    void *context;
} ArgandCellPlacement;
typedef struct ArgandCellCompositeOptions {
    double origin_x, origin_y;
    ArgandCellPoint pivot;
    ArgandCellPlacement placement;
    double foreground_weight, background_weight;
    ArgandRgba key;
    ArgandMixRules rules;
} ArgandCellCompositeOptions;
/* Both weights one, black key, pivot and origin zero, stock rules. */
ArgandCellCompositeOptions argand_cell_composite_options_default(void);
ArgandResult argand_cell_layer_composite(ArgandCellLayer *host, const ArgandCellLayer *source,
                                         const ArgandCellCompositeOptions *options);

#ifdef __cplusplus
}
#endif
#endif
