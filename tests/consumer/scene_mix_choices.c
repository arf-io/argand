/* Every mix choice the scene layer names reaches the rule it names: the
 * mix options' rounding (mix-text) and cell art's base and mix. Each frame
 * cell is checked against the shared functions of <argand/mix.h> under
 * the constant the name stands for; text-effect's FLATTEN mix rules and
 * wait's mixed sequence ink likewise. */
#include <argand/scene.h>
#include <argand/mix.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"scene_mix_choices line %d: %s\n",__LINE__,#condition); exit(EXIT_FAILURE); } } while (0)

static const ArgandCellStyle under = {.foreground = {0x20, 0x40, 0x60, 255}, .background = {0xc8, 0x0a, 0x00, 255}};
static const ArgandByteView upper = {"\xe2\x96\x80", 3};

static ArgandCellView render(const char *const *steps, size_t count)
{
    static ArgandScene *scene;
    if (scene) argand_scene_destroy(scene);
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    for (size_t i = 0; i < count; ++i)
        if (argand_scene_command(scene, (ArgandByteView){steps[i], strlen(steps[i])}) != ARGAND_RESULT_OK) {
            fprintf(stderr, "command failed: %s\n  %s\n", argand_scene_error(scene), steps[i]);
            exit(EXIT_FAILURE);
        }
    CHECK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL) == ARGAND_RESULT_OK);
    const ArgandFrame *frame;
    CHECK(argand_scene_render(scene, (ArgandCellSize){4, 1}, &frame) == ARGAND_RESULT_OK);
    ArgandCellView cell;
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &cell) == ARGAND_RESULT_OK);
    return cell;
}

static int same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue; }
static ArgandRgba opaque(ArgandRgba c) { c.alpha = 255; return c; }

static const char screen[] = "{\"op\":\"box\",\"id\":\"screen\",\"kind\":\"stack\",\"item\":{\"columns\":{\"min\":4,\"max\":4,"
                             "\"bounded\":true},\"rows\":{\"min\":1,\"max\":1,\"bounded\":true}}}";
static const char under_art[] = "{\"op\":\"art\",\"id\":\"under\",\"size\":{\"columns\":1,\"rows\":1},\"cells\":[[9600,2113632,13109760]]}";
static const char under_cell[] = "{\"op\":\"cell-art\",\"id\":\"beneath\",\"parent\":\"screen\",\"art\":\"under\"}";

static void mix_text(void)
{
    static const char *const names[] = {"nearest", "truncate-permille"};
    static const ArgandMixRounding rules[] = {ARGAND_MIX_ROUND_NEAREST, ARGAND_MIX_TRUNCATE_PERMILLE};
    ArgandRgba seen[2];
    for (int i = 0; i < 2; ++i) {
        char text[512];
        snprintf(text, sizeof text, "{\"op\":\"mix-text\",\"id\":\"text\",\"parent\":\"screen\",\"text\":\"a\",\"ink\":{\"color\":\"#0064ff\",\"alpha\":0.3335},"
                 "\"scrim\":{\"color\":\"#0064ff\",\"alpha\":0.3335},\"mix\":{\"rounding\":\"%s\"}}", names[i]);
        const char *const steps[] = {screen, under_art, under_cell, text};
        const ArgandCellView cell = render(steps, 4);
        const ArgandMixRules r = {.rounding = rules[i]};
        const ArgandRgba ink = {0, 0x64, 0xff, 255};
        const ArgandRgba bg = opaque(argand_rgba_mix(argand_glyph_flatten(upper, under, &r), ink, .3335, &r));
        CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'a');
        CHECK(same(cell.style.background, bg) && same(cell.style.foreground, opaque(argand_rgba_mix(bg, ink, .3335, &r))));
        seen[i] = cell.style.background;
    }
    CHECK(!same(seen[0], seen[1]));
}

static void cell_art(void)
{
    static const char *const bases[] = {"flatten", "background"}, *const mixes[] = {"encoded", "linear"};
    static const ArgandFlatten flattens[] = {ARGAND_FLATTEN_COVERAGE, ARGAND_FLATTEN_BACKGROUND};
    static const ArgandMixRounding roundings[] = {ARGAND_MIX_ROUND_NEAREST, ARGAND_MIX_LINEAR_LIGHT};
    static const char over_art[] = "{\"op\":\"art\",\"id\":\"over\",\"size\":{\"columns\":1,\"rows\":1},\"cells\":[[65,16777215,255]]}";
    ArgandRgba seen[4];
    for (int b = 0; b < 2; ++b)
        for (int m = 0; m < 2; ++m) {
            char over[256];
            snprintf(over, sizeof over, "{\"op\":\"cell-art\",\"id\":\"top\",\"parent\":\"screen\",\"art\":\"over\",\"opacity\":0.4,\"base\":\"%s\",\"mix\":\"%s\"}",
                     bases[b], mixes[m]);
            const char *const steps[] = {screen, under_art, over_art, under_cell, over};
            const ArgandCellView cell = render(steps, 5);
            const ArgandMixRules r = {.rounding = roundings[m], .flatten = flattens[b]};
            const ArgandRgba base = argand_glyph_flatten(upper, under, &r);
            CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'A');
            CHECK(same(cell.style.foreground, argand_rgba_mix(base, (ArgandRgba){255, 255, 255, 255}, .4, &r)));
            CHECK(same(cell.style.background, argand_rgba_mix(base, (ArgandRgba){0, 0, 255, 255}, .4, &r)));
            seen[b * 2 + m] = cell.style.background;
        }
    for (int i = 0; i < 4; ++i)
        for (int j = i + 1; j < 4; ++j) CHECK(!same(seen[i], seen[j]));
    /* The packed form is three words a cell: any other count is refused and says so; the right count is taken. */
    ArgandScene *scene;
    CHECK(argand_scene_create(NULL, NULL, &scene) == ARGAND_RESULT_OK && argand_scene_register_stock(scene) == ARGAND_RESULT_OK);
    static const char *const short_art[] = {
        "{\"op\":\"art\",\"id\":\"packed\",\"size\":{\"columns\":1,\"rows\":1},\"words\":[65]}",
        "{\"op\":\"art\",\"id\":\"packed\",\"size\":{\"columns\":2,\"rows\":1},\"words\":[65,16777215,255]}",
        "{\"op\":\"art\",\"id\":\"packed\",\"size\":{\"columns\":1,\"rows\":1},\"words\":[65,16777215,255,66]}",
    };
    for (size_t i = 0; i < sizeof short_art / sizeof *short_art; ++i) {
        CHECK(argand_scene_command(scene, (ArgandByteView){short_art[i], strlen(short_art[i])}) != ARGAND_RESULT_OK);
        CHECK(strstr(argand_scene_error(scene), "words") && strstr(argand_scene_error(scene), "Three words a cell"));
    }
    static const char packed[] = "{\"op\":\"art\",\"id\":\"packed\",\"size\":{\"columns\":1,\"rows\":1},\"words\":[65,16777215,255]}";
    CHECK(argand_scene_command(scene, (ArgandByteView){packed, strlen(packed)}) == ARGAND_RESULT_OK);
    argand_scene_destroy(scene);
}

/* text-effect's effect.mix reaches the FLATTEN ink's rules: the background
 * flatten keeps the beneath cell's background, the stock flatten mixes the
 * half block's ink in. */
static void text_effect_mix(void)
{
    ArgandRgba seen[2];
    for (int i = 0; i < 2; ++i) {
        char text[512];
        snprintf(text, sizeof text, "{\"op\":\"text-effect\",\"id\":\"text\",\"parent\":\"screen\",\"text\":\"a\",\"foreground\":\"#0064ff\","
                 "\"effect\":{\"visibility\":\"visible\",\"ink\":\"flatten\"%s}}", i ? ",\"mix\":{\"rounding\":\"weighted\",\"flatten\":\"background\"}" : "");
        const char *const steps[] = {screen, under_art, under_cell, text};
        const ArgandCellView cell = render(steps, 4);
        CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'a');
        const ArgandMixRules r = i ? (ArgandMixRules){.rounding = ARGAND_MIX_ROUND_WEIGHTED, .flatten = ARGAND_FLATTEN_BACKGROUND} : (ArgandMixRules){0};
        CHECK(same(cell.style.background, opaque(argand_glyph_flatten(upper, under, &r))));
        seen[i] = cell.style.background;
    }
    CHECK(!same(seen[0], seen[1]));
}

/* wait's sequence and mixed ink: the first frame of the sequence, its ink
 * mixed at inkAlpha over the flattened cell beneath. */
static void wait_ink(void)
{
    static const char wait[] = "{\"op\":\"wait\",\"id\":\"spin\",\"parent\":\"screen\",\"phaseUs\":1000000,\"sequence\":\"xy\","
                               "\"ink\":\"#0064ff\",\"inkAlpha\":0.5}";
    const char *const steps[] = {screen, under_art, under_cell, wait};
    const ArgandCellView cell = render(steps, 4);
    CHECK(cell.glyph.count == 1 && cell.glyph.data[0] == 'x');
    const ArgandRgba beneath = opaque(argand_glyph_flatten(upper, under, NULL)), ink = {0, 0x64, 0xff, 255};
    CHECK(same(cell.style.foreground, opaque(argand_rgba_mix(beneath, ink, .5, NULL))));
}

int main(void)
{
    mix_text();
    cell_art();
    text_effect_mix();
    wait_ink();
    puts("scene_mix_choices: every named rule reached");
    return 0;
}
