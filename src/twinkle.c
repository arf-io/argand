/* Twinkle levels and stock twinkling cells. */
#include <argand/twinkle.h>

#include "argand_math.h"

#define PI 3.14159265358979323846

static uint32_t mix32(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
static double unit(uint32_t seed, uint32_t index) { return mix32(seed ^ ((index + 1u) * 0x9e3779b1u)) / 4294967296.0; }

static bool share(double v) { return v >= 0 && v <= 1; }

bool argand_twinkle_valid(const ArgandTwinkle *t)
{
    return t && t->shape >= ARGAND_TWINKLE_NONE && t->shape <= ARGAND_TWINKLE_ENVELOPE && share(t->floor) && share(t->peak) &&
           share(t->duty) && share(t->attack) && isfinite(t->exponent) && t->exponent >= 0;
}

static double wrap_unit(double v)
{
    if (!isfinite(v)) return 0;
    v -= floor(v);
    return v < 1 ? v : 0;
}

double argand_twinkle_level(const ArgandTwinkle *t, ArgandTimeUs time, double phase, double variation, double *rise)
{
    if (rise) *rise = 0;
    if (!t || t->shape == ARGAND_TWINKLE_NONE || !argand_twinkle_valid(t)) return 1;
    const double period = (double)t->period_us + wrap_unit(variation) * (double)t->period_range_us;
    if (!(period > 0)) return 1;
    const double u = wrap_unit(fmod((double)time, period) / period + wrap_unit(phase));
    double k;
    if (t->shape == ARGAND_TWINKLE_SINE) k = .5 + .5 * argand_sin(2 * PI * u);
    else if (t->shape == ARGAND_TWINKLE_PULSE) {
        const double wave = argand_sin(PI * u);
        k = wave > 0 ? argand_pow(wave, t->exponent ? t->exponent : 8) : 0;
    } else {
        const double duty = t->duty ? t->duty : .5, attack = t->attack ? t->attack : .35;
        const double lit = u / duty;
        k = u >= duty ? 0 : lit < attack ? lit / attack : attack < 1 ? (1 - lit) / (1 - attack) : 1;
    }
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    if (rise) *rise = k;
    const double peak = t->peak ? t->peak : 1;
    const double level = t->floor + (peak - t->floor) * k;
    return level < 0 ? 0 : level > 1 ? 1 : level;
}

static const ArgandRgba PALE = {235, 235, 245, 255};

static ArgandRgba pick(const ArgandRgba *palette, size_t count, double at, ArgandRgba fallback)
{
    if (!count) return fallback;
    size_t i = (size_t)(wrap_unit(at) * (double)count);
    return palette[i < count ? i : count - 1];
}

bool argand_cell_stars_valid(const ArgandCellStars *s)
{
    if (!s || !share(s->density) || !share(s->alpha) || !argand_twinkle_valid(&s->twinkle) || (!s->glyphs && s->glyph_count) ||
        (!s->palette && s->palette_count)) return false;
    for (size_t i = 0; i < s->glyph_count; ++i) if (s->glyphs[i] < 32 || s->glyphs[i] > 0x10ffff) return false;
    return true;
}

ArgandResult argand_cell_stars_sample(const ArgandCellStars *s, ArgandTimeUs time, int32_t x, int32_t y, bool *visible, uint32_t *scalar,
                                      ArgandRgba *color, double *alpha)
{
    static const uint32_t stock[] = {0xb7, '.', '+', '*'};
    if (!visible || !scalar || !color || !alpha || !argand_cell_stars_valid(s)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *visible = false;
    const uint32_t h = mix32(s->seed ^ (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u);
    if (unit(h, 0) >= (s->density ? s->density : .03)) return ARGAND_RESULT_OK;
    const uint32_t *glyphs = s->glyph_count ? s->glyphs : stock;
    const size_t count = s->glyph_count ? s->glyph_count : sizeof stock / sizeof *stock;
    size_t g = (size_t)(unit(h, 1) * (double)count);
    *scalar = glyphs[g < count ? g : count - 1];
    *color = pick(s->palette, s->palette_count, unit(h, 2), s->color.alpha ? s->color : PALE);
    *alpha = (s->alpha ? s->alpha : 1) * argand_twinkle_level(&s->twinkle, time, unit(h, 3), unit(h, 4), NULL);
    *visible = *alpha > 0;
    return ARGAND_RESULT_OK;
}
