#ifndef ARGAND_PLOT_H
#define ARGAND_PLOT_H

#include <argand/canvas.h>
#include <argand/paint_mix.h>
#include <argand/paint_sample.h>
#include <argand/skin.h>
#include <argand/component.h>
#include <argand/motion.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandPlotDomain { double min, max; } ArgandPlotDomain;
typedef struct ArgandPlotBounds { ArgandPlotDomain x, y; } ArgandPlotBounds;
typedef struct ArgandPlotViewport {
    ArgandPlotBounds domain;
    ArgandCellRect cells;
    double cell_aspect; /* Physical cell width divided by height. Zero selects 0.5. */
    bool equal_units;
} ArgandPlotViewport;

/* Inclusive domain, x increasing right and y increasing up. Project to
 * continuous cell edges. A constant axis places its value at the center. */
ArgandResult argand_plot_project(const ArgandPlotViewport *viewport, ArgandPoint value, ArgandPoint *out);
/* Clip a directed segment to the inclusive domain. A hidden segment leaves
 * both endpoints untouched. Endpoints and visibility are written on success. */
ArgandResult argand_plot_clip_segment(ArgandPlotBounds domain, ArgandPoint a, ArgandPoint b,
                                      bool *visible, ArgandPoint *first, ArgandPoint *last);

typedef enum ArgandPlotKind {
    ARGAND_PLOT_BARS, ARGAND_PLOT_PIE, ARGAND_PLOT_DONUT, ARGAND_PLOT_SCATTER, ARGAND_PLOT_LINE, ARGAND_PLOT_EDGES
} ArgandPlotKind;
typedef struct ArgandPlotDatum { ArgandPoint point; ArgandRgba color; } ArgandPlotDatum;
/* A wipe uncovers the plot from its leading edge. Grow raises bars from
 * the baseline instead. Pies and donuts always sweep. */
typedef enum ArgandPlotRevealStyle { ARGAND_PLOT_REVEAL_WIPE, ARGAND_PLOT_REVEAL_GROW } ArgandPlotRevealStyle;
typedef struct ArgandPlotReveal {
    ArgandTimeUs start_us, duration_us;
    ArgandEasing easing;
    ArgandPlotRevealStyle style;
} ArgandPlotReveal;
typedef enum ArgandPlotMarker { ARGAND_PLOT_MARK_POINT, ARGAND_PLOT_MARK_PLUS } ArgandPlotMarker;

/* What a chart's samples are drawn over.
 *   FILL     the stock rule: the box is filled with the background and a
 *            lit cell reduces its ink samples alone.
 *   BENEATH  nothing is filled. Every sample of a lit cell starts as the
 *            cell already beneath, flattened to one color by
 *            argand_glyph_flatten with mix.rules; uncovered samples keep that ground
 *            and it is the color beneath geometric braille and blocks.
 *            Cells without ink are left as they are.
 * ink_alpha mixes each covered sample's ink over its ground (the
 * background under FILL) at that coverage by argand_rgba_mix with mix.rules; zero
 * selects 1. With FILL and a zero ink_alpha inks are used as given. */
typedef enum ArgandPlotGroundKind { ARGAND_PLOT_GROUND_FILL, ARGAND_PLOT_GROUND_BENEATH } ArgandPlotGroundKind;
typedef struct ArgandPlotGround {
    ArgandPlotGroundKind kind;
    double ink_alpha;
    ArgandMixOptions mix;
} ArgandPlotGround;

/* An optional paint for every lit sample, as a pattern material colors a
 * chart dot by dot: each covered sample's ink becomes the paint sampled at
 * the sample's center, in cells, with the node's upper left at origin, at
 * the given index and converted by conversion. It replaces the datum (or
 * segment) ink before the ground mix. A nonzero repaint_us repaints on
 * that cadence under full motion. The paint is borrowed for as long as the
 * options are mounted; a failing sample fails the frame. */
typedef struct ArgandPlotPaint {
    const ArgandPaint *paint;
    ArgandPoint origin;
    double index;
    ArgandRgbaConversion conversion;
    ArgandTimeUs repaint_us;
} ArgandPlotPaint;

/* One datum as it is about to be drawn: its index, the point as drawn
 * (a growing bar's value is its revealed end), the reveal progress and
 * the clock. */
typedef struct ArgandPlotInkAt {
    size_t index;
    ArgandPoint point;
    double progress;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
} ArgandPlotInkAt;
/* Optional ink for each datum, asked once per datum per paint. color
 * receives the datum's ink (or the foreground) and may replace it. A
 * nonzero repaint_us repaints on that cadence under full motion. The user
 * pointer must outlive the mount. */
typedef struct ArgandPlotInk {
    ArgandResult (*color)(void *user, const ArgandPlotInkAt *at, ArgandRgba *color);
    void *user;
    ArgandTimeUs repaint_us;
} ArgandPlotInk;
typedef struct ArgandPlotOptions {
    ArgandPlotKind kind;
    const ArgandPlotDatum *data;
    size_t count, data_limit;    /* Zero limit uses the full supplied array. */
    size_t sample_stride;        /* Zero or one uses every sample. */
    ArgandPlotBounds domain;
    bool auto_x, auto_y;
    double baseline;            /* Bars extend from this value to datum.y. */
    double hole_ratio;          /* Donut inner radius in (0,1). Zero selects 0.5. */
    double cell_aspect;
    bool equal_units, sample_colors, ascii;
    ArgandGlyphStyle sampling;
    ArgandCellSize preferred;
    ArgandRgba foreground, background;
    ArgandPlotReveal reveal;
    /* Bars. */
    double bar_fill;            /* Centered fraction of a slot each bar covers, in (0,1]. Zero selects 0.8. */
    uint32_t bar_gap;           /* Sample columns cut from the trailing edge of a wider bar. */
    bool bar_snap;              /* Slots are whole sample columns, packed from the leading edge. */
    bool bar_horizontal;        /* Bars run left to right from the baseline, datum.y on domain.y mapped
                                   across the columns, in slots stacked from the top; slots, fill, gap
                                   and snap then count sample rows. */
    /* Pie and donut. */
    double start_degrees;       /* Where the first slice begins, clockwise from twelve o'clock. */
    double sweep_degrees;       /* Arc the slices share. Zero selects 360. */
    double visible_degrees;     /* Arc drawn from the start. Zero draws the whole sweep. */
    bool counterclockwise;
    double rim_inset;           /* Sample columns cut from the outer radius. */
    double radius;              /* Outer radius in sample columns, about center. Zero fits the circle to the box. */
    ArgandPoint center;         /* With a radius: the circle's center in cells from the upper left. */
    /* Optional angle rule for each sample: its offset from the center in
     * sample columns and rows, x right and y down, to the turn clockwise
     * from twelve o'clock in [0,1). Start, direction and sweep apply after. */
    ArgandResult (*turn)(void *user, ArgandPoint offset, double *turn);
    void *turn_user;
    /* Scatter, line and edges. */
    bool sample_centers;          /* Map the domain onto sample centers, so both ends land on a sample. */
    ArgandPlotMarker marker;      /* Scatter mark. */
    ArgandSampleAverage average;  /* How mixed samples in one cell combine. */
    ArgandLineRule line_rule;     /* How lines and edges choose their samples. */
    ArgandPlotGround ground;
    ArgandCellRule cell_rule;   /* Cell sampling of lit tiles. */
    ArgandPlotInk ink;
    ArgandPlotPaint sample_paint;
} ArgandPlotOptions;

/* The mount owns the dataset. Bars use datum.y, pies and donuts use
 * nonnegative datum.y weights, edges take consecutive endpoint pairs.
 * Set replaces the complete configuration and dataset on success. */
ArgandResult argand_plot_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                               const ArgandPlotOptions *options, ArgandNodeId *out);
ArgandResult argand_plot_set(ArgandTree *tree, ArgandNodeId node, const ArgandPlotOptions *options);

/* STROKES draws five-row, three-column characters, one glyph per cell.
 * SEGMENTS draws seven-segment characters on the 2 by 4 sample grid, in
 * equal slots, as large as the assigned box and the fit allow. Neighbouring
 * digits are at least one whole cell apart, so strokes never touch under any
 * sampling.
 * BLOCKS draws seven segments in a four-column, five-row slot of whole
 * cells, one blank column apart: the top and middle strokes span the two
 * inner columns of rows 0 and 2 in a lower-half glyph, the bottom stroke
 * the inner columns of row 4 in an upper-half glyph, and each vertical
 * stroke one full cell at an outer column of row 1 or 3.
 * CELLS draws each character from a caller's face, any slot size: see
 * ArgandDigitsCellFace. BLOCKS is the stock face of that kind. */
typedef enum ArgandDigitsFace { ARGAND_DIGITS_STROKES, ARGAND_DIGITS_SEGMENTS, ARGAND_DIGITS_BLOCKS, ARGAND_DIGITS_CELLS } ArgandDigitsFace;

/* How digits meet a box that is not of their size.
 * KEEP keeps their proportions. Segments take the largest size that fits in
 * the width and in the height: from 1.2 to 2.25 times as high as wide, and
 * small ones up to the slim three by five cells they measure. The other faces
 * keep their scale and take a smaller one where that does not fit. Below five
 * rows strokes and blocks with their stock glyphs are drawn in half blocks.
 * What fits in no shape is plain text, and a number longer than its box ends
 * with an ellipsis ('~' with ascii), so that it is never read as another.
 * GROW is KEEP, and the other faces take the largest scale that fits as well.
 * FILL stretches segments over the whole box, each way by itself, draws
 * nothing where a digit has under two cells, and cuts the other faces off. */
typedef enum ArgandDigitsFit { ARGAND_DIGITS_FIT_KEEP, ARGAND_DIGITS_FIT_GROW, ARGAND_DIGITS_FIT_FILL } ArgandDigitsFit;
/* Where they stand in what is left over. AUTO is the middle for segments, for
 * GROW and for whatever had to become smaller, else the start. */
typedef enum ArgandDigitsPlace { ARGAND_DIGITS_PLACE_AUTO, ARGAND_DIGITS_PLACE_START, ARGAND_DIGITS_PLACE_MIDDLE, ARGAND_DIGITS_PLACE_END } ArgandDigitsPlace;

/* One cell of a character in a cell face: its glyph (empty leaves the cell
 * untouched) and the segment, 0 to 7 in ArgandDigitsSegment order, whose ink
 * colors it. */
typedef struct ArgandDigitsCell { ArgandGlyph glyph; uint32_t segment; } ArgandDigitsCell;
/* A character slot of columns by rows face cells, slots gap face columns
 * apart; each face cell covers scale by scale cells. cell describes face
 * cell (x, y) of a character, which is any byte of the text or value. */
typedef struct ArgandDigitsCellFace {
    uint32_t columns, rows, gap;
    ArgandResult (*cell)(void *user, char character, uint32_t x, uint32_t y, ArgandDigitsCell *out);
    void *user;
} ArgandDigitsCellFace;

/* One lit segment: its character slot from the left, and its place in the
 * order top, upper right, lower right, bottom, lower left, upper left,
 * middle. A decimal point and a colon report segment 7. */
typedef struct ArgandDigitsSegment {
    uint32_t slot, segment;
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
} ArgandDigitsSegment;
/* Optional ink for the segments face. color receives the foreground and
 * may replace it. A nonzero repaint_us repaints on that cadence under
 * full motion. The user pointer must outlive the mount. */
typedef struct ArgandDigitsInk {
    ArgandResult (*color)(void *user, ArgandDigitsSegment segment, ArgandRgba *color);
    void *user;
    ArgandTimeUs repaint_us;
} ArgandDigitsInk;

typedef struct ArgandDigitsOptions {
    int64_t value;
    uint8_t fractional_digits;   /* Decimal placement, from 0 to 18. */
    bool ascii;
    ArgandRgba foreground, background;
    ArgandDigitsFace face;
    uint8_t minimum_digits;       /* Pad the whole part with leading zeros, up to 19. */
    ArgandGlyph glyph;            /* Strokes face: the cell glyph. Empty selects a full block. */
    uint32_t stroke;              /* Segments face: thickness in samples, less where it would close the digit. Zero selects 2, and a fifth of the width in large digits (FILL: 2). */
    ArgandGlyphStyle sampling;  /* Segments face. */
    ArgandSampleAverage average;
    ArgandDigitsInk ink;          /* Segments and blocks faces. */
    ArgandByteView text;          /* Nonempty replaces the value; see below. */
    uint32_t scale;               /* Strokes and blocks faces: each face cell covers scale by scale cells. Zero selects 1. */
    ArgandGlyph low_glyph, high_glyph; /* Blocks face: the lower- and upper-half strokes. Empty selects ▄ and ▀. */
    ArgandDigitsCellFace cells;   /* Cells face. */
    /* Segments face: a wipe uncovers the digits from the left, sample
     * column by sample column (the reveal style is unused); the ground and
     * cell rule are the plot's. */
    ArgandPlotReveal reveal;
    ArgandPlotGround ground;
    ArgandCellRule cell_rule;
    ArgandPlotPaint sample_paint;
    ArgandDigitsFit fit;
    ArgandDigitsPlace across, down; /* Unused by FILL. */
} ArgandDigitsOptions;

/* Draw a signed fixed-point number, or the characters of text: one slot
 * per byte, with digits, '-', '.' and ':' drawn and any other byte left as
 * a blank slot (a cell face decides for itself), at most 40 bytes. A cell
 * face needs a callback and a nonempty slot, and a callback that fails or
 * names a segment past 7 for a glyph fails the frame with CALLBACK_FAILED.
 * The mount copies the text. In the blocks face, glyph is the vertical
 * stroke (empty selects a full block). An invalid face, fit, place, sampling mode,
 * average or glyph fails with INVALID_ARGUMENT, and longer text with
 * OUT_OF_RANGE. */
ArgandResult argand_digits_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandDigitsOptions *options, ArgandNodeId *out);
ArgandResult argand_digits_set(ArgandTree *tree, ArgandNodeId node, const ArgandDigitsOptions *options);

#ifdef __cplusplus
}
#endif
#endif
