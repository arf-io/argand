#ifndef ARGAND_MATERIAL_H
#define ARGAND_MATERIAL_H

#include <argand/blend.h>
#include <argand/paint.h>
#include <argand/paint_mix.h>
#include <argand/paint_sample.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Paint a mounted node's colors from ArgandPaint samples, so a material (any
 * paint kind: solid, gradient, palette, channel tracks or a sampler
 * callback) colors a stock component. Install with argand_tree_set_paint_hook.
 *   ink       Recolors every glyph the node writes, label and editor
 *             text included. NULL leaves glyph ink alone.
 *   fill      Fills the node's area beneath its own output, cell by cell.
 *   origin    Where the node's local (0, 0) lies in the paint's space,
 *             normally the node's position on screen, so a pattern lines
 *             up across nodes. Each cell samples at origin + local, plus
 *             one half when centers is set.
 *   index     The sample index for every cell of the node.
 *   ink_opacity, fill_opacity  Multiply the sampled alpha. Zero is opaque.
 *   conversion  How sampled colors become bytes; zero is the stock rule.
 *   repaint_us  Repaint cadence under full motion; zero is a frame (ARGAND_FRAME_US).
 *   mix       Optional: the node's fills and glyphs are written by the
 *             encoded-sRGB rule of <argand/paint_mix.h> instead of the
 *             surface's linear-light blend (see ArgandMaterialMix).
 *   index_step  Steps the ink's sample index along the node's glyphs:
 *             glyph number n of a paint (in the order written) samples
 *             at index + index_step * n, so a hue or a palette walks
 *             along a label's characters.
 *   fill_index_step  The same for the fill paint, by cell in row order.
 *   ink_composite, fill_composite  How the node's writes combine with
 *             what is beneath: a blend mode, a Porter-Duff operator and
 *             the space they mix in. With either set, every fill the node
 *             writes (and the fill paint) composites over the cell's
 *             background by fill_composite, and every glyph's ink over
 *             the cell's resulting background by ink_composite; a NULL
 *             one is normal source-over. A glyph beneath a fill takes
 *             the fill's composite too. A glyph written with a
 *             background of its own composites that background as a fill.
 *             Dissolve varies by cell. Not combined with mix: a record
 *             with both fails the frame. With the method SUBCELL in
 *             either, both steps mix whole cells (cell_blend.h): the fill
 *             is a pane over the cell, and a block character is drawn with
 *             what is beneath it, inside the cell.
 *   ink_effects, fill_effects  Color effects applied, in order, to every
 *             glyph's ink (after the ink paint, or to the node's own ink
 *             without one) and to every fill color, a glyph's own
 *             background included. An invalid list fails the frame.
 *   painting  Set by the hook while its node paints; leave it zero.
 * The record and the paints it points to are borrowed for as long as the
 * hook is installed, and the record is written while the node paints. */
/* How a node's own writes mix over the frame: every translucent widget,
 * panel and glyph.
 *   fill_alpha  The exact coverage of each fill; zero uses the fill
 *               color's alpha / 255. Fills go through argand_paint_mix_fill
 *               with the fill options (stock: half blocks and braille
 *               beneath take the tint).
 *   ink_alpha   The same for glyph ink. A single-column glyph goes through
 *               argand_paint_mix_glyph with the glyph options: it folds the
 *               coverage of the glyph it replaces into the background and
 *               mixes its ink over that. Its own background is not written;
 *               a node's background comes from its fills. Wide glyphs are
 *               written as the component wrote them. */
typedef struct ArgandMaterialMix {
    double fill_alpha, ink_alpha;
    ArgandMixOptions fill, glyph;
} ArgandMaterialMix;
typedef struct ArgandMaterialHook {
    const ArgandPaint *ink, *fill;
    ArgandCellPoint origin;
    bool centers;
    double index;
    double ink_opacity, fill_opacity;
    ArgandRgbaConversion conversion;
    ArgandTimeUs repaint_us;
    const ArgandMaterialMix *mix;
    ArgandPaintContext *painting;
    double index_step, fill_index_step;
    const ArgandCompositeOptions *ink_composite, *fill_composite;
    const ArgandColorEffect *ink_effects, *fill_effects;
    size_t ink_effect_count, fill_effect_count;
} ArgandMaterialHook;

/* The paint hook for a material record. Invalid paints or mix options fail
 * the frame. */
ArgandPaintHook argand_material_hook(ArgandMaterialHook *material);

/* One sample of a paint as RGBA at a cell, through a material record, at
 * the record's index. */
ArgandResult argand_material_sample(const ArgandMaterialHook *material, const ArgandPaint *paint,
                                    ArgandCellPoint local, ArgandTimeUs now, ArgandMotionPolicy motion, ArgandRgba *out);

#ifdef __cplusplus
}
#endif
#endif
