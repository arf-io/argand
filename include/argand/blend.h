#ifndef ARGAND_BLEND_H
#define ARGAND_BLEND_H

#include <argand/color.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandBlendMode {
    ARGAND_BLEND_NORMAL,
    ARGAND_BLEND_MULTIPLY, ARGAND_BLEND_SCREEN, ARGAND_BLEND_OVERLAY,
    ARGAND_BLEND_DARKEN, ARGAND_BLEND_LIGHTEN, ARGAND_BLEND_COLOR_DODGE, ARGAND_BLEND_COLOR_BURN,
    ARGAND_BLEND_HARD_LIGHT, ARGAND_BLEND_SOFT_LIGHT, ARGAND_BLEND_DIFFERENCE, ARGAND_BLEND_EXCLUSION,
    ARGAND_BLEND_HUE, ARGAND_BLEND_SATURATION, ARGAND_BLEND_COLOR, ARGAND_BLEND_LUMINOSITY,
    ARGAND_BLEND_ADD, ARGAND_BLEND_SUBTRACT, ARGAND_BLEND_DIVIDE, ARGAND_BLEND_LINEAR_BURN,
    ARGAND_BLEND_LINEAR_LIGHT, ARGAND_BLEND_VIVID_LIGHT, ARGAND_BLEND_PIN_LIGHT, ARGAND_BLEND_HARD_MIX,
    ARGAND_BLEND_DARKER_COLOR, ARGAND_BLEND_LIGHTER_COLOR, ARGAND_BLEND_DISSOLVE
} ArgandBlendMode;

typedef enum ArgandCompositeOperator {
    ARGAND_COMPOSITE_SOURCE_OVER,
    ARGAND_COMPOSITE_SOURCE, ARGAND_COMPOSITE_DESTINATION, ARGAND_COMPOSITE_CLEAR,
    ARGAND_COMPOSITE_SOURCE_IN, ARGAND_COMPOSITE_SOURCE_OUT, ARGAND_COMPOSITE_SOURCE_ATOP,
    ARGAND_COMPOSITE_DESTINATION_OVER, ARGAND_COMPOSITE_DESTINATION_IN,
    ARGAND_COMPOSITE_DESTINATION_OUT, ARGAND_COMPOSITE_DESTINATION_ATOP,
    ARGAND_COMPOSITE_XOR, ARGAND_COMPOSITE_LIGHTER
} ArgandCompositeOperator;

/* What of a cell is mixed. CHANNELS is each color by itself: the ground with the ground, the ink with the ink. SUBCELL is
 * the picture that the two cells show, at 4 x 8 points, drawn again with the character that comes closest (cell_blend.h). A
 * single color, a canvas and a mesh have no such picture: they take CHANNELS, refuse SUBCELL as INVALID_ARGUMENT, and never
 * mix in another way than they were asked to. */
typedef enum ArgandCompositeMethod { ARGAND_COMPOSITE_METHOD_CHANNELS, ARGAND_COMPOSITE_METHOD_SUBCELL } ArgandCompositeMethod;

typedef struct ArgandCompositeOptions {
    ArgandBlendMode blend;
    ArgandCompositeOperator operation;
    ArgandColorSpace space;     /* sRGB, linear sRGB, OKLab, OKLCH or DEFAULT. */
    ArgandGamutPolicy gamut;
    ArgandHueInterpolation hue;
    uint64_t seed, sample_index; /* Used for deterministic dissolve. */
    ArgandCompositeMethod method;
    uint32_t glyphs;            /* SUBCELL: ARGAND_GLYPH_SET_ bits (base.h). CHANNELS draws no characters and takes only zero. */
} ArgandCompositeOptions;

/* Lowercase canonical names, with "none" also accepted for normal blend.
 * Unknown names return ARGAND_RESULT_UNSUPPORTED_CAPABILITY. */
ArgandResult argand_blend_mode_parse(const char *name, ArgandBlendMode *out);
ArgandResult argand_composite_operator_parse(const char *name, ArgandCompositeOperator *out);

/* Evaluate the blend in encoded sRGB and mix surviving contributions in
 * options.space. Lighter adds premultiplied encoded sRGB energy. Return
 * straight color in the chosen space, or quantize once to RGBA8. A NULL
 * options pointer selects normal, source-over, linear sRGB and gamut clip.
 * Errors preserve the output. */
ArgandResult argand_color_composite(ArgandColor backdrop, ArgandColor source, const ArgandCompositeOptions *options,
                                    ArgandColor *out);
ArgandResult argand_rgba_composite(ArgandRgba backdrop, ArgandRgba source, const ArgandCompositeOptions *options,
                                   ArgandRgba *out);

#ifdef __cplusplus
}
#endif
#endif
