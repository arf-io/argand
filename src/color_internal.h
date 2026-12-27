#ifndef ARGAND_INTERNAL_COLOR_H
#define ARGAND_INTERNAL_COLOR_H

#include <argand/color.h>
#include <math.h>
#include "argand_math.h"

double argand_srgb_decode_byte(uint8_t byte);

static inline double argand_srgb_decode(double channel)
{
    /* A channel that is exactly some byte over 255, as colors read from
     * frames are, takes the table: the same value without the power. */
    if (channel >= 0.0 && channel <= 1.0) {
        const int byte = (int)(channel * 255.0 + 0.5);
        if ((double)byte / 255.0 == channel) return argand_srgb_decode_byte((uint8_t)byte);
    }
    return channel <= 0.04045 ? channel / 12.92 : argand_pow((channel + 0.055) / 1.055, 2.4);
}

static inline double argand_srgb_encode(double channel)
{
    if (channel >= 1.0) return 1.0;
    return channel <= 0.0031308 ? 12.92 * channel : 1.055 * argand_pow(channel, 1.0 / 2.4) - 0.055;
}

/* Exact fast paths at byte precision (color.c). Most compositing decodes
 * bytes and rounds the encoded result to a byte; these avoid the power
 * function without changing a single result.
 *   argand_srgb_decode_byte(b)   is argand_srgb_decode(b / 255.0), bit for bit.
 *   argand_srgb_encode_byte(x)   is (uint8_t)round(255.0 * argand_srgb_encode(x))
 *                            for every finite x; values within a guard band
 *                            of a rounding boundary take the formula itself. */
uint8_t argand_srgb_encode_byte(double linear);

static inline bool argand_unit_interval(double value)
{
    return value >= 0.0 && value <= 1.0;
}

/* A space a color can be in. DEFAULT is none; the options that may hold it go through argand_space_chosen. */
static inline bool argand_color_space_valid(ArgandColorSpace space)
{
    return space >= ARGAND_COLOR_SRGB && space <= ARGAND_COLOR_CMYK;
}

static inline bool argand_gamut_valid(ArgandGamutPolicy gamut)
{
    return gamut >= ARGAND_GAMUT_CLIP && gamut <= ARGAND_GAMUT_DEFAULT;
}

/* What the space of an option stands for. A direction of hue is of use only to a space that has one. */
static inline ArgandColorSpace argand_space_chosen(ArgandColorSpace space, ArgandHueInterpolation hue)
{
    return space != ARGAND_COLOR_DEFAULT ? space : hue == ARGAND_HUE_SHORTER ? ARGAND_COLOR_OKLAB : ARGAND_COLOR_OKLCH;
}

static inline bool argand_color_interpolation_valid(ArgandColorInterpolation spec)
{
    return argand_color_space_valid(argand_space_chosen(spec.space, spec.hue)) && argand_gamut_valid(spec.gamut) &&
           spec.hue >= ARGAND_HUE_SHORTER && spec.hue <= ARGAND_HUE_DECREASING &&
           (spec.alpha == ARGAND_ALPHA_PREMULTIPLIED || spec.alpha == ARGAND_ALPHA_STRAIGHT);
}

static inline double argand_wrap_positive(double value, double period)
{
    double result = fmod(value, period);
    if (result < 0.0) {
        result += period;
        /* Very small negative remainders can round up to the period. */
        if (result == period) result = nextafter(period, 0.0);
    }
    return result == 0.0 ? 0.0 : result;
}

#endif
