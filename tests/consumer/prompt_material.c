/* A prompt as a material, with no callback: a paint for the field behind
 * it, for the selection and for the ink of each character, and stock
 * twinkling cells beneath the text. In C and from a scene document. */
#include <argand/editor.h>
#include <argand/prompt.h>
#include <argand/scene.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "prompt material consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

enum { W = 24, H = 3 };
static const ArgandCellSize SIZE = {W, H};
static const ArgandMountOptions display = {.enabled = true, .focusable = false, .hit_testable = false};

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue; }

static ArgandCellView cell(ArgandTree *tree, int32_t x, int32_t y)
{
    ArgandCellView c;
    OK(argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){x, y}, &c));
    return c;
}

/* A hue that turns 40 degrees per index, and a lightness that falls per index. */
static ArgandPaint hue(void)
{
    ArgandPaint p = {.kind = ARGAND_PAINT_CHANNELS, .opacity = 1};
    p.content.channels = (ArgandPaintChannels){.space = ARGAND_COLOR_OKLCH, .per_index = true, .hue_step = 40,
        .channel = {argand_paint_track_constant(.78), argand_paint_track_constant(.13), argand_paint_track_constant(30), argand_paint_track_constant(0)}};
    return p;
}
static ArgandPaint bands(void)
{
    ArgandPaint p = {.kind = ARGAND_PAINT_CHANNELS, .opacity = 1};
    p.content.channels = (ArgandPaintChannels){.space = ARGAND_COLOR_OKLCH, .per_index = true,
        .channel = {{.initial = .5, .step = -.15, .minimum = 0, .maximum = 1}, argand_paint_track_constant(.08), argand_paint_track_constant(260), argand_paint_track_constant(0)}};
    return p;
}

static void in_c(void)
{
    ArgandEditor *editor;
    ArgandTree *tree;
    ArgandNodeId prompt;
    OK(argand_editor_create(NULL, (ArgandByteView){"night\nsky", 9}, NULL, &editor));
    OK(argand_editor_set_selection(editor, (ArgandEditorSelection){.anchor = {.offset = 1}, .active = {.offset = 3}}));
    OK(argand_tree_create(NULL, &tree));
    const ArgandPaint ink = hue(), field = bands();
    ArgandPaint chosen = {.kind = ARGAND_PAINT_SOLID, .opacity = 1, .content.solid = {.space = ARGAND_COLOR_SRGB, .channel = {1, .8, .2, 0}, .alpha = 1}};
    static const uint32_t kinds[] = {'*'};
    const ArgandCellStars stars = {.seed = 4, .density = .5, .glyphs = kinds, .glyph_count = 1, .color = {255, 255, 255, 255},
                                   .twinkle = {.shape = ARGAND_TWINKLE_SINE, .period_us = 2000000, .period_range_us = 2000000, .floor = .2}};
    ArgandPromptOptions options = argand_prompt_options_default();
    options.editor = editor;
    options.flow = ARGAND_PROMPT_GROW;
    options.min_rows = options.max_rows = 3;
    options.text.color = (ArgandRgba){200, 200, 200, 255};
    options.fill_paint = &field;
    options.fill_index_rows = true;
    options.ink_paint = &ink;
    options.ink_index_step = 1;
    options.selection_paint = &chosen;
    options.stars = &stars;
    OK(argand_prompt_mount(tree, (ArgandNodeId){0}, display, &options, &prompt));
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, SIZE));
    /* No cadence was given: a prompt with a material repaints by itself. */
    CHECK(argand_tree_next_update(tree).scheduled && argand_tree_next_update(tree).at == ARGAND_FRAME_US);

    /* The ink steps along the characters: every cluster has the next hue. */
    ArgandRgba expected, previous = {0};
    for (int x = 0; x < 5; ++x) {
        const ArgandCellView c = cell(tree, x, 0);
        CHECK(c.glyph.count == 1 && c.glyph.data[0] == "night"[x]);
        OK(argand_paint_sample_index_rgba(&ink, (ArgandPaintSample){.x = x, .y = 0, .motion = ARGAND_MOTION_FULL}, x, (ArgandRgbaConversion){0}, &expected));
        if (x != 1 && x != 2) CHECK(same(c.style.foreground, expected));
        CHECK(!same(c.style.foreground, previous));
        previous = c.style.foreground;
    }
    CHECK(cell(tree, 0, 1).glyph.data[0] == 's');

    /* The field is banded by distance from the caret's row (the caret is on
     * row 0, at offset 3): rows further away are darker, and a row is one color. */
    const ArgandRgba row0 = cell(tree, 20, 0).style.background, row1 = cell(tree, 20, 1).style.background, row2 = cell(tree, 20, 2).style.background;
    CHECK(row0.blue > row1.blue && row1.blue > row2.blue);
    CHECK(same(cell(tree, 10, 2).style.background, row2) || cell(tree, 10, 2).glyph.count);

    /* The selection takes its paint: clusters 1 and 2 sit on a warm ground. */
    const ArgandRgba picked = cell(tree, 1, 0).style.background;
    CHECK(picked.red > 200 && picked.blue < 120 && same(cell(tree, 2, 0).style.background, picked) && !same(cell(tree, 3, 0).style.background, picked));

    /* Stars lie on the field beneath the text, and twinkle. */
    unsigned stars_now = 0, changed = 0;
    ArgandRgba before[W * H];
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const ArgandCellView c = cell(tree, x, y);
        before[y * W + x] = c.style.foreground;
        if (c.glyph.count == 1 && c.glyph.data[0] == '*') ++stars_now;
    }
    CHECK(stars_now > 10 && stars_now < 60);
    OK(argand_tree_tick(tree, 700000, ARGAND_MOTION_FULL));
    CHECK(argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE);
    OK(argand_tree_publish(tree, SIZE));
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const ArgandCellView c = cell(tree, x, y);
        if (c.glyph.count == 1 && c.glyph.data[0] == '*' && !same(c.style.foreground, before[y * W + x])) ++changed;
    }
    CHECK(changed > stars_now / 3);
    CHECK(cell(tree, 0, 0).glyph.data[0] == 'n');            /* text stays above the stars */

    /* Invalid stars are refused at set. */
    const ArgandCellStars bad = {.density = 3};
    options.stars = &bad;
    CHECK(argand_prompt_set(tree, prompt, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    argand_editor_destroy(editor);
    puts("prompt material: field paint banded by row, ink stepping by character, selection paint and stars");
}

static void in_a_document(void)
{
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    const char *doc =
        "[{\"op\":\"paint\",\"id\":\"hue\",\"kind\":\"channels\",\"channels\":{\"space\":\"oklch\",\"perIndex\":true,\"hueStep\":40,"
        "\"channels\":[{\"initial\":0.78,\"minimum\":0.78,\"maximum\":0.78},{\"initial\":0.13,\"minimum\":0.13,\"maximum\":0.13},"
        "{\"initial\":30,\"minimum\":30,\"maximum\":30},{}]}},"
        "{\"op\":\"paint\",\"id\":\"dusk\",\"kind\":\"solid\",\"solid\":{\"space\":\"srgb\",\"channels\":[0.1,0.1,0.3,0]}},"
        "{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"abc\",\"fillPaint\":\"dusk\",\"inkPaint\":\"hue\",\"inkIndexStep\":1,"
        "\"stars\":{\"seed\":4,\"density\":0.5,\"glyphs\":\"*\",\"twinkle\":{\"shape\":\"sine\",\"periodUs\":2000000,\"floor\":0.2}}}]";
    if (argand_scene_command(scene, (ArgandByteView){doc, strlen(doc)}) != ARGAND_RESULT_OK) {
        fprintf(stderr, "scene refused: %s\n", argand_scene_error(scene));
        exit(EXIT_FAILURE);
    }
    OK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL));
    const ArgandFrame *frame;
    OK(argand_scene_render(scene, (ArgandCellSize){24, 2}, &frame));
    ArgandCellView a, b, c, far;
    OK(argand_frame_cell(frame, (ArgandCellPoint){0, 0}, &a));
    OK(argand_frame_cell(frame, (ArgandCellPoint){1, 0}, &b));
    OK(argand_frame_cell(frame, (ArgandCellPoint){2, 0}, &c));
    OK(argand_frame_cell(frame, (ArgandCellPoint){23, 0}, &far));
    CHECK(a.glyph.data[0] == 'a' && b.glyph.data[0] == 'b' && c.glyph.data[0] == 'c');
    CHECK(!same(a.style.foreground, b.style.foreground) && !same(b.style.foreground, c.style.foreground));
    CHECK(far.style.background.blue > far.style.background.red && far.style.background.blue >= 70);
    unsigned stars = 0;
    for (int x = 3; x < 24; ++x) {
        ArgandCellView s;
        OK(argand_frame_cell(frame, (ArgandCellPoint){x, 0}, &s));
        stars += s.glyph.count == 1 && s.glyph.data[0] == '*';
    }
    CHECK(stars > 3);
    argand_scene_destroy(scene);
    puts("prompt material: the same from a scene document");
}

int main(void)
{
    in_c();
    in_a_document();
    return 0;
}
