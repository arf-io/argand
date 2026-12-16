#ifndef ARGAND_INTERNAL_CANVAS_H
#define ARGAND_INTERNAL_CANVAS_H

#include <argand/cell_fit.h>

/* The options of a sampler under a glyph style: its own average, in the mode of the style. */
static inline ArgandSampleOptions argand_styled_sample(ArgandGlyphStyle style, ArgandSampleOptions options)
{
    options.mode = argand_glyph_style_sampling(style, options.mode);
    return options;
}

/* The names of the modes, in their order, as argand_sampling_mode_parse and a scene's fields read them. */
#define ARGAND_SAMPLING_NAMES "cell half-block braille hybrid quadrant sextant octant wedge finest shapes glow shades shapes-sextants"

static inline bool argand_sampling_valid(ArgandSamplingMode mode)
{
    return mode >= ARGAND_SAMPLE_CELL && mode <= ARGAND_SAMPLE_SHAPES_SEXTANTS;
}

/* The sets of characters a mode fits a cell with; zero for the others. */
static inline uint32_t argand_sampling_glyphs(ArgandSamplingMode mode)
{
    static const uint16_t glyphs[] = {ARGAND_CELL_GLYPHS_QUADRANTS, ARGAND_CELL_GLYPHS_SEXTANTS, ARGAND_CELL_GLYPHS_OCTANTS, ARGAND_CELL_GLYPHS_WEDGES, ARGAND_CELL_GLYPHS_FINEST,
                                      ARGAND_CELL_GLYPHS_SHAPES, ARGAND_CELL_GLYPHS_GLOW, ARGAND_CELL_GLYPHS_SHADES, ARGAND_CELL_GLYPHS_SHAPES_SEXTANTS};
    return mode >= ARGAND_SAMPLE_QUADRANT && mode <= ARGAND_SAMPLE_SHAPES_SEXTANTS ? glyphs[mode - ARGAND_SAMPLE_QUADRANT] : 0;
}

/* Whether a mode draws 4 x 8 points a cell in a way of ShadyTerm's: SHAPES, GLOW, SHADES or SHAPES_SEXTANTS. */
static inline bool argand_sampling_shaped(ArgandSamplingMode mode)
{
    return mode >= ARGAND_SAMPLE_SHAPES && mode <= ARGAND_SAMPLE_SHAPES_SEXTANTS;
}

static inline bool argand_average_valid(ArgandSampleAverage average)
{
    return average >= ARGAND_AVERAGE_LINEAR && average <= ARGAND_AVERAGE_NEWEST;
}

ArgandResult argand_frame_write_sampled_cell(ArgandFrame *frame, ArgandCellPoint position, const ArgandSampledCell *cell);
ArgandResult argand_frame_write_samples(ArgandFrame *frame, ArgandCellPoint position, const ArgandCellSamples *samples,
                                 ArgandSamplingMode mode);

#endif
