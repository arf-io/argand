/* Pattern materials: the integer pattern field, its palette, the ArgandPaint
 * samplers over it, and the 24 stock materials. */
#include <argand/pattern_material.h>

#include <math.h>
#include <string.h>

#include "prompt_material_sine.inc"

/* ---- integer helpers ---- */

static int32_t clamp32(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t mod_phase(int64_t value, int32_t divisor)
{
    const int64_t r = value % divisor;
    return (int32_t)(r < 0 ? r + divisor : r);
}
static uint64_t abs64(int64_t value) { return value < 0 ? (uint64_t)(-(value + 1)) + 1 : (uint64_t)value; }
static int32_t sin_phase(int64_t phase) { return SINE[mod_phase(phase, 1024)]; }

static uint64_t isqrt(uint64_t n)
{
    uint64_t result = 0, bit = UINT64_C(1) << 62;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= result + bit) { n -= result + bit; result = (result >> 1) + bit; }
        else result >>= 1;
        bit >>= 2;
    }
    return result;
}
static uint64_t square_sat(int64_t v) { const uint64_t m = abs64(v); return m > UINT32_MAX ? UINT64_MAX : m * m; }
static uint64_t distance_q8(int64_t x, int64_t y)
{
    const uint64_t xx = square_sat(x), yy = square_sat(y);
    return xx > UINT64_MAX - yy ? UINT32_MAX : isqrt(xx + yy);
}

static uint32_t rgb(int32_t r, int32_t g, int32_t b)
{
    return (uint32_t)clamp32(r, 0, 255) << 16 | (uint32_t)clamp32(g, 0, 255) << 8 | (uint32_t)clamp32(b, 0, 255);
}
static int32_t red(uint32_t c) { return (int32_t)((c >> 16) & 255); }
static int32_t green(uint32_t c) { return (int32_t)((c >> 8) & 255); }
static int32_t blue(uint32_t c) { return (int32_t)(c & 255); }
static uint32_t packed(ArgandRgba c) { return (uint32_t)c.red << 16 | (uint32_t)c.green << 8 | c.blue; }
static ArgandRgba unpacked(uint32_t c) { return (ArgandRgba){(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, 255}; }

static uint32_t mix_rgb(uint32_t a, uint32_t b, int32_t p)
{
    p = clamp32(p, 0, 1000);
    return rgb(red(a) + (red(b) - red(a)) * p / 1000, green(a) + (green(b) - green(a)) * p / 1000,
               blue(a) + (blue(b) - blue(a)) * p / 1000);
}
static int32_t smooth(int32_t p)
{
    p = clamp32(p, 0, 1000);
    return (int32_t)(((int64_t)p * p * (3000 - 2 * p)) / 1000000);
}
static uint32_t saturate(uint32_t c, int32_t amount)
{
    const int32_t l = (2126 * red(c) + 7152 * green(c) + 722 * blue(c)) / 10000;
    return rgb(l + (red(c) - l) * amount / 1000, l + (green(c) - l) * amount / 1000, l + (blue(c) - l) * amount / 1000);
}
static uint32_t hsv(int64_t hue, int32_t saturation, int32_t value)
{
    const int32_t h = mod_phase(hue, 360), c = value * saturation / 1000, within = h % 120;
    const int32_t x = c * (60 - (within > 60 ? within - 60 : 60 - within)) / 60, m = value - c;
    int32_t r = 0, g = 0, b = 0;
    switch (h / 60) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
    }
    return rgb((r + m) * 255 / 1000, (g + m) * 255 / 1000, (b + m) * 255 / 1000);
}
static int32_t decay(int32_t value, int32_t factor, uint32_t distance)
{
    if (distance > 256) distance = 256;
    for (uint32_t i = 0; i < distance; ++i) value = value * factor / 1000;
    return value;
}

/* ---- the record ---- */

ArgandPatternMaterial argand_pattern_material_defaults(void)
{
    static const ArgandRgba dusk[] = {{0x28, 0x30, 0x4f, 255}, {0x78, 0x5c, 0x89, 255}, {0x36, 0x78, 0x76, 255},
                                      {0xae, 0x73, 0x57, 255}, {0x50, 0x45, 0x65, 255}};
    ArgandPatternMaterial c;
    memset(&c, 0, sizeof c);
    c.kind = ARGAND_PATTERN_PLASMA;
    c.focus_x = 12800; c.focus_y = 4096;
    c.period_ms = 5000;
    c.saturation = 700; c.brightness = 260;
    c.speed_falloff = 500; c.saturation_falloff = 760; c.brightness_falloff = 940;
    c.aspect = 2000; c.scale = 6144;
    c.pivot_x = 12800; c.pivot_y = 4096;
    c.rotation_period_ms = 18000; c.rotation = ARGAND_PATTERN_TURN_SPIN; c.swing = 65000;
    c.base = unpacked(0x11100e);
    c.palette_count = 5;
    c.smooth = true;
    c.motion = true;
    c.wave_amplitude = 640;
    c.palette = dusk;
    return c;
}

static bool within(int64_t v, int64_t lo, int64_t hi) { return v >= lo && v <= hi; }

bool argand_pattern_material_valid(const ArgandPatternMaterial *c)
{
    const int64_t q30 = INT64_C(1) << 30;
    return c && (unsigned)c->kind <= ARGAND_PATTERN_DIAMOND && (unsigned)c->focus <= ARGAND_PATTERN_FOCUS_DIAGONAL &&
           (unsigned)c->rotation <= ARGAND_PATTERN_TURN_SWING && (unsigned)c->wrap <= ARGAND_PATTERN_WRAP_STEPS &&
           (unsigned)c->color <= ARGAND_PATTERN_COLOR_RGB_SINE && within(c->focus_x, -q30, q30) && within(c->focus_y, -q30, q30) &&
           within(c->pivot_x, -q30, q30) && within(c->pivot_y, -q30, q30) && within(c->period_ms, 1, 86400000) &&
           within(c->rotation_period_ms, 1, 86400000) && within(c->saturation, -10000, 10000) &&
           within(c->brightness, 0, 10000) && within(c->speed_falloff, 1, 1000) && within(c->saturation_falloff, 0, 1000) &&
           within(c->brightness_falloff, 0, 1000) && within(c->aspect, 0, 100000) && within(c->scale, 1, 16777216) &&
           within(c->angle, -360000000, 360000000) && within(c->swing, -360000000, 360000000) &&
           within(c->phase, -q30, q30) && within(c->hue_offset, -360000, 360000) &&
           within(c->origin_x, -(1 << 22), 1 << 22) && within(c->origin_y, -(1 << 22), 1 << 22) &&
           within(c->wave_amplitude, 0, 1000000) && c->palette_count >= 1 && c->palette;
}

/* ---- the formulas ---- */

static uint32_t palette_at(const ArgandPatternMaterial *c, int64_t phase)
{
    if (c->color == ARGAND_PATTERN_COLOR_HUE_WHEEL) return hsv(phase * 360 / 1024 + c->hue_offset, 1000, 1000);
    if (c->color == ARGAND_PATTERN_COLOR_RGB_SINE)
        return rgb((sin_phase(phase) + 1000) * 255 / 2000, (sin_phase(phase + 341) + 1000) * 255 / 2000,
                   (sin_phase(phase + 683) + 1000) * 255 / 2000);
    const int32_t count = (int32_t)c->palette_count;
    if (count == 1) return packed(c->palette[0]);
    int32_t p, index;
    if (c->wrap == ARGAND_PATTERN_WRAP_MIRROR) {
        p = mod_phase(phase, 2048);
        if (p > 1024) p = 2048 - p;
        p *= count - 1;
        index = p / 1024;
        if (index >= count - 1) return packed(c->palette[count - 1]);
    } else {
        p = mod_phase(phase, 1024) * count;
        index = p / 1024;
    }
    int32_t blend = (p % 1024) * 1000 / 1024;
    if (c->smooth) blend = smooth(blend);
    if (c->wrap == ARGAND_PATTERN_WRAP_STEPS) blend = 0;
    return mix_rgb(packed(c->palette[index]), packed(c->palette[(index + 1) % count]), blend);
}

static ArgandResult palette_through(const ArgandPatternMaterial *c, int64_t phase, uint32_t *out)
{
    if (!c->palette_hook.color) { *out = palette_at(c, phase); return ARGAND_RESULT_OK; }
    ArgandRgba color;
    const ArgandResult r = c->palette_hook.color(c->palette_hook.user, c, phase, &color);
    if (r != ARGAND_RESULT_OK) return r;
    *out = packed(color);
    return ARGAND_RESULT_OK;
}

static ArgandResult field_at(const ArgandPatternMaterial *c, uint64_t time_us, int32_t x_q8, int32_t y_q8, uint32_t *out)
{
    const uint64_t time_ms = c->motion ? time_us / 1000 : 0;
    uint64_t period = c->period_ms;
    const int64_t fx = (int64_t)x_q8 - c->focus_x, fy = (int64_t)y_q8 - c->focus_y;
    uint32_t distance = 0;
    if (c->focus == ARGAND_PATTERN_FOCUS_ROW) distance = (uint32_t)(abs64(fy) / 256);
    if (c->focus == ARGAND_PATTERN_FOCUS_COLUMN) distance = (uint32_t)(abs64(fx) / 256);
    if (c->focus == ARGAND_PATTERN_FOCUS_RADIAL) distance = (uint32_t)(distance_q8(fx, fy * c->aspect / 1000) / 256);
    if (c->focus == ARGAND_PATTERN_FOCUS_DIAGONAL) distance = (uint32_t)(abs64(fx - fy) / 362);
    for (uint32_t d = 0; d < distance && d < 64; ++d) {
        period = period * 1000 / (uint64_t)c->speed_falloff;
        if (period > 3600000000u) { period = 3600000000u; break; }
    }
    int32_t phase = (int32_t)((time_ms % period) * 1024 / period);
    if (c->reverse) phase = -phase;
    const int32_t saturation = decay(c->saturation, c->saturation_falloff, distance);
    const int32_t brightness = decay(c->brightness, c->brightness_falloff, distance);
    const int64_t dx = (int64_t)x_q8 - c->pivot_x;
    const int64_t dy = ((int64_t)y_q8 - c->pivot_y) * c->aspect / 1000;
    int32_t angle = (int32_t)((int64_t)c->angle * 1024 / 360000);
    int32_t rotation = (int32_t)((time_ms % c->rotation_period_ms) * 1024 / c->rotation_period_ms);
    if (c->reverse) rotation = -rotation;
    if (c->rotation == ARGAND_PATTERN_TURN_SPIN) angle += rotation;
    if (c->rotation == ARGAND_PATTERN_TURN_SWING) angle += (int32_t)((int64_t)sin_phase(rotation) * c->swing * 1024 / 360000000);
    const int64_t px = ((int64_t)x_q8 + (int64_t)c->origin_x * 256) * 1024 / c->scale;
    const int64_t py = ((int64_t)y_q8 + (int64_t)c->origin_y * 256) * c->aspect * 1024 / (1000 * (int64_t)c->scale);
    int64_t p = 0;
    switch (c->kind) {
    case ARGAND_PATTERN_SOLID: *out = packed(c->base); return ARGAND_RESULT_OK;
    case ARGAND_PATTERN_LINEAR: p = px; break;
    case ARGAND_PATTERN_DIAGONAL: p = (px + py) / 2; break;
    case ARGAND_PATTERN_WAVE: p = px + (int64_t)sin_phase(py + phase) * c->wave_amplitude / 1000; break;
    case ARGAND_PATTERN_ROTATING_LINEAR:
        p = (dx * sin_phase(angle + 256) + dy * sin_phase(angle)) * 1024 / (1000 * (int64_t)c->scale); break;
    case ARGAND_PATTERN_PLASMA:
        p = (sin_phase(px + phase) + sin_phase(py - phase) + sin_phase((px + py) / 2 + phase) +
             sin_phase((int64_t)distance_q8(dx, dy) * 1024 / c->scale - phase)) / 4; break;
    case ARGAND_PATTERN_CONCENTRIC: p = (int64_t)distance_q8(fx, fy * c->aspect / 1000) * 1024 / c->scale; break;
    case ARGAND_PATTERN_MOIRE: p = sin_phase(px + phase) + sin_phase(px * 103 / 100 + py / 2 - phase); break;
    case ARGAND_PATTERN_AURORA:
        p = py / 2 + (int64_t)sin_phase(px / 2 + phase) * c->wave_amplitude / 1000 + sin_phase(px * 3 - phase) / 5; break;
    case ARGAND_PATTERN_INTERFERENCE: p = (sin_phase(px + phase) + sin_phase(py - phase) + sin_phase(px - py + phase)) / 3; break;
    case ARGAND_PATTERN_CHEVRONS:
        p = (mod_phase(px, 2048) >= 1024 ? mod_phase(px, 2048) - 1024 : 1024 - mod_phase(px, 2048)) + py; break;
    case ARGAND_PATTERN_DIAMOND:
        p = ((int64_t)abs64(fx) + (int64_t)abs64(fy * c->aspect / 1000)) * 1024 / c->scale; break;
    }
    p += phase + c->phase;
    uint32_t color;
    const ArgandResult r = palette_through(c, p, &color);
    if (r != ARGAND_RESULT_OK) return r;
    *out = mix_rgb(packed(c->base), saturate(color, saturation), brightness);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_pattern_material_field(const ArgandPatternMaterial *material, uint64_t time_us, int32_t x, int32_t y,
                                           ArgandRgba *out)
{
    if (!out || !argand_pattern_material_valid(material)) return ARGAND_RESULT_INVALID_ARGUMENT;
    uint32_t c;
    const ArgandResult r = field_at(material, time_us, x, y, &c);
    if (r == ARGAND_RESULT_OK) *out = unpacked(c);
    return r;
}

ArgandResult argand_pattern_material_palette(const ArgandPatternMaterial *material, int64_t phase, ArgandRgba *out)
{
    if (!out || !argand_pattern_material_valid(material) || phase > INT64_MAX / 360 || phase < -(INT64_MAX / 360))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = unpacked(palette_at(material, phase));
    return ARGAND_RESULT_OK;
}

ArgandResult argand_pattern_material_color(const ArgandPatternMaterial *material, uint64_t time_us, int32_t x, int32_t y,
                                           ArgandRgba *out)
{
    if (!out || !argand_pattern_material_valid(material)) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (material->field.color) {
        ArgandRgba color;
        const ArgandResult r = material->field.color(material->field.user, material, time_us, x, y, &color);
        if (r == ARGAND_RESULT_OK) *out = color;
        return r;
    }
    return argand_pattern_material_field(material, time_us, x, y, out);
}

static bool q8(double v, int32_t *out)
{
    if (!(v >= -8388608.0 && v < 8388607.0)) return false;
    *out = (int32_t)floor(v * 256);
    return true;
}

static ArgandResult sample_at(const ArgandPatternMaterial *m, ArgandPaintSample sample, int32_t x, int32_t y, ArgandColor *out)
{
    ArgandRgba c;
    const ArgandResult r = argand_pattern_material_color(m, sample.motion == ARGAND_MOTION_FULL ? sample.elapsed_us : 0, x, y, &c);
    if (r == ARGAND_RESULT_OK) *out = argand_color_from_rgba((ArgandRgba){c.red, c.green, c.blue, 255});
    return r;
}

ArgandResult argand_pattern_material_paint(void *user, ArgandPaintSample sample, double index, ArgandColor *out)
{
    (void)index;
    int32_t x, y;
    if (!user || !out || !q8(floor(sample.x), &x) || !q8(floor(sample.y), &y)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return sample_at(user, sample, x, y, out);
}

ArgandResult argand_pattern_material_point_paint(void *user, ArgandPaintSample sample, double index, ArgandColor *out)
{
    (void)index;
    int32_t x, y;
    if (!user || !out || !q8(sample.x, &x) || !q8(sample.y, &y)) return ARGAND_RESULT_INVALID_ARGUMENT;
    return sample_at(user, sample, x, y, out);
}

ArgandResult argand_pattern_material_palette_paint(void *user, ArgandPaintSample sample, double index, ArgandColor *out)
{
    (void)sample;
    const ArgandPatternMaterial *m = user;
    if (!out || !argand_pattern_material_valid(m) || !(index > -4e15 && index < 4e15)) return ARGAND_RESULT_INVALID_ARGUMENT;
    uint32_t c;
    const ArgandResult r = palette_through(m, (int64_t)llround(index), &c);
    if (r == ARGAND_RESULT_OK) *out = argand_color_from_rgba(unpacked(c));
    return r;
}

/* ---- stock materials ---- */

/* A track as the stock materials author it: initial, rate, range, step,
 * period in ms, boundary, easing and seed. */
typedef struct Track { double initial, rate, min, max, step; uint32_t period_ms; ArgandPaintBoundary boundary; ArgandEasing easing; uint32_t seed; } Track;
#define FIXED(v) {(v), 0, 0, 1, 0, 1000, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 1}
#define T(i, r, lo, hi, ms, b, e, s) {(i), (r), (lo), (hi), 0, (ms), (b), (e), (s)}
/* A channel or an index a material does not use: every member named, so
 * no compiler reads the record as partly initialized. */
#define UNUSED {0, 0, 0, 0, 0, 0, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 0}

typedef struct Stock {
    const char *name, *description;
    ArgandColorSpace space;
    int channels;
    Track channel[4];
    int stop_count;
    double stops[4][3];
    Track index;
    int color_count;
    ArgandRgba colors[8];
    int pattern;                    /* a pattern kind, or -1 */
    uint32_t base;
    ArgandRgba palette[8];          /* a pattern material's base and palette */
    uint32_t palette_count;
} Stock;

#define C(h) {(uint8_t)((h) >> 16), (uint8_t)((h) >> 8), (uint8_t)(h), 255}
static const Stock STOCK[] = {
    {"oklch-hue", "OKLCH at lightness 0.76 and chroma 0.08, its hue turning 90 degrees a second.", ARGAND_COLOR_OKLCH, 3,
     {FIXED(.76), T(.08, 0, 0, .5, 1000, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 1), T(190, 90, 0, 360, 1000, ARGAND_PAINT_LOOP, ARGAND_LINEAR, 1)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
    {"oklch-breathe", "OKLCH violet whose lightness breathes between 0.45 and 0.9.", ARGAND_COLOR_OKLCH, 3,
     {T(.55, .3, .45, .9, 1000, ARGAND_PAINT_BOUNCE, ARGAND_SMOOTHER, 1), T(.12, 0, 0, .5, 1000, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 1),
      T(300, 0, 0, 360, 1000, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 1)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
    {"oklab", "OKLab at lightness 0.72 with its a axis swinging between green and red.", ARGAND_COLOR_OKLAB, 3,
     {FIXED(.72), T(-.1, .1, -.15, .15, 1000, ARGAND_PAINT_BOUNCE, ARGAND_LINEAR, 1), T(.05, 0, -.5, .5, 1000, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 1)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
    {"hsl", "HSL at saturation 0.6 and lightness 0.62, its hue turning 120 degrees a second.", ARGAND_COLOR_HSL, 3,
     {T(30, 120, 0, 360, 1000, ARGAND_PAINT_LOOP, ARGAND_LINEAR, 1), FIXED(.6), FIXED(.62)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
    {"hsv", "HSV at saturation 0.5 and value 0.9, its hue turning backward 60 degrees a second, smoothed.", ARGAND_COLOR_HSV, 3,
     {T(200, -60, 0, 360, 1000, ARGAND_PAINT_LOOP, ARGAND_SMOOTH, 1), FIXED(.5), FIXED(.9)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
    {"rgb", "sRGB whose red bounces and blue loops on a two-second ease-out.", ARGAND_COLOR_SRGB, 3,
     {T(.2, .5, 0, 1, 1000, ARGAND_PAINT_BOUNCE, ARGAND_LINEAR, 1), FIXED(.7), T(.4, .25, .2, .9, 2000, ARGAND_PAINT_LOOP, ARGAND_EASE_OUT, 1)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
    {"linear-rgb", "Linear-light RGB whose red bounces over teal.", ARGAND_COLOR_LINEAR_SRGB, 3,
     {T(.05, .3, 0, 1, 1000, ARGAND_PAINT_BOUNCE, ARGAND_LINEAR, 1), FIXED(.35), FIXED(.6)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
    {"cmyk", "CMYK whose magenta loops through its range each 3.3 seconds.", ARGAND_COLOR_CMYK, 4,
     {FIXED(.1), T(.2, .3, 0, 1, 1000, ARGAND_PAINT_LOOP, ARGAND_LINEAR, 1), FIXED(.5), FIXED(.1)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
    {"indexed", "Five neon colors stepped through twice a second.", ARGAND_COLOR_SRGB, 1,
     {T(0, 2, 0, 64, 1000, ARGAND_PAINT_LOOP, ARGAND_LINEAR, 1)},
     0, {{0}}, UNUSED, 5, {C(0x693cc7), C(0xec509d), C(0xff9966), C(0x42aebb), C(0x8c67d8)}, -1, 0, {{0}}, 0},
    {"gradient", "A loop through cyan, violet and amber in OKLCH, once every four seconds.", ARGAND_COLOR_OKLCH, 3,
     {FIXED(.7), T(.1, 0, 0, .5, 1000, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 1), T(0, 0, 0, 360, 1000, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 1)},
     3, {{.78, .12, 210}, {.7, .15, 310}, {.82, .09, 40}}, T(0, .25, 0, 1, 1000, ARGAND_PAINT_LOOP, ARGAND_LINEAR, 1),
     0, {{0}}, -1, 0, {{0}}, 0},
    {"random", "An OKLCH hue held at a seeded random level, drawing the next after three minutes.", ARGAND_COLOR_OKLCH, 3,
     {FIXED(.74), T(.1, 0, 0, .5, 1000, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 1), T(0, 2, 0, 360, 1000, ARGAND_PAINT_RANDOM, ARGAND_LINEAR, 2030)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
    {"smooth-random", "An OKLCH hue easing between seeded random levels three minutes apart.", ARGAND_COLOR_OKLCH, 3,
     {FIXED(.74), T(.1, 0, 0, .5, 1000, ARGAND_PAINT_CLAMP, ARGAND_LINEAR, 1), T(0, 2, 0, 360, 1000, ARGAND_PAINT_SMOOTH_RANDOM, ARGAND_LINEAR, 7)},
     0, {{0}}, UNUSED, 0, {{0}}, -1, 0, {{0}}, 0},
#define PATTERN(name, help, kind, base, n, ...) \
    {name, help, ARGAND_COLOR_SRGB, 0, {UNUSED, UNUSED, UNUSED, UNUSED}, 0, {{0}}, UNUSED, 0, {{0}}, kind, base, {__VA_ARGS__}, n}
    PATTERN("pattern-solid", "The flat base color, warm black.", ARGAND_PATTERN_SOLID, 0x11100e, 5,
            C(0x665d55), C(0xb6a4c4), C(0x9fb9b0), C(0xc7bca7), C(0x9cacca)),
    PATTERN("pattern-linear", "Neon bands sliding across the columns.", ARGAND_PATTERN_LINEAR, 0x100e1b, 5,
            C(0x693cc7), C(0xec509d), C(0xff9966), C(0x42aebb), C(0x8c67d8)),
    PATTERN("pattern-diagonal", "Lava colors running down a diagonal.", ARGAND_PATTERN_DIAGONAL, 0x100b0b, 5,
            C(0x240b15), C(0x741c27), C(0xc13e26), C(0xee7f2d), C(0xffca71)),
    PATTERN("pattern-wave", "Blue bands bent by a travelling sine.", ARGAND_PATTERN_WAVE, 0x0b111c, 5,
            C(0x162c58), C(0x2857a0), C(0x4288c6), C(0x8fbbde), C(0x46648c)),
    PATTERN("pattern-rotating-linear", "Rainbow bands turning about the pivot.", ARGAND_PATTERN_ROTATING_LINEAR, 0x11100e, 7,
            C(0xdc6470), C(0xe9a05c), C(0xe5ce77), C(0x78b394), C(0x71a7d7), C(0xa78acd), C(0xd38bb3)),
    PATTERN("pattern-plasma", "Four sines in velvet colors.", ARGAND_PATTERN_PLASMA, 0x111018, 5,
            C(0x31354f), C(0x655679), C(0x4e7875), C(0xa77d64), C(0x7e7096)),
    PATTERN("pattern-concentric", "Copper rings spreading from the focus.", ARGAND_PATTERN_CONCENTRIC, 0x11100e, 5,
            C(0x392824), C(0x714a38), C(0xac7050), C(0xd4a477), C(0x9c6450)),
    PATTERN("pattern-moire", "Lavender interference of two close gratings.", ARGAND_PATTERN_MOIRE, 0x121016, 4,
            C(0x51435e), C(0x857695), C(0xb4a4c6), C(0x8799b1)),
    PATTERN("pattern-aurora", "Green and violet curtains rippling down the rows.", ARGAND_PATTERN_AURORA, 0x11100e, 4,
            C(0x386865), C(0x70b793), C(0x889bc5), C(0xb790c7)),
    PATTERN("pattern-interference", "Three crossing sines in vapor pastels.", ARGAND_PATTERN_INTERFERENCE, 0x11100e, 4,
            C(0x664d95), C(0xd587c1), C(0xa5cddd), C(0x9e9ddb)),
    PATTERN("pattern-chevrons", "Primary-colored chevrons marching down.", ARGAND_PATTERN_CHEVRONS, 0x151216, 4,
            C(0xe1524a), C(0xe1be48), C(0x487ace), C(0x4dab91)),
    PATTERN("pattern-diamond", "Gold diamonds widening from the focus.", ARGAND_PATTERN_DIAMOND, 0x11100e, 5,
            C(0x453b25), C(0x8f7441), C(0xb79855), C(0xd5c493), C(0xf2dfb4)),
#undef PATTERN
};
#undef C
#undef FIXED
#undef T
enum { STOCK_COUNT = sizeof STOCK / sizeof *STOCK };

/* The stock materials' trigonometry: the 4096-step table, as sine
 * easing's cosine and as the conversion's hue. */
static const ArgandMath table = {.source = ARGAND_MATH_TABLE};

size_t argand_material_stock_count(void) { return STOCK_COUNT; }

ArgandResult argand_material_stock_info(size_t index, ArgandStockMaterialInfo *out)
{
    if (index >= STOCK_COUNT || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = (ArgandStockMaterialInfo){STOCK[index].name, STOCK[index].description, STOCK[index].pattern >= 0};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_material_stock_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < STOCK_COUNT; ++i)
        if (!strcmp(STOCK[i].name, name)) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

static ArgandPaintTrack track_of(Track t, uint32_t seed)
{
    const bool random = t.boundary == ARGAND_PAINT_RANDOM || t.boundary == ARGAND_PAINT_SMOOTH_RANDOM;
    return (ArgandPaintTrack){.initial = t.initial, .step = t.step, .rate = t.rate, .minimum = t.min, .maximum = t.max,
                              .period_us = (ArgandTimeUs)t.period_ms * 1000, .boundary = t.boundary, .easing = t.easing,
                              .seed = random && seed ? seed : t.seed, .math = &table};
}

void argand_material_stock_bind(ArgandStockMaterial *m)
{
    if (!m) return;
    m->hook.ink = &m->ink;
    if (m->ink.kind == ARGAND_PAINT_SAMPLER && m->ink.content.sampler.sample == argand_pattern_material_paint)
        m->ink.content.sampler.user = &m->pattern;
    if (m->ink.kind == ARGAND_PAINT_CHANNELS) {
        ArgandPaintChannels *c = &m->ink.content.channels;
        if (c->stop_count) c->stops = m->stops;
    }
}

ArgandPaintHook argand_material_stock_hook(ArgandStockMaterial *m)
{
    argand_material_stock_bind(m);
    return argand_material_hook(m ? &m->hook : NULL);
}

ArgandResult argand_material_stock(const char *name, const ArgandMaterialStockOptions *options, ArgandStockMaterial *out)
{
    size_t index;
    if (!out || argand_material_stock_find(name, &index) != ARGAND_RESULT_OK) return ARGAND_RESULT_INVALID_ARGUMENT;
    static const ArgandMaterialStockOptions none;
    const ArgandMaterialStockOptions *o = options ? options : &none;
    if (o->palette.count && !o->palette.colors) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Stock *s = &STOCK[index];
    ArgandStockMaterial m;
    memset(&m, 0, sizeof m);
    m.pattern = argand_pattern_material_defaults();
    ArgandRgbaConversion conversion = {.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_ENCODED, .chroma_steps = 16, .math = &table};
    m.ink.opacity = 1;
    if (s->pattern >= 0) {
        m.pattern.kind = (ArgandPattern)s->pattern;
        m.pattern.period_ms = o->period_ms ? o->period_ms : 3000;
        m.pattern.brightness = 1000;
        m.pattern.saturation = 1000;
        if (o->palette.count > UINT32_MAX) return ARGAND_RESULT_INVALID_ARGUMENT;
        m.pattern.palette_count = o->palette.count ? (uint32_t)o->palette.count : s->palette_count;
        m.pattern.palette = o->palette.count ? o->palette.colors : s->palette;
        m.pattern.base = o->base.alpha ? o->base : unpacked(s->base);
        if (!argand_pattern_material_valid(&m.pattern)) return ARGAND_RESULT_INVALID_ARGUMENT;
        m.ink.kind = ARGAND_PAINT_SAMPLER;
        m.ink.content.sampler = (ArgandPaintSampler){.sample = argand_pattern_material_paint, .user = NULL};
    } else {
        if (o->period_ms || o->base.alpha || (o->palette.count && !s->color_count))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        m.ink.kind = ARGAND_PAINT_CHANNELS;
        ArgandPaintChannels *c = &m.ink.content.channels;
        c->space = s->space;
        for (int k = 0; k < s->channels; ++k) c->channel[k] = track_of(s->channel[k], o->seed);
        if (s->stop_count) {
            for (int i = 0; i < s->stop_count; ++i)
                m.stops[i] = (ArgandColor){.space = s->space, .channel = {s->stops[i][0], s->stops[i][1], s->stops[i][2], 0}, .alpha = 1};
            c->stop_count = (size_t)s->stop_count;
            c->stop_position = track_of(s->index, o->seed);
        }
        if (s->color_count) {
            c->palette = o->palette.count ? o->palette : (ArgandPaletteView){.colors = s->colors, .count = (size_t)s->color_count};
        }
        /* OKLab, OKLCH and linear light round to the nearest byte in linear light. */
        if (s->space == ARGAND_COLOR_OKLCH || s->space == ARGAND_COLOR_OKLAB || s->space == ARGAND_COLOR_LINEAR_SRGB)
            conversion.rounding = ARGAND_QUANTIZE_LINEAR;
    }
    m.hook.conversion = conversion;
    *out = m;
    argand_material_stock_bind(out);
    return ARGAND_RESULT_OK;
}
