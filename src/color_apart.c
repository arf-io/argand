/* Colors for telling things apart: hues at one lightness and one chroma, far from each other, with a contrast held. */
#include <argand/color.h>

#include "argand_math.h"

enum { HUES = 180, LIGHTNESSES = 100 };    /* A hue every two degrees, and a lightness every hundredth. */

static const double blue = 250;
/* The chroma that a lightness has to leave: hues are told apart well from the first, and hardly any more below the second,
 * which is taken only where no lightness has the first. */
static const double clear_chroma[] = {0.05, 0.03};

static double light_of(ArgandRgba color)
{
    ArgandColor linear;
    color.alpha = 255;
    if (argand_color_convert(argand_color_from_rgba(color), ARGAND_COLOR_LINEAR_SRGB, ARGAND_GAMUT_CLIP, &linear) != ARGAND_RESULT_OK) return 0;
    return 0.2126 * linear.channel[0] + 0.7152 * linear.channel[1] + 0.0722 * linear.channel[2];
}

double argand_color_contrast(ArgandRgba a, ArgandRgba b)
{
    const double x = light_of(a), y = light_of(b);
    return (fmax(x, y) + 0.05) / (fmin(x, y) + 0.05);
}

static ArgandColor hue_at(double lightness, double chroma, double hue)
{
    return (ArgandColor){.space = ARGAND_COLOR_OKLCH, .channel = {lightness, chroma, hue, 0}, .alpha = 1};
}

static bool exists(ArgandColor color)
{
    ArgandColor out;
    return argand_color_convert(color, ARGAND_COLOR_LINEAR_SRGB, ARGAND_GAMUT_REJECT, &out) == ARGAND_RESULT_OK;
}

/* The most chroma up to this one that every hue has. */
static double fitting(double lightness, double chroma)
{
    for (int i = 0; i < HUES; ++i) {
        const double hue = i * (360.0 / HUES);
        if (exists(hue_at(lightness, chroma, hue))) continue;
        double low = 0, high = chroma;
        for (int step = 0; step < 16; ++step) {
            const double middle = (low + high) / 2;
            if (exists(hue_at(lightness, middle, hue))) low = middle;
            else high = middle;
        }
        chroma = low;
    }
    return chroma;
}

/* Whether every hue keeps the contrast, with a little to spare for the ones between. */
static bool keeps(ArgandRgba ground, double contrast, double lightness, double chroma)
{
    for (int i = 0; i < HUES; ++i) {
        ArgandRgba color;
        if (argand_color_to_rgba(hue_at(lightness, chroma, i * (360.0 / HUES)), ARGAND_GAMUT_CLIP, &color) != ARGAND_RESULT_OK ||
            argand_color_contrast(color, ground) < contrast * 1.01) return false;
    }
    return true;
}

/* Degrees of a color from the first: each new one halves one of the widest gaps, so 0, 180, 90, 270, 45, 225… No order
 * leaves the next one further from all before it. */
static double turn_of(size_t index)
{
    double turn = 0, half = 180;
    for (; index; index >>= 1, half /= 2) if (index & 1) turn += half;
    return turn;
}

ArgandResult argand_colors_apart(const ArgandColorsApart *options, ArgandRgba *out, size_t count)
{
    const ArgandColorsApart o = options ? *options : (ArgandColorsApart){0};
    if ((count && !out) || !(o.lightness >= 0 && o.lightness <= 1) || !(o.chroma >= 0) || !isfinite(o.chroma) || !isfinite(o.turn) ||
        !(o.contrast == 0 || (o.contrast >= 1 && o.contrast <= 21))) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!count) return ARGAND_RESULT_OK;
    const double contrast = o.contrast > 0 ? o.contrast : 3, wanted = o.chroma > 0 ? fmin(o.chroma, 1) : 0.12;
    const double start = o.lightness > 0 ? o.lightness : 0.75;
    double lightness = 0, chroma = 0;
    bool found = false;
    for (int n = 0; n < 2 * (2 * LIGHTNESSES + 1) && !found; ++n) {           /* start, a step lighter, a step darker, two… */
        const int i = n % (2 * LIGHTNESSES + 1);
        const double least = fmin(wanted, clear_chroma[n / (2 * LIGHTNESSES + 1)]);
        lightness = start + (i & 1 ? (i + 1) / 2 : -(i / 2)) * (1.0 / LIGHTNESSES);
        if (!(lightness >= 0 && lightness <= 1)) continue;
        chroma = fitting(lightness, wanted);
        found = chroma >= least && (!o.ground.alpha || keeps(o.ground, contrast, lightness, chroma));
    }
    if (!found) return ARGAND_RESULT_OUT_OF_RANGE;
    const double first = blue + fmod(o.turn, 360);
    for (size_t i = 0; i < count; ++i) {
        const ArgandResult result = argand_color_to_rgba(hue_at(lightness, chroma, first + turn_of(i)), ARGAND_GAMUT_CLIP, &out[i]);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}
