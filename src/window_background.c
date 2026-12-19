/* The window palette, the 15 window backgrounds and glass. Every operation
 * rounds separately; trigonometry is argand_series_sin, roots argand_newton_sqrt and
 * powers argand_series_pow (the observatory variant's sines are the bundled
 * argand_sin and argand_cos), and the OKLCH conversion of the palette is integer
 * arithmetic over fixed tables, so frames are the same on every platform. */
#include <argand/window_background.h>

#include <argand/mix.h>
#include <argand/numeric.h>

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "glyphs_internal.h"
#include "allocator.h"
#include "cell_fit_internal.h"
#include "window_background_internal.h"
#include "text_transition_wheel.inc"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#define PI 3.14159265358979323846

static uint32_t packed(ArgandRgba c) { return ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue; }
static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }
static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double absolute(double x) { return x < 0 ? -x : x; }
static bool within(double v, double lo, double hi) { return isfinite(v) && v >= lo && v <= hi; }

static double floor_of(double x)
{
    const int64_t i = (int64_t)x;
    return (double)(i - (x < (double)i));
}

/* A floor for any finite double: integers of 2^53 and beyond are their own. */
static double floor_number(double v)
{
    if (v >= 9007199254740992.0 || v <= -9007199254740992.0) return v;
    const int64_t i = (int64_t)v;
    return (double)(i - (v < (double)i));
}

static double positive_modulo(double v, double m)
{
    double r = v - m * floor_number(v / m);
    if (r < 0.0) r += m;
    if (r >= m) r = 0.0;
    return r;
}

static double atan_small(double v)
{
    const double reduced = v / (1.0 + argand_newton_sqrt(1.0 + v * v)), squared = reduced * reduced;
    double term = reduced, sum = reduced;
    for (int d = 3; d <= 81; d += 2) { term *= -squared; sum += term / d; }
    return 2.0 * sum;
}

/* ---- the palette ---- */

static double channel_linear(uint32_t c)
{
    const double v = c / 255.0;
    return v <= .04045 ? v / 12.92 : argand_series_pow((v + .055) / 1.055, 2.4);
}

static double atan2_degrees(double y, double x)
{
    if (x == 0.0 && y == 0.0) return 0.0;
    const double ax = absolute(x), ay = absolute(y);
    double angle = ax >= ay ? atan_small(ay / ax) * (180.0 / 3.14159265358979323846)
                            : 90.0 - atan_small(ax / ay) * (180.0 / 3.14159265358979323846);
    if (x < 0.0) angle = 180.0 - angle;
    return y < 0.0 ? -angle : angle;
}

typedef struct Lch { double lightness, chroma, hue; } Lch;

static Lch to_oklch(uint32_t color)
{
    const double r = channel_linear((color >> 16) & 255u), g = channel_linear((color >> 8) & 255u), b = channel_linear(color & 255u);
    const double l = argand_series_pow(.4122214708 * r + .5363325363 * g + .0514459929 * b, 1.0 / 3.0);
    const double m = argand_series_pow(.2119034982 * r + .6806995451 * g + .1073969566 * b, 1.0 / 3.0);
    const double s = argand_series_pow(.0883024619 * r + .2817188376 * g + .6299787005 * b, 1.0 / 3.0);
    const double a = 1.9779984951 * l - 2.428592205 * m + .4505937099 * s;
    const double bb = .0259040371 * l + .7827717662 * m - .808675766 * s;
    return (Lch){.2104542553 * l + .793617785 * m - .0040720468 * s, argand_newton_sqrt(a * a + bb * bb),
                 positive_modulo(atan2_degrees(bb, a), 360.0)};
}

static const uint32_t stock_stops[5] = {0x647795u, 0xaf88bbu, 0x69a9a5u, 0xb89477u, 0x73709fu};

ArgandResult argand_window_palette_prepare(const ArgandWindowPaletteOptions *given, ArgandWindowPalette *out)
{
    static const ArgandWindowPaletteOptions zero = {0};
    const ArgandWindowPaletteOptions *o = given ? given : &zero;
    if (!out || (o->color_count && !o->colors) || (o->weight_count && !o->weights) || (o->set & ~0x1ffu))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (o->color_count > ARGAND_WINDOW_PALETTE_STOPS || o->weight_count > ARGAND_WINDOW_PALETTE_STOPS) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint32_t set = o->set;
    const bool lock = set & ARGAND_WINDOW_PALETTE_SET_LOCK_LIGHTNESS ? o->lock_lightness : true;
    const double lightness = set & ARGAND_WINDOW_PALETTE_SET_LIGHTNESS ? o->lightness : .62;
    const double chroma_cap = set & ARGAND_WINDOW_PALETTE_SET_CHROMA ? o->chroma : .14;
    const double brightness = set & ARGAND_WINDOW_PALETTE_SET_BRIGHTNESS ? o->brightness : .28;
    const double feather = set & ARGAND_WINDOW_PALETTE_SET_FEATHER ? o->feather : 1;
    const double text_lightness = set & ARGAND_WINDOW_PALETTE_SET_TEXT_LIGHTNESS ? o->text_lightness : .83;
    const double text_chroma = set & ARGAND_WINDOW_PALETTE_SET_TEXT_CHROMA ? o->text_chroma : .10;
    const uint32_t background = set & ARGAND_WINDOW_PALETTE_SET_BACKGROUND ? packed(o->background) : 0x101319u;
    const uint32_t ink = set & ARGAND_WINDOW_PALETTE_SET_INK ? packed(o->ink) : 0xdfd8ccu;
    if (!within(lightness, 0, 1) || !within(chroma_cap, 0, .4) || !within(brightness, 0, 1) || !within(o->hue_offset, -3600, 3600) ||
        !within(feather, 0, 1) || !within(text_lightness, 0, 1) || !within(text_chroma, 0, .4))
        return ARGAND_RESULT_OUT_OF_RANGE;
    for (size_t i = 0; i < o->weight_count; ++i)
        if (!(o->weights[i] > 0) || !within(o->weights[i], 0, 1000)) return ARGAND_RESULT_OUT_OF_RANGE;
    const uint32_t count = o->color_count ? (uint32_t)o->color_count : 5;
    Lch stops[ARGAND_WINDOW_PALETTE_STOPS];
    double weights[ARGAND_WINDOW_PALETTE_STOPS], cumulative[ARGAND_WINDOW_PALETTE_STOPS + 1], total = 0.0;
    for (uint32_t i = 0; i < count; ++i) {
        stops[i] = to_oklch(o->color_count ? packed(o->colors[i]) : stock_stops[i]);
        weights[i] = i < o->weight_count ? o->weights[i] : 1.0;
        cumulative[i] = total;
        total += weights[i];
    }
    cumulative[count] = total;
    const double paper = to_oklch(background).lightness;
    for (uint32_t i = 0; i < ARGAND_WINDOW_PALETTE_RAMP; ++i) {
        const double position = ((double)i / 2048) * total;
        uint32_t index = 0;
        while (index + 1u < count && cumulative[index + 1u] <= position) ++index;
        const Lch a = stops[index], b = stops[(index + 1u) % count];
        double fraction = (position - cumulative[index]) / weights[index];
        if (feather == 0.0) fraction = 0.0;
        else {
            const double t = clamp((fraction - (1.0 - feather) / 2.0) / feather, 0.0, 1.0);
            fraction = t * t * (3.0 - 2.0 * t);
        }
        double h1 = a.hue, h2 = b.hue;
        if (a.chroma < .005) h1 = h2;
        if (b.chroma < .005) h2 = h1;
        const double delta = positive_modulo(h2 - h1 + 540.0, 360.0) - 180.0;
        const double hue = h1 + delta * fraction + o->hue_offset;
        const double l = lock ? lightness : a.lightness * (1.0 - fraction) + b.lightness * fraction;
        double chroma = a.chroma * (1.0 - fraction) + b.chroma * fraction + .025;
        chroma = chroma < chroma_cap ? chroma : chroma_cap;
        const double mixed_l = clamp(paper + (l - paper) * brightness, 0.0, 1.0);
        const double mixed_c = clamp(chroma * brightness, 0.0, .4);
        out->ramp[i] = rgb(wheel_oklch((int32_t)floor_number(mixed_l * 1000.0 + .5), (int32_t)floor_number(mixed_c * 10000.0 + .5),
                                       (int32_t)floor_number(hue * 1000.0 + .5)));
    }
    const int32_t tl = (int32_t)floor_number(text_lightness * 1000.0 + .5);
    const int32_t tc = (int32_t)floor_number(text_chroma * 10000.0 + .5);
    for (uint32_t hue = 0; hue < ARGAND_WINDOW_PALETTE_WHEEL; ++hue) out->wheel[hue] = rgb(wheel_oklch(tl, tc, (int32_t)(hue * 1000u)));
    out->stop_total = total;
    out->background = rgb(background);
    out->ink = rgb(ink);
    return ARGAND_RESULT_OK;
}

static uint32_t color_at(const ArgandWindowPalette *p, double phase)
{
    double fraction = phase / p->stop_total;
    fraction -= floor_number(fraction);
    uint32_t index = (uint32_t)floor_number(fraction * 2048);
    if (index >= 2048) index = 2047;
    return packed(p->ramp[index]);
}

static uint32_t ink_at(const ArgandWindowPalette *p, double hue)
{
    const double rounded = hue >= 9007199254740992.0 || hue <= -9007199254740992.0 ? hue : floor_number(hue + .5);
    int64_t index = (int64_t)rounded % 360;
    if (index < 0) index += 360;
    return packed(p->wheel[index]);
}

ArgandResult argand_window_palette_color_at(const ArgandWindowPalette *palette, double phase, ArgandRgba *out)
{
    if (!palette || !out || !isfinite(phase) || !(palette->stop_total > 0) || !(absolute(phase / palette->stop_total) < 9007199254740992.0))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = rgb(color_at(palette, phase));
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_palette_ink(const ArgandWindowPalette *palette, double hue_degrees, ArgandRgba *out)
{
    if (!palette || !out || !within(hue_degrees, -9.2e18, 9.2e18)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = rgb(ink_at(palette, hue_degrees));
    return ARGAND_RESULT_OK;
}

/* ---- the backgrounds ---- */

static const ArgandNameInfo styles[] = {
    {"linear", "A straight gradient across the screen at the gradient angle."},
    {"double-axis", "A gradient turned on two axes, tilting in depth as it turns."},
    {"wave", "A gradient rippled by a slow sine across it."},
    {"plasma", "Four interfering sines, rings among them, drifting as plasma."},
    {"caustics", "Bright folded bands like light through water."},
    {"vortex", "A spiral turning around the pivot."},
    {"contours", "Broad crossing swells read as contour bands."},
    {"aurora", "Curtains hanging across the screen, rippling along their length."},
    {"woven", "A fine crossed weave of two sines."},
    {"moire", "Two close line gratings beating into moire."},
    {"tunnel", "Rings receding into a tunnel at the pivot, twisting slowly."},
    {"diamond", "Concentric diamonds around the pivot."},
    {"bilinear", "A saddle of two axes multiplied together."},
    {"checker", "A soft checkerboard of crossed sines."},
    {"warp", "Slow rings at the pivot, the field of a starfield flight."},
};
enum { STYLE_COUNT = sizeof styles / sizeof *styles, WARP = 14 };

struct ArgandWindowBackground {
    ArgandAllocator allocator;
    size_t bytes;
    int style;
    ArgandWindowBackgroundOptions o;    /* Stock values resolved; palette points at the copy. */
    ArgandWindowPalette palette;
    ArgandTimeUs now_us;
    ArgandSubcellPaint paint;
    char star[4];
};

size_t argand_window_background_count(void) { return STYLE_COUNT; }

ArgandResult argand_window_background_info(size_t index, ArgandNameInfo *out)
{
    if (!out || index >= STYLE_COUNT) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = styles[index];
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_background_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < STYLE_COUNT; i++)
        if (!strcmp(styles[i].name, name)) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

static double angle(double y, double x)
{
    if (!x && !y) return 0;
    const double ax = absolute(x), ay = absolute(y);
    double a = ax >= ay ? atan_small(ay / ax) : PI / 2 - atan_small(ax / ay);
    if (x < 0) a = PI - a;
    return y < 0 ? -a : a;
}

static double logarithm(double x)
{
    int e = 0;
    while (x < .75) { x *= 2; e--; }
    while (x > 1.5) { x *= .5; e++; }
    const double y = (x - 1) / (x + 1), q = y * y;
    double t = y, sum = y;
    for (int k = 3; k < 65; k += 2) { t *= q; sum += t / k; }
    return 2 * sum + e * .693147180559945309417;
}

static double fract(double x) { return x - floor_of(x); }

/* The series sine and cosine as values, so a variant can replace them. */
static double series_sine(double radians) { return argand_series_sin(radians); }
static double series_cosine(double radians) { return argand_series_cos(radians); }

static double field(const ArgandWindowBackground *b, double nx, double ny, ArgandTimeUs now)
{
    const ArgandWindowBackgroundOptions *o = &b->o;
    const bool bundled = o->variant == ARGAND_WINDOW_BACKGROUND_OBSERVATORY;
    double (*const sine)(double) = bundled ? argand_sin : series_sine;
    double (*const cosine)(double) = bundled ? argand_cos : series_cosine;
    const double dt = (double)(now / 1000) / 1000.0, t = (0 + dt * 1000) / 1000;
    const double a = (o->gradient_angle + 0 + dt * o->rotation_speed) * PI / 180;
    const double c = (o->axis_pitch + 0 + dt * o->second_axis_speed) * PI / 180;
    const double x = nx - o->pivot_x, y = ny - o->pivot_y;
    const double xr = x * cosine(a) - y * sine(a), yr = x * sine(a) + y * cosine(a);
    const double z = yr * sine(c), v = yr * cosine(c), r = argand_newton_sqrt(xr * xr + v * v), ang = angle(v, xr);
    double p = xr;
    switch (b->style) {
    case 0: p = nx * cosine(o->gradient_angle * PI / 180) + ny * sine(o->gradient_angle * PI / 180); break;
    case 1: p = xr + z * .6; break;
    case 2: p = xr + sine(v * 8 + t * .5) * .16; break;
    case 3: p = (sine(xr * 6 + t * .4) + sine(v * 8 - t * .6) + sine((xr + v) * 5 + t * .3) +
                 sine(r * 9 - t * .4)) * .18; break;
    case 4: p = absolute(sine(xr * 8 + t * .23) + sine(v * 10 - t * .36)) * .22 +
                sine((xr + v) * 12 + t * .5) * .1; break;
    case 5: p = r * .6 + sine(ang * 3 + r * 14 - t * .9) * .22; break;
    case 6: p = sine(xr * 3 + t * .17) * .3 + sine(v * 4 - t * .21) * .3; break;
    case 7: p = v + .2 * sine(xr * 6 + t * .3) + .08 * sine(xr * 17 - t * .6); break;
    case 8: p = sine(xr * 18 + t * .4) * cosine(v * 15 - t * .3) * .3; break;
    case 9: p = (sine(xr * 25 + t * .2) + sine((xr * cosine(c) - v * sine(c)) * 26 - t * .15)) * .17; break;
    /* The twist goes out and back once round, by as much as .06 a radian came to: a twist that only grows leaves a seam where
     * the angle starts again, since the colours repeat after the whole palette and not after one of them. */
    case 10: p = -logarithm(r > .025 ? r : .025) * .3 + sine(ang) * .19; break;
    case 11: p = absolute(xr) + absolute(v); break;
    case 12: p = xr * v * 2 + xr * .4 + v * .6; break;
    case 13: p = sine(xr * 12) * sine(v * 12); break;
    case 14: p = r * .5 + sine(ang * 3 + t * .12) * .07; break;
    }
    return (p + 0 + dt * o->gradient_speed + o->gradient_phase) / o->gradient_screens;
}

ArgandResult argand_window_background_field(const ArgandWindowBackground *background, double nx, double ny, ArgandTimeUs time, double *out)
{
    if (!background || !out || !isfinite(nx) || !isfinite(ny)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = field(background, nx, ny, time);
    return ARGAND_RESULT_OK;
}

const ArgandWindowPalette *argand_window_background_palette(const ArgandWindowBackground *background)
{
    return background ? &background->palette : NULL;
}

size_t argand_window_background_size_(void) { return sizeof(ArgandWindowBackground); }

ArgandWindowBackgroundVariant argand_window_background_variant_(const ArgandWindowBackground *background) { return background->o.variant; }

ArgandResult argand_window_background_init_(void *memory, const char *name, const ArgandWindowBackgroundOptions *given)
{
    size_t index;
    if (!memory) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult r = argand_window_background_find(name, &index);
    if (r) return r;
    static const ArgandWindowBackgroundOptions zero = {0};
    ArgandWindowBackgroundOptions o = given ? *given : zero;
    const uint32_t set = o.set;
    const ArgandGlyphStyle sampling = argand_glyph_style_or(o.sampling, ARGAND_GLYPHS_HALF_BLOCK);
    const bool drawn = sampling == ARGAND_GLYPHS_HALF_BLOCK || sampling == ARGAND_GLYPHS_HALF_COLUMNS || sampling == ARGAND_GLYPHS_BRAILLE ||
                       sampling == ARGAND_GLYPHS_CELL || (sampling >= ARGAND_GLYPHS_QUADRANT && sampling <= ARGAND_GLYPHS_WEDGE) || sampling == ARGAND_GLYPHS_FINEST;
    if ((set & ~0x1ffu) || !drawn || (unsigned)o.stars > ARGAND_WINDOW_BACKGROUND_NO_STARS ||
        (unsigned)o.variant > ARGAND_WINDOW_BACKGROUND_OBSERVATORY || (unsigned)o.cell_ink > ARGAND_WINDOW_BACKGROUND_CELL_MATCH)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!(set & ARGAND_WINDOW_BACKGROUND_SET_SCREENS)) o.gradient_screens = .75;
    if (!(set & ARGAND_WINDOW_BACKGROUND_SET_ANGLE)) o.gradient_angle = -18;
    if (!(set & ARGAND_WINDOW_BACKGROUND_SET_SPEED)) o.gradient_speed = .06;
    if (!(set & ARGAND_WINDOW_BACKGROUND_SET_PIVOT_X)) o.pivot_x = .5;
    if (!(set & ARGAND_WINDOW_BACKGROUND_SET_PIVOT_Y)) o.pivot_y = .5;
    if (!(set & ARGAND_WINDOW_BACKGROUND_SET_AXIS_PITCH)) o.axis_pitch = 20;
    if (!(set & ARGAND_WINDOW_BACKGROUND_SET_ROTATION)) o.rotation_speed = 4;
    if (!(set & ARGAND_WINDOW_BACKGROUND_SET_SECOND_AXIS)) o.second_axis_speed = 2;
    if (!(set & ARGAND_WINDOW_BACKGROUND_SET_STAR_DENSITY)) o.star_density = .035;
    if (!within(o.gradient_screens, .01, 100) || !within(o.gradient_speed, -100, 100) || !within(o.pivot_x, -10, 10) ||
        !within(o.pivot_y, -10, 10) || !within(o.star_density, 0, 1) || !within(o.gradient_angle, -1e6, 1e6) ||
        !within(o.gradient_phase, -1e6, 1e6) || !within(o.axis_pitch, -1e6, 1e6) || !within(o.rotation_speed, -1e6, 1e6) ||
        !within(o.second_axis_speed, -1e6, 1e6))
        return ARGAND_RESULT_OUT_OF_RANGE;
    if (o.palette && !(o.palette->stop_total > 0 && isfinite(o.palette->stop_total))) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandWindowBackground *b = memory;
    memset(b, 0, sizeof *b);
    if (o.palette) b->palette = *o.palette;
    else if ((r = argand_window_palette_prepare(NULL, &b->palette))) return r;
    o.palette = &b->palette;
    b->o = o;
    b->style = (int)index;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_window_background_create(const ArgandAllocator *allocator, const char *name, const ArgandWindowBackgroundOptions *given,
                                             ArgandWindowBackground **out)
{
    ArgandAllocator a;
    if (!out || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    ArgandWindowBackground *b = argand_allocate(&a, sizeof *b, 8);
    if (!b) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandResult r = argand_window_background_init_(b, name, given);
    if (r) { argand_release(&a, b, sizeof *b, 8); return r; }
    b->allocator = a;
    b->bytes = sizeof *b;
    *out = b;
    return ARGAND_RESULT_OK;
}

void argand_window_background_destroy(ArgandWindowBackground *background)
{
    if (!background || !background->bytes) return;
    const ArgandAllocator a = background->allocator;
    argand_release(&a, background, background->bytes, 8);
}

static ArgandResult sample(void *context, const ArgandSubcellQuery *q, ArgandRgba *color, double *level)
{
    const ArgandWindowBackground *b = context;
    const double f = field(b, q->position.x / q->size.columns, q->position.y / q->size.rows, b->now_us);
    *color = rgb(color_at(&b->palette, f));
    *level = fract(f);
    return ARGAND_RESULT_OK;
}

static ArgandResult threshold(void *context, ArgandCellPoint cell, unsigned dot, double *out)
{
    (void)context;
    *out = (argand_hash32((uint32_t)cell.x * 33 + (uint32_t)cell.y * 977 + dot * 71) % 997) / 997.0;
    return ARGAND_RESULT_OK;
}

static const uint32_t star_glyphs[12] = {46, 0xb7, 0x2219, 0x22c5, 0x2801, 0x2802, 0x2804, 0x2840, 0x2808, 0x2810, 0x2820, 0x2880};

static size_t encode(uint32_t c, char out[4])
{
    if (c < 0x80) { out[0] = (char)c; return 1; }
    if (c < 0x800) { out[0] = (char)(0xc0 | (c >> 6)); out[1] = (char)(0x80 | (c & 63)); return 2; }
    out[0] = (char)(0xe0 | (c >> 12)); out[1] = (char)(0x80 | ((c >> 6) & 63)); out[2] = (char)(0x80 | (c & 63));
    return 3;
}

static uint32_t mix(uint32_t a, uint32_t b, double amount, ArgandMixRounding rounding)
{
    const ArgandMixRules rules = {.rounding = rounding, .flatten = ARGAND_FLATTEN_STOCK, .scale = 0};
    return packed(argand_rgba_mix(rgb(a), rgb(b), amount, &rules));
}

static uint32_t decode(ArgandByteView g)
{
    const unsigned char *b = (const unsigned char *)g.data;
    if (!g.count) return 32;
    if (g.count == 1) return b[0];
    if (g.count == 2) return ((b[0] & 31u) << 6) | (b[1] & 63u);
    if (g.count == 3) return ((b[0] & 15u) << 12) | ((b[1] & 63u) << 6) | (b[2] & 63u);
    return ((b[0] & 7u) << 18) | ((b[1] & 63u) << 12) | ((b[2] & 63u) << 6) | (b[3] & 63u);
}


ArgandResult argand_window_background_shade(void *context, const ArgandShadeSample *s, ArgandShadeCell *out, bool *keep)
{
    ArgandWindowBackground *b = context;
    if (!b || !s || !out || !keep) return ARGAND_RESULT_INVALID_ARGUMENT;
    b->now_us = s->now;
    b->paint = (ArgandSubcellPaint){.layout = argand_glyph_style_or(b->o.sampling, ARGAND_GLYPHS_HALF_BLOCK), .sample = sample, .sample_context = b, .threshold = threshold,
                                    .ink = b->palette.ink, .paper = b->palette.background};
    const ArgandGlyphStyle layout = argand_glyph_style_or(s->glyphs, b->paint.layout);
    ArgandResult result = argand_shade_subcells(&b->paint, s, out, keep);
    if (result == ARGAND_RESULT_OK && layout == ARGAND_GLYPHS_CELL && b->o.cell_ink == ARGAND_WINDOW_BACKGROUND_CELL_MATCH)
        out->style.foreground = out->style.background;
    if (result != ARGAND_RESULT_OK || b->style == WARP || b->o.stars == ARGAND_WINDOW_BACKGROUND_NO_STARS) return result;
    const bool bundled = b->o.variant == ARGAND_WINDOW_BACKGROUND_OBSERVATORY;
    /* Twinkling stars: a hashed few cells fade in and out on their own period. */
    const uint32_t x = (uint32_t)s->position.x, y = (uint32_t)s->position.y;
    const uint32_t n = argand_hash32(41041u ^ x * 1973u ^ y * 9277u);
    if (n / 4294967296.0 > b->o.star_density) return ARGAND_RESULT_OK;
    const double ms = (double)(b->now_us / 1000) / 1000.0 * 1000;
    const uint32_t period = 2600 + n % 5800;
    const double phase = fract((ms + n % period) / period);
    double sine = bundled ? argand_sin(phase * PI) : argand_series_sin(phase * PI);
    if (sine < 0) sine = 0;
    double alpha = sine * sine;
    alpha *= alpha;
    alpha *= alpha;
    alpha *= bundled ? .65 : .7;
    const bool upper = out->glyph.count == 3 && (unsigned char)out->glyph.data[2] == 0x80 && (unsigned char)out->glyph.data[1] == 0x96;
    const bool left = out->glyph.count == 3 && (unsigned char)out->glyph.data[1] == 0x96 && (unsigned char)out->glyph.data[2] == 0x8c;
    double share = 0;
    const bool fitted = argand_glyphs_fitted(layout) && argand_cell_glyph_share(decode(out->glyph), &share);
    const uint32_t bg = fitted ? mix(packed(out->style.background), packed(out->style.foreground), share, ARGAND_MIX_ROUND_WEIGHTED) : upper || left ? mix(packed(out->style.foreground), packed(out->style.background), .5, ARGAND_MIX_ROUND_WEIGHTED)
                                      : packed(out->style.background);
    const uint32_t fg = mix(bg, ink_at(&b->palette, n % 360), alpha, ARGAND_MIX_ROUND_WEIGHTED);
    *out = (ArgandShadeCell){.glyph = {b->star, encode(star_glyphs[n % 12], b->star)}, .columns = 1, .style = {.foreground = rgb(fg), .background = rgb(bg)}};
    return ARGAND_RESULT_OK;
}

/* ---- glass ---- */

/* The colour a cell reads as: half blocks average, braille weighs by its
 * dots, a full block is its ink. */
static uint32_t flattened(uint32_t glyph, uint32_t fg, uint32_t bg)
{
    if (glyph == 0x2588) return fg;
    if (glyph == 0x2580 || glyph == 0x2584) return mix(bg, fg, .5, ARGAND_MIX_ROUND_NEAREST);
    if (glyph >= 0x2800 && glyph <= 0x28ff) {
        unsigned bits = glyph - 0x2800, n = 0;
        for (; bits; bits >>= 1) n += bits & 1;
        return mix(bg, fg, n / 8.0, ARGAND_MIX_ROUND_NEAREST);
    }
    double share;
    return glyph >= 0x1cd00 && argand_cell_glyph_share(glyph, &share) ? mix(bg, fg, share, ARGAND_MIX_ROUND_NEAREST) : bg;
}

ArgandResult argand_window_glass_shade(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    const ArgandWindowGlass *g = context;
    (void)keep;
    if (!g || !sample || !out || !within(g->alpha, 0, 1) || (g->line_count && (!g->lines || !g->ink)))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t color = packed(g->color);
    const uint32_t below = decode(sample->below.glyph);
    uint32_t fg = packed(sample->below.style.foreground);
    const uint32_t bg = mix(packed(sample->below.style.background), color, g->alpha, ARGAND_MIX_ROUND_NEAREST);
    double share;
    if (below == 0x2580 || below == 0x2584 || (below >= 0x2800 && below <= 0x28ff) || (below >= 0x1cd00 && argand_cell_glyph_share(below, &share))) fg = mix(fg, color, g->alpha, ARGAND_MIX_ROUND_NEAREST);
    const uint32_t flat = flattened(below, fg, bg);
    const int32_t row = sample->position.y, column = sample->position.x - g->indent;
    const ArgandByteView line = row >= 0 && (size_t)row < g->line_count ? g->lines[row] : (ArgandByteView){NULL, 0};
    if (line.data && column >= 0 && column < (int32_t)line.count && column < (int32_t)sample->size.columns - 2 * g->indent) {
        *out = (ArgandShadeCell){.glyph = {line.data + column, 1}, .columns = 1, .style = {.foreground = rgb(packed(g->ink[row])), .background = rgb(flat)}};
    } else {
        *out = (ArgandShadeCell){.glyph = {" ", 1}, .columns = 1, .style = {.foreground = rgb(flat), .background = rgb(flat)}};
    }
    return ARGAND_RESULT_OK;
}
