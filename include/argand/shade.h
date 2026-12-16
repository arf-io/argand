#ifndef ARGAND_SHADE_H
#define ARGAND_SHADE_H

#include <argand/cell_layer.h>
#include <argand/mix.h>
#include <argand/motion.h>
#include <argand/paint.h>
#include <argand/surface.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One drawn cell as a shade callback reads and writes it. */
typedef struct ArgandShadeCell {
    ArgandByteView glyph;  /* Empty for a cell with background only. */
    uint8_t columns;       /* 1 or 2 when a glyph is present. */
    ArgandCellStyle style;
} ArgandShadeCell;

typedef struct ArgandShadeSample {
    ArgandCellPoint position;  /* Region-local. */
    ArgandCellSize size;       /* The shaded region. */
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
    ArgandShadeCell below;   /* The cell as drawn so far. A continuation reports no glyph. */
    ArgandCellPoint cell;    /* The same cell in its target: view-local, or the layer's cell. */
    const ArgandMixRules *rules; /* The target's mix rules, its stock resolved, for mixing over below. */
    ArgandGlyphStyle glyphs;  /* The tree's glyph style; argand_shade_subcells draws in it in place of its layout. */
} ArgandShadeSample;

/* *out starts as the cell below and *keep as true. Clearing *keep leaves
 * the cell unchanged. Glyph bytes written to *out must outlive the
 * callback (static or the context's storage); the SDK copies them when it
 * returns. A two-column glyph that would leave the region is written as
 * its background only. One callback shape serves a frame (argand_surface_shade,
 * argand_paint_shade, the shade view of <argand/paint_view.h>) and a cell
 * layer (argand_cell_layer_shade). */
typedef ArgandResult (*ArgandCellShade)(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);

/* Mixing over what is beneath, by the rules of <argand/mix.h> (NULL is
 * the zero record), with opaque results; pass sample->rules to agree with
 * the target. A tint mixes the background toward color by alpha, starting
 * from the color the cell flattens to when flatten is set; the glyph and
 * its ink stay. A glyph is written in one column over the color the cell
 * flattens to, which becomes its background, with its ink mixed from that
 * color toward color by alpha. The glyph bytes are borrowed. */
ArgandShadeCell argand_shade_tint(ArgandShadeCell cell, ArgandRgba color, double alpha, bool flatten, const ArgandMixRules *rules);
ArgandShadeCell argand_shade_glyph(ArgandShadeCell cell, ArgandByteView glyph, ArgandRgba color, double alpha, const ArgandMixRules *rules);

/* Rewrite every visible cell of a view-local region from what is already
 * drawn there: translucent and tinted glass, dimmed backdrops, procedural
 * and textured fills sampled per cell or per subcell, scanlines. Cells are
 * visited row by row and the region publishes atomically on success. The
 * callback must not reenter the frame. */
ArgandResult argand_surface_shade(const ArgandSurfaceView *view, ArgandCellRect local, ArgandTimeUs now, ArgandMotionPolicy motion,
                                  ArgandCellShade shade, void *context, ArgandOwnerToken owner);
/* With the paint context's time and motion. The mounted node owns every write. */
ArgandResult argand_paint_shade(ArgandPaintContext *paint, ArgandCellRect local, ArgandCellShade shade, void *context);
/* Rewrite every cell of a region of a cell layer, clipped to the layer, in
 * row order, by the layer's rules (sample->rules: the given ones with the
 * layer's stock). A cell reads below as its scalar in one column (a space
 * is " ") and stores the one scalar written back: an empty glyph is a
 * space, and a glyph of more than one scalar is INVALID_ARGUMENT. Colors
 * are stored opaque. Cells before a failure stay written. */
ArgandResult argand_cell_layer_shade(ArgandCellLayer *layer, ArgandCellRect bounds, ArgandTimeUs now, ArgandMotionPolicy motion,
                                     ArgandMixRules rules, ArgandCellShade shade, void *context);

/* Subcell sampling: a shade that paints a field by sampling it at fixed
 * points inside each cell and encoding the samples as glyph and colors.
 *   CELL         one sample at the center becomes the background; a blank
 *                glyph takes the ink.
 *   UPPER_LOWER  samples at a quarter and three quarters of the height
 *                become the ink and background of an upper half block.
 *   LEFT_RIGHT   the same across the width, for a left half block.
 *   BRAILLE      eight dots at the centers of a 2 x 4 grid; a dot is
 *                raised when its sample level exceeds its threshold. The
 *                ink is the center sample and the background is paper.
 * The rest sample the centers of equal parts and take the character and the
 * two colors that argand_cell_fit (cell_fit.h) finds closest; a cell whose
 * samples hardly differ is a space.
 *   QUADRANTS    2 x 2 parts.
 *   SEXTANTS     2 x 3 parts.
 *   OCTANTS      2 x 4 parts, which many fonts lack yet.
 *   WEDGES       2 x 4 samples, and 4 x 8 where an edge goes through the
 *                cell, drawn with edges at an angle and level ones.
 *   FINEST       as many, drawn with the closest of quadrants, eighths,
 *                sextants and wedges.
 *   SHAPES       as many, as ShadyTerm draws: octants, wedges, eighths, and
 *                braille for what barely appears (cell_fit.h). */
typedef enum ArgandSubcellLayout {
    ARGAND_SUBCELL_CELL, ARGAND_SUBCELL_UPPER_LOWER, ARGAND_SUBCELL_LEFT_RIGHT, ARGAND_SUBCELL_BRAILLE,
    ARGAND_SUBCELL_QUADRANTS, ARGAND_SUBCELL_SEXTANTS, ARGAND_SUBCELL_OCTANTS, ARGAND_SUBCELL_WEDGES, ARGAND_SUBCELL_FINEST,
    ARGAND_SUBCELL_SHAPES, ARGAND_SUBCELL_GLOW, ARGAND_SUBCELL_SHADES, ARGAND_SUBCELL_SHAPES_SEXTANTS
} ArgandSubcellLayout;

typedef struct ArgandSubcellQuery {
    ArgandPoint position;    /* Region-local, in cells; (0,0) is the region's upper left. */
    ArgandCellSize size;     /* The shaded region. */
    ArgandTimeUs now;
    ArgandMotionPolicy motion;
} ArgandSubcellQuery;

/* Return the field's color and a level in any range; only braille reads
 * the level. */
typedef ArgandResult (*ArgandSubcellSample)(void *context, const ArgandSubcellQuery *query, ArgandRgba *color, double *level);
/* Dots are numbered row-major, left then right, top to bottom, 0..7. */
typedef ArgandResult (*ArgandSubcellThreshold)(void *context, ArgandCellPoint cell, unsigned dot, double *out);

typedef struct ArgandSubcellPaint {
    ArgandSubcellLayout layout;
    ArgandSubcellSample sample;
    void *sample_context;
    ArgandSubcellThreshold threshold;  /* NULL raises a dot whose level exceeds .5. */
    void *threshold_context;
    ArgandRgba ink, paper;         /* Ink of CELL; paper beneath BRAILLE. */
} ArgandSubcellPaint;

/* An ArgandCellShade whose context is a const ArgandSubcellPaint. Use it directly
 * as a panel background or call it from a shade that adds to it. Glyph
 * bytes are static. */
ArgandResult argand_shade_subcells(void *paint, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep);
/* The layout that stands for a glyph style; AS_DRAWN is the stock given. */
ArgandSubcellLayout argand_glyph_style_layout(ArgandGlyphStyle style, ArgandSubcellLayout stock);

#ifdef __cplusplus
}
#endif
#endif
