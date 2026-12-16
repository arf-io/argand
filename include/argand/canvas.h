#ifndef ARGAND_CANVAS_H
#define ARGAND_CANVAS_H

#include <argand/blend.h>
#include <argand/frame.h>
#include <argand/mix.h>

#ifdef __cplusplus
extern "C" {
#endif

/* How the 2 x 4 samples of a cell become one character and two colors.
 *   CELL        one color, the mean of all.
 *   HALF_BLOCK  the upper and the lower half.
 *   BRAILLE     dots on the mean of what is beneath.
 *   HYBRID      braille where the samples have edges, else half blocks.
 * The rest choose, by argand_cell_fit (cell_fit.h), the character of a set that
 * comes closest to the eight samples. Their colors are means in OKLab,
 * whatever the rule of averaging.
 *   QUADRANT    parts of 2 x 2.
 *   SEXTANT     parts of 2 x 3.
 *   OCTANT      parts of 2 x 4, which many fonts lack yet.
 *   WEDGE       edges at an angle, and level ones at eight heights.
 *   FINEST      the closest of quadrants, eighths, sextants and wedges. */
typedef enum ArgandSamplingMode {
    ARGAND_SAMPLE_CELL,
    ARGAND_SAMPLE_HALF_BLOCK,
    ARGAND_SAMPLE_BRAILLE,
    ARGAND_SAMPLE_HYBRID,
    ARGAND_SAMPLE_QUADRANT,
    ARGAND_SAMPLE_SEXTANT,
    ARGAND_SAMPLE_OCTANT,
    ARGAND_SAMPLE_WEDGE,
    ARGAND_SAMPLE_FINEST,
    ARGAND_SAMPLE_SHAPES,
    ARGAND_SAMPLE_GLOW,
    ARGAND_SAMPLE_SHADES,
    ARGAND_SAMPLE_SHAPES_SEXTANTS
} ArgandSamplingMode;

typedef struct ArgandCanvasPixel {
    ArgandRgba color;
    ArgandOwnerToken owner;
    bool covered;                  /* Geometric coverage, independent of brightness. */
    uint64_t stamp;                /* Draw order: the canvas numbers each sample write from one. */
} ArgandCanvasPixel;

typedef struct ArgandCellSamples {
    ArgandCanvasPixel pixels[8];   /* Row-major 2 by 4, top-left first. */
    ArgandRgba background[8];      /* Colors beneath geometric fragments. */
} ArgandCellSamples;

typedef struct ArgandSampledCell {
    char glyph[4];                 /* UTF-8; a null byte follows unless all four are used. */
    size_t glyph_size;             /* Excludes the terminator. */
    ArgandCellStyle style;
    ArgandOwnerToken owner;
} ArgandSampledCell;

/* The mode that stands for a glyph style; AS_DRAWN is the stock given. */
ArgandSamplingMode argand_glyph_style_sampling(ArgandGlyphStyle style, ArgandSamplingMode stock);
/* "as-drawn", "cell", "half-block", "quadrant", "sextant", "octant", "wedge",
 * "braille", "finest" and "shapes". The name of an unknown style is NULL; an unknown
 * name is UNSUPPORTED_CAPABILITY and leaves *out. */
const char *argand_glyph_style_name(ArgandGlyphStyle style);
ArgandResult argand_glyph_style_parse(const char *name, ArgandGlyphStyle *out);
ArgandResult argand_sampling_mode_parse(const char *name, ArgandSamplingMode *out);
/* Pure sample reduction. Geometric braille preserves all eight dots,
 * including a full mask. Output colors are straight RGBA8. */
ArgandResult argand_cell_sample(const ArgandCellSamples *samples, ArgandSamplingMode mode, ArgandSampledCell *out);

/* How the samples behind one cell color are combined. Every rule weights
 * a sample by its alpha.
 *   LINEAR  mean in linear light. The stock rule, used by argand_cell_sample.
 *   SRGB    integer mean of the encoded channels, rounded to nearest.
 *   SRGB_FLOOR  the same mean rounded down.
 *   OKLAB   mean of OKLab lightness and both opponent axes.
 *   OKLCH   mean lightness and chroma with a chroma-weighted circular
 *           mean of hue, so mixed hues keep their saturation.
 *   HSL     mean saturation and lightness with a saturation-weighted
 *           circular mean of hue.
 *   LAST    no mixing: the last contributing sample in row-major order.
 *   NEWEST  no mixing: the most recently drawn sample, by stamp, so the
 *           latest stroke through a cell sets its color. Equal stamps and
 *           colors without one fall back to LAST. */
typedef enum ArgandSampleAverage {
    ARGAND_AVERAGE_LINEAR, ARGAND_AVERAGE_SRGB, ARGAND_AVERAGE_SRGB_FLOOR, ARGAND_AVERAGE_OKLAB, ARGAND_AVERAGE_OKLCH,
    ARGAND_AVERAGE_HSL, ARGAND_AVERAGE_LAST, ARGAND_AVERAGE_NEWEST
} ArgandSampleAverage;
typedef struct ArgandSampleOptions { ArgandSamplingMode mode; ArgandSampleAverage average; } ArgandSampleOptions;
ArgandResult argand_cell_sample_with(const ArgandCellSamples *samples, ArgandSampleOptions options, ArgandSampledCell *out);
/* What cell sampling writes for a tile with geometric coverage.
 *   MEAN   the stock rule: a space over the mean of all eight samples.
 *   BLOCK  a full block in the mean of the covered samples over the mean
 *          of the eight colors beneath them, as geometric braille colors
 *          its dots, so a partly covered tile shows its ink at full
 *          strength. A tile without coverage keeps the stock rule.
 * Other modes ignore the rule. */
typedef enum ArgandCellRule { ARGAND_CELL_RULE_MEAN, ARGAND_CELL_RULE_BLOCK } ArgandCellRule;
ArgandResult argand_cell_sample_rule(const ArgandCellSamples *samples, ArgandSampleOptions options, ArgandCellRule cell,
                                     ArgandSampledCell *out);

typedef struct ArgandCanvas ArgandCanvas;

typedef struct ArgandCanvasInk {
    ArgandRgba color;
    ArgandOwnerToken owner;
    const ArgandCompositeOptions *composite;
} ArgandCanvasInk;

/* Coordinates are signed sample-grid positions. Each cell encodes a 2 by
 * 4 sample tile when rasterized. Either sample extent may be zero. */
ArgandResult argand_canvas_create(const ArgandAllocator *allocator, ArgandCellSize samples, ArgandCanvas **out);
void argand_canvas_destroy(ArgandCanvas *canvas);
ArgandCellSize argand_canvas_size(const ArgandCanvas *canvas);
ArgandResult argand_canvas_clear(ArgandCanvas *canvas, ArgandRgba background);
ArgandResult argand_canvas_pixel(const ArgandCanvas *canvas, ArgandCellPoint sample, ArgandCanvasPixel *out);

/* Draw clipped primitives with the supplied ink. Lines include endpoints.
 * Filled triangles include their edges, with a collinear triangle drawing
 * the outer segment. Rectangle dimensions are sample counts. Errors
 * preserve the previous canvas. */
ArgandResult argand_canvas_point(ArgandCanvas *canvas, ArgandCellPoint point, ArgandCanvasInk ink);
ArgandResult argand_canvas_line(ArgandCanvas *canvas, ArgandCellPoint a, ArgandCellPoint b, ArgandCanvasInk ink);
/* How a line chooses its samples.
 *   ROUNDED    the stock rule: the nearest sample to the exact line along
 *              the major axis, halves rounding away from the lower end.
 *   BRESENHAM  integer error stepping from a toward b; on a tie the rule
 *              depends on the direction of travel.
 *   CUT_BRESENHAM  the segment is first cut to the canvas, each crossing
 *              placed by an integer quotient truncated toward zero, and
 *              the cut segment is stepped as BRESENHAM. */
typedef enum ArgandLineRule { ARGAND_LINE_ROUNDED, ARGAND_LINE_BRESENHAM, ARGAND_LINE_CUT_BRESENHAM } ArgandLineRule;
ArgandResult argand_canvas_line_with(ArgandCanvas *canvas, ArgandCellPoint a, ArgandCellPoint b, ArgandCanvasInk ink, ArgandLineRule rule);
ArgandResult argand_canvas_triangle(ArgandCanvas *canvas, ArgandCellPoint a, ArgandCellPoint b, ArgandCellPoint c,
                             ArgandCanvasInk ink);
ArgandResult argand_canvas_fill(ArgandCanvas *canvas, ArgandCellRect rect, ArgandCanvasInk ink);
ArgandResult argand_canvas_border(ArgandCanvas *canvas, ArgandCellRect rect, ArgandCanvasInk ink);

/* Depth-tested fragments. A canvas gains a depth plane the first time
 * argand_canvas_depth_clear is called. Each sample then remembers one depth,
 * and argand_canvas_fragment draws one sample through a depth test, a mix and
 * a conditional depth write. The two-dimensional primitives above ignore
 * the plane and leave it untouched. Depth is any finite number; the rule
 * decides which direction is nearer. */
typedef enum ArgandDepthCompare {
    ARGAND_DEPTH_LESS, ARGAND_DEPTH_LESS_EQUAL, ARGAND_DEPTH_GREATER, ARGAND_DEPTH_GREATER_EQUAL, ARGAND_DEPTH_ALWAYS
} ArgandDepthCompare;

typedef struct ArgandCanvasFragment {
    ArgandCellPoint sample;
    double depth;
    ArgandCanvasInk ink;
    uint32_t opacity;              /* Numerator over ArgandDepthRule.opacity_scale. */
} ArgandCanvasFragment;

typedef struct ArgandFragmentBlend {
    ArgandCellPoint sample;
    ArgandRgba backdrop, source;
    double depth, stored_depth;
    uint32_t opacity, opacity_scale;
} ArgandFragmentBlend;

/* A zero rule passes nearer-is-smaller fragments, composites by ink alpha
 * and always writes depth.
 *   mix              how a passing fragment joins the color beneath it.
 *                    STOCK sends ink.composite through the stock
 *                    compositor, the fragment opacity scaling the ink
 *                    alpha. Any other rounding of <argand/mix.h> mixes
 *                    the encoded channels by the opacity over
 *                    opacity_scale, ignoring ink alpha: RATIO_NEAREST and
 *                    RATIO_FLOOR are the exact integer interpolations.
 *   opacity_scale    zero ignores ArgandCanvasFragment.opacity (fully opaque).
 *                    Otherwise opacity / opacity_scale is the coverage of
 *                    the fragment and a zero opacity draws nothing.
 *   write_threshold  a passing fragment stores its depth only when its
 *                    opacity is at least this numerator, so translucent
 *                    fragments can leave the depth of what is behind them.
 *   blend            replaces the mix. It returns the new sample color. */
typedef struct ArgandDepthRule {
    ArgandDepthCompare compare;
    ArgandMixRounding mix;
    uint32_t opacity_scale, write_threshold;
    ArgandResult (*blend)(void *user, const ArgandFragmentBlend *fragment, ArgandRgba *out);
    void *user;
} ArgandDepthRule;

/* Allocate the depth plane if needed and set every sample to depth. */
ArgandResult argand_canvas_depth_clear(ArgandCanvas *canvas, double depth);
/* WRONG_PHASE until the canvas has a depth plane. */
ArgandResult argand_canvas_depth(const ArgandCanvas *canvas, ArgandCellPoint sample, double *out);
/* A NULL rule is the zero rule. Samples outside the canvas are skipped.
 * *drawn, when given, reports whether the fragment passed and drew. */
ArgandResult argand_canvas_fragment(ArgandCanvas *canvas, const ArgandDepthRule *rule, ArgandCanvasFragment fragment,
                                    bool *drawn);

/* Which samples count as lit when a tile becomes a cell.
 *   GEOMETRIC  every sample a primitive or fragment covered.
 *   CONTRAST   covered samples whose color differs from the canvas
 *              background; ink in the background color reads as empty. */
typedef enum ArgandCanvasCoverage { ARGAND_COVERAGE_GEOMETRIC, ARGAND_COVERAGE_CONTRAST } ArgandCanvasCoverage;
typedef struct ArgandCanvasRender {
    ArgandSampleOptions sample;
    ArgandCanvasCoverage coverage;
} ArgandCanvasRender;

/* Create a frame with ownership of its glyph bytes. The optional allocator
 * belongs to the resulting frame. Edge samples outside the canvas use
 * its background. Errors preserve the caller's output pointer. */
ArgandResult argand_canvas_render(const ArgandCanvas *canvas, ArgandSamplingMode mode,
                           const ArgandAllocator *allocator, ArgandFrame **out);
ArgandResult argand_canvas_render_with(const ArgandCanvas *canvas, ArgandCanvasRender options,
                                const ArgandAllocator *allocator, ArgandFrame **out);
/* Reduce the tile of one cell without building a frame. */
ArgandResult argand_canvas_cell(const ArgandCanvas *canvas, ArgandCellPoint cell, ArgandCanvasRender options,
                                ArgandSampledCell *out);

#ifdef __cplusplus
}
#endif
#endif
