#include <argand/mix.h>

#include "cell_fit_internal.h"
#include "color_internal.h"

#include <math.h>

bool argand_mix_rules_valid(const ArgandMixRules *rules)
{
    return !rules || ((unsigned)rules->rounding <= ARGAND_MIX_RATIO_FLOOR && (unsigned)rules->flatten <= ARGAND_FLATTEN_SHAPES);
}

static uint8_t nearest(uint8_t from, uint8_t to, double alpha)
{
    return (uint8_t)floor(from + ((double)to - from) * alpha + .5);
}

static uint8_t weighted(uint8_t from, uint8_t to, double alpha)
{
    return (uint8_t)floor(from * (1 - alpha) + to * alpha + .5);
}

static uint8_t permille(uint8_t from, uint8_t to, int32_t p)
{
    const int32_t value = from + ((int32_t)to - from) * p / 1000;
    return (uint8_t)(value < 0 ? 0 : value > 255 ? 255 : value);
}

static uint8_t linear(uint8_t from, uint8_t to, double alpha)
{
    const double x = argand_srgb_decode_byte(from), y = argand_srgb_decode_byte(to);
    const double v = argand_srgb_encode(x + (y - x) * alpha) * 255.0 + .5;
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static uint8_t ratio(uint8_t from, uint8_t to, uint32_t p, uint32_t w, bool half)
{
    const uint64_t sum = (uint64_t)from * (w - p) + (uint64_t)to * p;
    return (uint8_t)((sum + (half ? w / 2 : 0)) / w);
}

/* share is the coverage in 0..1; units the same coverage counted in w. */
static ArgandRgba mix(ArgandRgba a, ArgandRgba b, double share, double units, uint32_t w, const ArgandMixRules *rules)
{
    share = !(share > 0) ? 0 : share > 1 ? 1 : share;
    const ArgandMixRounding rounding = rules ? rules->rounding : ARGAND_MIX_ROUND_STOCK;
    if (rules && rules->mix) return rules->mix(rules->user, a, b, share);
    if (rounding == ARGAND_MIX_RATIO_NEAREST || rounding == ARGAND_MIX_RATIO_FLOOR) {
        const uint32_t p = !(units > 0) ? 0 : units >= w ? w : (uint32_t)units;
        const bool half = rounding == ARGAND_MIX_RATIO_NEAREST;
        return (ArgandRgba){ratio(a.red, b.red, p, w, half), ratio(a.green, b.green, p, w, half),
                            ratio(a.blue, b.blue, p, w, half), ratio(a.alpha, b.alpha, p, w, half)};
    }
    if (rounding == ARGAND_MIX_TRUNCATE_PERMILLE) {
        const int32_t p = (int32_t)floor(share * 1000 + .5);
        return (ArgandRgba){permille(a.red, b.red, p), permille(a.green, b.green, p), permille(a.blue, b.blue, p),
                            permille(a.alpha, b.alpha, p)};
    }
    if (rounding == ARGAND_MIX_ROUND_WEIGHTED)
        return (ArgandRgba){weighted(a.red, b.red, share), weighted(a.green, b.green, share),
                            weighted(a.blue, b.blue, share), weighted(a.alpha, b.alpha, share)};
    if (rounding == ARGAND_MIX_LINEAR_LIGHT)
        return (ArgandRgba){linear(a.red, b.red, share), linear(a.green, b.green, share),
                            linear(a.blue, b.blue, share), nearest(a.alpha, b.alpha, share)};
    return (ArgandRgba){nearest(a.red, b.red, share), nearest(a.green, b.green, share),
                        nearest(a.blue, b.blue, share), nearest(a.alpha, b.alpha, share)};
}

ArgandRgba argand_rgba_mix(ArgandRgba from, ArgandRgba to, double coverage, const ArgandMixRules *rules)
{
    const uint32_t w = rules && rules->scale ? rules->scale : 1;
    return mix(from, to, w == 1 ? coverage : coverage / w, coverage, w, rules);
}

static uint32_t single_scalar(ArgandByteView glyph)
{
    const unsigned char *b = (const unsigned char *)glyph.data;
    if (!glyph.count) return 0;
    if (b[0] < 0x80) return glyph.count == 1 ? b[0] : 0xfffd;
    if ((b[0] & 0xe0) == 0xc0) return glyph.count == 2 ? ((b[0] & 31u) << 6) | (b[1] & 63u) : 0xfffd;
    if ((b[0] & 0xf0) == 0xe0)
        return glyph.count == 3 ? ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u) : 0xfffd;
    if (glyph.count != 4) return 0xfffd;
    if ((b[0] & 0xf8) == 0xf0)
        return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
    return 0xfffd;
}

ArgandGlyphInk argand_glyph_ink(ArgandByteView glyph)
{
    if (!glyph.count) return (ArgandGlyphInk){.coverage = 0, .tint = false, .decorative = true};
    const uint32_t scalar = single_scalar(glyph);
    if (scalar == 0x2588) return (ArgandGlyphInk){.coverage = 1, .tint = false, .decorative = false};
    if (scalar == 0x2580 || scalar == 0x2584) return (ArgandGlyphInk){.coverage = .5, .tint = true, .decorative = true};
    if (scalar >= 0x2800 && scalar <= 0x28ff) {
        unsigned bits = scalar - 0x2800, dots = 0;
        for (; bits; bits >>= 1) dots += bits & 1;
        return (ArgandGlyphInk){.coverage = dots / 8.0, .tint = true, .decorative = true};
    }
    double share;
    if (scalar >= 0x1cd00 && argand_cell_glyph_share(scalar, &share)) return (ArgandGlyphInk){.coverage = share, .tint = true, .decorative = true};
    return (ArgandGlyphInk){.coverage = 0, .tint = false, .decorative = scalar == ' ' || scalar == 0x258c || scalar == 0x2590};
}

const ArgandMixRules *argand_styled_rules(ArgandGlyphStyle style, const ArgandMixRules *rules, ArgandMixRules *storage)
{
    if (style == ARGAND_GLYPHS_AS_DRAWN || (rules && (rules->classify || (rules->flatten != ARGAND_FLATTEN_STOCK && rules->flatten != ARGAND_FLATTEN_HALF_BLOCKS))))
        return rules;
    *storage = rules ? *rules : (ArgandMixRules){0};
    storage->flatten = ARGAND_FLATTEN_SHAPES;
    return storage;
}

ArgandGlyphInk argand_glyph_ink_by(ArgandByteView glyph, const ArgandMixRules *rules)
{
    if (rules && rules->classify) return rules->classify(rules->user, glyph);
    double share;
    if (rules && rules->flatten == ARGAND_FLATTEN_SHAPES && glyph.count && argand_cell_glyph_share(single_scalar(glyph), &share) && share < 1)
        return (ArgandGlyphInk){.coverage = share, .tint = true, .decorative = true};
    return argand_glyph_ink(glyph);
}

static double coverage(ArgandByteView glyph, const ArgandMixRules *rules)
{
    const ArgandFlatten flatten = rules && !rules->classify ? rules->flatten : ARGAND_FLATTEN_STOCK;
    if (flatten == ARGAND_FLATTEN_BACKGROUND) return 0;
    if (flatten != ARGAND_FLATTEN_HALF_BLOCKS) return argand_glyph_ink_by(glyph, rules).coverage;
    const uint32_t scalar = single_scalar(glyph);
    return scalar == 0x2580 || scalar == 0x2584 || scalar == 0x258c || scalar == 0x2590 ? .5 : 0;
}

static ArgandRgba opaque(ArgandRgba color)
{
    color.alpha = 255;
    return color;
}

ArgandRgba argand_glyph_flatten(ArgandByteView glyph, ArgandCellStyle style, const ArgandMixRules *rules)
{
    if (!glyph.count) return opaque(style.background);
    const double share = coverage(glyph, rules);
    if (!(share > 0)) return opaque(style.background);
    if (share >= 1) return opaque(style.foreground);
    const uint32_t w = rules && rules->scale ? rules->scale : 1;
    return opaque(mix(style.background, style.foreground, share, share * w, w, rules));
}
