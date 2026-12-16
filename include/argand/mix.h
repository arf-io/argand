#ifndef ARGAND_MIX_H
#define ARGAND_MIX_H

#include <argand/frame.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The rule set every painter that mixes over what is already drawn uses:
 * how a cell reads as one color (flatten) and how a channel moves toward
 * another by a coverage (mix). Every record that carries these rules gives
 * the zero record its own stock meaning, named where the record is.
 *
 * Mix arithmetic for a channel c moving toward t by a coverage a, clamped
 * to 0..1 (not a number is zero), each operation rounded in binary64:
 *   STOCK              the record's own stock; the functions below read
 *                      it as ROUND_NEAREST
 *   ROUND_NEAREST      floor(c + (t - c) * a + 1/2)
 *   ROUND_WEIGHTED     floor(c * (1 - a) + t * a + 1/2)
 *   TRUNCATE_PERMILLE  p = floor(a * 1000 + 1/2), then c + (t - c) * p / 1000
 *                      in integers, the quotient truncated toward zero
 *   LINEAR_LIGHT       decode both channels from sRGB, interpolate, encode,
 *                      then truncate value * 255 + 1/2 into 0..255; alpha
 *                      mixes by ROUND_NEAREST
 *   RATIO_NEAREST      in integers, with the coverage a count p out of the
 *                      rules' scale w: (c * (w - p) + t * p + w / 2) / w,
 *                      w / 2 and the quotient truncated
 *   RATIO_FLOOR        the same without the w / 2
 * All four channels mix. */
typedef enum ArgandMixRounding {
    ARGAND_MIX_ROUND_STOCK, ARGAND_MIX_ROUND_NEAREST, ARGAND_MIX_ROUND_WEIGHTED, ARGAND_MIX_TRUNCATE_PERMILLE,
    ARGAND_MIX_LINEAR_LIGHT, ARGAND_MIX_RATIO_NEAREST, ARGAND_MIX_RATIO_FLOOR
} ArgandMixRounding;

/* The coverage of a glyph when its cell flattens to one color.
 *   STOCK        the record's own stock; the functions below read it as
 *                COVERAGE
 *   COVERAGE     a full block covers the cell; an upper or lower half
 *                block one half; braille its raised dots in eighths;
 *                sextants, octants and wedges (U+1CD00 and on) what they
 *                fill; anything else nothing
 *   HALF_BLOCKS  upper, lower, left and right half blocks one half;
 *                anything else, full blocks and braille included, nothing
 *   BACKGROUND   nothing: a cell reads as its background
 *   SHAPES       every block character its share: half and eighth blocks,
 *                shades, quadrants, sextants, octants, wedges and braille.
 *                All of them but the full block count as ink that shades,
 *                so they are tinted and survive. For pictures made of
 *                them, as cell_fit.h and the finer samplings draw
 * Only a glyph of one scalar is classified. */
typedef enum ArgandFlatten {
    ARGAND_FLATTEN_STOCK, ARGAND_FLATTEN_COVERAGE, ARGAND_FLATTEN_HALF_BLOCKS, ARGAND_FLATTEN_BACKGROUND, ARGAND_FLATTEN_SHAPES
} ArgandFlatten;

/* How a glyph already in a cell takes part in a mix. Coverage is the share
 * of the cell its ink fills, 0 to 1. Tint marks ink that shades the cell,
 * which a fill tints along with the background. Decorative glyphs survive
 * a fill that erases text. */
typedef struct ArgandGlyphInk { double coverage; bool tint, decorative; } ArgandGlyphInk;
/* A custom flatten rule: classify a glyph. */
typedef ArgandGlyphInk (*ArgandGlyphInkFn)(void *user, ArgandByteView glyph);
/* The stock classification: COVERAGE's shares; upper and lower halves and
 * braille tint, and so do sextants, octants and wedges; those, space, half
 * blocks, left and right halves and braille are decorative, as is an empty
 * glyph. */
ArgandGlyphInk argand_glyph_ink(ArgandByteView glyph);

/* A custom mix rule: the color from moves to toward to by coverage, already
 * divided by the rules' scale and clamped to 0..1. */
typedef ArgandRgba (*ArgandMixFn)(void *user, ArgandRgba from, ArgandRgba to, double coverage);

/* A zero record is the stock of whatever carries it.
 *   scale     coverage units per whole; zero is one. The RATIO rules need
 *             a whole number of units.
 *   classify  replaces flatten: the glyph's coverage is what it returns.
 *   mix       replaces rounding. */
typedef struct ArgandMixRules {
    ArgandMixRounding rounding;
    ArgandFlatten flatten;
    uint32_t scale;
    ArgandGlyphInkFn classify;
    ArgandMixFn mix;
    void *user;
} ArgandMixRules;

/* Known rounding and flatten. NULL is valid. */
bool argand_mix_rules_valid(const ArgandMixRules *rules);
/* from moved toward to by coverage / scale under the rules (NULL is the
 * zero record). */
ArgandRgba argand_rgba_mix(ArgandRgba from, ArgandRgba to, double coverage, const ArgandMixRules *rules);
/* The one opaque color a cell reads as: its background mixed toward its
 * ink by the coverage of its glyph. No coverage is the background and full
 * coverage the ink, whatever the mix. An empty glyph is the background. */
ArgandRgba argand_glyph_flatten(ArgandByteView glyph, ArgandCellStyle style, const ArgandMixRules *rules);

#ifdef __cplusplus
}
#endif
#endif
