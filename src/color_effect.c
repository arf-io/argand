/* Color effects: a list of adjustments applied to one RGBA color. */
#include <argand/color.h>

#include "color_internal.h"
#include "argand_math.h"

#include <string.h>

static bool unit(double v) { return v >= 0 && v <= 1; }

static bool effect_valid(ArgandColorEffect e)
{
    if (!isfinite(e.amount)) return false;
    switch (e.kind) {
    case ARGAND_EFFECT_INVERT: case ARGAND_EFFECT_OPACITY: case ARGAND_EFFECT_GRAYSCALE: case ARGAND_EFFECT_THRESHOLD: return unit(e.amount);
    case ARGAND_EFFECT_CONTRAST: case ARGAND_EFFECT_SATURATE: case ARGAND_EFFECT_BRIGHTNESS: return e.amount >= 0;
    case ARGAND_EFFECT_GAMMA: return e.amount > 0;
    case ARGAND_EFFECT_POSTERIZE: return e.amount >= 2 && e.amount <= 256;
    case ARGAND_EFFECT_EXPOSURE: return fabs(e.amount) <= 64;
    case ARGAND_EFFECT_HUE: return true;
    }
    return false;
}

bool argand_color_effects_valid(const ArgandColorEffect *effects, size_t count)
{
    if (!effects && count) return false;
    for (size_t i = 0; i < count; ++i) if (!effect_valid(effects[i])) return false;
    return true;
}

static double clamp(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static uint8_t byte(double encoded) { return (uint8_t)floor(clamp(encoded) * 255 + .5); }

/* Relative luminance of encoded sRGB bytes, in linear light. */
static double luminance(ArgandRgba c)
{
    return .2126 * argand_srgb_decode_byte(c.red) + .7152 * argand_srgb_decode_byte(c.green) + .0722 * argand_srgb_decode_byte(c.blue);
}

static ArgandRgba encoded_map(ArgandRgba c, ArgandColorEffect e)
{
    uint8_t *channel[3] = {&c.red, &c.green, &c.blue};
    for (int k = 0; k < 3; ++k) {
        const double v = *channel[k] / 255.0;
        double out = v;
        switch (e.kind) {
        case ARGAND_EFFECT_INVERT: out = v + (1 - 2 * v) * e.amount; break;
        case ARGAND_EFFECT_CONTRAST: out = (v - .5) * e.amount + .5; break;
        case ARGAND_EFFECT_GAMMA: out = v > 0 ? argand_pow(v, 1 / e.amount) : 0; break;
        case ARGAND_EFFECT_BRIGHTNESS: out = v * e.amount; break;
        case ARGAND_EFFECT_POSTERIZE: {
            const double levels = floor(e.amount + .5) - 1;
            out = floor(v * levels + .5) / levels;
            break;
        }
        default: break;
        }
        *channel[k] = byte(out);
    }
    return c;
}

static ArgandRgba apply(ArgandRgba c, ArgandColorEffect e)
{
    switch (e.kind) {
    case ARGAND_EFFECT_INVERT: case ARGAND_EFFECT_CONTRAST: case ARGAND_EFFECT_GAMMA: case ARGAND_EFFECT_BRIGHTNESS: case ARGAND_EFFECT_POSTERIZE:
        return encoded_map(c, e);
    case ARGAND_EFFECT_OPACITY:
        c.alpha = (uint8_t)floor(c.alpha * e.amount + .5);
        return c;
    case ARGAND_EFFECT_GRAYSCALE: {
        const double gray = luminance(c);
        const double lin[3] = {argand_srgb_decode_byte(c.red), argand_srgb_decode_byte(c.green), argand_srgb_decode_byte(c.blue)};
        c.red = argand_srgb_encode_byte(clamp(lin[0] + (gray - lin[0]) * e.amount));
        c.green = argand_srgb_encode_byte(clamp(lin[1] + (gray - lin[1]) * e.amount));
        c.blue = argand_srgb_encode_byte(clamp(lin[2] + (gray - lin[2]) * e.amount));
        return c;
    }
    case ARGAND_EFFECT_EXPOSURE: {
        const double gain = argand_pow(2, e.amount);
        c.red = argand_srgb_encode_byte(clamp(argand_srgb_decode_byte(c.red) * gain));
        c.green = argand_srgb_encode_byte(clamp(argand_srgb_decode_byte(c.green) * gain));
        c.blue = argand_srgb_encode_byte(clamp(argand_srgb_decode_byte(c.blue) * gain));
        return c;
    }
    case ARGAND_EFFECT_THRESHOLD: {
        const uint8_t v = luminance(c) >= e.amount ? 255 : 0;
        return (ArgandRgba){v, v, v, c.alpha};
    }
    case ARGAND_EFFECT_HUE: {
        ArgandRgba out;
        return argand_rgba_rotate_hue(c, e.amount, ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, ARGAND_QUANTIZE_ENCODED, &out) == ARGAND_RESULT_OK ? out : c;
    }
    case ARGAND_EFFECT_SATURATE: {
        ArgandColor lch;
        ArgandRgba out;
        if (argand_color_convert(argand_color_from_rgba(c), ARGAND_COLOR_OKLCH, ARGAND_GAMUT_CLIP, &lch) != ARGAND_RESULT_OK) return c;
        lch.channel[1] *= e.amount;
        if (argand_color_to_rgba(lch, ARGAND_GAMUT_CLIP, &out) != ARGAND_RESULT_OK) return c;
        out.alpha = c.alpha;
        return out;
    }
    }
    return c;
}

ArgandRgba argand_rgba_apply_effects(ArgandRgba color, const ArgandColorEffect *effects, size_t count)
{
    if (!argand_color_effects_valid(effects, count)) return color;
    for (size_t i = 0; i < count; ++i) color = apply(color, effects[i]);
    return color;
}

ArgandResult argand_color_effect_parse(const char *name, ArgandColorEffectKind *out)
{
    static const char *const names[] = {"invert", "opacity", "grayscale", "exposure", "contrast", "gamma", "posterize",
                                        "threshold", "hue", "saturate", "brightness"};
    if (!name || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i)
        if (!strcmp(name, names[i])) {
            *out = (ArgandColorEffectKind)i;
            return ARGAND_RESULT_OK;
        }
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}
