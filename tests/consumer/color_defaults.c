/* ARGAND_COLOR_DEFAULT and ARGAND_GAMUT_DEFAULT: what they stand for wherever a space or a gamut is chosen, that zero
 * stays what it was, and that neither is a space a color can be in. */
#include <argand/blend.h>
#include <argand/cell_fit.h>
#include <argand/color.h>
#include <argand/gradient_fill.h>
#include <argand/paint_sample.h>
#include <argand/text_paint.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "color defaults line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ArgandColorInterpolation by_default = {.space = ARGAND_COLOR_DEFAULT, .gamut = ARGAND_GAMUT_DEFAULT},
                                      in_oklab = {.space = ARGAND_COLOR_OKLAB, .gamut = ARGAND_GAMUT_REDUCE_CHROMA};
static const ArgandColor red = {.channel = {1, 0, 0}, .alpha = 1}, blue = {.channel = {0, 0, 1}, .alpha = .5},
                         outside = {.space = ARGAND_COLOR_OKLCH, .channel = {.7, .4, 150}, .alpha = 1};
static const ArgandHueInterpolation turning[] = {ARGAND_HUE_LONGER, ARGAND_HUE_INCREASING, ARGAND_HUE_DECREASING};

static bool alike(ArgandColor a, ArgandColor b) { return a.space == b.space && !memcmp(a.channel, b.channel, sizeof a.channel) && a.alpha == b.alpha; }
static bool same(ArgandRgba a, ArgandRgba b) { return !memcmp(&a, &b, sizeof a); }

static uint32_t next_random(void)
{
    static uint32_t state = 20261225;
    state ^= state << 13;
    state ^= state >> 17;
    return state ^= state << 5;
}

static ArgandRgba random_color(void)
{
    const uint32_t v = next_random();
    return (ArgandRgba){(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
}

static ArgandColor mixed(double at, ArgandColorInterpolation how)
{
    ArgandColor out;
    CHECK(!argand_color_mix(red, blue, at, how, &out));
    return out;
}

static void mixing(void)
{
    static const double places[] = {0, .25, .5, 1};
    for (size_t i = 0; i < 4; ++i) {
        CHECK(mixed(places[i], by_default).space == ARGAND_COLOR_OKLAB && alike(mixed(places[i], by_default), mixed(places[i], in_oklab)));
        /* A direction of hue is only of use to a space that has one. */
        for (size_t k = 0; k < 3; ++k) {
            ArgandColorInterpolation turn = by_default, named = in_oklab;
            turn.hue = named.hue = turning[k];
            named.space = ARGAND_COLOR_OKLCH;
            CHECK(mixed(places[i], turn).space == ARGAND_COLOR_OKLCH && alike(mixed(places[i], turn), mixed(places[i], named)));
        }
    }
    /* Zero is what it was: sRGB. */
    CHECK(alike(mixed(.5, (ArgandColorInterpolation){.alpha = ARGAND_ALPHA_STRAIGHT}), (ArgandColor){.channel = {.5, 0, .5}, .alpha = .75}));

    const ArgandGradientStop stops[] = {{.position = 0, .color = red}, {.position = 1, .color = blue}};
    const ArgandRgba colors[] = {{255, 0, 0, 255}, {0, 0, 255, 128}, {0, 255, 0, 255}};
    for (int i = -1; i <= 5; ++i) {
        ArgandColor a, b;
        ArgandGradient gradient = {.stops = stops, .count = 2, .interpolation = by_default}, named = gradient;
        named.interpolation = in_oklab;
        CHECK(!argand_gradient_sample(&gradient, i / 4.0, &a) && !argand_gradient_sample(&named, i / 4.0, &b) && alike(a, b) && a.space == ARGAND_COLOR_OKLAB);
        for (unsigned count = 1; count <= 3; count += 2)
            for (unsigned step = 0; step < 2; ++step) {
                ArgandPaletteRamp ramp = {.palette = {colors, count}, .filter = step ? ARGAND_PALETTE_STEP : ARGAND_PALETTE_LINEAR, .interpolation = by_default}, by_name = ramp;
                by_name.interpolation = in_oklab;
                CHECK(!argand_palette_sample(&ramp, i / 4.0, &a) && !argand_palette_sample(&by_name, i / 4.0, &b) && alike(a, b) && a.space == ARGAND_COLOR_OKLAB);
            }
    }
}

static void compositing(void)
{
    const ArgandCompositeOptions own = {.space = ARGAND_COLOR_DEFAULT, .gamut = ARGAND_GAMUT_DEFAULT},
                                 lab = {.space = ARGAND_COLOR_OKLAB, .gamut = ARGAND_GAMUT_REDUCE_CHROMA}, zero = {0},
                                 linear = {.space = ARGAND_COLOR_LINEAR_SRGB};
    unsigned unlike_zero = 0;
    for (unsigned i = 0; i < 3000; ++i) {
        const ArgandRgba under = random_color(), over = random_color();
        ArgandCompositeOptions a = own, b = lab;
        a.blend = b.blend = (ArgandBlendMode)(i % (ARGAND_BLEND_DISSOLVE + 1));
        a.operation = b.operation = (ArgandCompositeOperator)(i / 31 % (ARGAND_COMPOSITE_LIGHTER + 1));
        a.seed = b.seed = i;
        if (i % 4 == 3) {
            a.hue = b.hue = turning[i / 4 % 3];
            b.space = ARGAND_COLOR_OKLCH;
        }
        ArgandRgba x, y;
        ArgandColor c, d;
        CHECK(!argand_rgba_composite(under, over, &a, &x) && !argand_rgba_composite(under, over, &b, &y) && same(x, y));
        CHECK(!argand_color_composite(argand_color_from_rgba(under), argand_color_from_rgba(over), &a, &c) &&
              !argand_color_composite(argand_color_from_rgba(under), argand_color_from_rgba(over), &b, &d) && alike(c, d) && c.space == b.space);
        CHECK(!argand_rgba_composite(under, over, &zero, &y));
        unlike_zero += !same(x, y);
        /* Without options it stays linear light. */
        CHECK(!argand_rgba_composite(under, over, NULL, &x) && !argand_rgba_composite(under, over, &linear, &y) && same(x, y));
    }
    CHECK(unlike_zero > 1500);
}

static void converting(void)
{
    ArgandColor a, b;
    ArgandRgba x, y, clipped;
    CHECK(!argand_color_convert(outside, ARGAND_COLOR_SRGB, ARGAND_GAMUT_DEFAULT, &a) && !argand_color_convert(outside, ARGAND_COLOR_SRGB, ARGAND_GAMUT_REDUCE_CHROMA, &b) && alike(a, b));
    CHECK(!argand_color_to_rgba(outside, ARGAND_GAMUT_DEFAULT, &x) && !argand_color_to_rgba(outside, ARGAND_GAMUT_REDUCE_CHROMA, &y) && same(x, y));
    CHECK(!argand_color_to_rgba(outside, ARGAND_GAMUT_CLIP, &clipped) && !same(x, clipped));
    CHECK(!argand_color_to_rgba(outside, (ArgandGamutPolicy)0, &x) && same(x, clipped));
    ArgandRgbaConversion few = {.gamut = ARGAND_GAMUT_DEFAULT, .rounding = ARGAND_QUANTIZE_LINEAR, .chroma_steps = 8}, named = few;
    named.gamut = ARGAND_GAMUT_REDUCE_CHROMA;
    CHECK(!argand_color_to_rgba_with(outside, few, &x) && !argand_color_to_rgba_with(outside, named, &y) && same(x, y));
    const ArgandRgba strong = {250, 20, 90, 200};
    CHECK(!argand_rgba_rotate_hue(strong, 100, ARGAND_COLOR_DEFAULT, ARGAND_GAMUT_DEFAULT, ARGAND_QUANTIZE_ENCODED, &x) &&
          !argand_rgba_rotate_hue(strong, 100, ARGAND_COLOR_OKLCH, ARGAND_GAMUT_REDUCE_CHROMA, ARGAND_QUANTIZE_ENCODED, &y) && same(x, y));
    CHECK(!argand_rgba_rotate_hue(strong, 100, ARGAND_COLOR_HSL, ARGAND_GAMUT_CLIP, ARGAND_QUANTIZE_ENCODED, &y) && !same(x, y));
}

static ArgandSampledCell fitted(uint32_t set, ArgandColorSpace space, ArgandGamutPolicy gamut)
{
    const ArgandRgba g = {0, 255, 0, 255}, b = {0, 0, 255, 255}, samples[8] = {g, b, b, g, g, b, b, g};
    const ArgandCellFitOptions options = {.glyphs = ARGAND_GLYPH_SET_QUADRANTS, .set = set, .space = space, .gamut = gamut};
    ArgandSampledCell out;
    CHECK(!argand_cell_fit_for(samples, (ArgandCellSize){2, 4}, &options, &out));
    return out;
}

static bool same_cell(ArgandSampledCell a, ArgandSampledCell b)
{
    return a.glyph_size == b.glyph_size && !memcmp(a.glyph, b.glyph, a.glyph_size) && same(a.style.foreground, b.style.foreground) && same(a.style.background, b.style.background);
}

static void fitting(void)
{
    const ArgandSampledCell lab = fitted(ARGAND_CELL_FIT_SET_SPACE, ARGAND_COLOR_OKLAB, ARGAND_GAMUT_REDUCE_CHROMA);
    CHECK(same_cell(fitted(0, ARGAND_COLOR_DEFAULT, ARGAND_GAMUT_DEFAULT), lab) && same_cell(fitted(ARGAND_CELL_FIT_SET_SPACE, ARGAND_COLOR_DEFAULT, ARGAND_GAMUT_DEFAULT), lab));
    CHECK(!same_cell(fitted(0, (ArgandColorSpace)0, (ArgandGamutPolicy)0), lab));
}

/* A row of grounds under a sweep. */
enum { ACROSS = 24 };
static void swept(ArgandGradientFill fill, ArgandRgba out[ACROSS])
{
    static const ArgandGradientStop stops[] = {{.position = 0, .color = {.channel = {1, .2, 0}, .alpha = 1}}, {.position = 1, .color = {.channel = {0, .3, 1}, .alpha = .6}}};
    const ArgandCellRect whole = {{0, 0}, {ACROSS, 1}};
    fill.gradient.stops = stops;
    fill.gradient.count = 2;
    ArgandFrame *frame;
    ArgandSurfaceView view;
    CHECK(!argand_frame_create(NULL, whole.size, &frame) && !argand_surface_root(frame, &view) && !argand_surface_fill(&view, whole, (ArgandRgba){30, 90, 20, 255}, 0));
    CHECK(!argand_surface_fill_gradient(&view, whole, &fill));
    for (int32_t x = 0; x < ACROSS; ++x) {
        ArgandCellBackground ground;
        CHECK(!argand_frame_background(frame, (ArgandCellPoint){x, 0}, &ground));
        out[x] = ground.color;
    }
    argand_frame_destroy(frame);
}

static void filling(void)
{
    enum { BOTH = ARGAND_GRADIENT_SET_INTERPOLATION | ARGAND_GRADIENT_SET_COMPOSITE };
    ArgandRgba plain[ACROSS], other[ACROSS];
    ArgandGradientFill fill = {0};
    swept(fill, plain);
    fill.interpolation = by_default;
    fill.composite = (ArgandCompositeOptions){.space = ARGAND_COLOR_DEFAULT, .gamut = ARGAND_GAMUT_DEFAULT};
    swept(fill, other);
    CHECK(!memcmp(plain, other, sizeof plain));
    fill.set = BOTH;
    swept(fill, other);
    CHECK(!memcmp(plain, other, sizeof plain));
    /* A direction of hue without a space is a sweep of hues. */
    fill = (ArgandGradientFill){.interpolation.hue = ARGAND_HUE_LONGER};
    swept(fill, plain);
    fill.interpolation.space = ARGAND_COLOR_OKLCH;
    swept(fill, other);
    CHECK(!memcmp(plain, other, sizeof plain));
    fill.interpolation.space = ARGAND_COLOR_OKLAB;
    swept(fill, other);
    CHECK(memcmp(plain, other, sizeof plain));
}

/* A paint of channels: `space` is what its numbers mean and where its stops mix. */
static ArgandColor channels(ArgandPaintChannels paint, double index)
{
    ArgandColor out;
    CHECK(!argand_paint_channels_sample(&paint, (ArgandPaintSample){0}, index, &out));
    return out;
}

static void painting(void)
{
    const ArgandColor stops[] = {red, blue};
    ArgandPaintChannels ramp = {.space = ARGAND_COLOR_DEFAULT, .stops = stops, .stop_count = 2, .stop_position = argand_paint_track_constant(.2)}, named = ramp;
    named.space = ARGAND_COLOR_OKLAB;
    CHECK(channels(ramp, 0).space == ARGAND_COLOR_OKLAB && alike(channels(ramp, 0), channels(named, 0)));
    named.space = ARGAND_COLOR_SRGB;
    CHECK(channels(named, 0).space == ARGAND_COLOR_SRGB && alike(channels(named, 0), (ArgandColor){.channel = {1 - .4, 0, .4}, .alpha = 1}));
    /* A turn of hue from one index to the next is only of use to a space that has one. */
    ramp = (ArgandPaintChannels){.space = ARGAND_COLOR_DEFAULT, .channel = {argand_paint_track_constant(.7), argand_paint_track_constant(.1), argand_paint_track_constant(40)}, .per_index = true, .hue_step = 25};
    named = ramp;
    named.space = ARGAND_COLOR_OKLCH;
    for (int i = 0; i < 5; ++i) CHECK(channels(ramp, i).space == ARGAND_COLOR_OKLCH && alike(channels(ramp, i), channels(named, i)));
    ramp.space = (ArgandColorSpace)(ARGAND_COLOR_DEFAULT + 1);
    ArgandColor kept = blue;
    CHECK(argand_paint_channels_sample(&ramp, (ArgandPaintSample){0}, 0, &kept) == ARGAND_RESULT_INVALID_ARGUMENT && alike(kept, blue));

    /* The gamut of a paint's bytes, and of a painted text. */
    static const ArgandGamutPolicy ways[] = {ARGAND_GAMUT_DEFAULT, ARGAND_GAMUT_REDUCE_CHROMA, ARGAND_GAMUT_CLIP, (ArgandGamutPolicy)0};
    const ArgandPaint paint = {.kind = ARGAND_PAINT_SOLID, .content.solid = outside, .opacity = 1};
    ArgandRgba bytes[4], indexed[4], letters[4];
    ArgandTextLayout *layout;
    const ArgandTextLayoutOptions one_line = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .tab_stop = 4, .base_direction = ARGAND_DIRECTION_LTR};
    CHECK(!argand_text_layout_create_borrowed(NULL, (ArgandByteView){"a", 1}, &one_line, &layout));
    for (int i = 0; i < 4; ++i) {
        CHECK(!argand_paint_sample_rgba(&paint, (ArgandPaintSample){0}, ways[i], &bytes[i]));
        CHECK(!argand_paint_sample_index_rgba(&paint, (ArgandPaintSample){0}, 3, (ArgandRgbaConversion){.gamut = ways[i]}, &indexed[i]));
        ArgandFrame *frame;
        ArgandSurfaceView view;
        ArgandCellView cell;
        CHECK(!argand_frame_create(NULL, (ArgandCellSize){1, 1}, &frame) && !argand_surface_root(frame, &view));
        CHECK(!argand_text_paint(&view, (ArgandCellPoint){0, 0}, layout, &(ArgandTextPaintOptions){.base = {.color.foreground = {1, 1, 1, 255}, .foreground = &paint}, .gamut = ways[i]}));
        CHECK(!argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &cell));
        letters[i] = cell.style.foreground;
        argand_frame_destroy(frame);
        CHECK(same(bytes[i], indexed[i]) && same(bytes[i], letters[i]));
    }
    CHECK(argand_text_paint(&(ArgandSurfaceView){0}, (ArgandCellPoint){0, 0}, layout, &(ArgandTextPaintOptions){.gamut = (ArgandGamutPolicy)(ARGAND_GAMUT_DEFAULT + 1)}) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_text_layout_destroy(layout);
    CHECK(same(bytes[0], bytes[1]) && same(bytes[2], bytes[3]) && !same(bytes[0], bytes[2]));
}

static void refused(void)
{
    enum { BAD = ARGAND_RESULT_INVALID_ARGUMENT };
    const ArgandColor nowhere = {.space = ARGAND_COLOR_DEFAULT, .alpha = 1};
    ArgandColor out = red;
    ArgandRgba bytes = {1, 2, 3, 4};
    ArgandColorSpace space = ARGAND_COLOR_HSL;
    size_t index;
    /* No color is in it, and it is nothing to convert to. */
    CHECK(argand_color_convert(red, ARGAND_COLOR_DEFAULT, ARGAND_GAMUT_CLIP, &out) == BAD && argand_color_convert(nowhere, ARGAND_COLOR_SRGB, ARGAND_GAMUT_CLIP, &out) == BAD);
    CHECK(argand_color_to_rgba(nowhere, ARGAND_GAMUT_DEFAULT, &bytes) == BAD && argand_color_mix(nowhere, red, .5, by_default, &out) == BAD);
    CHECK(!argand_color_space_name(ARGAND_COLOR_DEFAULT) && !argand_color_channel_count(ARGAND_COLOR_DEFAULT) && argand_color_space_parse("default", &space));
    CHECK(argand_palette_nearest((ArgandPaletteView){&bytes, 1}, nowhere, ARGAND_GAMUT_DEFAULT, &index) == BAD);
    /* One past either is no name. */
    const ArgandColorSpace past = (ArgandColorSpace)(ARGAND_COLOR_DEFAULT + 1);
    const ArgandGamutPolicy far = (ArgandGamutPolicy)(ARGAND_GAMUT_DEFAULT + 1);
    CHECK(argand_color_mix(red, blue, .5, (ArgandColorInterpolation){.space = past}, &out) == BAD && argand_color_mix(red, blue, .5, (ArgandColorInterpolation){.gamut = far}, &out) == BAD);
    CHECK(argand_rgba_composite(bytes, bytes, &(ArgandCompositeOptions){.space = past}, &bytes) == BAD && argand_rgba_composite(bytes, bytes, &(ArgandCompositeOptions){.gamut = far}, &bytes) == BAD);
    CHECK(argand_color_to_rgba(red, far, &bytes) == BAD && argand_rgba_rotate_hue(bytes, 1, past, ARGAND_GAMUT_CLIP, ARGAND_QUANTIZE_ENCODED, &bytes) == BAD);
    CHECK(alike(out, red) && same(bytes, (ArgandRgba){1, 2, 3, 4}) && space == ARGAND_COLOR_HSL);
}

int main(void)
{
    mixing();
    compositing();
    converting();
    fitting();
    filling();
    painting();
    refused();
    return EXIT_SUCCESS;
}
