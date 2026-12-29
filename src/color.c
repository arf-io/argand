/* Oklab matrices follow Björn Ottosson's published D65 transforms. */
#include "color_internal.h"

#include <argand/numeric.h>

typedef struct Components { double x, y, z; } Components;

static const double radians_per_degree = 0.017453292519943295769;
static const double gamut_epsilon = 2e-7;

static double unit_clip(double value)
{
    return value < 0.0 ? 0.0 : value > 1.0 ? 1.0 : value;
}

static bool color_valid(ArgandColor color)
{
    if (!argand_color_space_valid(color.space) || !argand_unit_interval(color.alpha)) return false;
    const double a = color.channel[0], b = color.channel[1], c = color.channel[2];
    switch (color.space) {
    case ARGAND_COLOR_SRGB:
    case ARGAND_COLOR_LINEAR_SRGB:
        return argand_unit_interval(a) && argand_unit_interval(b) && argand_unit_interval(c);
    case ARGAND_COLOR_HSL:
    case ARGAND_COLOR_HSV:
        return isfinite(a) && argand_unit_interval(b) && argand_unit_interval(c);
    case ARGAND_COLOR_OKLAB:
        return argand_unit_interval(a) && isfinite(b) && isfinite(c);
    case ARGAND_COLOR_OKLCH:
        return argand_unit_interval(a) && isfinite(b) && b >= 0.0 && isfinite(c);
    case ARGAND_COLOR_CMYK:
        return argand_unit_interval(a) && argand_unit_interval(b) && argand_unit_interval(c) &&
               argand_unit_interval(color.channel[3]);
    case ARGAND_COLOR_DEFAULT: break;
    }
    return false;
}

static ArgandColor triple(ArgandColorSpace space, Components c, double alpha)
{
    return (ArgandColor){.space = space, .channel = {c.x, c.y, c.z, 0.0}, .alpha = alpha};
}

static Components hue_rgb(double hue, double chroma, double minimum)
{
    const double sector = hue / 60.0;
    const double x = chroma * (1.0 - fabs(fmod(sector, 2.0) - 1.0));
    Components c;
    switch ((int)sector) {
    case 0: c = (Components){chroma, x, 0}; break;
    case 1: c = (Components){x, chroma, 0}; break;
    case 2: c = (Components){0, chroma, x}; break;
    case 3: c = (Components){0, x, chroma}; break;
    case 4: c = (Components){x, 0, chroma}; break;
    default: c = (Components){chroma, 0, x}; break;
    }
    return (Components){unit_clip(c.x + minimum), unit_clip(c.y + minimum), unit_clip(c.z + minimum)};
}

static Components to_encoded(ArgandColor source)
{
    const double a = source.channel[0], b = source.channel[1], c = source.channel[2];
    if (source.space == ARGAND_COLOR_HSL) {
        const double chroma = 2.0 * fmin(c, 1.0 - c) * b;
        return hue_rgb(argand_wrap_positive(a, 360.0), chroma, c - chroma / 2.0);
    }
    if (source.space == ARGAND_COLOR_HSV) {
        const double chroma = c * b;
        return hue_rgb(argand_wrap_positive(a, 360.0), chroma, c - chroma);
    }
    if (source.space == ARGAND_COLOR_CMYK) {
        const double k = 1.0 - source.channel[3];
        return (Components){(1.0 - a) * k, (1.0 - b) * k, (1.0 - c) * k};
    }
    return (Components){a, b, c};
}

static ArgandColor from_encoded(Components rgb, ArgandColorSpace target, double alpha)
{
    if (target == ARGAND_COLOR_SRGB) return triple(target, rgb, alpha);
    const double largest = fmax(rgb.x, fmax(rgb.y, rgb.z));
    const double smallest = fmin(rgb.x, fmin(rgb.y, rgb.z));
    if (target == ARGAND_COLOR_CMYK) {
        if (largest == 0.0) return (ArgandColor){.space = target, .channel = {0, 0, 0, 1}, .alpha = alpha};
        return (ArgandColor){.space = target, .channel = {(largest - rgb.x) / largest, (largest - rgb.y) / largest,
                                   (largest - rgb.z) / largest, 1.0 - largest}, .alpha = alpha};
    }
    const double delta = largest - smallest;
    const double lightness = smallest + delta / 2.0;
    if (delta == 0.0)
        return triple(target, (Components){0, 0, largest}, alpha);
    double sector;
    if (largest == rgb.x)
        sector = (rgb.y - rgb.z) / delta;
    else if (largest == rgb.y)
        sector = 2.0 + (rgb.z - rgb.x) / delta;
    else
        sector = 4.0 + (rgb.x - rgb.y) / delta;
    const double hue = argand_wrap_positive(sector * 60.0, 360.0);
    if (target == ARGAND_COLOR_HSV)
        return triple(target, (Components){hue, delta / largest, largest}, alpha);
    const double denominator = lightness <= 0.5 ? largest + smallest :
                                                    (1.0 - largest) + (1.0 - smallest);
    return triple(target, (Components){hue, unit_clip(delta / denominator), lightness}, alpha);
}

static Components linear_to_lab(Components c)
{
    if (c.x == c.y && c.y == c.z) return (Components){argand_cbrt(c.x), 0, 0};
    const double l = argand_cbrt(0.4122214708*c.x + 0.5363325363*c.y + 0.0514459929*c.z);
    const double m = argand_cbrt(0.2119034982*c.x + 0.6806995451*c.y + 0.1073969566*c.z);
    const double s = argand_cbrt(0.0883024619*c.x + 0.2817188376*c.y + 0.6299787005*c.z);
    return (Components){
        unit_clip(0.2104542553*l + 0.7936177850*m - 0.0040720468*s),
        1.9779984951*l - 2.4285922050*m + 0.4505937099*s,
        0.0259040371*l + 0.7827717662*m - 0.8086757660*s
    };
}

static Components lab_to_linear(Components c)
{
    if (c.y == 0.0 && c.z == 0.0) {
        const double gray = c.x * c.x * c.x;
        return (Components){gray, gray, gray};
    }
    double l = c.x + 0.3963377774*c.y + 0.2158037573*c.z;
    double m = c.x - 0.1055613458*c.y - 0.0638541728*c.z;
    double s = c.x - 0.0894841775*c.y - 1.2914855480*c.z;
    l = l*l*l;
    m = m*m*m;
    s = s*s*s;
    return (Components){
         4.0767416621*l - 3.3077115913*m + 0.2309699292*s,
        -1.2684380046*l + 2.6097574011*m - 0.3413193965*s,
        -0.0041960863*l - 0.7034186147*m + 1.7076147010*s
    };
}

static bool in_gamut(Components c, double tolerance)
{
    return c.x >= -tolerance && c.x <= 1.0 + tolerance &&
           c.y >= -tolerance && c.y <= 1.0 + tolerance &&
           c.z >= -tolerance && c.z <= 1.0 + tolerance;
}

static bool finite_components(Components c)
{
    return isfinite(c.x) && isfinite(c.y) && isfinite(c.z);
}

static ArgandResult gamut_map_steps(Components lab, ArgandGamutPolicy gamut, unsigned steps, Components *out);

static ArgandResult gamut_map(Components lab, ArgandGamutPolicy gamut, Components *out)
{
    return gamut_map_steps(lab, gamut, 40, out);
}

static ArgandResult gamut_map_steps(Components lab, ArgandGamutPolicy gamut, unsigned steps, Components *out)
{
    Components c = lab_to_linear(lab);
    if (!finite_components(c)) return ARGAND_RESULT_OUT_OF_RANGE;
    if (gamut == ARGAND_GAMUT_REJECT && !in_gamut(c, gamut_epsilon)) return ARGAND_RESULT_OUT_OF_RANGE;
    if ((gamut == ARGAND_GAMUT_REDUCE_CHROMA || gamut == ARGAND_GAMUT_DEFAULT) && !in_gamut(c, 0.0)) {
        c = lab_to_linear((Components){lab.x, 0, 0});
        if (lab.x > 0.0 && lab.x < 1.0) {
            /* Valid sRGB chroma fits in this bracket. An enormous
             * upper bound would lose useful precision after 40 steps. */
            const double scale = fmax(1.0, fmax(fabs(lab.y), fabs(lab.z)));
            lab.y /= scale;
            lab.z /= scale;
            double low = 0.0, high = 1.0;
            for (unsigned i = 0; i < steps; ++i) {
                const double mid = (low + high) * 0.5;
                const Components candidate = lab_to_linear(
                    (Components){lab.x, lab.y * mid, lab.z * mid});
                if (in_gamut(candidate, 0.0)) {
                    low = mid;
                    c = candidate;
                } else {
                    high = mid;
                }
            }
        }
    }
    *out = (Components){unit_clip(c.x), unit_clip(c.y), unit_clip(c.z)};
    return ARGAND_RESULT_OK;
}

static ArgandColor canonical(ArgandColor source)
{
    if (source.space == ARGAND_COLOR_HSL || source.space == ARGAND_COLOR_HSV)
        source.channel[0] = argand_wrap_positive(source.channel[0], 360.0);
    if (source.space == ARGAND_COLOR_OKLCH)
        source.channel[2] = argand_wrap_positive(source.channel[2], 360.0);
    if (source.space != ARGAND_COLOR_CMYK) source.channel[3] = 0.0;
    return source;
}

ArgandResult argand_color_convert(ArgandColor source, ArgandColorSpace target, ArgandGamutPolicy gamut,
                                  ArgandColor *out)
{
    if (!out || !argand_color_space_valid(target) || !argand_gamut_valid(gamut) || !color_valid(source))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    source = canonical(source);
    if (source.space == target) {
        *out = source;
        return ARGAND_RESULT_OK;
    }
    const bool source_ok = source.space == ARGAND_COLOR_OKLAB || source.space == ARGAND_COLOR_OKLCH;
    const bool target_ok = target == ARGAND_COLOR_OKLAB || target == ARGAND_COLOR_OKLCH;
    Components linear = {0};
    Components lab = {source.channel[0], source.channel[1], source.channel[2]};
    if (source.space == ARGAND_COLOR_OKLCH) {
        const double angle = lab.z * radians_per_degree;
        const double chroma = lab.y;
        lab.y = chroma * argand_cos(angle);
        lab.z = chroma * argand_sin(angle);
    } else if (!source_ok) {
        const Components encoded = to_encoded(source);
        if (!target_ok && target != ARGAND_COLOR_LINEAR_SRGB && source.space != ARGAND_COLOR_LINEAR_SRGB) {
            *out = from_encoded(encoded, target, source.alpha);
            return ARGAND_RESULT_OK;
        }
        linear = source.space == ARGAND_COLOR_LINEAR_SRGB ? encoded :
            (Components){argand_srgb_decode(encoded.x), argand_srgb_decode(encoded.y), argand_srgb_decode(encoded.z)};
        if (target_ok) lab = linear_to_lab(linear);
    }
    if (target_ok) {
        if (target == ARGAND_COLOR_OKLCH) {
            const double chroma = argand_hypot(lab.y, lab.z);
            if (!isfinite(chroma)) return ARGAND_RESULT_OUT_OF_RANGE;
            const double hue = chroma == 0.0 ? 0.0 :
                               argand_wrap_positive(argand_atan2(lab.z, lab.y) / radians_per_degree, 360.0);
            lab = (Components){lab.x, chroma, hue};
        }
        *out = triple(target, lab, source.alpha);
        return ARGAND_RESULT_OK;
    }
    if (source_ok) {
        const ArgandResult status = gamut_map(lab, gamut, &linear);
        if (status != ARGAND_RESULT_OK) return status;
    }
    if (target == ARGAND_COLOR_LINEAR_SRGB) {
        *out = triple(target, linear, source.alpha);
    } else {
        const Components encoded = {argand_srgb_encode(linear.x), argand_srgb_encode(linear.y), argand_srgb_encode(linear.z)};
        *out = from_encoded(encoded, target, source.alpha);
    }
    return ARGAND_RESULT_OK;
}

ArgandColor argand_color_from_rgba(ArgandRgba rgba)
{
    return (ArgandColor){.space = ARGAND_COLOR_SRGB, .channel = {rgba.red / 255.0, rgba.green / 255.0, rgba.blue / 255.0, 0.0},
                         .alpha = rgba.alpha / 255.0};
}

static uint8_t byte_channel(double channel)
{
    return (uint8_t)round(unit_clip(channel) * 255.0);
}

ArgandResult argand_color_to_rgba(ArgandColor source, ArgandGamutPolicy gamut, ArgandRgba *out)
{
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandColor rgb;
    const ArgandResult status = argand_color_convert(source, ARGAND_COLOR_SRGB, gamut, &rgb);
    if (status != ARGAND_RESULT_OK) return status;
    *out = (ArgandRgba){byte_channel(rgb.channel[0]), byte_channel(rgb.channel[1]),
                        byte_channel(rgb.channel[2]), byte_channel(rgb.alpha)};
    return ARGAND_RESULT_OK;
}

static const double srgb_decoded[256] = {
#include "srgb_decode_bytes.inc"
};

/* Entry b - 1: the linear light near which the encoded channel reaches byte b. */
static const double srgb_thresholds[255] = {
#include "srgb_encode_thresholds.inc"
};

double argand_srgb_decode_byte(uint8_t byte)
{
    return srgb_decoded[byte];
}

uint8_t argand_srgb_encode_byte(double linear)
{
    /* Encoding is monotonic, so the byte is the count of thresholds at or
     * below the input. The tables and the formula each carry an error far
     * below the guard; inside it the formula decides. */
    static const double guard = 1e-11;
    if (!(linear > guard)) return (uint8_t)round(255.0 * argand_srgb_encode(linear));
    if (linear >= 1.0) return 255;
    unsigned low = 0, high = 255;
    while (low < high) {
        const unsigned middle = (low + high) / 2;
        if (linear >= srgb_thresholds[middle]) low = middle + 1;
        else high = middle;
    }
    if ((low < 255 && srgb_thresholds[low] - linear <= guard) || (low > 0 && linear - srgb_thresholds[low - 1] <= guard))
        return (uint8_t)round(255.0 * argand_srgb_encode(linear));
    return (uint8_t)low;
}

static const double srgb_linear[256] = {
#include "srgb_linear.inc"
#include "argand_math.h"
};

/* The byte whose decoded linear light is nearest, halves rounding down. */
static uint8_t linear_byte(double linear)
{
    if (!(linear > 0.0)) return 0;
    if (linear >= 1.0) return 255;
    unsigned low = 0, high = 255;
    while (low < high) {
        const unsigned middle = (low + high) / 2;
        if (linear > (srgb_linear[middle] + srgb_linear[middle + 1]) * 0.5) low = middle + 1;
        else high = middle;
    }
    return (uint8_t)low;
}

ArgandResult argand_color_to_rgba_with(ArgandColor source, ArgandRgbaConversion conversion, ArgandRgba *out)
{
    if (!out || !argand_gamut_valid(conversion.gamut) ||
        (conversion.rounding != ARGAND_QUANTIZE_ENCODED && conversion.rounding != ARGAND_QUANTIZE_LINEAR))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (conversion.math && !argand_math_valid(conversion.math)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const unsigned steps = conversion.chroma_steps ? conversion.chroma_steps : 40;
    if (conversion.rounding == ARGAND_QUANTIZE_ENCODED && steps == 40 && !conversion.math)
        return argand_color_to_rgba(source, conversion.gamut, out);
    if (!color_valid(source)) return ARGAND_RESULT_INVALID_ARGUMENT;
    source = canonical(source);
    Components linear;
    if (source.space == ARGAND_COLOR_OKLAB || source.space == ARGAND_COLOR_OKLCH) {
        Components lab = {source.channel[0], source.channel[1], source.channel[2]};
        if (source.space == ARGAND_COLOR_OKLCH) {
            if (conversion.math) {
                lab.y = source.channel[1] * argand_math_cos(conversion.math, lab.z);
                lab.z = source.channel[1] * argand_math_sin(conversion.math, source.channel[2]);
            } else {
                const double angle = lab.z * radians_per_degree;
                lab.y = source.channel[1] * argand_cos(angle);
                lab.z = source.channel[1] * argand_sin(angle);
            }
        }
        const ArgandResult status = gamut_map_steps(lab, conversion.gamut, steps, &linear);
        if (status != ARGAND_RESULT_OK) return status;
    } else {
        ArgandColor converted;
        const ArgandResult status = argand_color_convert(source, ARGAND_COLOR_LINEAR_SRGB, conversion.gamut, &converted);
        if (status != ARGAND_RESULT_OK) return status;
        linear = (Components){converted.channel[0], converted.channel[1], converted.channel[2]};
    }
    if (conversion.rounding == ARGAND_QUANTIZE_LINEAR) {
        *out = (ArgandRgba){linear_byte(linear.x), linear_byte(linear.y), linear_byte(linear.z),
                            byte_channel(source.alpha)};
    } else {
        *out = (ArgandRgba){byte_channel(argand_srgb_encode(linear.x)), byte_channel(argand_srgb_encode(linear.y)),
                            byte_channel(argand_srgb_encode(linear.z)), byte_channel(source.alpha)};
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_color_to_rgba_quantized(ArgandColor source, ArgandGamutPolicy gamut, ArgandQuantize quantize,
                                            ArgandRgba *out)
{
    return argand_color_to_rgba_with(source, (ArgandRgbaConversion){.gamut = gamut, .rounding = quantize, .chroma_steps = 0, .math = NULL}, out);
}

ArgandResult argand_rgba_rotate_hue(ArgandRgba color, double degrees, ArgandColorSpace space, ArgandGamutPolicy gamut,
                                    ArgandQuantize quantize, ArgandRgba *out)
{
    if (!out || !isfinite(degrees) || !argand_gamut_valid(gamut) ||
        (quantize != ARGAND_QUANTIZE_ENCODED && quantize != ARGAND_QUANTIZE_LINEAR) ||
        (space != ARGAND_COLOR_HSL && space != ARGAND_COLOR_OKLCH && space != ARGAND_COLOR_DEFAULT)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double turn = fmod(degrees, 360.0);
    ArgandRgba result;
    if (space == ARGAND_COLOR_HSL) {
        ArgandColor hsl;
        ArgandResult status = argand_color_convert(argand_color_from_rgba(color), ARGAND_COLOR_HSL, gamut, &hsl);
        if (status != ARGAND_RESULT_OK) return status;
        hsl.channel[0] += turn;
        status = argand_color_to_rgba(hsl, gamut, &result);
        if (status != ARGAND_RESULT_OK) return status;
    } else {
        const Components lab = linear_to_lab((Components){argand_srgb_decode_byte(color.red),
            argand_srgb_decode_byte(color.green), argand_srgb_decode_byte(color.blue)});
        const double angle = turn * radians_per_degree, c = argand_cos(angle), s = argand_sin(angle);
        const ArgandColor rotated = {.space = ARGAND_COLOR_OKLAB, .channel = {lab.x, lab.y * c - lab.z * s, lab.y * s + lab.z * c, 0.0}, .alpha = 1.0};
        const ArgandResult status = argand_color_to_rgba_quantized(rotated, gamut, quantize, &result);
        if (status != ARGAND_RESULT_OK) return status;
    }
    result.alpha = color.alpha;
    *out = result;
    return ARGAND_RESULT_OK;
}

static bool powerless(ArgandColor c)
{
    if (c.space == ARGAND_COLOR_OKLCH) return c.channel[1] <= 1e-7;
    return c.channel[1] == 0.0 || c.channel[2] == 0.0 ||
           (c.space == ARGAND_COLOR_HSL && c.channel[2] == 1.0);
}

static double hue_delta(double difference, ArgandHueInterpolation policy)
{
    switch (policy) {
    case ARGAND_HUE_SHORTER:
        return difference > 180.0 ? difference - 360.0 :
               difference < -180.0 ? difference + 360.0 : difference;
    case ARGAND_HUE_LONGER:
        return difference >= 0.0 && difference < 180.0 ? difference - 360.0 :
               difference > -180.0 && difference < 0.0 ? difference + 360.0 : difference;
    case ARGAND_HUE_INCREASING: return difference < 0.0 ? difference + 360.0 : difference;
    case ARGAND_HUE_DECREASING: return difference > 0.0 ? difference - 360.0 : difference;
    }
    return difference;
}

static double weighted(double a, double b, double weight_a, double weight_b)
{
    if ((a >= 0.0 && b >= 0.0) || (a <= 0.0 && b <= 0.0))
        return weight_a < weight_b ? b + (a - b) * weight_a : a + (b - a) * weight_b;
    return a * weight_a + b * weight_b;
}

ArgandResult argand_color_mix(ArgandColor a, ArgandColor b, double progress,
                              ArgandColorInterpolation spec, ArgandColor *out)
{
    if (!out || !argand_unit_interval(progress) || !argand_color_interpolation_valid(spec) ||
        !color_valid(a) || !color_valid(b)) return ARGAND_RESULT_INVALID_ARGUMENT;
    spec.space = argand_space_chosen(spec.space, spec.hue);
    if (progress == 0.0 || progress == 1.0)
        return argand_color_convert(progress == 0.0 ? a : b, spec.space, spec.gamut, out);

    ArgandColor first, second;
    ArgandResult status = argand_color_convert(a, spec.space, spec.gamut, &first);
    if (status != ARGAND_RESULT_OK) return status;
    status = argand_color_convert(b, spec.space, spec.gamut, &second);
    if (status != ARGAND_RESULT_OK) return status;

    const bool premultiplied = spec.alpha == ARGAND_ALPHA_PREMULTIPLIED;
    const double opacity = weighted(first.alpha, second.alpha, 1.0 - progress, progress);
    ArgandColor result = {.space = spec.space, .channel = {0}, .alpha = unit_clip(opacity)};
    if (premultiplied && opacity == 0.0) {
        *out = result;
        return ARGAND_RESULT_OK;
    }
    double weight_a = 1.0 - progress, weight_b = progress;
    if (premultiplied) {
        const double largest_alpha = fmax(first.alpha, second.alpha);
        const double a_weighted = weight_a * (first.alpha / largest_alpha);
        const double b_weighted = weight_b * (second.alpha / largest_alpha);
        const double total = a_weighted + b_weighted;
        weight_a = a_weighted / total;
        weight_b = b_weighted / total;
    }
    size_t polar = SIZE_MAX;
    if (spec.space == ARGAND_COLOR_HSL || spec.space == ARGAND_COLOR_HSV) polar = 0;
    if (spec.space == ARGAND_COLOR_OKLCH) polar = 2;
    for (size_t i = 0; i < (spec.space == ARGAND_COLOR_CMYK ? 4u : 3u); ++i) {
        if (i == polar) {
            const bool missing_a = powerless(first) || (premultiplied && first.alpha == 0.0);
            const bool missing_b = powerless(second) || (premultiplied && second.alpha == 0.0);
            const double x = first.channel[i], y = second.channel[i];
            if (missing_a || missing_b)
                result.channel[i] = missing_a ? (missing_b ? 0.0 : y) : x;
            else
                result.channel[i] = argand_wrap_positive(x + progress * hue_delta(y - x, spec.hue), 360.0);
        } else {
            const double value = weighted(first.channel[i], second.channel[i], weight_a, weight_b);
            if (!isfinite(value)) return ARGAND_RESULT_OUT_OF_RANGE;
            result.channel[i] = (spec.space == ARGAND_COLOR_OKLAB || spec.space == ARGAND_COLOR_OKLCH) &&
                                i != 0 ? value : unit_clip(value);
        }
    }
    *out = result;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_palette_lookup(ArgandPaletteView palette, size_t index, ArgandRgba *out)
{
    if (!out || !palette.colors || palette.count == 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (palette.count > SIZE_MAX / sizeof(*palette.colors) || index >= palette.count)
        return ARGAND_RESULT_OUT_OF_RANGE;
    *out = palette.colors[index];
    return ARGAND_RESULT_OK;
}

ArgandResult argand_palette_nearest(ArgandPaletteView palette, ArgandColor source, ArgandGamutPolicy gamut,
                                    size_t *out_index)
{
    if (!out_index || !palette.colors || palette.count == 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (palette.count > SIZE_MAX / sizeof(*palette.colors)) return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandColor linear;
    const ArgandResult status = argand_color_convert(source, ARGAND_COLOR_LINEAR_SRGB, gamut, &linear);
    if (status != ARGAND_RESULT_OK) return status;
    /* A common scale leaves the distance ordering unchanged and avoids
     * rounding opposite byte alphas unevenly around an exact midpoint. */
    const double alpha = linear.alpha * 255.0;
    const double r = linear.channel[0] * alpha, g = linear.channel[1] * alpha;
    const double b = linear.channel[2] * alpha;
    size_t best = 0;
    double best_distance = INFINITY;
    for (size_t i = 0; i < palette.count; ++i) {
        const ArgandRgba entry = palette.colors[i];
        const ArgandColor c = argand_color_from_rgba(entry);
        const double entry_alpha = entry.alpha;
        const double dr = argand_srgb_decode(c.channel[0]) * entry_alpha - r;
        const double dg = argand_srgb_decode(c.channel[1]) * entry_alpha - g;
        const double db = argand_srgb_decode(c.channel[2]) * entry_alpha - b;
        const double da = entry_alpha - alpha;
        const double distance = dr*dr + dg*dg + db*db + da*da;
        if (distance < best_distance) {
            best_distance = distance;
            best = i;
        }
    }
    *out_index = best;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_palette_nearest_encoded(ArgandPaletteView palette, ArgandRgba source, size_t *out_index)
{
    if (!out_index || !palette.colors || palette.count == 0) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (palette.count > SIZE_MAX / sizeof(*palette.colors)) return ARGAND_RESULT_OUT_OF_RANGE;
    size_t best = 0;
    long best_distance = -1;
    for (size_t i = 0; i < palette.count; ++i) {
        const ArgandRgba entry = palette.colors[i];
        const long dr = (long)source.red - entry.red, dg = (long)source.green - entry.green;
        const long db = (long)source.blue - entry.blue;
        const long distance = dr*dr + dg*dg + db*db;
        if (best_distance < 0 || distance < best_distance) {
            best_distance = distance;
            best = i;
        }
    }
    *out_index = best;
    return ARGAND_RESULT_OK;
}
