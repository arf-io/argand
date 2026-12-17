#ifndef ARGAND_INTERNAL_CANVAS_H
#define ARGAND_INTERNAL_CANVAS_H

#include <argand/cell_fit.h>

#include "glyphs_internal.h"

/* The options of a sampler under a glyph style: its own average, in the mode of the style. */
static inline ArgandSampleOptions argand_styled_sample(ArgandGlyphStyle style, ArgandSampleOptions options)
{
    options.mode = argand_glyph_style_or(style, options.mode);
    return options;
}

/* The styles a sampler draws, by their names: a scene's sampling fields offer these. */
#define ARGAND_SAMPLING_NAMES "cell half-block braille hybrid quadrant sextant octant wedge finest shapes glow shades shapes-sextants"

/* A sampler draws every style but HALF_COLUMNS, SAMPLES and DITHER; AS_DRAWN is CELL. */
static inline bool argand_sampling_valid(ArgandGlyphStyle mode)
{
    return mode >= ARGAND_GLYPHS_AS_DRAWN && mode <= ARGAND_GLYPHS_HYBRID;
}

/* The sets of characters a mode fits a cell with; zero for the others. */
static inline uint32_t argand_sampling_glyphs(ArgandGlyphStyle mode) { return argand_glyphs_fit_set(mode); }

/* Whether a mode draws 4 x 8 points a cell in a way of ShadyTerm's: SHAPES, GLOW, SHADES or SHAPES_SEXTANTS. */
static inline bool argand_sampling_shaped(ArgandGlyphStyle mode)
{
    return mode >= ARGAND_GLYPHS_SHAPES && mode <= ARGAND_GLYPHS_SHAPES_SEXTANTS;
}

static inline bool argand_average_valid(ArgandSampleAverage average)
{
    return average >= ARGAND_AVERAGE_LINEAR && average <= ARGAND_AVERAGE_NEWEST;
}

ArgandResult argand_frame_write_sampled_cell(ArgandFrame *frame, ArgandCellPoint position, const ArgandSampledCell *cell);
ArgandResult argand_frame_write_samples(ArgandFrame *frame, ArgandCellPoint position, const ArgandCellSamples *samples,
                                 ArgandGlyphStyle mode);

#endif
