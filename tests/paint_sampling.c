#include <argand/paint_sample.h>

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static const ArgandColorInterpolation linear = {
    .space = ARGAND_COLOR_LINEAR_SRGB, .gamut = ARGAND_GAMUT_REJECT, .hue = ARGAND_HUE_SHORTER, .alpha = ARGAND_ALPHA_PREMULTIPLIED
};

static void near(double actual, double expected, double tolerance)
{
    if (!(fabs(actual - expected) <= tolerance)) {
        fprintf(stderr, "got %.17g, expected %.17g (tolerance %.3g)\n",
                actual, expected, tolerance);
        exit(EXIT_FAILURE);
    }
}

static ArgandColor color(ArgandColorSpace space, double a, double b, double c, double alpha)
{
    return (ArgandColor){.space = space, .channel = {a, b, c, 0}, .alpha = alpha};
}

static ArgandColor conversion(ArgandColor source, ArgandColorSpace space)
{
    ArgandColor result;
    CHECK(argand_color_convert(source, space, ARGAND_GAMUT_REJECT, &result) == ARGAND_RESULT_OK);
    CHECK(result.alpha == source.alpha && result.space == space);
    return result;
}

static bool same_rgba(ArgandRgba a, ArgandRgba b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

static void conversions(void)
{
    const double exact = 1e-12;
    ArgandColor result = conversion(color(ARGAND_COLOR_SRGB, .04045, .5, 1, .25), ARGAND_COLOR_LINEAR_SRGB);
    near(result.channel[0], .0031308049535603713, exact);
    near(result.channel[1], .21404114048223255, exact);
    CHECK(result.channel[2] == 1);
    result = conversion(color(ARGAND_COLOR_HSL, -300, 1, .5, 1), ARGAND_COLOR_SRGB);
    CHECK(result.channel[0] == 1 && result.channel[1] == 1 && result.channel[2] == 0);
    result = conversion(color(ARGAND_COLOR_HSV, 480, .75, .8, 1), ARGAND_COLOR_HSL);
    near(result.channel[0], 120, exact);
    near(result.channel[1], .6, exact);
    near(result.channel[2], .5, exact);
    result = conversion((ArgandColor){.space = ARGAND_COLOR_CMYK, .channel = {.25, 0, 1, .2}, .alpha = 1}, ARGAND_COLOR_SRGB);
    near(result.channel[0], .6, exact);
    near(result.channel[1], .8, exact);
    CHECK(result.channel[2] == 0);
    result = conversion(result, ARGAND_COLOR_CMYK);
    near(result.channel[0], .25, exact);
    CHECK(result.channel[1] == 0 && result.channel[2] == 1);
    near(result.channel[3], .2, exact);
    result = conversion(color(ARGAND_COLOR_SRGB, 0, 0, 0, .25), ARGAND_COLOR_CMYK);
    CHECK(result.channel[0] == 0 && result.channel[1] == 0 && result.channel[2] == 0 &&
          result.channel[3] == 1);

    const double primary_lab[3][3] = {
        {.6279553606, .2248630611, .1258462985},
        {.8664396115, -.2338875742, .1794984799},
        {.4520137184, -.0324569842, -.3115281477}
    };
    for (size_t i = 0; i < 3; ++i) {
        ArgandColor primary = {.space = ARGAND_COLOR_LINEAR_SRGB, .channel = {0}, .alpha = 1};
        primary.channel[i] = 1;
        result = conversion(primary, ARGAND_COLOR_OKLAB);
        for (size_t j = 0; j < 3; ++j) near(result.channel[j], primary_lab[i][j], 5e-10);
        result = conversion(conversion(result, ARGAND_COLOR_OKLCH), ARGAND_COLOR_LINEAR_SRGB);
        for (size_t j = 0; j < 3; ++j) near(result.channel[j], primary.channel[j], 2e-7);
    }
    result = conversion(color(ARGAND_COLOR_LINEAR_SRGB, .125, .125, .125, 1), ARGAND_COLOR_OKLCH);
    near(result.channel[0], .5, exact);
    CHECK(result.channel[1] == 0 && result.channel[2] == 0);
    result = conversion(color(ARGAND_COLOR_OKLAB, .5, -1e-7, 0, 1), ARGAND_COLOR_OKLCH);
    CHECK(result.channel[1] == 1e-7 && result.channel[2] == 180);
    result = conversion(result, ARGAND_COLOR_OKLAB);
    near(result.channel[1], -1e-7, 1e-20);
    near(result.channel[2], 0, 1e-20);

    ArgandRgba bytes;
    CHECK(argand_color_to_rgba(color(ARGAND_COLOR_SRGB, .5, 0, 1, .5), ARGAND_GAMUT_REJECT, &bytes) ==
          ARGAND_RESULT_OK && same_rgba(bytes, (ArgandRgba){128, 0, 255, 128}));
    CHECK(argand_color_to_rgba(color(ARGAND_COLOR_LINEAR_SRGB, .5, 0, 1, .5), ARGAND_GAMUT_REJECT, &bytes) ==
          ARGAND_RESULT_OK && same_rgba(bytes, (ArgandRgba){188, 0, 255, 128}));
    for (unsigned i = 0; i <= 255; ++i) {
        ArgandRgba sample = {(uint8_t)i, (uint8_t)(255 - i), (uint8_t)(i ^ 53u), (uint8_t)i};
        ArgandColor rgb = argand_color_from_rgba(sample);
        CHECK(argand_color_to_rgba(rgb, ARGAND_GAMUT_REJECT, &bytes) == ARGAND_RESULT_OK &&
              same_rgba(bytes, sample));
        CHECK(argand_color_to_rgba(conversion(rgb, ARGAND_COLOR_LINEAR_SRGB), ARGAND_GAMUT_REJECT, &bytes) ==
              ARGAND_RESULT_OK && same_rgba(bytes, sample));
    }

    const ArgandColor wide = color(ARGAND_COLOR_OKLCH, .65, .4, 40, .25);
    result = color(ARGAND_COLOR_HSL, 123, .2, .4, .3);
    CHECK(argand_color_convert(wide, ARGAND_COLOR_LINEAR_SRGB, ARGAND_GAMUT_REJECT, &result) ==
          ARGAND_RESULT_OUT_OF_RANGE && result.space == ARGAND_COLOR_HSL && result.channel[0] == 123);
    CHECK(argand_color_convert(wide, ARGAND_COLOR_LINEAR_SRGB, ARGAND_GAMUT_CLIP, &result) == ARGAND_RESULT_OK);
    CHECK(result.channel[0] == 1 && result.channel[1] == 0 && result.channel[2] == 0 &&
          result.alpha == .25);
    CHECK(argand_color_convert(wide, ARGAND_COLOR_LINEAR_SRGB, ARGAND_GAMUT_REDUCE_CHROMA, &result) ==
          ARGAND_RESULT_OK);
    result = conversion(result, ARGAND_COLOR_OKLCH);
    near(result.channel[0], .65, 3e-6);
    near(result.channel[2], 40, 2e-4);
    CHECK(result.channel[1] > .18 && result.channel[1] < .23);
    for (unsigned i = 0; i <= 1; ++i) {
        ArgandColor neutral;
        CHECK(argand_color_convert(color(ARGAND_COLOR_OKLCH, i, .2, 45, 1), ARGAND_COLOR_LINEAR_SRGB,
                                   ARGAND_GAMUT_REDUCE_CHROMA, &neutral) == ARGAND_RESULT_OK);
        CHECK(neutral.channel[0] == i && neutral.channel[1] == i && neutral.channel[2] == i);
    }
    CHECK(argand_color_convert(color(ARGAND_COLOR_OKLAB, .5, DBL_MAX, DBL_MAX, 1),
                               ARGAND_COLOR_LINEAR_SRGB, ARGAND_GAMUT_CLIP, &result) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_color_convert(color(ARGAND_COLOR_SRGB, NAN, 0, 0, 1),
                               ARGAND_COLOR_SRGB, ARGAND_GAMUT_CLIP, &result) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(result.space == ARGAND_COLOR_OKLCH);
}

static void interpolation(void)
{
    const ArgandColor red = color(ARGAND_COLOR_SRGB, 1, 0, 0, 0);
    const ArgandColor blue = color(ARGAND_COLOR_SRGB, 0, 0, 1, 1);
    ArgandColor result;
    CHECK(argand_color_mix(red, blue, .5, linear, &result) == ARGAND_RESULT_OK);
    CHECK(result.channel[0] == 0 && result.channel[2] == 1 && result.alpha == .5);
    CHECK(argand_color_mix(red, blue, 0, linear, &result) == ARGAND_RESULT_OK);
    CHECK(result.channel[0] == 1 && result.alpha == 0);
    CHECK(argand_color_mix(red, color(ARGAND_COLOR_SRGB, 0, 1, 0, 0), .5, linear, &result) == ARGAND_RESULT_OK);
    CHECK(result.channel[0] == 0 && result.channel[1] == 0 && result.channel[2] == 0 && result.alpha == 0);
    ArgandColorInterpolation spec = linear;
    spec.alpha = ARGAND_ALPHA_STRAIGHT;
    CHECK(argand_color_mix(red, blue, .5, spec, &result) == ARGAND_RESULT_OK);
    CHECK(result.channel[0] == .5 && result.channel[2] == .5 && result.alpha == .5);

    const double smallest = nextafter(0.0, 1.0);
    CHECK(argand_color_mix(color(ARGAND_COLOR_LINEAR_SRGB, 0, 1, 0, smallest),
                           color(ARGAND_COLOR_LINEAR_SRGB, 0, 0, 1, smallest),
                           .5, linear, &result) == ARGAND_RESULT_OK);
    CHECK(result.channel[1] == .5 && result.channel[2] == .5 && result.alpha == smallest);
    const ArgandColor huge = color(ARGAND_COLOR_OKLAB, .5, DBL_MAX, -DBL_MAX, 1);
    spec.space = ARGAND_COLOR_OKLAB;
    CHECK(argand_color_mix(huge, huge, .5, spec, &result) == ARGAND_RESULT_OK &&
          result.channel[1] == DBL_MAX && result.channel[2] == -DBL_MAX);

    spec.space = ARGAND_COLOR_HSL;
    const ArgandColor a = color(ARGAND_COLOR_HSL, -10, 1, .5, .25);
    const ArgandColor b = color(ARGAND_COLOR_HSL, 10, 1, .5, .75);
    const double midpoint[] = {0, 180, 0, 180};
    for (size_t i = 0; i < sizeof(midpoint) / sizeof(*midpoint); ++i) {
        spec.hue = (ArgandHueInterpolation)i;
        CHECK(argand_color_mix(a, b, .5, spec, &result) == ARGAND_RESULT_OK);
        CHECK(result.channel[0] == midpoint[i] && result.alpha == .5);
    }
    spec.hue = ARGAND_HUE_LONGER;
    CHECK(argand_color_mix(b, b, .25, spec, &result) == ARGAND_RESULT_OK && result.channel[0] == 280);
    spec.hue = ARGAND_HUE_SHORTER;
    CHECK(argand_color_mix(b, color(ARGAND_COLOR_HSL, 190, 1, .5, .75),
                           .5, spec, &result) == ARGAND_RESULT_OK && result.channel[0] == 100);
    spec.alpha = ARGAND_ALPHA_PREMULTIPLIED;
    CHECK(argand_color_mix(a, b, .5, spec, &result) == ARGAND_RESULT_OK && result.channel[0] == 0);
    CHECK(argand_color_mix(color(ARGAND_COLOR_HSL, 210, 0, .5, 1), b,
                           .5, spec, &result) == ARGAND_RESULT_OK && result.channel[0] == 10);
    CHECK(argand_color_mix(color(ARGAND_COLOR_HSL, 210, 1, .5, 0), b,
                           .5, spec, &result) == ARGAND_RESULT_OK && result.channel[0] == 10);
    CHECK(argand_color_mix(color(ARGAND_COLOR_HSL, 20, 1, .5, smallest),
                           color(ARGAND_COLOR_HSL, 100, 1, .5, 1),
                           .75, spec, &result) == ARGAND_RESULT_OK);
    CHECK(result.channel[0] == 80 && result.alpha == .75);
    spec.space = ARGAND_COLOR_OKLCH;
    CHECK(argand_color_mix(color(ARGAND_COLOR_OKLCH, .6, 1e-8, 45, 1),
                           color(ARGAND_COLOR_OKLCH, .6, .1, 100, 1),
                           .5, spec, &result) == ARGAND_RESULT_OK && result.channel[2] == 100);
    CHECK(argand_color_mix(a, b, INFINITY, spec, &result) == ARGAND_RESULT_INVALID_ARGUMENT &&
          result.space == ARGAND_COLOR_OKLCH);
}

static void ramps(void)
{
    const ArgandRgba black = {0, 0, 0, 255}, white = {255, 255, 255, 255};
    const ArgandRgba colors[] = {black, white, white, {255, 0, 0, 0}, {0, 255, 0, 0}};
    const ArgandPaletteView palette = {.colors = colors, .count = sizeof(colors) / sizeof(*colors)};
    ArgandRgba bytes;
    size_t nearest = SIZE_MAX;
    CHECK(argand_palette_lookup(palette, 1, &bytes) == ARGAND_RESULT_OK && same_rgba(bytes, white));
    CHECK(argand_palette_lookup(palette, palette.count, &bytes) == ARGAND_RESULT_OUT_OF_RANGE &&
          same_rgba(bytes, white));
    CHECK(argand_palette_nearest(palette, argand_color_from_rgba(white), ARGAND_GAMUT_REJECT, &nearest) ==
          ARGAND_RESULT_OK && nearest == 1);
    CHECK(argand_palette_nearest(palette, color(ARGAND_COLOR_SRGB, 0, 0, 1, 0), ARGAND_GAMUT_REJECT, &nearest) ==
          ARGAND_RESULT_OK && nearest == 3);
    CHECK(argand_palette_nearest((ArgandPaletteView){.colors = colors, .count = SIZE_MAX}, argand_color_from_rgba(white),
                                 ARGAND_GAMUT_REJECT, &nearest) == ARGAND_RESULT_OUT_OF_RANGE && nearest == 3);
    const ArgandRgba alpha_tie[] = {{0, 0, 0, 252}, {0, 0, 0, 3}};
    CHECK(argand_palette_nearest((ArgandPaletteView){.colors = alpha_tie, .count = 2}, color(ARGAND_COLOR_SRGB, 0, 0, 0, .5),
                                 ARGAND_GAMUT_REJECT, &nearest) == ARGAND_RESULT_OK && nearest == 0);

    const ArgandColor low = argand_color_from_rgba(black), high = argand_color_from_rgba(white);
    const ArgandGradientStop stops[] = {
        {.position = .1, .color = low, .from_here = ARGAND_EASE_IN}, {.position = .5, .color = high, .from_here = ARGAND_LINEAR}, {.position = .5, .color = low, .from_here = ARGAND_STEP_END}, {.position = .9, .color = high, .from_here = ARGAND_LINEAR}
    };
    ArgandGradient gradient = {.stops = stops, .count = 4, .address = ARGAND_PAINT_PAD, .interpolation = linear};
    ArgandColor result;
    CHECK(argand_gradient_sample(&gradient, -5, &result) == ARGAND_RESULT_OK && result.channel[0] == 0);
    CHECK(argand_gradient_sample(&gradient, .3, &result) == ARGAND_RESULT_OK);
    near(result.channel[0], .25, 1e-12);
    CHECK(argand_gradient_sample(&gradient, nextafter(.5, 0), &result) == ARGAND_RESULT_OK &&
          result.channel[0] > .99999999);
    CHECK(argand_gradient_sample(&gradient, .5, &result) == ARGAND_RESULT_OK && result.channel[0] == 0);
    CHECK(argand_gradient_sample(&gradient, .8, &result) == ARGAND_RESULT_OK && result.channel[0] == 0);
    CHECK(argand_gradient_sample(&gradient, 5, &result) == ARGAND_RESULT_OK && result.channel[0] == 1);
    gradient.address = ARGAND_PAINT_REPEAT;
    CHECK(argand_gradient_sample(&gradient, -.7, &result) == ARGAND_RESULT_OK);
    near(result.channel[0], .25, 1e-12);
    gradient.address = ARGAND_PAINT_REFLECT;
    CHECK(argand_gradient_sample(&gradient, -1.7, &result) == ARGAND_RESULT_OK);
    near(result.channel[0], .25, 1e-12);
    ArgandGradientStop bad_stops[] = {{.position = 0, .color = low, .from_here = ARGAND_LINEAR}, {.position = 1, .color = high, .from_here = (ArgandEasing)-1}};
    gradient.stops = bad_stops;
    gradient.count = 2;
    CHECK(argand_gradient_sample(&gradient, 0, &result) == ARGAND_RESULT_INVALID_ARGUMENT &&
          result.channel[0] > .249 && result.channel[0] < .251);

    ArgandPaletteRamp ramp = {.palette = {.colors = colors, .count = 2}, .filter = ARGAND_PALETTE_LINEAR, .address = ARGAND_PAINT_PAD, .interpolation = linear, .easing = ARGAND_LINEAR};
    CHECK(argand_palette_sample(&ramp, .5, &result) == ARGAND_RESULT_OK && result.channel[0] == .5);
    ramp.address = ARGAND_PAINT_REPEAT;
    CHECK(argand_palette_sample(&ramp, -.25, &result) == ARGAND_RESULT_OK && result.channel[0] == .5);
    CHECK(argand_palette_sample(&ramp, 1, &result) == ARGAND_RESULT_OK && result.channel[0] == 0);
    ramp.filter = ARGAND_PALETTE_STEP;
    CHECK(argand_palette_sample(&ramp, .499, &result) == ARGAND_RESULT_OK && result.channel[0] == 0);
    CHECK(argand_palette_sample(&ramp, .5, &result) == ARGAND_RESULT_OK && result.channel[0] == 1);
    ramp.address = ARGAND_PAINT_REFLECT;
    CHECK(argand_palette_sample(&ramp, 1.25, &result) == ARGAND_RESULT_OK && result.channel[0] == 1);
    ramp.palette.count = 1;
    CHECK(argand_palette_sample(&ramp, 40, &result) == ARGAND_RESULT_OK && result.channel[0] == 0);

    const ArgandRgba bins[] = {black, white, black, white, black, white};
    ramp.palette = (ArgandPaletteView){.colors = bins, .count = 6};
    ramp.address = ARGAND_PAINT_PAD;
    const double split = 5.0 / 6.0;
    CHECK(argand_palette_sample(&ramp, nextafter(split, 0), &result) == ARGAND_RESULT_OK &&
          result.channel[0] == 0);
    CHECK(argand_palette_sample(&ramp, split, &result) == ARGAND_RESULT_OK && result.channel[0] == 1);
    ramp.address = ARGAND_PAINT_REPEAT;
    ramp.filter = ARGAND_PALETTE_LINEAR;
    ramp.easing = ARGAND_STEP_START;
    CHECK(argand_palette_sample(&ramp, split, &result) == ARGAND_RESULT_OK && result.channel[0] == 1);
    CHECK(argand_palette_sample(&ramp, nextafter(split, 1), &result) == ARGAND_RESULT_OK &&
          result.channel[0] == 0);
}

static void fields(void)
{
    ArgandPaintField field = {.scale_x = 1, .scale_y = 1, .wave_amplitude = .5};
    ArgandPaintSample sample = {.x = .25, .y = .25, .motion = ARGAND_MOTION_FULL};
    const double expected[] = {.25, .3535533905932738, .125, .75, .9489233003918702,
                               1.6730125135097733, .2785533905932738, 2.0/3, 1, .5, 0, 0};
    double coordinate;
    for (size_t i = 0; i < sizeof(expected) / sizeof(*expected); ++i) {
        field.pattern = (ArgandPaintPattern)i;
        CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK);
        near(coordinate, expected[i], 1e-12);
    }
    field.pattern = ARGAND_PAINT_PLASMA;
    field.phase = .125;
    CHECK(argand_paint_coordinate(&field, (ArgandPaintSample){.x = 0x1p54, .y = 0, .elapsed_us = 0, .motion = ARGAND_MOTION_FULL},
                                  &coordinate) == ARGAND_RESULT_OK);
    near(coordinate, .125, 1e-12);
    field.phase = 0;
    field.pattern = ARGAND_PAINT_LINEAR;
    field.angle_degrees = -1e-16;
    CHECK(argand_paint_coordinate(&field, (ArgandPaintSample){.x = 0, .y = 1, .elapsed_us = 0, .motion = ARGAND_MOTION_FULL},
                                  &coordinate) == ARGAND_RESULT_OK);
    near(coordinate, -1.7453292519943296e-18, 1e-31);
    field.pattern = ARGAND_PAINT_CHECKER;
    sample.x = 0;
    sample.y = -1;
    field.angle_degrees = 90;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK && coordinate == 1);
    field.angle_degrees = 0;
    field.rotation = ARGAND_PATTERN_TURN_SWING;
    field.rotation_period_us = 400;
    field.swing_degrees = 90;
    sample.elapsed_us = 200;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK && coordinate == 1);
    field.rotation = ARGAND_PATTERN_TURN_FIXED;
    field.angle_degrees = 0;
    sample.x = -.25;
    sample.y = .25;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK && coordinate == 1);
    field.pattern = ARGAND_PAINT_CHEVRONS;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK && coordinate == 1);

    field = (ArgandPaintField){.pattern = ARGAND_PAINT_LINEAR, .origin_x = 4, .origin_y = 6,
                          .scale_x = 2, .scale_y = 3, .rotation = ARGAND_PATTERN_TURN_SPIN,
                          .rotation_period_us = 400, .swing_degrees = 90};
    sample = (ArgandPaintSample){.x = 4, .y = 7, .elapsed_us = 100, .motion = ARGAND_MOTION_FULL};
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK && coordinate == .5);
    sample.elapsed_us = 500;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK && coordinate == .5);
    field.reverse_rotation = true;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK && coordinate == -.5);
    field.rotation = ARGAND_PATTERN_TURN_SWING;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK && coordinate == -.5);
    sample.motion = ARGAND_MOTION_REDUCED;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK && coordinate == 0);
    field.scale_y = 0;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_INVALID_ARGUMENT &&
          coordinate == 0);
    field.scale_y = 1;
    field.origin_x = -DBL_MAX;
    sample.x = DBL_MAX;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OUT_OF_RANGE &&
          coordinate == 0);
}

static void paint(void)
{
    const ArgandTween phase = {.from = 0, .to = 1, .duration_us = 400, .easing = ARGAND_LINEAR, .repeat = ARGAND_LOOP};
    const ArgandKeyframe keys[] = {{.at_us = 0, .value = .25, .easing = ARGAND_LINEAR}, {.at_us = 400, .value = .75, .easing = ARGAND_LINEAR}};
    const ArgandKeyframeTrack track = {.keys = keys, .count = 2, .delay_us = 0, .repeat = ARGAND_ONCE};
    const ArgandRgba colors[] = {{0, 0, 0, 255}, {255, 255, 255, 255}};
    ArgandPaint paint = {
        .kind = ARGAND_PAINT_PALETTE,
        .field = {.pattern = ARGAND_PAINT_UNIFORM, .scale_x = 1, .scale_y = 1, .phase_track = &phase},
        .content.palette = {.palette = {.colors = colors, .count = 2}, .filter = ARGAND_PALETTE_LINEAR, .address = ARGAND_PAINT_PAD, .interpolation = linear, .easing = ARGAND_LINEAR},
        .opacity = .5,
        .opacity_track = &track
    };
    ArgandPaintSample sample = {.x = 10, .y = 20, .elapsed_us = 200, .motion = ARGAND_MOTION_FULL};
    ArgandRgba bytes;
    CHECK(argand_paint_sample_rgba(&paint, sample, ARGAND_GAMUT_REJECT, &bytes) == ARGAND_RESULT_OK &&
          same_rgba(bytes, (ArgandRgba){188, 188, 188, 64}));
    sample.motion = ARGAND_MOTION_REDUCED;
    CHECK(argand_paint_sample_rgba(&paint, sample, ARGAND_GAMUT_REJECT, &bytes) == ARGAND_RESULT_OK &&
          same_rgba(bytes, (ArgandRgba){0, 0, 0, 32}));
    paint.kind = ARGAND_PAINT_SOLID;
    paint.content.solid = color(ARGAND_COLOR_SRGB, 1, .5, 0, .5);
    CHECK(argand_paint_sample_rgba(&paint, sample, ARGAND_GAMUT_REJECT, &bytes) == ARGAND_RESULT_OK &&
          same_rgba(bytes, (ArgandRgba){255, 128, 0, 16}));
    const ArgandKeyframe invalid_keys[] = {{.at_us = 0, .value = .25, .easing = ARGAND_LINEAR}, {.at_us = 400, .value = 2, .easing = ARGAND_LINEAR}};
    const ArgandKeyframeTrack invalid = {.keys = invalid_keys, .count = 2, .delay_us = 0, .repeat = ARGAND_ONCE};
    paint.opacity_track = &invalid;
    CHECK(argand_paint_sample_rgba(&paint, sample, ARGAND_GAMUT_REJECT, &bytes) == ARGAND_RESULT_INVALID_ARGUMENT &&
          same_rgba(bytes, (ArgandRgba){255, 128, 0, 16}));
}

static void checker(ArgandPaintField field, ArgandPaintSample sample, double expected)
{
    double coordinate;
    CHECK(argand_paint_coordinate(&field, sample, &coordinate) == ARGAND_RESULT_OK);
    CHECK(coordinate == expected);
}

static void rotation_boundaries(void)
{
    ArgandPaintField field = {.pattern = ARGAND_PAINT_CHECKER, .scale_x = 1, .scale_y = 1,
                              .angle_degrees = -150, .rotation = ARGAND_PATTERN_TURN_SPIN,
                              .rotation_period_us = 3};
    ArgandPaintSample sample = {.x = -1, .y = 0, .elapsed_us = 2, .motion = ARGAND_MOTION_FULL};
    checker(field, sample, 1);

    field.rotation_period_us = UINT64_C(3) << 62;
    sample.elapsed_us = UINT64_C(2) << 62;
    checker(field, sample, 1);
    --sample.elapsed_us;
    checker(field, sample, 0);
    sample.elapsed_us += 2;
    sample.x = 1;
    checker(field, sample, 0);

    field.rotation_period_us = 3;
    field.angle_degrees = -30;
    sample.elapsed_us = 1;
    checker(field, sample, 1);
    field.angle_degrees = nextafter(-30, 0);
    checker(field, sample, 0);
    field.angle_degrees = nextafter(-30, -INFINITY);
    sample.x = -1;
    checker(field, sample, 0);

    const ArgandTimeUs tick = (UINT64_C(1) << 53) + 1;
    field.angle_degrees = -.5;
    field.rotation_period_us = 720 * tick;
    checker(field, (ArgandPaintSample){.x = 0, .y = 1, .elapsed_us = tick, .motion = ARGAND_MOTION_FULL}, 1);
    field.angle_degrees = -0x1.642cp+5;
    field.rotation_period_us = UINT64_C(15414383575434977280);
    checker(field, (ArgandPaintSample){.x = -1, .y = 0, .elapsed_us = UINT64_C(5759904886925369250), .motion = ARGAND_MOTION_FULL}, 1);

    field.angle_degrees = 45;
    field.rotation_period_us = UINT64_C(1) << 63;
    checker(field, (ArgandPaintSample){.x = -1, .y = 0, .elapsed_us = UINT64_C(1) << 60, .motion = ARGAND_MOTION_FULL}, 1);
    checker(field, (ArgandPaintSample){.x = -1, .y = 0, .elapsed_us = (UINT64_C(1) << 60) - 1, .motion = ARGAND_MOTION_FULL}, 0);

    field.angle_degrees = 0;
    field.rotation = ARGAND_PATTERN_TURN_SWING;
    field.rotation_period_us = 12;
    field.swing_degrees = 180;
    const ArgandTimeUs twelfths[] = {1, 5, 7, 11};
    for (size_t i = 0; i < sizeof(twelfths) / sizeof(*twelfths); ++i) {
        sample.elapsed_us = twelfths[i];
        checker(field, sample, 1);
    }
    field.rotation_period_us = UINT64_C(1) << 63;
    field.swing_degrees = 90;
    sample = (ArgandPaintSample){.x = 0, .y = -1, .elapsed_us = UINT64_C(1) << 62, .motion = ARGAND_MOTION_FULL};
    checker(field, sample, 1);
    --sample.elapsed_us;
    checker(field, sample, 0);
    sample.motion = ARGAND_MOTION_REDUCED;
    checker(field, sample, 1);
}

int main(void)
{
    conversions();
    interpolation();
    ramps();
    fields();
    rotation_boundaries();
    paint();
    puts("Color conversions, gamut, interpolation, palettes, 12 fields and explicit paint time");
    return 0;
}
