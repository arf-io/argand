/* Dot mapping and coverage/fallback policy are informed by native/src/sampling.c,
 * 53191655ec77. Apache-2.0, see LICENSE. */
#include "canvas_internal.h"
#include "color_internal.h"

#include <math.h>
#include <string.h>
#include "argand_math.h"

static const struct { const char *name; ArgandSamplingMode mode; } styles[] = {
    {"as-drawn", ARGAND_SAMPLE_CELL}, {"cell", ARGAND_SAMPLE_CELL}, {"half-block", ARGAND_SAMPLE_HALF_BLOCK}, {"quadrant", ARGAND_SAMPLE_QUADRANT},
    {"sextant", ARGAND_SAMPLE_SEXTANT}, {"octant", ARGAND_SAMPLE_OCTANT}, {"wedge", ARGAND_SAMPLE_WEDGE}, {"braille", ARGAND_SAMPLE_BRAILLE},
    {"finest", ARGAND_SAMPLE_FINEST}, {"shapes", ARGAND_SAMPLE_SHAPES}, {"glow", ARGAND_SAMPLE_GLOW},
    {"shades", ARGAND_SAMPLE_SHADES}, {"shapes-sextants", ARGAND_SAMPLE_SHAPES_SEXTANTS}};

ArgandSamplingMode argand_glyph_style_sampling(ArgandGlyphStyle style, ArgandSamplingMode stock)
{
    return style > ARGAND_GLYPHS_AS_DRAWN && style <= ARGAND_GLYPHS_SHAPES_SEXTANTS ? styles[style].mode : stock;
}

const char *argand_glyph_style_name(ArgandGlyphStyle style)
{
    return style >= ARGAND_GLYPHS_AS_DRAWN && style <= ARGAND_GLYPHS_SHAPES_SEXTANTS ? styles[style].name : NULL;
}

ArgandResult argand_glyph_style_parse(const char *name, ArgandGlyphStyle *out)
{
    if (!name || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (unsigned i = 0; i < sizeof styles / sizeof *styles; ++i)
        if (!strcmp(name, styles[i].name)) {
            *out = (ArgandGlyphStyle)i;
            return ARGAND_RESULT_OK;
        }
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

ArgandResult argand_sampling_mode_parse(const char *name, ArgandSamplingMode *out)
{
    if (!name || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const size_t length = strlen(name);
    unsigned index = 0;
    for (const char *at = ARGAND_SAMPLING_NAMES; at; ++index) {
        const char *const end = strchr(at, ' ');
        if (length == (end ? (size_t)(end - at) : strlen(at)) && !memcmp(name, at, length)) {
            *out = (ArgandSamplingMode)index;
            return ARGAND_RESULT_OK;
        }
        at = end ? end + 1 : NULL;
    }
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}

static ArgandRgba average_linear(const ArgandRgba colors[8], unsigned selected)
{
    unsigned count = 0, alpha = 0;
    double linear[3] = {0};
    unsigned encoded[3] = {0}, linear_segment = 7;
    for (unsigned i = 0; i < 8; ++i) {
        if (!(selected & (1u << i))) continue;
        const ArgandRgba color = colors[i];
        const uint8_t channels[] = {color.red, color.green, color.blue};
        for (unsigned j = 0; j < 3; ++j) {
            if (color.alpha && channels[j] > 10) linear_segment &= ~(1u << j);
            encoded[j] += color.alpha * channels[j];
            linear[j] += color.alpha * argand_srgb_decode_byte(channels[j]);
        }
        alpha += color.alpha;
        ++count;
    }
    if (!alpha) return (ArgandRgba){0};
    uint8_t rgb[3];
    for (unsigned j = 0; j < 3; ++j) {
        rgb[j] = linear_segment & (1u << j) ? (uint8_t)((encoded[j] + alpha / 2) / alpha) :
                 argand_srgb_encode_byte(linear[j] / alpha);
    }
    return (ArgandRgba){rgb[0], rgb[1], rgb[2], (uint8_t)((alpha + count / 2) / count)};
}

/* Mean in a perceptual or cylindrical space. Channel 0 or 2 can be a hue,
 * which is averaged on the circle, weighted by the paired chroma or
 * saturation so that a grey sample cannot pull the hue. */
static ArgandRgba average_space(const ArgandRgba colors[8], unsigned selected, ArgandColorSpace space)
{
    const int hue = space == ARGAND_COLOR_OKLCH ? 2 : space == ARGAND_COLOR_HSL ? 0 : -1;
    const int purity = 1; /* OKLCH chroma and HSL saturation. */
    const double radians = 0.017453292519943295769;
    double sum[3] = {0}, sine = 0, cosine = 0;
    unsigned count = 0, alpha = 0;
    for (unsigned i = 0; i < 8; ++i) {
        if (!(selected & (1u << i))) continue;
        ++count;
        const ArgandRgba color = colors[i];
        if (!color.alpha) continue;
        ArgandColor converted;
        if (argand_color_convert(argand_color_from_rgba(color), space, ARGAND_GAMUT_CLIP, &converted) != ARGAND_RESULT_OK)
            continue;
        for (int j = 0; j < 3; ++j) if (j != hue) sum[j] += color.alpha * converted.channel[j];
        if (hue >= 0) {
            const double weight = color.alpha * converted.channel[purity];
            sine += weight * argand_sin(converted.channel[hue] * radians);
            cosine += weight * argand_cos(converted.channel[hue] * radians);
        }
        alpha += color.alpha;
    }
    if (!alpha) return (ArgandRgba){0};
    ArgandColor mean = {.space = space, .alpha = 1};
    for (int j = 0; j < 3; ++j) if (j != hue) mean.channel[j] = sum[j] / alpha;
    if (hue >= 0) {
        double degrees = sine || cosine ? argand_atan2(sine, cosine) / radians : 0;
        if (degrees < 0) degrees += 360;
        mean.channel[hue] = degrees;
    }
    ArgandRgba out;
    if (argand_color_to_rgba(mean, ARGAND_GAMUT_CLIP, &out) != ARGAND_RESULT_OK) return average_linear(colors, selected);
    out.alpha = (uint8_t)((alpha + count / 2) / count);
    return out;
}

static ArgandRgba average(const ArgandRgba colors[8], unsigned selected, ArgandSampleAverage rule)
{
    if (rule == ARGAND_AVERAGE_LINEAR) return average_linear(colors, selected);
    if (rule == ARGAND_AVERAGE_OKLAB) return average_space(colors, selected, ARGAND_COLOR_OKLAB);
    if (rule == ARGAND_AVERAGE_OKLCH) return average_space(colors, selected, ARGAND_COLOR_OKLCH);
    if (rule == ARGAND_AVERAGE_HSL) return average_space(colors, selected, ARGAND_COLOR_HSL);
    unsigned count = 0, alpha = 0, encoded[3] = {0};
    ArgandRgba last = {0};
    for (unsigned i = 0; i < 8; ++i) {
        if (!(selected & (1u << i))) continue;
        const ArgandRgba color = colors[i];
        encoded[0] += color.alpha * color.red;
        encoded[1] += color.alpha * color.green;
        encoded[2] += color.alpha * color.blue;
        alpha += color.alpha;
        ++count;
        if (color.alpha) last = color;
    }
    if (!alpha) return (ArgandRgba){0};
    if (rule == ARGAND_AVERAGE_LAST || rule == ARGAND_AVERAGE_NEWEST) return last;
    const unsigned bias = rule == ARGAND_AVERAGE_SRGB ? alpha / 2 : 0;
    return (ArgandRgba){(uint8_t)((encoded[0] + bias) / alpha), (uint8_t)((encoded[1] + bias) / alpha),
                        (uint8_t)((encoded[2] + bias) / alpha), (uint8_t)((alpha + count / 2) / count)};
}

/* The selected sample drawn last, by stamp; equal stamps keep the later one. */
static ArgandRgba newest(const ArgandCellSamples *samples, unsigned selected)
{
    ArgandRgba color = average((const ArgandRgba[8]){samples->pixels[0].color, samples->pixels[1].color,
        samples->pixels[2].color, samples->pixels[3].color, samples->pixels[4].color, samples->pixels[5].color,
        samples->pixels[6].color, samples->pixels[7].color}, selected, ARGAND_AVERAGE_LAST);
    uint64_t latest = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const ArgandCanvasPixel *pixel = &samples->pixels[i];
        if ((selected & (1u << i)) && pixel->color.alpha && pixel->stamp && pixel->stamp >= latest) {
            latest = pixel->stamp;
            color = pixel->color;
        }
    }
    return color;
}

static unsigned contrast_mask(const ArgandRgba colors[8])
{
    enum { LUMINANCE_SCALE = 25500 };
    uint32_t values[8], sum = 0, deviation = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const ArgandRgba c = colors[i];
        values[i] = (30u*c.red + 59u*c.green + 11u*c.blue) * c.alpha;
        sum += values[i];
    }
    unsigned mask = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const uint32_t above_mean = 8 * values[i];
        deviation += above_mean > sum ? above_mean - sum : sum - above_mean;
        if (above_mean > sum + 8u * LUMINANCE_SCALE) mask |= 1u << i;
    }
    return deviation > 12u * 8u * LUMINANCE_SCALE && mask != 255 ? mask : 0;
}

static void set_glyph(ArgandSampledCell *cell, uint32_t scalar)
{
    if (scalar < 128) {
        cell->glyph[0] = (char)scalar;
        cell->glyph_size = 1;
    } else {
        cell->glyph[0] = (char)(0xe0u | (scalar >> 12));
        cell->glyph[1] = (char)(0x80u | ((scalar >> 6) & 0x3fu));
        cell->glyph[2] = (char)(0x80u | (scalar & 0x3fu));
        cell->glyph_size = 3;
    }
}

ArgandResult argand_cell_sample_rule(const ArgandCellSamples *samples, ArgandSampleOptions options, ArgandCellRule rule_cell,
                                     ArgandSampledCell *out)
{
    const ArgandSamplingMode mode = options.mode;
    const ArgandSampleAverage rule = options.average;
    if (!samples || !out || !argand_sampling_valid(mode) || rule < ARGAND_AVERAGE_LINEAR || rule > ARGAND_AVERAGE_NEWEST ||
        rule_cell < ARGAND_CELL_RULE_MEAN || rule_cell > ARGAND_CELL_RULE_BLOCK)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSampledCell cell = {0};
    ArgandRgba pixels[8];
    unsigned geometry = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const ArgandCanvasPixel pixel = samples->pixels[i];
        pixels[i] = pixel.color;
        if (pixel.covered) {
            geometry |= 1u << i;
            if (!cell.owner && pixel.color.alpha) cell.owner = pixel.owner;
        }
    }
    if (argand_sampling_glyphs(mode)) {
        const ArgandOwnerToken owner = cell.owner;
        const ArgandResult result = argand_cell_fit(pixels, (ArgandCellSize){2, 4}, argand_sampling_glyphs(mode), &cell);
        if (result != ARGAND_RESULT_OK) return result;
        cell.owner = owner;
        *out = cell;
        return ARGAND_RESULT_OK;
    }
    unsigned dots = 0;
    if (mode == ARGAND_SAMPLE_BRAILLE || mode == ARGAND_SAMPLE_HYBRID)
        dots = geometry ? geometry : contrast_mask(pixels);
    if (dots) {
        static const unsigned braille_bits[] = {1, 8, 2, 16, 4, 32, 64, 128};
        unsigned braille = 0;
        for (unsigned i = 0; i < 8; ++i) {
            if (dots & (1u << i)) braille |= braille_bits[i];
        }
        set_glyph(&cell, UINT32_C(0x2800) + braille);
        cell.style.foreground = rule == ARGAND_AVERAGE_NEWEST ? newest(samples, dots) : average(pixels, dots, rule);
        cell.style.background = geometry ? average(samples->background, 255, rule) :
                                           average(pixels, 255 ^ dots, rule);
    } else if (mode == ARGAND_SAMPLE_HALF_BLOCK || mode == ARGAND_SAMPLE_HYBRID) {
        set_glyph(&cell, UINT32_C(0x2580));
        cell.style.foreground = average(pixels, 15, rule);
        cell.style.background = average(pixels, 240, rule);
        /* What is clear above is drawn from below: a character without ink would leave the cell to its background. */
        if (!cell.style.foreground.alpha && cell.style.background.alpha) {
            set_glyph(&cell, UINT32_C(0x2584));
            cell.style = (ArgandCellStyle){.foreground = cell.style.background};
        }
    } else if (mode == ARGAND_SAMPLE_CELL && rule_cell == ARGAND_CELL_RULE_BLOCK && geometry) {
        set_glyph(&cell, UINT32_C(0x2588));
        cell.style.foreground = rule == ARGAND_AVERAGE_NEWEST ? newest(samples, geometry) : average(pixels, geometry, rule);
        cell.style.background = average(samples->background, 255, rule);
    } else {
        set_glyph(&cell, ' ');
        cell.style.background = average(pixels, 255, rule);
    }
    *out = cell;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_cell_sample_with(const ArgandCellSamples *samples, ArgandSampleOptions options, ArgandSampledCell *out)
{
    return argand_cell_sample_rule(samples, options, ARGAND_CELL_RULE_MEAN, out);
}

ArgandResult argand_cell_sample(const ArgandCellSamples *samples, ArgandSamplingMode mode, ArgandSampledCell *out)
{
    return argand_cell_sample_with(samples, (ArgandSampleOptions){.mode = mode, .average = ARGAND_AVERAGE_LINEAR}, out);
}

ArgandResult argand_frame_write_sampled_cell(ArgandFrame *frame, ArgandCellPoint position, const ArgandSampledCell *cell)
{
    if (!cell->style.foreground.alpha && !cell->style.background.alpha) return ARGAND_RESULT_OK;
    return argand_frame_set_glyph(frame, position, (ArgandByteView){cell->glyph, cell->glyph_size},
                                  1, cell->style, cell->owner);
}

ArgandResult argand_frame_write_samples(ArgandFrame *frame, ArgandCellPoint position, const ArgandCellSamples *samples,
                                 ArgandSamplingMode mode)
{
    ArgandSampledCell cell;
    const ArgandResult result = argand_cell_sample(samples, mode, &cell);
    return result == ARGAND_RESULT_OK ? argand_frame_write_sampled_cell(frame, position, &cell) : result;
}
