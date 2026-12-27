/* Colors for telling things apart: one lightness, one chroma, hues far from all before them, a contrast that is held. */
#include <argand/color.h>
#include <argand/palette.h>
#include <argand/scene.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

static ArgandColor lab(ArgandRgba color, ArgandColorSpace space)
{
    ArgandColor out;
    OK(argand_color_convert(argand_color_from_rgba(color), space, ARGAND_GAMUT_CLIP, &out));
    return out;
}

static double between(ArgandRgba a, ArgandRgba b)
{
    const ArgandColor x = lab(a, ARGAND_COLOR_OKLAB), y = lab(b, ARGAND_COLOR_OKLAB);
    return sqrt(pow(x.channel[0] - y.channel[0], 2) + pow(x.channel[1] - y.channel[1], 2) + pow(x.channel[2] - y.channel[2], 2));
}

static double nearest_of(const ArgandRgba *colors, size_t count)
{
    double least = 9;
    for (size_t i = 0; i < count; ++i)
        for (size_t j = 0; j < i; ++j) least = fmin(least, between(colors[i], colors[j]));
    return least;
}

static bool same(ArgandRgba a, ArgandRgba b) { return !memcmp(&a, &b, sizeof a); }

static void contrast(void)
{
    const ArgandRgba black = {0, 0, 0, 255}, white = {255, 255, 255, 255}, gray = {118, 118, 118, 255};
    CHECK(fabs(argand_color_contrast(black, white) - 21) < 1e-9 && argand_color_contrast(white, black) == argand_color_contrast(black, white));
    CHECK(argand_color_contrast(gray, gray) == 1);
    CHECK(fabs(argand_color_contrast(gray, white) - 4.54) < 0.01);         /* As every table of it says. */
    CHECK(argand_color_contrast((ArgandRgba){0, 0, 0, 9}, white) == argand_color_contrast(black, white));
}

/* Of one lightness and one chroma, and the first ones stay when more are asked for. */
static void alike_but_for_the_hue(void)
{
    ArgandRgba few[5], many[24];
    OK(argand_colors_apart(NULL, few, 5));
    OK(argand_colors_apart(NULL, many, 24));
    CHECK(!memcmp(few, many, sizeof few));
    for (size_t i = 0; i < 24; ++i) {
        const ArgandColor c = lab(many[i], ARGAND_COLOR_OKLCH);
        CHECK(many[i].alpha == 255 && fabs(c.channel[0] - 0.75) < 0.004 && fabs(c.channel[1] - 0.12) < 0.004);
    }
    /* How near the two nearest are: 0.24 sin(a / 2), where the least angle a is a turn halved as often as it takes. */
    static const struct { size_t count; double least; } far[] = {{2, 0.24}, {3, 0.1697}, {4, 0.1697}, {8, 0.0918}, {16, 0.0468}, {24, 0.0235}};
    for (size_t i = 0; i < 6; ++i) CHECK(fabs(nearest_of(many, far[i].count) - far[i].least) < 0.004);
}

static void what_is_asked_for(void)
{
    ArgandRgba first[2], turned[2], other[2];
    OK(argand_colors_apart(&(ArgandColorsApart){.lightness = 0.6, .chroma = 0.05}, first, 2));
    OK(argand_colors_apart(&(ArgandColorsApart){.lightness = 0.6, .chroma = 0.05, .turn = 90}, turned, 2));
    OK(argand_colors_apart(&(ArgandColorsApart){.lightness = 0.6, .chroma = 0.05, .turn = -270}, other, 2));
    const ArgandColor a = lab(first[0], ARGAND_COLOR_OKLCH), b = lab(turned[0], ARGAND_COLOR_OKLCH);
    CHECK(fabs(a.channel[0] - 0.6) < 0.004 && fabs(a.channel[1] - 0.05) < 0.004);
    CHECK(fabs(fmod(b.channel[2] - a.channel[2] + 360, 360) - 90) < 4);
    CHECK(!memcmp(turned, other, sizeof turned));
    /* More chroma than there is at every hue: as much as there is, and the same for each. */
    ArgandRgba full[12];
    OK(argand_colors_apart(&(ArgandColorsApart){.chroma = 0.4}, full, 12));
    double least = 1, most = 0;
    for (size_t i = 0; i < 12; ++i) {
        const double chroma = lab(full[i], ARGAND_COLOR_OKLCH).channel[1];
        least = fmin(least, chroma);
        most = fmax(most, chroma);
    }
    CHECK(least > 0.12 && most - least < 0.006);
}

/* On every ground, the contrast is held for each color, and they still differ. */
static void on_every_ground(void)
{
    ArgandRgba colors[40];
    for (unsigned gray = 0; gray < 256; gray += 3)
        for (int tint = 0; tint < 3; ++tint) {
            const ArgandRgba ground = {(uint8_t)gray, (uint8_t)(tint == 1 ? gray / 2 : gray), (uint8_t)(tint == 2 ? 255 - gray : gray), 255};
            OK(argand_colors_apart(&(ArgandColorsApart){.ground = ground}, colors, 40));
            for (size_t i = 0; i < 40; ++i) CHECK(argand_color_contrast(colors[i], ground) >= 3);
            CHECK(nearest_of(colors, 6) > 0.035);    /* 0.1 sin(45 / 2) for a chroma of 0.05, less the bytes. */
        }
    /* A dark ground leaves the stock lightness as it is, a light one makes them darker. */
    const ArgandRgba night = {12, 13, 22, 255}, paper = {250, 248, 240, 255};
    ArgandRgba stock[4], on[4];
    OK(argand_colors_apart(NULL, stock, 4));
    OK(argand_colors_apart(&(ArgandColorsApart){.ground = night, .contrast = 4.5}, on, 4));
    CHECK(!memcmp(stock, on, sizeof on));
    OK(argand_colors_apart(&(ArgandColorsApart){.ground = paper, .contrast = 4.5}, on, 4));
    for (size_t i = 0; i < 4; ++i) CHECK(argand_color_contrast(on[i], paper) >= 4.5 && lab(on[i], ARGAND_COLOR_OKLCH).channel[0] < 0.6);
    /* An alpha of zero is no ground at all. */
    OK(argand_colors_apart(&(ArgandColorsApart){.ground = {250, 248, 240, 0}, .contrast = 4.5}, on, 4));
    CHECK(!memcmp(stock, on, sizeof on));
}

static void refused(void)
{
    ArgandRgba out[2] = {{1, 2, 3, 4}, {5, 6, 7, 8}};
    const ArgandRgba before[2] = {{1, 2, 3, 4}, {5, 6, 7, 8}};
    static const ArgandColorsApart bad[] = {{.lightness = -0.1}, {.lightness = 1.1}, {.chroma = -1}, {.chroma = NAN}, {.contrast = 0.5},
        {.contrast = 22}, {.turn = INFINITY}, {.lightness = NAN}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) CHECK(argand_colors_apart(&bad[i], out, 2) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_colors_apart(NULL, NULL, 2) == ARGAND_RESULT_INVALID_ARGUMENT);
    /* No color stands out that much from a gray, and near white there are no two that differ. */
    CHECK(argand_colors_apart(&(ArgandColorsApart){.ground = {118, 118, 118, 255}, .contrast = 7}, out, 2) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_colors_apart(&(ArgandColorsApart){.ground = {0, 0, 0, 255}, .contrast = 20}, out, 2) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(!memcmp(out, before, sizeof out));
    OK(argand_colors_apart(NULL, NULL, 0));
}

/* An entry of a palette file made of them. */
static void entry(void)
{
    const ArgandByteView json = TEXT("[{\"id\":\"runs\",\"background\":\"#faf8f0\",\"apart\":{\"count\":6,\"contrast\":4.5}},"
        "{\"apart\":{\"count\":3,\"lightness\":0.6,\"chroma\":5e-2,\"turn\":-20,\"note\":[1]},\"id\":\"plain\"},{\"id\":\"as ever\",\"colors\":[0]}]");
    ArgandPaletteSet *set;
    ArgandNamedPalette got;
    ArgandRgba want[6];
    OK(argand_palette_set_decode_json(json, NULL, NULL, &set));
    OK(argand_palette_set_find(set, TEXT("runs"), &got));
    OK(argand_colors_apart(&(ArgandColorsApart){.ground = {0xfa, 0xf8, 0xf0, 255}, .contrast = 4.5}, want, 6));
    CHECK(got.colors.count == 6 && !memcmp(got.colors.colors, want, sizeof want));
    OK(argand_palette_set_find(set, TEXT("plain"), &got));
    OK(argand_colors_apart(&(ArgandColorsApart){.lightness = 0.6, .chroma = 0.05, .turn = -20}, want, 3));
    CHECK(got.colors.count == 3 && !memcmp(got.colors.colors, want, 3 * sizeof *want));
    OK(argand_palette_set_find(set, TEXT("as ever"), &got));
    CHECK(got.colors.count == 1 && same(got.colors.colors[0], (ArgandRgba){0, 0, 0, 255}));
    argand_palette_set_destroy(set);

    set = NULL;
    static const struct { const char *json; ArgandResult result; } bad[] = {
        {"[{\"id\":\"a\",\"apart\":{\"count\":2},\"colors\":[0]}]", ARGAND_RESULT_INVALID_ARGUMENT},   /* Either. */
        {"[{\"id\":\"a\",\"apart\":{}}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"contrast\":3}}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"count\":0}}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"count\":1.5}}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"count\":2,\"count\":2}}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"count\":\"2\"}}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"count\":2,\"lightness\":3}}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"count\":2,\"turn\":-}}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"count\":2,\"turn\":1e999}}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":[2]}]", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"count\":2}", ARGAND_RESULT_INVALID_ARGUMENT},
        {"[{\"id\":\"a\",\"apart\":{\"count\":257}}]", ARGAND_RESULT_OUT_OF_RANGE},
        {"[{\"id\":\"a\",\"background\":\"#000000\",\"apart\":{\"count\":2,\"contrast\":20}}]", ARGAND_RESULT_OUT_OF_RANGE},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        const ArgandResult r = argand_palette_set_decode_json((ArgandByteView){bad[i].json, strlen(bad[i].json)}, NULL, NULL, &set);
        if (r != bad[i].result) fprintf(stderr, "%s gave %d\n", bad[i].json, (int)r);
        CHECK(r == bad[i].result && !set);
    }
}

static void say(ArgandScene *scene, const char *command)
{
    const ArgandResult r = argand_scene_command(scene, (ArgandByteView){command, strlen(command)});
    if (r) fprintf(stderr, "%s\n", argand_scene_error(scene));
    CHECK(!r);
}

/* A scene paints with an entry that is made of them. */
static void in_a_scene(void)
{
    ArgandScene *scene;
    const ArgandFrame *frame;
    ArgandRgba want[4];
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    say(scene, "{\"op\":\"palette-set\",\"id\":\"ours\",\"json\":[{\"id\":\"runs\",\"background\":\"#faf8f0\","
               "\"apart\":{\"count\":4,\"contrast\":4.5}}]}");
    say(scene, "{\"op\":\"paint\",\"id\":\"p\",\"kind\":\"palette\",\"field\":{\"pattern\":\"linear\",\"scaleX\":40,\"scaleY\":1},"
               "\"palette\":{\"named\":{\"set\":\"ours\",\"palette\":\"runs\"}}}");
    say(scene, "{\"op\":\"material\",\"id\":\"m\",\"ink\":\"p\"}");
    say(scene, "{\"op\":\"rule\",\"id\":\"r\",\"material\":\"m\"}");
    OK(argand_scene_render(scene, (ArgandCellSize){40, 2}, &frame));
    OK(argand_colors_apart(&(ArgandColorsApart){.ground = {0xfa, 0xf8, 0xf0, 255}, .contrast = 4.5}, want, 4));
    bool first = false;
    for (int32_t x = 0; x < 40; ++x) {
        ArgandCellView cell;
        OK(argand_frame_cell(frame, (ArgandCellPoint){x, 0}, &cell));
        first = first || same(cell.style.foreground, want[0]);
    }
    CHECK(first);
    argand_scene_destroy(scene);
}

int main(void)
{
    contrast();
    alike_but_for_the_hue();
    what_is_asked_for();
    on_every_ground();
    refused();
    entry();
    in_a_scene();
    return 0;
}
