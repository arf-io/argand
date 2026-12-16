#ifndef ARGAND_COLOR_H
#define ARGAND_COLOR_H

#include <argand/base.h>
#include <argand/numeric.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ArgandColorSpace {
    ARGAND_COLOR_SRGB,
    ARGAND_COLOR_LINEAR_SRGB,
    ARGAND_COLOR_HSL,
    ARGAND_COLOR_HSV,
    ARGAND_COLOR_OKLAB,
    ARGAND_COLOR_OKLCH,
    ARGAND_COLOR_CMYK
} ArgandColorSpace;

typedef struct ArgandColor {
    ArgandColorSpace space;
    double channel[4];
    double alpha;
} ArgandColor;

/* Channel order follows the space name. RGB, S/L/V, OK lightness, CMYK,
 * and straight alpha are in [0,1]. Hue is finite degrees modulo 360.
 * OKLab a/b are finite signed values and OKLCH chroma is finite and
 * nonnegative. The fourth channel is used only by CMYK. */

typedef enum ArgandGamutPolicy {
    ARGAND_GAMUT_CLIP,
    ARGAND_GAMUT_REDUCE_CHROMA,
    ARGAND_GAMUT_REJECT
} ArgandGamutPolicy;

typedef enum ArgandHueInterpolation {
    ARGAND_HUE_SHORTER,
    ARGAND_HUE_LONGER,
    ARGAND_HUE_INCREASING,
    ARGAND_HUE_DECREASING
} ArgandHueInterpolation;

typedef enum ArgandAlphaInterpolation {
    ARGAND_ALPHA_PREMULTIPLIED,
    ARGAND_ALPHA_STRAIGHT
} ArgandAlphaInterpolation;

typedef struct ArgandColorInterpolation {
    ArgandColorSpace space;
    ArgandGamutPolicy gamut;
    ArgandHueInterpolation hue;
    ArgandAlphaInterpolation alpha;
} ArgandColorInterpolation;

/* Pure conversion. RGB-based destinations apply the gamut policy to the
 * linear-light RGB intermediate. CMYK uses a device-independent formula.
 * All result-pointer APIs preserve their outputs on error. */
ArgandResult argand_color_convert(ArgandColor source, ArgandColorSpace target, ArgandGamutPolicy gamut,
                                  ArgandColor *out);
ArgandColor argand_color_from_rgba(ArgandRgba rgba);
ArgandResult argand_color_to_rgba(ArgandColor source, ArgandGamutPolicy gamut, ArgandRgba *out);
/* ENCODED rounds each encoded channel to the nearest byte. LINEAR selects
 * the byte whose decoded value is nearest in linear light, with a tie at a
 * midpoint going to the lower byte. Alpha always rounds directly. */
typedef enum ArgandQuantize { ARGAND_QUANTIZE_ENCODED, ARGAND_QUANTIZE_LINEAR } ArgandQuantize;
/* How a color becomes bytes. A zero record is argand_color_to_rgba's rule.
 *   chroma_steps  Bisection steps of REDUCE_CHROMA; zero is 40. Fewer
 *                 steps stop at a slightly lower chroma. */
typedef struct ArgandRgbaConversion {
    ArgandGamutPolicy gamut;
    ArgandQuantize rounding;
    uint8_t chroma_steps;
    const ArgandMath *math;  /* OKLCH hue to OKLab axes (argand_math_sin, argand_math_cos); NULL is stock. */
} ArgandRgbaConversion;
ArgandResult argand_color_to_rgba_with(ArgandColor source, ArgandRgbaConversion conversion, ArgandRgba *out);
/* argand_color_to_rgba_with at the stock chroma steps. */
ArgandResult argand_color_to_rgba_quantized(ArgandColor source, ArgandGamutPolicy gamut, ArgandQuantize quantize,
                                            ArgandRgba *out);
/* Rotate hue by finite degrees in HSL or OKLCH (an OKLab a/b rotation),
 * keeping alpha. OKLCH uses lightness clamped to [0,1], the gamut policy
 * and the quantizer; HSL always rounds encoded channels. */
ArgandResult argand_rgba_rotate_hue(ArgandRgba color, double degrees, ArgandColorSpace space, ArgandGamutPolicy gamut,
                                    ArgandQuantize quantize, ArgandRgba *out);

/* Both operands convert to interpolation.space. Progress is finite in
 * [0,1]. The result is straight alpha in that space. See the color
 * contract for powerless hue and transparent endpoint behavior. */
ArgandResult argand_color_mix(ArgandColor a, ArgandColor b, double progress,
                              ArgandColorInterpolation interpolation, ArgandColor *out);

/* ---- Colors as words ----------------------------------------------- */

/* The spaces' names, as scene documents have them: srgb linear-srgb hsl hsv
 * oklab oklch cmyk. NULL for a space that is none. */
const char *argand_color_space_name(ArgandColorSpace space);
ArgandResult argand_color_space_parse(const char *name, ArgandColorSpace *out);

/* A channel as a person reads and sets it.
 *   minimum, maximum  What may be typed. Chroma, a and b have no limit of
 *                     their own; these are wider than any screen shows.
 *   low, high         What a control slides over: chroma to 0.34, a and b
 *                     to 0.34 either way, which holds all of sRGB.
 *   turns             A hue, which goes round: 370 is 10. */
typedef struct ArgandColorChannel {
    const char *name;
    double minimum, maximum, low, high;
    bool turns;
} ArgandColorChannel;
/* 4 for CMYK, otherwise 3; 0 for a space that is none. */
uint32_t argand_color_channel_count(ArgandColorSpace space);
ArgandResult argand_color_channel(ArgandColorSpace space, uint32_t index, ArgandColorChannel *out);

/* "oklch 0.72 0.11 250", with the alpha after the channels when it is not
 * 1: channels to four places, hues to two. ARGAND_COLOR_TEXT_BYTES hold any. */
enum { ARGAND_COLOR_TEXT_BYTES = 96 };
ArgandResult argand_color_format(ArgandColor color, char *out, size_t size, size_t *written);
/* The same read back, and what a person types: "#rrggbb", "#rrggbbaa" and
 * "#rgb", the first two also without the #, and a space's name with its
 * channels and perhaps an alpha, parted by spaces, commas, a slash or
 * parentheses: "hsl(200, 0.5, 0.6 / 0.8)". Channels outside what may be
 * typed and an alpha outside 0 to 1 are OUT_OF_RANGE, all else that is no
 * color INVALID_ARGUMENT. Hexadecimal digits give an sRGB color. */
ArgandResult argand_color_parse(ArgandByteView text, ArgandColor *out);

/* ---- Color effects ------------------------------------------------- */

/* One adjustment of a color. A list applies in order.
 *   INVERT      toward the inverse color; amount 1 is the full inverse.
 *   OPACITY     alpha times amount.
 *   GRAYSCALE   toward the gray of equal luminance; amount 1 is gray.
 *   EXPOSURE    linear light times 2^amount (photographic stops).
 *   CONTRAST    encoded channels away from mid gray; amount 1 is unchanged.
 *   GAMMA       encoded channels raised to 1 / amount; amount 1 is unchanged.
 *   POSTERIZE   amount levels per encoded channel (2 or more, rounded).
 *   THRESHOLD   white where luminance is at least amount, else black.
 *   HUE         hue rotated by amount degrees in OKLCH.
 *   SATURATE    OKLCH chroma times amount.
 *   BRIGHTNESS  encoded channels times amount.
 * Alpha is changed only by OPACITY. Results are clipped to sRGB. */
typedef enum ArgandColorEffectKind {
    ARGAND_EFFECT_INVERT, ARGAND_EFFECT_OPACITY, ARGAND_EFFECT_GRAYSCALE, ARGAND_EFFECT_EXPOSURE, ARGAND_EFFECT_CONTRAST,
    ARGAND_EFFECT_GAMMA, ARGAND_EFFECT_POSTERIZE, ARGAND_EFFECT_THRESHOLD, ARGAND_EFFECT_HUE, ARGAND_EFFECT_SATURATE,
    ARGAND_EFFECT_BRIGHTNESS
} ArgandColorEffectKind;
typedef struct ArgandColorEffect {
    ArgandColorEffectKind kind;
    double amount;
} ArgandColorEffect;
/* Amounts must be finite; INVERT, OPACITY, GRAYSCALE and THRESHOLD take 0
 * to 1; CONTRAST, SATURATE and BRIGHTNESS are not negative; GAMMA is
 * positive; POSTERIZE is 2 to 256. An empty list is valid. */
bool argand_color_effects_valid(const ArgandColorEffect *effects, size_t count);
/* The color after every effect. An invalid list returns the color as given. */
ArgandRgba argand_rgba_apply_effects(ArgandRgba color, const ArgandColorEffect *effects, size_t count);
/* Lowercase names: invert opacity grayscale exposure contrast gamma
 * posterize threshold hue saturate brightness. */
ArgandResult argand_color_effect_parse(const char *name, ArgandColorEffectKind *out);

typedef struct ArgandPaletteView {
    const ArgandRgba *colors;
    size_t count;
} ArgandPaletteView;

ArgandResult argand_palette_lookup(ArgandPaletteView palette, size_t index, ArgandRgba *out);

/* Nearest by squared distance in premultiplied linear sRGB plus alpha.
 * Equal distances select the lowest index. */
ArgandResult argand_palette_nearest(ArgandPaletteView palette, ArgandColor source, ArgandGamutPolicy gamut,
                                    size_t *out_index);
/* Nearest by squared distance between the encoded sRGB bytes, alpha
 * ignored, as integer renderers reduce to a palette. Equal distances
 * select the lowest index, so the order of the palette decides ties. */
ArgandResult argand_palette_nearest_encoded(ArgandPaletteView palette, ArgandRgba source, size_t *out_index);

#ifdef __cplusplus
}
#endif
#endif
