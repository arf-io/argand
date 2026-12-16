#ifndef ARGAND_PAINT_MIX_H
#define ARGAND_PAINT_MIX_H

#include <argand/component.h>
#include <argand/mix.h>
#include <argand/skin.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Mixing paints over what is already in the frame, in encoded sRGB with an
 * exact coverage instead of the surface's linear-light byte alpha, by the
 * rules of <argand/mix.h>. Stock rules mix by ROUND_NEAREST and flatten
 * by COVERAGE. A cell keeps its glyph unless an option removes or restyles
 * it. */

/* A color mixed over the frame at a coverage. A zero alpha draws nothing. */
typedef struct ArgandTint { ArgandRgba color; double alpha; } ArgandTint;

typedef enum ArgandMixInk {
    ARGAND_MIX_INK_KEEP,      /* Leave every glyph's ink. */
    ARGAND_MIX_INK_TINTED,    /* Tint the ink of glyphs whose class has tint set. */
    ARGAND_MIX_INK_ALL        /* Tint the ink of every glyph. */
} ArgandMixInk;
typedef enum ArgandMixErase {
    ARGAND_MIX_ERASE_NONE, ARGAND_MIX_ERASE_TEXT, /* Every glyph that is not decorative. */
    ARGAND_MIX_ERASE_ALL
} ArgandMixErase;
/* A zero record keeps glyphs and their ink and uses the stock rules.
 *   rules  every mix these options drive and the flatten a glyph written
 *          over a cell folds the cell to. A classify callback also decides
 *          which glyphs a fill tints or erases; otherwise argand_glyph_ink. */
typedef struct ArgandMixOptions {
    ArgandMixInk ink;
    ArgandMixErase erase;
    ArgandMixRules rules;
    ArgandWidthPolicy width;  /* Measure glyphs under this policy; zero writes every glyph one column. */
} ArgandMixOptions;

/* Mix color into the background of each visible cell in local bounds. A
 * NULL options pointer is the zero record. Erasing keeps the mixed
 * background. Alpha must be finite. */
ArgandResult argand_paint_mix_fill(ArgandPaintContext *paint, ArgandCellRect bounds, ArgandRgba color, double alpha,
                                   const ArgandMixOptions *options);
/* Write one single-column glyph whose ink is color mixed over the cell at
 * alpha. The background first folds in the coverage of the glyph it
 * replaces. Nonpositive alpha writes nothing. The node's glyph hook sees
 * the mixed colors and may restyle or drop the glyph. */
ArgandResult argand_paint_mix_glyph(ArgandPaintContext *paint, ArgandCellPoint lead, ArgandByteView glyph, ArgandRgba color,
                                    double alpha, const ArgandMixOptions *options);
/* Write one glyph over a scrim: the background folds in the replaced
 * glyph's coverage and then mixes toward the scrim color, and the ink
 * mixes over that background. A zero scrim alpha is argand_paint_mix_glyph.
 * A cluster that measures wide under a nonzero options->width writes two
 * columns. */
ArgandResult argand_paint_mix_cell(ArgandPaintContext *paint, ArgandCellPoint lead, ArgandByteView glyph, ArgandTint ink, ArgandTint scrim,
                                   const ArgandMixOptions *options);
/* Read the cell at a local position as it stands under this paint. False
 * when the cell is outside the node's visible clip. */
bool argand_paint_peek(const ArgandPaintContext *paint, ArgandCellPoint local, ArgandCellView *out);

/* ---- Layers ---------------------------------------------------------
 * Per-cell ink: the cell is node-local, index counts the run's clusters
 * (text) or the frame's position (see below). Set the tint to restyle. */
typedef ArgandResult (*ArgandMixInkAt)(void *user, ArgandCellPoint cell, size_t index, ArgandTimeUs now, ArgandTint *ink);

/* A run of text mixed over what lies beneath, one cluster per cell from
 * the node's origin; a hard break starts the next row at column zero.
 * Nothing wraps; cells past the node are dropped. Text is copied. */
typedef struct ArgandMixTextOptions {
    ArgandByteView text;
    ArgandTint ink, scrim;
    ArgandMixInkAt ink_at;
    void *user;
    ArgandMixOptions mix;
    ArgandTimeUs repaint_us;   /* Repaint cadence under full motion; zero for none. */
} ArgandMixTextOptions;
ArgandResult argand_mix_text_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandMixTextOptions *options,
                                   ArgandNodeId *out);
ArgandResult argand_mix_text_set(ArgandTree *tree, ArgandNodeId node, const ArgandMixTextOptions *options);

/* A frame around the node, mixed over what lies beneath. Top and bottom
 * rows are drawn first, column by column, then the sides. The ink index is
 * the cell's offset along its side: x for the top, the node's width plus
 * height plus x for the bottom, y for the left and the width plus y for
 * the right. Empty strokes fall back to the square set. */
typedef struct ArgandMixFrameOptions {
    ArgandBorderGlyphs glyphs;
    ArgandTint ink, scrim;
    ArgandMixInkAt ink_at;
    void *user;
    ArgandMixOptions mix;
    ArgandTimeUs repaint_us;
} ArgandMixFrameOptions;
ArgandResult argand_mix_frame_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount, const ArgandMixFrameOptions *options,
                                    ArgandNodeId *out);
ArgandResult argand_mix_frame_set(ArgandTree *tree, ArgandNodeId node, const ArgandMixFrameOptions *options);

#ifdef __cplusplus
}
#endif
#endif
