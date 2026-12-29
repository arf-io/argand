#include <argand/blend.h>
#include <string.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "line %d: %s\n", __LINE__, #e); exit(1); } } while (0)
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static void near(double actual, double reference)
{
    if (!(fabs(actual - reference) <= 1e-12)) {
        fprintf(stderr, "expected %.17g, found %.17g\n", reference, actual);
        exit(1);
    }
}

static void all_blends(void)
{
    const struct { const char *name; double gray; } cases[] = {
        {"normal",.75},{"multiply",.1875},{"screen",.8125},{"overlay",.375},
        {"darken",.25},{"lighten",.75},{"color-dodge",1},{"color-burn",0},
        {"hard-light",.625},{"soft-light",.375},{"difference",.5},{"exclusion",.625},
        {"hue",.25},{"saturation",.25},{"color",.25},{"luminosity",.75},
        {"add",1},{"subtract",0},{"divide",1.0/3},{"linear-burn",0},
        {"linear-light",.75},{"vivid-light",.5},{"pin-light",.5},{"hard-mix",1},
        {"darker-color",.25},{"lighter-color",.75},{"dissolve",.75}
    };
    const ArgandColor b = {.space=ARGAND_COLOR_SRGB,.channel={.25,.25,.25},.alpha=1}, s = {.space=ARGAND_COLOR_SRGB,.channel={.75,.75,.75},.alpha=1};
    ArgandCompositeOptions spec = {.space = ARGAND_COLOR_SRGB};
    ArgandColor color;
    CHECK(COUNT(cases) == ARGAND_BLEND_DISSOLVE + 1u);
    for (unsigned i = 0; i < COUNT(cases); ++i) {
        CHECK(argand_blend_mode_parse(cases[i].name, &spec.blend) == ARGAND_RESULT_OK &&
              spec.blend == (ArgandBlendMode)i);
        CHECK(argand_color_composite(b, s, &spec, &color) == ARGAND_RESULT_OK && color.alpha == 1);
        for (unsigned j = 0; j < 3; ++j) near(color.channel[j], cases[i].gray);
    }
    CHECK(argand_blend_mode_parse("none", &spec.blend) == ARGAND_RESULT_OK && spec.blend == ARGAND_BLEND_NORMAL);
    CHECK(argand_blend_mode_parse("Multiply", &spec.blend) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY &&
          spec.blend == ARGAND_BLEND_NORMAL);
    CHECK(argand_blend_mode_parse(NULL, &spec.blend) == ARGAND_RESULT_INVALID_ARGUMENT);

    const ArgandColor backdrop = {.space=ARGAND_COLOR_SRGB,.channel={.2,.4,.6},.alpha=1};
    const ArgandColor source = {.space=ARGAND_COLOR_SRGB,.channel={.8,.4,.1},.alpha=1};
    const double expected[][3] = {
        {.5408571428571429,.3122857142857143,.14085714285714286},
        {.0785,.4285,.7785},
        {.362 + (.675-.362)*.362/.387, .362 + (.275-.362)*.362/.387,0},
        {.325,.525,.725}
    };
    for (unsigned i = 0; i < COUNT(expected); ++i) {
        spec.blend = (ArgandBlendMode)(ARGAND_BLEND_HUE + i);
        CHECK(argand_color_composite(backdrop, source, &spec, &color) == ARGAND_RESULT_OK);
        for (unsigned j = 0; j < 3; ++j) near(color.channel[j], expected[i][j]);
    }
    spec.blend = ARGAND_BLEND_HARD_MIX;
    CHECK(argand_color_composite((ArgandColor){.space=ARGAND_COLOR_SRGB,.channel={0,1,.7},.alpha=1},
                                 (ArgandColor){.space=ARGAND_COLOR_SRGB,.channel={1,0,.23},.alpha=1}, &spec, &color) == ARGAND_RESULT_OK);
    CHECK(color.channel[0] == 1 && color.channel[1] == 1 && color.channel[2] == 0);
    CHECK(argand_color_composite((ArgandColor){.space=ARGAND_COLOR_SRGB,.channel={nextafter(.5,0),0,0},.alpha=1},
                                 (ArgandColor){.space=ARGAND_COLOR_SRGB,.channel={.5,0,0},.alpha=1}, &spec, &color) == ARGAND_RESULT_OK);
    CHECK(color.channel[0] == 0);
    for (unsigned i = 0; i <= 255; ++i) {
        ArgandRgba packed;
        const ArgandRgba d = {(uint8_t)i,0,0,255}, t = {(uint8_t)(255-i),0,0,255};
        CHECK(argand_rgba_composite(d,t,&spec,&packed) == ARGAND_RESULT_OK && packed.red == 255);
    }
}

static void all_operators(void)
{
    const struct { const char *name; double top, bottom; } cases[] = {
        {"source-over",.6,.16},{"source",.6,0},{"destination",0,.4},{"clear",0,0},
        {"source-in",.24,0},{"source-out",.36,0},{"source-atop",.24,.16},
        {"destination-over",.36,.4},{"destination-in",0,.24},{"destination-out",0,.16},
        {"destination-atop",.36,.24},{"xor",.36,.16},{"lighter",.6,.4}
    };
    const ArgandColor b = {.space=ARGAND_COLOR_SRGB,.channel={0,0,1},.alpha=.4}, s = {.space=ARGAND_COLOR_SRGB,.channel={1,0,0},.alpha=.6};
    ArgandCompositeOptions spec = {.space = ARGAND_COLOR_SRGB};
    ArgandColor color;
    CHECK(COUNT(cases) == ARGAND_COMPOSITE_LIGHTER + 1u);
    for (unsigned i = 0; i < COUNT(cases); ++i) {
        CHECK(argand_composite_operator_parse(cases[i].name, &spec.operation) == ARGAND_RESULT_OK &&
              spec.operation == (ArgandCompositeOperator)i);
        CHECK(argand_color_composite(b,s,&spec,&color) == ARGAND_RESULT_OK);
        const double alpha = cases[i].top + cases[i].bottom;
        near(color.alpha,alpha);
        near(color.channel[0],alpha ? cases[i].top/alpha : 0);
        near(color.channel[1],0);
        near(color.channel[2],alpha ? cases[i].bottom/alpha : 0);
    }
    CHECK(argand_composite_operator_parse("source-under",&spec.operation) ==
          ARGAND_RESULT_UNSUPPORTED_CAPABILITY && spec.operation == ARGAND_COMPOSITE_LIGHTER);
    ArgandRgba out;
    const ArgandRgba blue = {0,0,255,255}, red = {255,0,0,255};
    CHECK(argand_rgba_composite(blue,red,&spec,&out) == ARGAND_RESULT_OK &&
          out.red == 255 && out.blue == 255 && out.alpha == 255);
    spec.operation = ARGAND_COMPOSITE_SOURCE_OVER;
    spec.blend = ARGAND_BLEND_MULTIPLY;
    CHECK(argand_color_composite((ArgandColor){.space=ARGAND_COLOR_SRGB,.channel={0,0,1},.alpha=0},s,&spec,&color) == ARGAND_RESULT_OK &&
          color.channel[0] == 1 && color.channel[2] == 0 && color.alpha == .6);
    spec.blend = (ArgandBlendMode)99;
    CHECK(argand_color_composite(b,s,&spec,&color) == ARGAND_RESULT_INVALID_ARGUMENT &&
          color.channel[0] == 1 && color.alpha == .6);
}

static void gamma_and_dissolve(void)
{
    const ArgandRgba black = {0,0,0,255}, white = {255,255,255,128};
    ArgandRgba out, other;
    CHECK(argand_rgba_composite(black,white,NULL,&out) == ARGAND_RESULT_OK &&
          out.red == 188 && out.alpha == 255);
    ArgandCompositeOptions spec = {.space = ARGAND_COLOR_SRGB};
    CHECK(argand_rgba_composite(black,white,&spec,&out) == ARGAND_RESULT_OK &&
          out.red == 128 && out.alpha == 255);
    spec.space = ARGAND_COLOR_OKLAB;
    CHECK(argand_rgba_composite(black,white,&spec,&out) == ARGAND_RESULT_OK &&
          out.red == 100 && out.alpha == 255);
    spec.space = ARGAND_COLOR_OKLCH;
    CHECK(argand_rgba_composite(black,white,&spec,&out) == ARGAND_RESULT_OK &&
          out.red == 100 && out.alpha == 255);
    spec.blend = ARGAND_BLEND_DISSOLVE;
    spec.seed = UINT64_C(0x4aa6022ff22400dc);
    spec.space = ARGAND_COLOR_SRGB;
    unsigned highs = 0;
    for (uint64_t i = 0; i < 4096; ++i) {
        spec.sample_index = i;
        CHECK(argand_rgba_composite(black,white,&spec,&out) == ARGAND_RESULT_OK &&
              argand_rgba_composite(black,white,&spec,&other) == ARGAND_RESULT_OK);
        CHECK(out.alpha == 255 && out.red == other.red && (out.red == 0 || out.red == 255));
        highs += out.red == 255;
    }
    CHECK(highs > 1800 && highs < 2300);
}

static void exact_boundaries(void)
{
    const ArgandColor green = {.space=ARGAND_COLOR_SRGB,.channel={0,11.0/64,0},.alpha=1};
    const ArgandColor blue = {.space=ARGAND_COLOR_SRGB,.channel={0,0,59.0/64},.alpha=1};
    ArgandCompositeOptions spec = {.space=ARGAND_COLOR_SRGB,.blend=ARGAND_BLEND_LIGHTER_COLOR};
    ArgandColor got;
    CHECK(argand_color_composite(green,blue,&spec,&got) == ARGAND_RESULT_OK &&
          got.channel[1] == green.channel[1] && got.channel[2] == 0);
    spec.blend = ARGAND_BLEND_DARKER_COLOR;
    CHECK(argand_color_composite(blue,green,&spec,&got) == ARGAND_RESULT_OK &&
          got.channel[1] == 0 && got.channel[2] == blue.channel[2]);

    spec.blend = ARGAND_BLEND_COLOR_DODGE;
    const ArgandRgba backdrop = {210,210,210,255}, source = {3,3,3,255};
    ArgandRgba color;
    CHECK(argand_rgba_composite(backdrop,source,&spec,&color) == ARGAND_RESULT_OK &&
          color.red == 213 && color.green == 213 && color.blue == 213);

    const double tiny = nextafter(0,1);
    spec.blend = ARGAND_BLEND_NORMAL;
    const ArgandColor tiny_blue = {.space=ARGAND_COLOR_SRGB,.channel={0,0,1},.alpha=tiny};
    for (double alpha=.25; alpha<=.75; alpha+=.25) {
        const ArgandColor red = {.space=ARGAND_COLOR_SRGB,.channel={1,0,0},.alpha=alpha};
        spec.operation = ARGAND_COMPOSITE_SOURCE_ATOP;
        CHECK(argand_color_composite(tiny_blue,red,&spec,&got) == ARGAND_RESULT_OK &&
              got.alpha == tiny && got.channel[0] == alpha && got.channel[2] == 1-alpha);
        spec.operation = ARGAND_COMPOSITE_DESTINATION_ATOP;
        CHECK(argand_color_composite(red,tiny_blue,&spec,&got) == ARGAND_RESULT_OK &&
              got.alpha == tiny && got.channel[0] == alpha && got.channel[2] == 1-alpha);
    }
}

/* The mix of today takes no method but its own and no characters; what it has not is refused, and nothing is written. */
static void methods(void)
{
    const ArgandRgba beneath = {10, 20, 30, 255}, above = {200, 100, 50, 128}, before = {1, 2, 3, 4};
    ArgandCompositeOptions options = {.space = ARGAND_COLOR_LINEAR_SRGB, .method = ARGAND_COMPOSITE_METHOD_CHANNELS};
    ArgandRgba plain, out;
    CHECK(argand_rgba_composite(beneath, above, NULL, &plain) == ARGAND_RESULT_OK);
    CHECK(argand_rgba_composite(beneath, above, &options, &out) == ARGAND_RESULT_OK && !memcmp(&out, &plain, sizeof out));
    const struct { ArgandCompositeMethod method; uint32_t glyphs; } bad[] = {
        {ARGAND_COMPOSITE_METHOD_SUBCELL, 0}, {ARGAND_COMPOSITE_METHOD_SUBCELL, ARGAND_GLYPH_SET_QUADRANTS}, {(ArgandCompositeMethod)2, 0},
        {ARGAND_COMPOSITE_METHOD_CHANNELS, ARGAND_GLYPH_SET_QUADRANTS}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        options.method = bad[i].method;
        options.glyphs = bad[i].glyphs;
        out = before;
        CHECK(argand_rgba_composite(beneath, above, &options, &out) == ARGAND_RESULT_INVALID_ARGUMENT && !memcmp(&out, &before, sizeof out));
    }
}

int main(void)
{
    methods();
    all_blends();
    all_operators();
    gamma_and_dissolve();
    exact_boundaries();
    puts("All blend and Porter-Duff names, independent numeric fixtures, gamma and dissolve passed.");
    return EXIT_SUCCESS;
}
