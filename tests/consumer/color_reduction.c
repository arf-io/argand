/* Colour reductions (<argand/color_reduction.h>): the two stock palettes
 * are the xterm entries in their search order; the nearest colour wins and
 * the earliest wins a tie; the post-process leaves only palette colours in
 * a frame and its map can be replaced; a reduction node reduces its tree
 * while it is mounted, follows a set, and its removal clears the
 * post-process only when it is the one installed; and the scene's
 * color-reduction element draws the C frames, stops reducing when removed
 * or reset, reduces again after a restore, and refuses bad fields. */
#include <argand/color_reduction.h>
#include <argand/layout.h>
#include <argand/palette.h>
#include <argand/scene.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)

static const ArgandCellSize screen = {40, 6};
static const ArgandMountOptions plain = {.enabled = true, .focusable = false, .hit_testable = false};

static bool same(ArgandRgba a, ArgandRgba b) { return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha; }

static void stock(void)
{
    CHECK(argand_color_reduction_count() == 2);
    ArgandColorReductionInfo info;
    size_t index;
    OK(argand_color_reduction_info(0, &info));
    CHECK(!strcmp(info.name, "ansi16") && info.colors == 16 && info.description[0]);
    OK(argand_color_reduction_info(1, &info));
    CHECK(!strcmp(info.name, "xterm256") && info.colors == 256);
    CHECK(argand_color_reduction_info(2, &info) == ARGAND_RESULT_OUT_OF_RANGE);
    OK(argand_color_reduction_find("xterm256", &index));
    CHECK(index == 1);
    CHECK(argand_color_reduction_find("vga", &index) == ARGAND_RESULT_INVALID_ARGUMENT);
    ArgandColorReduction r = {.count = 7};
    CHECK(argand_color_reduction("vga", &r) == ARGAND_RESULT_INVALID_ARGUMENT && r.count == 7);

    OK(argand_color_reduction("ansi16", &r));
    CHECK(r.count == 16 && !r.map);
    for (uint32_t i = 0; i < 16; ++i) {
        ArgandRgba x;
        OK(argand_palette_xterm(i, &x));
        CHECK(same(r.colors[i], x));
    }
    OK(argand_color_reduction("xterm256", &r));
    CHECK(r.count == 256);
    for (uint32_t i = 0; i < 256; ++i) {
        ArgandRgba x;
        OK(argand_palette_xterm(i < 240 ? 16 + i : i - 240, &x));
        CHECK(same(r.colors[i], x));
    }
    /* The nearest colour; a tie takes the earliest, so 256 colours give
     * the cube's black (entry 16) before the VGA black. */
    ArgandRgba out;
    OK(argand_color_reduction("ansi16", &r));
    OK(argand_color_reduction_color(&r, &(ArgandFrameColor){.color = {200, 20, 30, 255}}, &out));
    CHECK(same(out, (ArgandRgba){0xaa, 0, 0, 255}));
    OK(argand_color_reduction_color(&r, &(ArgandFrameColor){.color = {250, 250, 90, 255}}, &out));
    CHECK(same(out, (ArgandRgba){0xff, 0xff, 0x55, 255}));
    const ArgandRgba two[] = {{0, 0, 0, 255}, {20, 0, 0, 255}};
    OK(argand_color_reduction_palette((ArgandPaletteView){.colors = two, .count = 2}, &r));
    OK(argand_color_reduction_color(&r, &(ArgandFrameColor){.color = {10, 0, 0, 255}}, &out));
    CHECK(same(out, two[0]));
    const ArgandRgba swapped[] = {{20, 0, 0, 255}, {0, 0, 0, 255}};
    OK(argand_color_reduction_palette((ArgandPaletteView){.colors = swapped, .count = 2}, &r));
    OK(argand_color_reduction_color(&r, &(ArgandFrameColor){.color = {10, 0, 0, 0}}, &out));
    CHECK(same(out, swapped[0]));
    /* Palettes are taken opaque; empty and oversized ones are refused. */
    const ArgandRgba clear[] = {{1, 2, 3, 0}};
    OK(argand_color_reduction_palette((ArgandPaletteView){.colors = clear, .count = 1}, &r));
    CHECK(r.count == 1 && same(r.colors[0], (ArgandRgba){1, 2, 3, 255}));
    CHECK(argand_color_reduction_palette((ArgandPaletteView){.colors = clear, .count = 0}, &r) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_color_reduction_palette((ArgandPaletteView){.colors = clear, .count = 257}, &r) == ARGAND_RESULT_INVALID_ARGUMENT);
    r.count = 0;
    CHECK(argand_color_reduction_color(&r, &(ArgandFrameColor){0}, &out) == ARGAND_RESULT_INVALID_ARGUMENT);
}

/* A screen of colours that are in no palette: a fill and a label. */
static ArgandResult screen_of(ArgandTree *tree, ArgandNodeId *box)
{
    ArgandNodeId root, label;
    const ArgandPanelOptions fill = {.fill = {0x12, 0x34, 0x56, 255}};
    const ArgandBoxLayout stack = {.kind = ARGAND_BOX_LAYOUT_STACK, .fallback = {.columns = {40, 40, true}, .rows = {6, 6, true}}};
    const ArgandLabelOptions text = {.text = {"Reduced colours", 15},
        .style = {.width = {.ambiguous = ARGAND_WIDTH_ONE, .emoji = ARGAND_WIDTH_TWO}, .wrap = ARGAND_WRAP_NONE, .align = ARGAND_TEXT_ALIGN_START,
                  .direction = ARGAND_DIRECTION_LTR, .tab_stop = 4, .color = {.foreground = {0xe2, 0xd9, 0xc9, 255}}}};
    ArgandResult r = argand_panel_mount(tree, (ArgandNodeId){0}, plain, &fill, &root);
    if (!r) r = argand_box_layout_mount(tree, root, plain, &stack, box);
    if (!r) r = argand_label_mount(tree, *box, plain, &text, &label);
    return r;
}

/* Whether every colour of the frame is in the palette. */
static bool reduced(const ArgandFrame *frame, const ArgandColorReduction *r)
{
    if (!frame) return false;
    const ArgandCellSize size = argand_frame_size(frame);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            if (argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell)) return false;
            bool fg = !cell.glyph.count, bg = false;
            for (size_t i = 0; i < r->count; ++i) {
                fg = fg || same(cell.style.foreground, r->colors[i]);
                bg = bg || same(cell.style.background, r->colors[i]);
            }
            if (!fg || !bg) return false;
        }
    return true;
}

static ArgandRgba at(const ArgandFrame *frame, int32_t x, int32_t y, bool foreground)
{
    ArgandCellView cell = {0};
    if (frame) argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell);
    return foreground ? cell.style.foreground : cell.style.background;
}

static ArgandResult grey(void *user, const ArgandFrameColor *color, ArgandRgba *out)
{
    (void)user;
    const uint8_t l = (uint8_t)((color->color.red + color->color.green + color->color.blue) / 3);
    *out = (ArgandRgba){l, l, l, 255};
    return ARGAND_RESULT_OK;
}

static void post_process(void)
{
    ArgandTree *tree;
    ArgandNodeId box;
    OK(argand_tree_create(NULL, &tree));
    OK(screen_of(tree, &box));
    ArgandColorReduction ansi;
    OK(argand_color_reduction("ansi16", &ansi));
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, screen));
    CHECK(!reduced(argand_tree_frame(tree), &ansi));
    OK(argand_tree_set_post_process(tree, argand_color_reduction_frame, &ansi));
    OK(argand_tree_publish(tree, screen));
    CHECK(reduced(argand_tree_frame(tree), &ansi));
    CHECK(same(at(argand_tree_frame(tree), 20, 4, false), (ArgandRgba){0x55, 0x55, 0x55, 255}));  /* #123456's nearest */
    /* The map replaces the formula. */
    ansi.map = grey;
    OK(argand_tree_publish(tree, screen));
    CHECK(same(at(argand_tree_frame(tree), 20, 4, false), (ArgandRgba){0x34, 0x34, 0x34, 255}));
    argand_tree_destroy(tree);
}

static void node(void)
{
    ArgandTree *tree;
    ArgandNodeId box, a, b;
    OK(argand_tree_create(NULL, &tree));
    OK(screen_of(tree, &box));
    ArgandColorReduction ansi, xterm, bad = {.count = 0};
    OK(argand_color_reduction("ansi16", &ansi));
    OK(argand_color_reduction("xterm256", &xterm));
    CHECK(argand_color_reduction_mount(tree, box, plain, &bad, &a) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_color_reduction_mount(tree, box, plain, NULL, &a) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_color_reduction_mount(tree, box, plain, &ansi, &a));
    ansi.colors[0] = (ArgandRgba){1, 1, 1, 255};  /* The node keeps its own copy. */
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, screen));
    OK(argand_color_reduction("ansi16", &ansi));
    CHECK(reduced(argand_tree_frame(tree), &ansi));
    /* It takes no cells: the label still reads, in reduced colours. */
    ArgandCellView cell;
    CHECK(!argand_frame_cell(argand_tree_frame(tree), (ArgandCellPoint){0, 0}, &cell) && cell.glyph.count == 1 && cell.glyph.data[0] == 'R');
    OK(argand_color_reduction_set(tree, a, &xterm));
    OK(argand_tree_publish(tree, screen));
    CHECK(reduced(argand_tree_frame(tree), &xterm) && !reduced(argand_tree_frame(tree), &ansi));
    CHECK(argand_color_reduction_set(tree, a, &bad) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_color_reduction_set(tree, box, &ansi) != ARGAND_RESULT_OK);  /* Not a reduction node. */
    /* Removing the node clears the reduction. */
    OK(argand_tree_remove(tree, a));
    OK(argand_tree_publish(tree, screen));
    CHECK(!reduced(argand_tree_frame(tree), &xterm) && same(at(argand_tree_frame(tree), 20, 4, false), (ArgandRgba){0x12, 0x34, 0x56, 255}));
    /* Two nodes: the later reduces; removing the earlier keeps it, removing
     * the later clears it. */
    OK(argand_color_reduction_mount(tree, box, plain, &ansi, &a));
    OK(argand_color_reduction_mount(tree, box, plain, &xterm, &b));
    OK(argand_tree_publish(tree, screen));
    CHECK(reduced(argand_tree_frame(tree), &xterm) && !reduced(argand_tree_frame(tree), &ansi));
    OK(argand_tree_remove(tree, a));
    OK(argand_tree_publish(tree, screen));
    CHECK(reduced(argand_tree_frame(tree), &xterm) && !reduced(argand_tree_frame(tree), &ansi));
    OK(argand_tree_remove(tree, b));
    OK(argand_tree_publish(tree, screen));
    CHECK(!reduced(argand_tree_frame(tree), &xterm));
    /* Another post-process replaces the node's until the node is set again;
     * the node's removal then leaves the other alone. */
    OK(argand_color_reduction_mount(tree, box, plain, &ansi, &a));
    ArgandColorReduction greyed = ansi;
    greyed.map = grey;
    OK(argand_tree_set_post_process(tree, argand_color_reduction_frame, &greyed));
    OK(argand_tree_remove(tree, a));
    OK(argand_tree_publish(tree, screen));
    CHECK(same(at(argand_tree_frame(tree), 20, 4, false), (ArgandRgba){0x34, 0x34, 0x34, 255}));
    argand_tree_destroy(tree);
    /* A node can be destroyed with its tree. */
    OK(argand_tree_create(NULL, &tree));
    OK(screen_of(tree, &box));
    OK(argand_color_reduction_mount(tree, box, plain, &ansi, &a));
    argand_tree_destroy(tree);
}

/* ---- the scene element ---- */

static ArgandResult command(ArgandScene *scene, const char *json) { return argand_scene_command(scene, (ArgandByteView){json, strlen(json)}); }

#define SCREEN "{\"op\":\"panel\",\"id\":\"screen\",\"fill\":\"#123456\"}," \
               "{\"op\":\"box\",\"id\":\"stack\",\"parent\":\"screen\",\"kind\":\"stack\"," \
               "\"item\":{\"columns\":{\"min\":40,\"max\":40,\"bounded\":true},\"rows\":{\"min\":6,\"max\":6,\"bounded\":true}}}," \
               "{\"op\":\"label\",\"id\":\"text\",\"parent\":\"stack\",\"text\":\"Reduced colours\",\"foreground\":\"#e2d9c9\"}"

static const ArgandFrame *render(ArgandScene *scene)
{
    const ArgandFrame *frame;
    return argand_scene_render(scene, screen, &frame) ? NULL : frame;
}

static void scene_element(void)
{
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(command(scene, "[" SCREEN ",{\"op\":\"color-reduction\",\"id\":\"r\",\"parent\":\"stack\",\"reduction\":\"xterm256\"}]"));
    ArgandColorReduction ansi, xterm;
    OK(argand_color_reduction("ansi16", &ansi));
    OK(argand_color_reduction("xterm256", &xterm));
    /* The frame the C post-process gives. */
    ArgandTree *tree;
    ArgandNodeId box;
    OK(argand_tree_create(NULL, &tree));
    OK(screen_of(tree, &box));
    OK(argand_tree_set_post_process(tree, argand_color_reduction_frame, &xterm));
    OK(argand_tree_tick(tree, 0, ARGAND_MOTION_FULL));
    OK(argand_tree_publish(tree, screen));
    const ArgandFrame *view = render(scene);
    size_t differ = 0;
    for (int32_t y = 0; view && y < 6; ++y)
        for (int32_t x = 0; x < 40; ++x)
            if (!same(at(view, x, y, true), at(argand_tree_frame(tree), x, y, true)) ||
                !same(at(view, x, y, false), at(argand_tree_frame(tree), x, y, false)))
                ++differ;
    CHECK(view && differ == 0);
    argand_tree_destroy(tree);
    CHECK(reduced(view, &xterm));
    /* Updated in place, to a palette of its own: fields merge, so the
     * stock name is reset to null; both at once are refused. */
    CHECK(command(scene, "{\"op\":\"color-reduction\",\"id\":\"r\",\"colors\":[\"#000000\",\"#ffffff\"]}") != ARGAND_RESULT_OK);
    OK(command(scene, "{\"op\":\"color-reduction\",\"id\":\"r\",\"reduction\":null,\"colors\":[\"#000000\",\"#ffffff\"]}"));
    view = render(scene);
    CHECK(same(at(view, 20, 4, false), (ArgandRgba){0, 0, 0, 255}) && same(at(view, 0, 0, true), (ArgandRgba){255, 255, 255, 255}));
    OK(command(scene, "{\"op\":\"color-reduction\",\"id\":\"r\",\"colors\":null}"));   /* Neither is ansi16. */
    CHECK(reduced(render(scene), &ansi));
    /* A snapshot restores the reduction. */
    ArgandJsonWriter *writer;
    OK(argand_json_writer_create(NULL, 0, &writer));
    OK(argand_scene_snapshot(scene, writer));
    /* Removing the element stops the reduction. */
    OK(command(scene, "{\"op\":\"remove\",\"id\":\"r\"}"));
    view = render(scene);
    CHECK(!reduced(view, &ansi) && same(at(view, 20, 4, false), (ArgandRgba){0x12, 0x34, 0x56, 255}));
    OK(argand_scene_restore(scene, argand_json_writer_view(writer)));
    CHECK(reduced(render(scene), &ansi));
    OK(command(scene, "{\"op\":\"reset\"}"));
    OK(command(scene, "[" SCREEN "]"));
    view = render(scene);
    CHECK(!reduced(view, &ansi) && same(at(view, 20, 4, false), (ArgandRgba){0x12, 0x34, 0x56, 255}));
    static const char *const bad[] = {
        "{\"op\":\"color-reduction\",\"id\":\"x\",\"parent\":\"stack\",\"reduction\":\"vga\"}",
        "{\"op\":\"color-reduction\",\"id\":\"x\",\"parent\":\"stack\",\"reduction\":\"ansi16\",\"colors\":[\"#000000\"]}",
        "{\"op\":\"color-reduction\",\"id\":\"x\",\"parent\":\"stack\",\"colors\":[]}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        if (command(scene, bad[i]) == ARGAND_RESULT_OK) { ++failures; fprintf(stderr, "scene accepted %s\n", bad[i]); }
    CHECK(!reduced(render(scene), &ansi));
    argand_json_writer_destroy(writer);
    argand_scene_destroy(scene);
}

int main(void)
{
    stock();
    post_process();
    node();
    scene_element();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
