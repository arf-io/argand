/* The six sky fields and the study and source starfields as backdrop
 * layers. Every operation rounds separately; sines are argand_table_sin, roots
 * argand_newton_sqrt, the source star's length and exposure argand_hypot and argand_exp,
 * colors the fixed OKLCH conversions of <argand/color.h> and
 * argand_text_transition_wheel, so frames are the same on every platform. */
#include <argand/sky.h>

#include <argand/color.h>
#include <argand/numeric.h>
#include <argand/text_transition.h>
#include <argand/weather.h>

#include <math.h>
#include <string.h>

#include "allocator.h"
#include "canvas_internal.h"
#include "sky_internal.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

static const ArgandNameInfo fields[] = {
    {"solid", "The background, flat."},
    {"linear", "A slow sweep of the palette across the screen."},
    {"plasma", "Four drifting sines and rings interfering as plasma."},
    {"wave", "Two crossing waves rolling in opposite directions."},
    {"caustic", "Folded bright bands like light through water."},
    {"contours", "Rings around the top-left corner drifting outward."},
    {"haze", "Clouds of deep colour with clear sky between them, turning through every hue."},
};
enum { HAZE = 6 };
enum { FIELD_COUNT = sizeof fields / sizeof *fields };

struct ArgandSky {
    ArgandAllocator allocator;
    size_t bytes;
    int style;
    ArgandSkyOptions o;             /* Stock values resolved. */
    uint32_t background;
    ArgandRgba wheel[360];          /* Source stars: the ink wheel. */
    ArgandTimeUs palette_time;
    bool palette_ready;
    uint32_t palette[256];
    /* The haze: for each whole degree of hue, its colour at 33 levels,
     * made on first use, and the background in OKLab. */
    ArgandRgba ramp[360][33];
    uint8_t ramp_ready[360];
    float paper[3];
};

static ArgandRgba rgb(uint32_t v) { return (ArgandRgba){(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, 255}; }
static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static bool within(double v, double lo, double hi) { return isfinite(v) && v >= lo && v <= hi; }

static double floor_of(double x)
{
    const int64_t i = (int64_t)x;
    return (double)i - (x < (double)i);
}

/* Per channel a + (b - a) * t, t clamped to [0, 1], rounded half up. */
static uint32_t mix(uint32_t a, uint32_t b, double t)
{
    t = clamp(t, 0, 1);
    uint32_t o = 0;
    for (int k = 0; k < 3; k++) {
        const int shift = k * 8;
        const double x = (a >> shift) & 255, y = (b >> shift) & 255;
        o |= (uint32_t)(x + (y - x) * t + .5) << shift;
    }
    return o;
}

/* OKLCH in millionths of lightness and chroma and thousandths of a degree
 * (table sine), chroma reduced into sRGB by 16 bisection steps and quantized
 * in linear light. */
static uint32_t oklch(int32_t l, int32_t c, int32_t h)
{
    if (l < 0 || l > 1000000 || c < 0 || c > 500000 || h < -36000000 || h > 36000000) return 0xffffffffu;
    if (!l) return 0;
    if (l == 1000000) return 0xffffffu;
    ArgandRgba out = {0, 0, 0, 255};
    const ArgandColor in = {.space = ARGAND_COLOR_OKLAB, .channel = {l / 1e6, c / 1e6 * argand_table_cos(h / 1000.0), c / 1e6 * argand_table_sin(h / 1000.0), 0},
                            .alpha = 1};
    if (argand_color_to_rgba_with(in, (ArgandRgbaConversion){.gamut = ARGAND_GAMUT_REDUCE_CHROMA, .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 16}, &out))
        return 0;
    return (uint32_t)out.red << 16 | (uint32_t)out.green << 8 | out.blue;
}

static double ease(double p) { p = clamp(p, 0, 1); return p * p * (3 - 2 * p); }

static double lattice_random(uint32_t s, uint32_t i, uint32_t p)
{
    return (argand_hash32(s ^ (i * 0x9e3779b9u) ^ (p * 0x85ebca6bu)) >> 8) / 16777216.0;
}

static double source_unit(uint32_t seed, uint32_t index) { return argand_hash32(seed ^ ((index + 1) * 0x9e3779b1u)) / 4294967296.0; }

/* ---- enumeration and creation ---- */

size_t argand_sky_count(void) { return FIELD_COUNT; }

ArgandResult argand_sky_info(size_t index, ArgandNameInfo *out)
{
    if (!out || index >= FIELD_COUNT) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = fields[index];
    return ARGAND_RESULT_OK;
}

ArgandResult argand_sky_find(const char *name, size_t *index)
{
    if (!name || !index) return ARGAND_RESULT_INVALID_ARGUMENT;
    for (size_t i = 0; i < FIELD_COUNT; i++)
        if (!strcmp(fields[i].name, name)) { *index = i; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_INVALID_ARGUMENT;
}

size_t argand_sky_size_(void) { return sizeof(ArgandSky); }

ArgandResult argand_sky_init_(void *memory, const char *name, const ArgandSkyOptions *given)
{
    size_t index;
    if (!memory) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandResult r = argand_sky_find(name, &index);
    if (r) return r;
    static const ArgandSkyOptions zero = {0};
    ArgandSkyOptions o = given ? *given : zero;
    const uint32_t set = o.set;
    if ((set & ~0xfffffu) || (unsigned)o.stars > ARGAND_SKY_SOURCE_STARS || !argand_sampling_valid(o.sampling))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!(set & ARGAND_SKY_SET_BACKGROUND)) o.background = rgb(0x111018);
    if (!(set & ARGAND_SKY_SET_SAMPLING)) o.sampling = ARGAND_GLYPHS_HYBRID;
    if (!(set & ARGAND_SKY_SET_SEED)) o.seed = 2030;
    if (!(set & ARGAND_SKY_SET_STAR_COUNT)) o.star_count = 150;
    if (!(set & ARGAND_SKY_SET_STAR_FAR)) o.star_far = 150;
    if (!(set & ARGAND_SKY_SET_DENSITY)) o.density = 9;
    if (!(set & ARGAND_SKY_SET_RADIUS)) o.radius = 280;
    if (!(set & ARGAND_SKY_SET_EXPOSURE)) o.exposure = 6500;
    if (!(set & ARGAND_SKY_SET_TRAIL)) o.trail_ms = 100;
    if (!(set & ARGAND_SKY_SET_TEXT_LIGHTNESS)) o.text_lightness = .83;
    if (!(set & ARGAND_SKY_SET_TEXT_CHROMA)) o.text_chroma = .1;
    if (!(set & ARGAND_SKY_SET_HAZE_DEPTH)) o.haze_depth = .6;
    if (!(set & ARGAND_SKY_SET_HAZE_TURN)) o.haze_turn_s = 90;
    if (!(set & ARGAND_SKY_SET_HAZE_SCALE)) o.haze_scale = 1;
    if (!(set & ARGAND_SKY_SET_HAZE_LIGHTNESS)) o.haze_lightness = .47;
    if (!(set & ARGAND_SKY_SET_HAZE_CHROMA)) o.haze_chroma = .19;
    if (!(set & ARGAND_SKY_SET_HAZE_HEADING)) o.haze_heading = 0;
    if (!(set & ARGAND_SKY_SET_HAZE_ENERGY)) o.haze_energy = 1;
    if (!(set & ARGAND_SKY_SET_HAZE_HUE)) o.haze_hue = 0;
    if (!(set & ARGAND_SKY_SET_HAZE_RANGE)) o.haze_range = 360;
    if (o.star_count > 1000000 || !within(o.star_far, 1, 100000) || o.density < 1 || o.density > 1024 ||
        !within(o.radius, 1, 100000) || !within(o.exposure, 0, 1e9) || !within(o.trail_ms, 0, 10000) ||
        !within(o.text_lightness, 0, 1) || !within(o.text_chroma, 0, .4) || o.viewport.columns > (1u << 20) ||
        o.viewport.rows > (1u << 20) || !within(o.haze_depth, 0, 1) || !within(o.haze_turn_s, 1, 86400) ||
        !within(o.haze_scale, .05, 20) || !within(o.haze_lightness, 0, 1) || !within(o.haze_chroma, 0, .4) ||
        !within(o.haze_heading, -3600, 3600) || !within(o.haze_energy, 0, 1) ||
        !within(o.haze_hue, -360, 360) || !within(o.haze_range, 0, 360))
        return ARGAND_RESULT_OUT_OF_RANGE;
    ArgandSky *sky = memory;
    memset(sky, 0, sizeof *sky);
    sky->style = (int)index;
    sky->o = o;
    sky->background = (uint32_t)o.background.red << 16 | (uint32_t)o.background.green << 8 | o.background.blue;
    ArgandColor paper;
    r = argand_color_convert(argand_color_from_rgba(rgb(sky->background)), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &paper);
    for (int k = 0; k < 3; k++) sky->paper[k] = (float)paper.channel[k];
    if (o.stars == ARGAND_SKY_SOURCE_STARS)
        for (int h = 0; h < 360 && !r; h++) r = argand_text_transition_wheel(o.text_lightness, o.text_chroma, h, &sky->wheel[h]);
    return r;
}

ArgandResult argand_sky_create(const ArgandAllocator *allocator, const char *name, const ArgandSkyOptions *options, ArgandSky **out)
{
    ArgandAllocator a;
    if (!out || !argand_allocator_get(allocator, &a)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    ArgandSky *sky = argand_allocate(&a, sizeof *sky, 8);
    if (!sky) return ARGAND_RESULT_ALLOCATION_FAILED;
    const ArgandResult r = argand_sky_init_(sky, name, options);
    if (r) { argand_release(&a, sky, sizeof *sky, 8); return r; }
    sky->allocator = a;
    sky->bytes = sizeof *sky;
    *out = sky;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_sky_update(ArgandSky *sky, const ArgandSkyOptions *options)
{
    if (!sky) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandSky next;
    const ArgandResult r = argand_sky_init_(&next, fields[sky->style].name, options);
    if (r) return r;
    /* The haze's ramps depend only on its background, depth, lightness, chroma and hues. */
    if (next.background == sky->background && next.o.haze_depth == sky->o.haze_depth &&
        next.o.haze_lightness == sky->o.haze_lightness && next.o.haze_chroma == sky->o.haze_chroma &&
        next.o.haze_hue == sky->o.haze_hue && next.o.haze_range == sky->o.haze_range) {
        memcpy(next.ramp, sky->ramp, sizeof next.ramp);
        memcpy(next.ramp_ready, sky->ramp_ready, sizeof next.ramp_ready);
    }
    next.allocator = sky->allocator;
    next.bytes = sky->bytes;
    *sky = next;
    return ARGAND_RESULT_OK;
}

void argand_sky_destroy(ArgandSky *sky)
{
    if (!sky || !sky->bytes) return;
    const ArgandAllocator a = sky->allocator;
    argand_release(&a, sky, sky->bytes, 8);
}

ArgandResult argand_sky_layers(ArgandSky *sky, ArgandBackdropLayer layers[ARGAND_SKY_LAYERS], size_t *count)
{
    if (!sky || !layers || !count) return ARGAND_RESULT_INVALID_ARGUMENT;
    memset(layers, 0, ARGAND_SKY_LAYERS * sizeof *layers);
    layers[0].kind = ARGAND_BACKDROP_LAYER_FIELD;
    layers[0].field = (ArgandBackdropField){.scalar = argand_sky_field_scalar, .color = argand_sky_field_color, .contrast = argand_sky_field_contrast,
                                            .user = sky, .grid = ARGAND_GLYPHS_SAMPLES, .sampling = sky->o.sampling,
                                            .average = ARGAND_AVERAGE_SRGB};
    const bool shapes = sky->o.set & ARGAND_SKY_SET_SAMPLING && argand_sampling_shaped(sky->o.sampling);
    if (sky->style == HAZE && (shapes || !(sky->o.set & ARGAND_SKY_SET_SAMPLING))) layers[0].field.grid = ARGAND_GLYPHS_HALF_BLOCK;
    *count = 1;
    if (sky->o.stars == ARGAND_SKY_STUDY_STARS) {
        layers[1].kind = ARGAND_BACKDROP_LAYER_STARS;
        layers[1].stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 50, .radius = sky->o.star_far,
                                            .per_cell = 1 + sky->o.star_count / 125, .max_extent = 8, .cull = ARGAND_STARS_CUBE,
                                            .output = ARGAND_STARS_DOTS, .star = argand_sky_study_star, .look = argand_sky_study_look,
                                            .project = argand_sky_study_project, .user = sky,
                                            .tag = {.owner = 0x10000000u, .role = ARGAND_LAYER_DETAIL, .priority = 2, .sampling = ARGAND_GLYPHS_BRAILLE}};
        *count = 2;
    } else if (sky->o.stars == ARGAND_SKY_SOURCE_STARS) {
        layers[1].kind = ARGAND_BACKDROP_LAYER_STARS;
        layers[1].stars = (ArgandStarfield){.source = ARGAND_STARS_LATTICE, .cell_size = 80, .radius = sky->o.radius,
                                            .per_cell = sky->o.density, .cull = ARGAND_STARS_SPHERE, .mirror_z = true,
                                            .output = ARGAND_STARS_GLYPHS, .trail_limit = 30, .star = argand_sky_source_star,
                                            .look = argand_sky_source_look, .user = sky,
                                            .paint = {.rounding = ARGAND_MIX_ROUND_WEIGHTED, .flatten = ARGAND_FLATTEN_HALF_BLOCKS}};
        *count = 2;
    }
    return ARGAND_RESULT_OK;
}

/* ---- the field ---- */

static double smooth(double t) { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); }

static double lattice(int32_t x, int32_t y, int32_t z)
{
    return (double)(argand_hash32((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) & 0xffffu) / 65535.0;
}

/* Value noise in [0, 1], smooth in x, y and z. */
static double noise(double x, double y, double z)
{
    const double fx = floor(x), fy = floor(y), fz = floor(z);
    const int32_t ix = (int32_t)fx, iy = (int32_t)fy, iz = (int32_t)fz;
    const double ux = smooth(x - fx), uy = smooth(y - fy), uz = smooth(z - fz);
    double plane[2];
    for (int k = 0; k < 2; k++) {
        const double a = lattice(ix, iy, iz + k), b = lattice(ix + 1, iy, iz + k);
        const double c = lattice(ix, iy + 1, iz + k), d = lattice(ix + 1, iy + 1, iz + k);
        plane[k] = a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
    }
    return plane[0] + (plane[1] - plane[0]) * uz;
}

static double haze_scalar(const ArgandSky *e, const ArgandBackdropView *view, ArgandBackdropSample at)
{
    const double w = view->size.columns ? view->size.columns : 1, h = view->size.rows ? view->size.rows : 1;
    const double u = (at.x + at.width * .5) / w, v = (at.y + at.height * .5) / h, t = view->time / 1e6, s = e->o.haze_scale;
    const double flow = noise(u * 1.6 * s + e->o.haze_heading * .01, v * 1.2 * s, t * .04);
    const double cloud = noise(u * 3.4 * s + flow * 1.4 + t * .02, v * 2.6 * s - t * .015, t * .07);
    const double fine = noise(u * 7.0 * s - t * .03, v * 5.0 * s, t * .1);
    const double level = clamp(smooth((.72 * cloud + .28 * fine - .3) / .42) * (.5 + .5 * e->o.haze_energy), 0, 1);
    double hue = flow * .42 + u * .2 + v * .1 + t / e->o.haze_turn_s;
    hue -= floor(hue);
    return floor(clamp(hue, 0, .99999) * 3600) + level * .999;
}

/* The haze's colours at one whole degree of hue: its tint mixed in OKLab
 * over the background by depth k / 32, k = 0..32. */
static const ArgandRgba *haze_ramp(ArgandSky *e, int degree)
{
    if (!e->ramp_ready[degree]) {
        const double turn = e->o.haze_range < 360 ? e->o.haze_range * (1 - fabs(1 - degree / 180.0)) : degree;
        const int32_t hue = ((int32_t)floor((e->o.haze_hue + turn) * 1000 + .5) % 360000 + 360000) % 360000;
        const uint32_t c = oklch((int32_t)(e->o.haze_lightness * 1e6 + .5), (int32_t)(e->o.haze_chroma * 1e6 + .5), hue);
        ArgandColor tint = {0};
        if (argand_color_convert(argand_color_from_rgba(rgb(c)), ARGAND_COLOR_OKLAB, ARGAND_GAMUT_CLIP, &tint)) memset(&tint, 0, sizeof tint);
        for (int k = 0; k <= 32; k++) {
            ArgandColor lab = {.space = ARGAND_COLOR_OKLAB, .alpha = 1};
            const double amount = e->o.haze_depth * k / 32.0;
            for (int i = 0; i < 3; i++) lab.channel[i] = e->paper[i] + (tint.channel[i] - e->paper[i]) * amount;
            ArgandRgba out = rgb(e->background);
            (void)argand_color_to_rgba(lab, ARGAND_GAMUT_CLIP, &out);
            out.alpha = 255;
            e->ramp[degree][k] = out;
        }
        e->ramp_ready[degree] = 1;
    }
    return e->ramp[degree];
}

static ArgandRgba haze_color(ArgandSky *e, double p)
{
    const double whole = floor(p), tenths = clamp(whole, 0, 3599);
    const double level = clamp((p - whole) / .999, 0, 1) * 32;
    const int d0 = (int)(tenths / 10), d1 = (d0 + 1) % 360, l0 = (int)level, l1 = l0 < 32 ? l0 + 1 : 32;
    const double f = tenths / 10 - d0, g = level - l0;
    const ArgandRgba *a = haze_ramp(e, d0), *b = haze_ramp(e, d1);
    const uint8_t *q[4] = {&a[l0].red, &b[l0].red, &a[l1].red, &b[l1].red};
    uint8_t out[3];
    for (int k = 0; k < 3; k++) {
        const double low = q[0][k] + (q[1][k] - q[0][k]) * f, high = q[2][k] + (q[3][k] - q[2][k]) * f;
        out[k] = (uint8_t)(low + (high - low) * g + .5);
    }
    return (ArgandRgba){out[0], out[1], out[2], 255};
}

ArgandResult argand_sky_field_scalar(void *user, const ArgandBackdropView *view, ArgandBackdropSample at, double *out)
{
    const ArgandSky *e = user;
    if (!e || !view || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (e->style == HAZE) { *out = haze_scalar(e, view, at); return ARGAND_RESULT_OK; }
    const double x = at.x * 2, y = at.y * 4, t = view->time / 1e6;
    double p = 0;
    switch (e->style) {
    case 1: p = x * .004 + t * .055; break;
    case 2: p = .25 * (argand_table_sin(x * .9 + t * 24) + argand_table_sin(y * 1.7 - t * 18) + argand_table_sin((x + y) * .55 + t * 11) +
                       argand_table_sin(argand_newton_sqrt((x - 180.0) * (x - 180) + (y - 80.0) * (y - 80)) * 1.4 - t * 14)); break;
    case 3: p = argand_table_sin(x * .8 + t * 19) + argand_table_sin(y * 1.5 + x * .5 - t * 11); break;
    case 4: p = argand_table_sin(x * 2 + t * 12) * argand_table_sin(y * 2.6 - t * 14) + argand_table_sin((x + y) * 1.7); break;
    case 5: p = argand_newton_sqrt(x * x + y * y) * .02 + t * .06; break;
    default: break;
    }
    *out = p;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_sky_field_color(void *user, const ArgandBackdropView *view, double p, ArgandRgba *out)
{
    ArgandSky *e = user;
    if (!e || !view || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!e->style) { *out = rgb(e->background); return ARGAND_RESULT_OK; }
    if (e->style == HAZE) { *out = haze_color(e, p); return ARGAND_RESULT_OK; }
    if (!e->palette_ready || e->palette_time != view->time) {
        const double t = view->time / 1e6;
        for (int i = 0; i < 256; i++) {
            double hue = 220 + i * 1.1 + t * 4;
            if (hue > 36000) hue -= 360 * floor(hue / 360);   /* oklch takes no more: after two and a half hours. */
            const uint32_t c = oklch((int32_t)((.32 + .13 * argand_table_sin(i * 360.0 / 256)) * 1e6), 50000, (int32_t)(hue * 1000));
            e->palette[i] = mix(e->background, c, .42);
        }
        e->palette_time = view->time;
        e->palette_ready = true;
    }
    double at = p * 63 + 128;
    if (at > 1e9 || at < -1e9) at -= 256 * floor(at / 256);
    const int ix = ((int)at % 256 + 256) % 256;
    *out = rgb(e->palette[ix]);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_sky_field_contrast(void *user, const ArgandRgba pixels[8], unsigned *dots)
{
    (void)user;
    if (!pixels || !dots) return ARGAND_RESULT_INVALID_ARGUMENT;
    double lum[8], mean = 0, deviation = 0;
    unsigned mask = 0;
    for (int i = 0; i < 8; i++) {
        lum[i] = pixels[i].red * .3 + pixels[i].green * .59 + pixels[i].blue * .11;
        mean += lum[i] / 8;
    }
    for (int i = 0; i < 8; i++) {
        deviation += fabs(lum[i] - mean);
        if (lum[i] > mean + 1) mask |= 1u << i;
    }
    *dots = deviation > 12 && mask && mask != 255 ? mask : 0;
    return ARGAND_RESULT_OK;
}

/* ---- the study starfield ---- */

ArgandResult argand_sky_study_star(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, int32_t z, uint32_t k, ArgandStar *out)
{
    (void)view;
    const ArgandSky *s = user;
    if (!s || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double side = 50;
    const uint32_t seed = argand_hash32(s->o.seed ^ (uint32_t)x * 0x9e3779b9u ^ (uint32_t)y * 0x85ebca6bu ^ (uint32_t)z * 0xc2b2ae35u);
    *out = (ArgandStar){.position = {(x + lattice_random(seed, k, 1)) * side, (y + lattice_random(seed, k, 2)) * side,
                                     (z + lattice_random(seed, k, 3)) * side},
                        .luminance = lattice_random(seed, k, 5), .hue = lattice_random(seed, k, 6),
                        .phase = lattice_random(seed, k, 4), .seed = seed};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_sky_study_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance_ignored, double depth,
                                   ArgandStarLook *out, ArgandStarMark *marks, size_t capacity)
{
    (void)distance_ignored; (void)depth;
    const ArgandSky *s = user;
    if (!s || !view || !star || !out || !marks || !capacity) return ARGAND_RESULT_INVALID_ARGUMENT;
    const double far = s->o.star_far;
    const ArgandVec3 d = {star->position.x - view->camera.position.x, star->position.y - view->camera.position.y,
                          star->position.z - view->camera.position.z};
    const double distance = argand_newton_sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    *out = (ArgandStarLook){0};
    if (distance > far || distance < .4) return ARGAND_RESULT_OK;
    double exposure = clamp(1 / (.65 + distance * distance / 1800), .12, 1);
    exposure *= ease((far - distance) / (far * .2)) * ease((distance - .4) / 1.5);
    const double twinkle = .83 + .17 * argand_table_sin(view->time / 1e6 * 40 + star->phase * 360);
    out->color = rgb(oklch((int32_t)((.73 + star->luminance * .16) * 1e6), 20000, (int32_t)((40 + star->hue * 270) * 1000)));
    marks[out->mark_count++] = (ArgandStarMark){.alpha = exposure * twinkle};
    if (exposure > .7 && out->mark_count < capacity) marks[out->mark_count++] = (ArgandStarMark){.dx = 1, .alpha = exposure * .2};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_sky_study_project(void *user, const ArgandBackdropView *view, const ArgandCameraPose *camera, ArgandVec3 world, bool *visible,
                                      double *x, double *y, double *depth)
{
    const ArgandSky *s = user;
    if (!s || !view || !camera || !visible || !x || !y || !depth) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t columns = s->o.viewport.columns ? s->o.viewport.columns : view->size.columns;
    const uint32_t rows = s->o.viewport.rows ? s->o.viewport.rows : view->size.rows > 4 ? view->size.rows - 4 : 1;
    const ArgandWeatherView wv = {.size = {columns, view->size.rows}, .viewport_rows = (int32_t)rows,
                                  .camera = {.pose = *camera, .fov_degrees = view->fov_degrees, .near_depth = view->near_depth,
                                             .far_depth = view->far_depth}};
    ArgandVec3 p;
    *visible = false;
    bool seen = false;
    const ArgandResult r = argand_weather_view_project(&wv, ARGAND_WEATHER_TRIG_TABLE, world, &seen, &p);
    if (r || !seen || !(fabs(p.x) < 1e9 && fabs(p.y) < 1e9)) return r;
    *x = (double)(int)p.x;
    *y = (double)(int)p.y;
    *depth = p.z;
    *visible = true;
    return ARGAND_RESULT_OK;
}

/* ---- the source starfield ---- */

ArgandResult argand_sky_source_star(void *user, const ArgandBackdropView *view, int32_t x, int32_t y, int32_t z, uint32_t i, ArgandStar *out)
{
    (void)view;
    const ArgandSky *a = user;
    if (!a || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t seed = argand_hash32(a->o.seed ^ (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u);
    const double random = source_unit(seed, i * 5 + 3);
    *out = (ArgandStar){.position = {(x + source_unit(seed, i * 5)) * 80, (y + source_unit(seed, i * 5 + 1)) * 80,
                                     -(z + source_unit(seed, i * 5 + 2)) * 80},
                        .luminance = .35 + ((random * random) * (random * random)) * 24,
                        .hue = source_unit(seed, i * 5 + 4) * 360, .seed = seed};
    return ARGAND_RESULT_OK;
}

ArgandResult argand_sky_source_look(void *user, const ArgandBackdropView *view, const ArgandStar *star, double distance_ignored, double depth,
                                    ArgandStarLook *out, ArgandStarMark *marks, size_t capacity)
{
    (void)distance_ignored; (void)depth;
    const ArgandSky *a = user;
    if (!a || !view || !star || !out || !marks || !capacity) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandVec3 c = view->camera.position;
    const double radius = a->o.radius;
    const double d = argand_hypot(argand_hypot(star->position.x - c.x, star->position.y - c.y), star->position.z - c.z);
    *out = (ArgandStarLook){0};
    if (d >= radius) return ARGAND_RESULT_OK;
    const double u = clamp((radius - d) / (radius * .28), 0, 1);
    const double alpha = (1 - argand_exp(-star->luminance * a->o.exposure / (16 + d * d))) * (u * u * (3 - 2 * u));
    if (alpha < .008) return ARGAND_RESULT_OK;
    out->color = a->wheel[(int)floor_of(star->hue + .5) % 360];
    marks[out->mark_count++] = (ArgandStarMark){.alpha = alpha, .scalar = d < 18 ? 0x22c6 : d < 55 ? 0x2219 : 0xb7};
    out->trail_alpha = a->o.trail_ms > 0 ? alpha * .5 : 0;
    return ARGAND_RESULT_OK;
}
