/* Links: an address belongs to a glyph, stays with it in other colors, goes with it from frame to frame, and reaches
 * the terminal as OSC 8 only when the terminal's links are on. */
#include <argand/color_map.h>
#include <argand/component.h>
#include <argand/material.h>
#include <argand/paint.h>
#include <argand/paint_mix.h>
#include <argand/paint_view.h>
#include <argand/panel_mesh.h>
#include <argand/panel_transform.h>
#include <argand/present.h>
#include <argand/scene.h>
#include <argand/shade.h>
#include <argand/surface.h>
#include <argand/table.h>
#include <argand/text_effect.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "links consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

static const ArgandRgba INK = {230, 230, 230, 255}, PAPER = {10, 12, 20, 255};
static const ArgandCellSize SIZE = {12, 3};

static ArgandByteView view_of(const char *s) { return (ArgandByteView){s, strlen(s)}; }

/* Whether the cell shows this glyph (NULL: any) and leads to the address, "" for nowhere. */
static bool leads(const ArgandFrame *frame, int32_t x, int32_t y, const char *glyph, const char *address)
{
    ArgandCellView cell;
    OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
    const bool is = (!glyph || (cell.glyph.count == strlen(glyph) && (!cell.glyph.count || !memcmp(cell.glyph.data, glyph, cell.glyph.count)))) &&
                    cell.link.count == strlen(address) && (!cell.link.count || !memcmp(cell.link.data, address, cell.link.count));
    if (!is) fprintf(stderr, "%d,%d shows '%.*s' and leads to '%.*s'\n", (int)x, (int)y, (int)cell.glyph.count, cell.glyph.data, (int)cell.link.count, cell.link.data);
    return is;
}

static bool inked(const ArgandFrame *frame, int32_t x, int32_t y, ArgandRgba ink)
{
    ArgandCellView cell;
    OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
    return cell.glyph.count && !memcmp(&cell.style.foreground, &ink, sizeof ink);
}

typedef struct Memory { size_t live, blocks; long fail_after; } Memory;
static void *take(void *context, size_t bytes, size_t alignment)
{
    Memory *m = context;
    (void)alignment;
    if (m->fail_after >= 0 && m->fail_after-- == 0) return NULL;
    void *block = malloc(bytes ? bytes : 1);
    if (block) { m->live += bytes; ++m->blocks; }
    return block;
}
static void give(void *context, void *address, size_t bytes, size_t alignment)
{
    Memory *m = context;
    (void)alignment;
    CHECK(m->live >= bytes && m->blocks);
    m->live -= bytes;
    --m->blocks;
    free(address);
}

#define A "https://example.org/a"
#define B "https://example.org/b?q=1&r=%20#x"

static ArgandResult turned(void *user, const ArgandFrameColor *color, ArgandRgba *out)
{
    (void)user;
    *out = (ArgandRgba){color->color.blue, color->color.red, color->color.green, color->color.alpha};
    return ARGAND_RESULT_OK;
}

static void addresses(void)
{
    Memory memory = {.fail_after = -1};
    const ArgandAllocator allocator = {&memory, take, give};
    const ArgandCellStyle style = {.foreground = INK, .background = PAPER};
    ArgandFrame *frame;
    OK(argand_frame_create(&allocator, SIZE, &frame));
    OK(argand_frame_link(frame, TEXT(A)));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){0, 0}, TEXT("x"), 1, style, 0));
    /* Whatever could end or change an escape sequence is refused, and so is anything a terminal would guess at. What
     * is refused changes nothing: writing still leads where it did. */
    const ArgandByteView refused[] = {
        TEXT("https://a\x1b\\b"), TEXT("https://a\x07"), TEXT("a b"), TEXT("a\nb"), TEXT("a\x7f"),
        TEXT("https://b\xc3\xbc" "cher.example"), TEXT("\x9c"), {"a\0b", 3}, {NULL, 4},
    };
    for (size_t i = 0; i < sizeof refused / sizeof *refused; ++i)
        CHECK(argand_frame_link(frame, refused[i]) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_frame_link(NULL, TEXT("x")) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){1, 0}, TEXT("y"), 1, style, 0));
    CHECK(leads(frame, 0, 0, "x", A) && leads(frame, 1, 0, "y", A));

    /* On a wide glyph both halves lead there. Another glyph in its place does not. */
    OK(argand_frame_link(frame, TEXT(B)));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){2, 1}, TEXT("\xe6\xb0\xb4"), 2, style, 0));
    CHECK(leads(frame, 2, 1, "\xe6\xb0\xb4", B) && leads(frame, 3, 1, NULL, B));
    OK(argand_frame_resize(frame, (ArgandCellSize){20, 5}));
    CHECK(leads(frame, 1, 0, "y", A) && leads(frame, 3, 1, NULL, B));
    OK(argand_frame_link(frame, (ArgandByteView){0}));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){1, 0}, TEXT("y"), 1, style, 0));
    CHECK(leads(frame, 1, 0, "y", ""));
    OK(argand_frame_clear_glyph(frame, (ArgandCellPoint){3, 1}));
    CHECK(leads(frame, 2, 1, "", ""));
    OK(argand_frame_map_colors(frame, turned, NULL));
    CHECK(leads(frame, 0, 0, "x", A));

    /* A thousand addresses, each in its cell, in a frame that is written again and again: those in use stay. */
    char address[64];
    size_t early = 0;
    for (int i = 0; i < 1000; ++i) {
        snprintf(address, sizeof address, "https://example.org/%04d", i);
        OK(argand_frame_link(frame, view_of(address)));
        OK(argand_frame_set_glyph(frame, (ArgandCellPoint){i % 20, 1 + i / 20 % 4}, TEXT("n"), 1, style, 0));
        for (int back = 0; back < 80 && back <= i; ++back) {
            snprintf(address, sizeof address, "https://example.org/%04d", i - back);
            CHECK(leads(frame, (i - back) % 20, 1 + (i - back) / 20 % 4, "n", address));
        }
        if (i == 500) early = memory.live;
        CHECK(i < 500 || memory.live < early + 200 * 24);
    }
    CHECK(leads(frame, 0, 0, "x", A));
    memory.fail_after = 0;
    CHECK(argand_frame_link(frame, TEXT("https://example.org/new")) == ARGAND_RESULT_ALLOCATION_FAILED);
    memory.fail_after = -1;
    argand_frame_destroy(frame);
    OK(argand_frame_create(&allocator, SIZE, &frame));
    memory.fail_after = 1;                       /* The address, but not the table. */
    CHECK(argand_frame_link(frame, TEXT(A)) == ARGAND_RESULT_ALLOCATION_FAILED);
    memory.fail_after = -1;
    argand_frame_destroy(frame);
    CHECK(!memory.live && !memory.blocks);
    puts("addresses: printable ASCII only, a thousand of them, those in use stay and the others go");
}

/* ---- A component that links what it draws --------------------------------- */

typedef struct Word { const char *text, *address; ArgandCellPoint at; } Word;

static ArgandResult word_measure(const void *state, ArgandMeasureContext *context, ArgandConstraints bounds, ArgandCellSize *out)
{
    ArgandNodeId child;
    ArgandCellSize preferred;
    (void)state;
    for (size_t i = 0; i < argand_measure_child_count(context); ++i) {
        OK(argand_measure_child_at(context, i, &child));
        OK(argand_measure_child(context, child, bounds, &preferred));
    }
    *out = (ArgandCellSize){bounds.columns.max, bounds.rows.max};
    return ARGAND_RESULT_OK;
}
static ArgandResult word_layout(const void *state, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)size;
    ArgandNodeId child;
    const size_t count = argand_layout_child_count(context);
    (void)state;
    for (size_t i = 0; i < count; ++i) {
        OK(argand_layout_child_at(context, i, &child));
        OK(argand_layout_place(context, child, (ArgandCellRect){{0, (int32_t)i + 1}, {size.columns, 1}}, 0, NULL));
    }
    return ARGAND_RESULT_OK;
}
static ArgandResult word_paint(const void *state, ArgandPaintContext *paint, ArgandCellSize size)
{
    Word *w = *(Word *const *)state;
    const ArgandCellStyle style = {.foreground = INK, .background = PAPER};
    (void)size;
    /* It never ends its link: that ends with its paint. */
    if (w->address) {
        const ArgandResult result = argand_paint_link(paint, view_of(w->address));
        if (result != ARGAND_RESULT_OK) return result;
    }
    for (size_t i = 0; w->text[i]; ++i) {
        const ArgandResult result = argand_paint_glyph(paint, (ArgandCellPoint){w->at.x + (int32_t)i, w->at.y}, (ArgandByteView){&w->text[i], 1}, 1, style);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}
static const ArgandComponentOps word_ops = {.measure = word_measure, .layout = word_layout, .update = NULL, .paint = word_paint, .event = NULL, .dispose = NULL};

static ArgandTree *words(const ArgandAllocator *allocator, Word *const *state, size_t count, ArgandNodeId *nodes)
{
    ArgandTree *tree;
    OK(argand_tree_create(allocator, &tree));
    for (size_t i = 0; i < count; ++i)
        OK(argand_tree_mount(tree, i ? nodes[0] : (ArgandNodeId){0}, &word_ops, (void *)(uintptr_t)&state[i], (ArgandMountOptions){.enabled = true}, &nodes[i]));
    return tree;
}

/* ---- From frame to frame -------------------------------------------------- */

#define ONE "https://one.example/"
#define TWO "https://two.example/"
#define OWN "https://own.example/"

static ArgandResult flat(void *context, ArgandPoint uv, ArgandMeshVertex *vertex, bool *visible)
{
    (void)context;
    *visible = true;
    *vertex = (ArgandMeshVertex){.position = {uv.x * SIZE.columns, uv.y * SIZE.rows}, .depth = 1, .opacity = 1};
    return ARGAND_RESULT_OK;
}
static ArgandResult stay(void *context, ArgandPoint texel, bool neighbour, ArgandSplatPoint *point, bool *visible)
{
    (void)context; (void)neighbour;
    *visible = true;
    *point = (ArgandSplatPoint){.position = texel, .depth = 1, .opacity = 1};
    return ARGAND_RESULT_OK;
}
static ArgandResult reddened(void *context, const ArgandShadeSample *sample, ArgandShadeCell *out, bool *keep)
{
    static char copy[8];
    (void)sample; (void)keep;
    if (context && out->glyph.count) { *out = (ArgandShadeCell){.glyph = TEXT("#"), .columns = 1, .style = out->style}; return ARGAND_RESULT_OK; }
    /* A copy of the glyph is the same glyph. */
    if (out->glyph.count) { memcpy(copy, out->glyph.data, out->glyph.count); out->glyph.data = copy; }
    out->style.foreground = (ArgandRgba){255, 0, 0, 255};
    return ARGAND_RESULT_OK;
}

static void bring(ArgandSurfaceView *root, const ArgandFrame *from, int way)
{
    const ArgandCellRect all = {{0, 0}, SIZE};
    if (way == 0) {
        const ArgandSurfaceLayer layer = {.source = from, .region = all, .opacity = 1, .owners = ARGAND_SURFACE_OWNERS_CLEAR};
        OK(argand_surface_compose(root, &layer, 1));
    } else if (way == 1) {
        const ArgandPanelLayer layer = {.source = from, .region = all, .viewport = all, .pose = {.scale = {1, 1}, .opacity = 1},
                                        .owners = ARGAND_SURFACE_OWNERS_CLEAR};
        OK(argand_surface_project_panels(root, &layer, 1));
    } else if (way == 2) {
        const ArgandPanelMesh mesh = {.source = from, .region = all, .viewport = all, .columns = 1, .rows = 1, .place = flat};
        OK(argand_surface_project_meshes(root, &mesh, 1, NULL));
    } else {
        const ArgandPanelSplat splat = {.source = from, .region = all, .viewport = all, .place = stay};
        OK(argand_surface_splat_panels(root, &splat, 1, NULL));
    }
}

/* What comes from another tree's frame brings its addresses along; what comes without one stays without, unless the
 * whole of it is made a link. */
static void composition(void)
{
    ArgandNodeId node;
    Word one = {"ab", ONE, {0, 0}}, two = {"cd", TWO, {1, 1}}, plain = {"ef", NULL, {4, 2}};
    Word *const words_of[3][1] = {{&one}, {&two}, {&plain}};
    ArgandTree *trees[3];
    for (int i = 0; i < 3; ++i) {
        trees[i] = words(NULL, words_of[i], 1, &node);
        OK(argand_tree_publish(trees[i], SIZE));
    }
    for (int way = 0; way < 4; ++way) {
        ArgandFrame *target;
        ArgandSurfaceView root;
        OK(argand_frame_create(NULL, SIZE, &target));
        OK(argand_surface_root(target, &root));
        OK(argand_surface_link(&root, TEXT(OWN)));
        OK(argand_surface_glyph(&root, (ArgandCellPoint){9, 2}, TEXT("z"), 1, (ArgandCellStyle){.foreground = INK}, 0));
        OK(argand_surface_link(&root, (ArgandByteView){0}));
        bring(&root, argand_tree_frame(trees[0]), way);
        CHECK(leads(target, 0, 0, "a", ONE) && leads(target, 9, 2, "z", OWN) && leads(target, 5, 0, NULL, ""));
        bring(&root, argand_tree_frame(trees[1]), way);
        CHECK(leads(target, 0, 0, "a", ONE) && leads(target, 1, 1, "c", TWO) && leads(target, 2, 1, "d", TWO) && leads(target, 9, 2, "z", OWN));
        bring(&root, argand_tree_frame(trees[2]), way);
        CHECK(leads(target, 4, 2, "e", ""));
        OK(argand_surface_link(&root, TEXT(OWN)));
        bring(&root, argand_tree_frame(trees[2]), way);
        bring(&root, argand_tree_frame(trees[1]), way);
        CHECK(leads(target, 4, 2, "e", OWN) && leads(target, 1, 1, "c", TWO));
        OK(argand_surface_link(&root, (ArgandByteView){0}));

        /* The same glyph in other colors leads where it did, another one does not. */
        OK(argand_surface_fill(&root, (ArgandCellRect){{9, 2}, {1, 1}}, (ArgandRgba){200, 0, 0, 90}, 5));
        CHECK(leads(target, 9, 2, "z", OWN));
        OK(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, SIZE}, 0, ARGAND_MOTION_FULL, reddened, NULL, 7));
        CHECK(leads(target, 9, 2, "z", OWN) && leads(target, 0, 0, "a", ONE) && leads(target, 2, 1, "d", TWO));
        OK(argand_surface_shade(&root, (ArgandCellRect){{9, 2}, {1, 1}}, 0, ARGAND_MOTION_FULL, reddened, &root, 7));
        CHECK(leads(target, 9, 2, "#", ""));
        OK(argand_surface_glyph(&root, (ArgandCellPoint){0, 0}, TEXT("a"), 1, (ArgandCellStyle){.foreground = INK}, 0));
        CHECK(leads(target, 0, 0, "a", ""));
        /* An opaque fill hides the character, and a hidden link is none. */
        OK(argand_surface_fill(&root, (ArgandCellRect){{1, 1}, {1, 1}}, (ArgandRgba){200, 0, 0, 255}, 5));
        CHECK(leads(target, 1, 1, "", ""));
        argand_frame_destroy(target);
    }
    CHECK(argand_surface_link(NULL, TEXT("x")) == ARGAND_RESULT_INVALID_ARGUMENT && argand_paint_link(NULL, TEXT("x")) == ARGAND_RESULT_INVALID_ARGUMENT);
    for (int i = 0; i < 3; ++i) argand_tree_destroy(trees[i]);
    puts("composition: layers, panels, meshes and splats bring their addresses, other colors keep them");
}

/* ---- Text and stock components -------------------------------------------- */

static ArgandResult before(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    (void)user; (void)size;
    return argand_paint_link(paint, TEXT(TWO));  /* Never ended: it must not reach what the component writes. */
}
static ArgandResult after(void *user, ArgandPaintContext *paint, ArgandCellSize size)
{
    const ArgandMixOptions all = {.ink = ARGAND_MIX_INK_ALL};
    (void)user;
    return argand_paint_mix_fill(paint, (ArgandCellRect){{0, 0}, size}, (ArgandRgba){0, 0, 255, 255}, .5, &all);
}
static ArgandResult put_back(void *user, ArgandPaintBlend *cell)
{
    (void)user;
    cell->style.foreground = (ArgandRgba){1, 2, 3, 255};
    return ARGAND_RESULT_OK;
}

static void components(void)
{
    const ArgandWidthPolicy width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO};
    char address[] = ONE;
    ArgandLabelOptions label = {.text = TEXT("read more"), .style = {.width = width, .tab_stop = 4, .color = {.foreground = INK}}, .link = view_of(address)};
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(NULL, &tree));
    OK(argand_label_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &label, &node));
    memset(address, 'x', sizeof address - 1);    /* The label has a copy. */
    OK(argand_tree_publish(tree, SIZE));
    CHECK(leads(argand_tree_frame(tree), 0, 0, "r", ONE) && leads(argand_tree_frame(tree), 4, 0, " ", ONE) && leads(argand_tree_frame(tree), 8, 0, "e", ONE));
    label.link = TEXT("not an address");
    CHECK(argand_label_set(tree, node, &label) == ARGAND_RESULT_INVALID_ARGUMENT);
    label.link = TEXT(TWO);
    OK(argand_label_set(tree, node, &label));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(leads(argand_tree_frame(tree), 0, 0, "r", TWO));
    ArgandPaintHook hook = {.before = before, .after = after};
    label.link = TEXT(ONE);
    OK(argand_label_set(tree, node, &label));
    OK(argand_tree_set_paint_hook(tree, node, &hook));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(leads(argand_tree_frame(tree), 0, 0, "r", ONE));
    hook = (ArgandPaintHook){.blend = put_back};
    OK(argand_tree_set_paint_hook(tree, node, &hook));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(leads(argand_tree_frame(tree), 0, 0, "r", ONE));
    label.link = (ArgandByteView){0};
    OK(argand_label_set(tree, node, &label));
    hook = (ArgandPaintHook){.before = before};
    OK(argand_tree_set_paint_hook(tree, node, &hook));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(leads(argand_tree_frame(tree), 0, 0, "r", ""));
    argand_tree_destroy(tree);

    /* A panel's title, through a color map, which shows another frame of the same tree. */
    const ArgandColorPair pair = {.from = INK, .to = {0, 200, 0, 255}};
    ArgandColorMap *map;
    const ArgandPanelOptions panel = {.framed = true, .title = {.text = TEXT("home"), .style = {.width = width, .tab_stop = 4, .color = {.foreground = INK}}, .link = TEXT(TWO)}};
    OK(argand_color_map_create(NULL, &pair, 1, &map));
    OK(argand_tree_create(NULL, &tree));
    OK(argand_panel_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &panel, &node));
    OK(argand_tree_set_color_map(tree, map));
    for (int i = 0; i < 200; ++i) {              /* And long enough that addresses are dropped. */
        ArgandPanelOptions next = panel;
        char other[64];
        snprintf(other, sizeof other, "https://example.org/%d", i);
        next.title.link = view_of(other);
        OK(argand_panel_set(tree, node, &next));
        OK(argand_tree_publish(tree, SIZE));
        CHECK(leads(argand_tree_frame(tree), 1, 0, "h", other) && leads(argand_tree_frame(tree), 0, 0, NULL, ""));
    }
    argand_tree_destroy(tree);
    argand_color_map_destroy(map);

    /* Spans, a tab, and text effects that move, echo and flatten what they write. */
    const char text[] = "to\tone or two";
    char span_address[] = ONE;
    const ArgandTextPaintStyle ink = {.color = {.foreground = INK}};
    ArgandTextPaintSpan spans[] = {{.source = {2, 6}, .style = ink}, {.source = {10, 13}, .style = ink}};
    spans[0].style.link = view_of(span_address);
    spans[1].style.link = TEXT(TWO);
    ArgandTextEffectViewOptions view = {.text = view_of(text), .layout = {.width = width, .tab_stop = 4}, .paint = {.base = ink, .spans = spans, .count = 2}};
    for (int effect = 0; effect < 3; ++effect) {
        view.effect = (ArgandTextEffect){0};
        if (effect) view.effect.duration_us = 1000;
        if (effect == 1) view.effect.trails = (ArgandTextTrails){.mode = ARGAND_TEXT_TRAIL_ECHO, .count = 2, .decay = .5};
        if (effect == 2) view.effect.ink = ARGAND_TEXT_INK_FLATTEN;
        memcpy(span_address, ONE, sizeof ONE);
        OK(argand_tree_create(NULL, &tree));
        OK(argand_text_effect_view_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &view, &node));
        memset(span_address, 'x', sizeof span_address - 1);
        for (int late = 0; late < 2; ++late) {
            OK(argand_tree_tick(tree, late ? 5000 : 600, ARGAND_MOTION_FULL));
            argand_tree_invalidate(tree, node, ARGAND_INVALIDATE_PAINT);
            OK(argand_tree_publish(tree, (ArgandCellSize){20, 2}));
            const ArgandFrame *f = argand_tree_frame(tree);
            CHECK(leads(f, 0, 0, "t", "") && leads(f, 2, 0, " ", ONE) && leads(f, 3, 0, " ", ONE) && leads(f, 4, 0, "o", ONE) && leads(f, 6, 0, "e", ONE));
            CHECK(leads(f, 8, 0, "o", "") && leads(f, 11, 0, "t", TWO) && leads(f, 13, 0, "o", TWO));
        }
        view.paint.base.link = TEXT(OWN);
        spans[1].style.link = (ArgandByteView){0};
        memcpy(span_address, ONE, sizeof ONE);
        OK(argand_text_effect_view_set(tree, node, &view));
        OK(argand_tree_publish(tree, (ArgandCellSize){20, 2}));
        CHECK(leads(argand_tree_frame(tree), 0, 0, "t", OWN) && leads(argand_tree_frame(tree), 4, 0, "o", ONE));
        span_address[3] = ' ';
        CHECK(argand_text_effect_view_set(tree, node, &view) == ARGAND_RESULT_INVALID_ARGUMENT);
        view.paint.base.link = TEXT("\x1b");
        CHECK(argand_text_effect_view_set(tree, node, &view) == ARGAND_RESULT_INVALID_ARGUMENT);
        view.paint.base.link = (ArgandByteView){0};
        spans[1].style.link = TEXT(TWO);
        argand_tree_destroy(tree);
    }

    /* Text painted into a frame of one's own, under a link of the frame, with one that is refused before it paints. */
    ArgandFrame *frame;
    ArgandSurfaceView root;
    ArgandTextLayout *layout;
    const ArgandTextLayoutOptions how = {.width = width, .tab_stop = 4};
    ArgandTextPaintOptions options = {.base = ink, .spans = spans + 1, .count = 1};
    OK(argand_text_layout_create_borrowed(NULL, view_of(text), &how, &layout));
    OK(argand_frame_create(NULL, (ArgandCellSize){20, 2}, &frame));
    OK(argand_surface_root(frame, &root));
    OK(argand_surface_link(&root, TEXT(OWN)));
    OK(argand_text_paint(&root, (ArgandCellPoint){0, 0}, layout, &options));
    OK(argand_surface_glyph(&root, (ArgandCellPoint){0, 1}, TEXT("!"), 1, ink.color, 0));
    CHECK(leads(frame, 0, 0, "t", OWN) && leads(frame, 11, 0, "t", TWO) && leads(frame, 0, 1, "!", OWN));
    spans[1].style.link = TEXT("a b");
    CHECK(argand_text_paint(&root, (ArgandCellPoint){0, 1}, layout, &options) == ARGAND_RESULT_INVALID_ARGUMENT && leads(frame, 0, 1, "!", OWN));
    argand_frame_destroy(frame);
    argand_text_layout_destroy(layout);
    puts("components: labels, titles, spans and text effects lead where they should, hooks do not change it");
}

/* ---- A table whose cells lead somewhere ----------------------------------- */

static ArgandResult read_row(void *user, uint32_t row, ArgandTableSort sort, ArgandByteView *cells, size_t columns)
{
    static const char names[] = "abcdefgh";
    (void)user; (void)sort;
    CHECK(columns == 2);
    cells[0] = (ArgandByteView){names + row, 1};
    cells[1] = TEXT("open");
    return ARGAND_RESULT_OK;
}
static ArgandResult read_links(void *user, uint32_t row, ArgandTableSort sort, ArgandByteView *links, size_t columns)
{
    static char address[32];
    (void)sort;
    CHECK(columns == 2 && !links[0].count);
    if (user) return ARGAND_RESULT_TRANSPORT_FAILED;
    snprintf(address, sizeof address, "https://row.example/%u", (unsigned)row);
    if (row != 2) links[1] = view_of(address);
    return ARGAND_RESULT_OK;
}

static void table(void)
{
    Memory memory = {.fail_after = -1};
    const ArgandAllocator allocator = {&memory, take, give};
    const ArgandTableColumn columns[] = {{.title = TEXT("n"), .columns = 4, .numeric = true}, {.title = TEXT("to"), .columns = 8, .align = ARGAND_ALIGN_END}};
    const ArgandByteView cells[] = {TEXT("3"), TEXT("three"), TEXT("1"), TEXT("one"), TEXT("2"), TEXT("two")};
    char address[] = ONE;
    ArgandByteView links[] = {TEXT(OWN), {0}, {0}, {0}, {0}, TEXT(TWO)};
    links[3] = view_of(address);
    const ArgandTableState sorted = {.selected = 0, .sort = {ARGAND_TABLE_ASCENDING, 0}};
    ArgandTableOptions options = {.columns = columns, .column_count = 2, .row_count = 3, .cells = cells, .cell_count = 6, .links = links, .state = &sorted};
    const ArgandCellSize size = {14, 5};
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(&allocator, &tree));
    OK(argand_table_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &options, &node));
    memset(address, 'x', sizeof address - 1);
    OK(argand_tree_publish(tree, size));
    /* The links go with their rows when these are sorted: 1, 2, 3. */
    const ArgandFrame *f = argand_tree_frame(tree);
    CHECK(leads(f, 0, 0, NULL, "") && leads(f, 0, 1, ">", "") && leads(f, 11, 1, "e", ONE) && leads(f, 11, 2, "o", TWO) && leads(f, 2, 2, NULL, "") && leads(f, 11, 3, "e", ""));
    /* A linked cell has the row's color until it is given one, and the selected row keeps its own. */
    const ArgandRgba blue = {90, 160, 255, 255};
    CHECK(!inked(f, 11, 1, blue) && !inked(f, 11, 2, blue));
    options.link_foreground = blue;
    options.links = NULL;
    OK(argand_table_configure(tree, node, &options));
    OK(argand_tree_publish(tree, size));
    CHECK(!inked(argand_tree_frame(tree), 11, 2, blue));
    options.links = links;
    links[3] = TEXT(ONE);
    OK(argand_table_configure(tree, node, &options));
    OK(argand_tree_publish(tree, size));
    f = argand_tree_frame(tree);
    CHECK(!inked(f, 11, 1, blue) && inked(f, 11, 2, blue) && inked(f, 9, 2, blue) && !inked(f, 0, 2, blue) && !inked(f, 11, 3, blue));
    links[3] = TEXT("a b");
    CHECK(argand_table_configure(tree, node, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.links = NULL;
    options.read_links = read_links;
    CHECK(argand_table_configure(tree, node, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options = (ArgandTableOptions){.columns = columns, .column_count = 2, .row_count = 4, .read_row = read_row, .read_links = read_links, .links = links};
    CHECK(argand_table_configure(tree, node, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.links = NULL;
    OK(argand_table_configure(tree, node, &options));
    OK(argand_tree_publish(tree, size));
    f = argand_tree_frame(tree);
    CHECK(leads(f, 11, 1, "n", "https://row.example/0") && leads(f, 11, 3, "n", "") && leads(f, 11, 4, "n", "https://row.example/3"));
    options.user = &options;
    OK(argand_table_configure(tree, node, &options));
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_TRANSPORT_FAILED && leads(argand_tree_frame(tree), 11, 1, "n", "https://row.example/0"));
    argand_tree_destroy(tree);
    CHECK(!memory.live && !memory.blocks);
    puts("table: links go with their cells, sorted or read one by one");
}

/* ---- Terminals ------------------------------------------------------------ */

typedef struct Out { char bytes[65536]; size_t count; } Out;
static Out out;
static ArgandResult write_out(void *context, ArgandByteView bytes)
{
    Out *o = context;
    CHECK(o->count + bytes.count < sizeof o->bytes);
    memcpy(o->bytes + o->count, bytes.data, bytes.count);
    o->count += bytes.count;
    o->bytes[o->count] = 0;
    return ARGAND_RESULT_OK;
}
static ArgandResult fail_out(void *context, ArgandByteView bytes)
{
    (void)context; (void)bytes;
    return ARGAND_RESULT_TRANSPORT_FAILED;
}
static size_t times(const char *what)
{
    size_t n = 0;
    for (const char *at = out.bytes; (at = strstr(at, what)); at += strlen(what)) ++n;
    return n;
}
#define END "\x1b]8;;\x1b\\"

static void terminals(void)
{
    ArgandNodeId nodes[2];
    Word one = {"go on", "https://one.example/", {0, 0}}, two = {"cd", NULL, {0, 0}};
    Word *const state[] = {&one, &two};
    ArgandTree *tree = words(NULL, state, 2, nodes);
    ArgandAnsiDiff *diff;
    OK(argand_ansi_diff_create(NULL, &diff));
    ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .interactive = true, .utf8 = true},
                                     .write = write_out, .write_context = &out};
    OK(argand_tree_publish(tree, SIZE));

    /* Off, there is nothing of it in the output. */
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    CHECK(out.count && !times("\x1b]8;"));
    presenter.capabilities.links = true;
    for (int mode = 0; mode < 3; ++mode) {
        out.count = 0;
        presenter.capabilities.color = mode == 2 ? ARGAND_COLOR_MONO : ARGAND_COLOR_TRUECOLOR;
        if (mode == 1) OK(argand_ansi_present(&presenter, argand_tree_frame(tree), NULL, 0));
        else OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
        /* Opened once around the whole of it, the space too, and closed. */
        CHECK(times("\x1b]8;id=") == 1 && times(";https://one.example/\x1b\\") == 1 && times(END) == 1);
        const char *open = strstr(out.bytes, "https://one.example/\x1b\\"), *close = strstr(out.bytes, END);
        CHECK(open < close && strstr(open, "go on") && strstr(open, "go on") < close);
    }
    presenter.capabilities.color = ARGAND_COLOR_TRUECOLOR;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    CHECK(!out.count);                           /* Nothing changed. */

    /* The same letters in the same colors, and another address: every cell of it is sent again, and no other. */
    one.address = "https://other.example/";
    argand_tree_invalidate(tree, nodes[0], ARGAND_INVALIDATE_PAINT);
    OK(argand_tree_publish(tree, SIZE));
    ArgandDamageView damage;
    OK(argand_tree_damage(tree, &damage));
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), &damage, false));
    CHECK(times("https://other.example/\x1b\\") == 1 && times("one.example") == 0 && strstr(out.bytes, "go on") && !strstr(out.bytes, "cd") && times(END) == 1);
    CHECK(argand_ansi_diff_stats(diff).last_cells_changed == 5);
    /* And none: the letters are sent again, as plain text. */
    one.address = NULL;
    argand_tree_invalidate(tree, nodes[0], ARGAND_INVALIDATE_PAINT);
    OK(argand_tree_publish(tree, SIZE));
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    CHECK(strstr(out.bytes, "go on") && !times("\x1b]8;"));

    /* Two links side by side; a change in one leaves the other alone; and a long address is plain text. */
    one.address = "https://one.example/";
    two.address = "https://two.example/";
    argand_tree_invalidate(tree, nodes[0], ARGAND_INVALIDATE_LAYOUT);
    OK(argand_tree_publish(tree, SIZE));
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    CHECK(times("\x1b]8;id=") == 2 && times(END) == 1);
    two.text = "ce";
    argand_tree_invalidate(tree, nodes[1], ARGAND_INVALIDATE_PAINT);
    OK(argand_tree_publish(tree, SIZE));
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    CHECK(times("one.example") == 0 && times(";https://two.example/\x1b\\") == 1 && times(END) == 1 && argand_ansi_diff_stats(diff).last_cells_changed == 1);
    char address[ARGAND_LINK_TERMINAL_BYTES + 2];
    memset(address, 'a', sizeof address);
    address[ARGAND_LINK_TERMINAL_BYTES] = 0;
    two.address = address;
    for (int extra = 0; extra < 3; ++extra) {
        if (extra == 1) { address[ARGAND_LINK_TERMINAL_BYTES] = 'a'; address[ARGAND_LINK_TERMINAL_BYTES + 1] = 0; }
        presenter.capabilities.link_bytes = extra == 2 ? ARGAND_LINK_TERMINAL_BYTES + 1 : 0;
        argand_tree_invalidate(tree, nodes[1], ARGAND_INVALIDATE_PAINT);
        OK(argand_tree_publish(tree, SIZE));
        out.count = 0;
        OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
        CHECK(times("aaaa") == (extra == 1 ? 0u : (ARGAND_LINK_TERMINAL_BYTES + (size_t)(extra == 2)) / 4) && strstr(out.bytes, "ce"));
    }
    /* A write that breaks off can leave a link open. The next one closes it first. */
    presenter.write = fail_out;
    argand_ansi_diff_invalidate(diff);
    CHECK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, true) == ARGAND_RESULT_TRANSPORT_FAILED);
    presenter.write = write_out;
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, true));
    CHECK(!strncmp(out.bytes, "\x1b[?2026h" END, 8 + sizeof END - 1));
    argand_ansi_diff_invalidate(diff);
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, true));
    CHECK(strncmp(out.bytes, "\x1b[?2026h" END, 8 + sizeof END - 1));
    /* Plain rows, for a file or a pipe, hold no link. */
    presenter.capabilities.interactive = false;
    out.count = 0;
    OK(argand_ansi_present(&presenter, argand_tree_frame(tree), NULL, 0));
    CHECK(!strcmp(out.bytes, "go on       \nce          \n            \n"));
    argand_ansi_diff_destroy(diff);
    argand_tree_destroy(tree);
    puts("terminals: opened once, closed always, sent again for a new address, off unless asked");
}

/* Addresses that change with every frame, for a long time, in full and in partial paints, with the differ behind. */
static void long_run(void)
{
    Memory memory = {.fail_after = -1};
    const ArgandAllocator allocator = {&memory, take, give};
    ArgandNodeId nodes[2];
    char address[64] = "https://example.org/start";
    Word one = {"news", address, {0, 0}}, two = {"home", "https://home.example/", {0, 0}};
    Word *const state[] = {&one, &two};
    ArgandTree *tree = words(&allocator, state, 2, nodes);
    ArgandAnsiDiff *diff;
    OK(argand_ansi_diff_create(&allocator, &diff));
    const ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .width = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO}, .interactive = true, .utf8 = true, .links = true},
                                           .write = write_out, .write_context = &out};
    size_t most = 0, early = 0;
    for (int i = 0; i < 20000; ++i) {
        snprintf(address, sizeof address, "https://example.org/item/%06d", i);
        argand_tree_invalidate(tree, nodes[0], i % 97 ? ARGAND_INVALIDATE_PAINT : ARGAND_INVALIDATE_LAYOUT);
        OK(argand_tree_publish(tree, SIZE));
        ArgandDamageView damage;
        OK(argand_tree_damage(tree, &damage));
        out.count = 0;
        OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), &damage, true));
        CHECK(leads(argand_tree_frame(tree), 0, 0, "n", address) && leads(argand_tree_frame(tree), 0, 1, "h", "https://home.example/"));
        CHECK(strstr(out.bytes, address));
        if (memory.live > most) most = memory.live;
        if (i == 500) early = most;
    }
    /* 20,000 addresses, and no more memory than after 500, but for a few that wait for their sweep. */
    CHECK(most <= early + 4 * strlen(address));
    argand_ansi_diff_destroy(diff);
    argand_tree_destroy(tree);
    CHECK(!memory.live && !memory.blocks);
    puts("long run: 20000 addresses one after the other, in the memory of 500");
}

/* A first frame that is full of links: there is no frame before it whose links could be kept. */
static void first(void)
{
    enum { MANY = 90 };
    static Word all[MANY];
    static char address[MANY][40];
    static Word *state[MANY];
    static ArgandNodeId nodes[MANY];
    for (int i = 0; i < MANY; ++i) {
        snprintf(address[i], sizeof address[i], "https://example.org/%d", i);
        all[i] = (Word){"row", address[i], {0, 0}};
        state[i] = &all[i];
    }
    ArgandTree *tree = words(NULL, state, MANY, nodes);
    for (int turn = 0; turn < 3; ++turn) {
        OK(argand_tree_publish(tree, (ArgandCellSize){10, MANY}));
        for (int i = 0; i < MANY; ++i) CHECK(leads(argand_tree_frame(tree), 0, i, "r", address[i]));
        argand_tree_invalidate(tree, nodes[turn], turn ? ARGAND_INVALIDATE_LAYOUT : ARGAND_INVALIDATE_PAINT);
    }
    argand_tree_destroy(tree);
    puts("first frame: ninety links at once");
}

/* What a host reads to open links itself. */
static void runs(void)
{
    const ArgandCellStyle style = {.foreground = INK, .background = PAPER};
    ArgandFrame *frame;
    ArgandLinkRun run = {0};
    CHECK(!argand_frame_next_link(NULL, &run) && !argand_frame_next_link(NULL, NULL));
    OK(argand_frame_create(NULL, SIZE, &frame));
    CHECK(!argand_frame_next_link(frame, &run) && !run.columns);
    /* To the edge of a row and on in the next; two addresses side by side; a wide glyph. */
    OK(argand_frame_link(frame, TEXT(A)));
    for (int x = 9; x < 12; ++x) OK(argand_frame_set_glyph(frame, (ArgandCellPoint){x, 0}, TEXT("a"), 1, style, 0));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){0, 1}, TEXT("a"), 1, style, 0));
    OK(argand_frame_link(frame, TEXT(B)));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){1, 1}, TEXT("\xe6\xb0\xb4"), 2, style, 0));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){11, 2}, TEXT("b"), 1, style, 0));
    static const struct { int32_t x, y; uint32_t columns; const char *address; } expected[] = {{9, 0, 3, A}, {0, 1, 1, A}, {1, 1, 2, B}, {11, 2, 1, B}};
    size_t count = 0;
    for (run = (ArgandLinkRun){0}; argand_frame_next_link(frame, &run); ++count) {
        CHECK(count < 4 && run.at.x == expected[count].x && run.at.y == expected[count].y && run.columns == expected[count].columns);
        CHECK(run.address.count == strlen(expected[count].address) && !memcmp(run.address.data, expected[count].address, run.address.count));
    }
    CHECK(count == 4 && !run.columns && !run.address.count);
    argand_frame_destroy(frame);
    puts("runs: in reading order, one for each address side by side, and none across the end of a row");
}

/* ---- In a scene document --------------------------------------------------- */

static ArgandResult read_name(void *user, uint32_t row, ArgandTableSort sort, ArgandByteView *cells, size_t columns)
{
    static const char *const names[] = {"ant", "bee"};
    (void)user; (void)sort;
    CHECK(columns == 1);
    cells[0] = view_of(names[row % 2]);
    return ARGAND_RESULT_OK;
}
static ArgandResult read_address(void *user, uint32_t row, ArgandTableSort sort, ArgandByteView *links, size_t columns)
{
    (void)sort; (void)columns;
    links[0] = row == 1 ? view_of(user) : (ArgandByteView){0};
    return ARGAND_RESULT_OK;
}

static void documents(void)
{
    const ArgandCellSize size = {20, 4};
    static char where[] = ONE;
    ArgandScene *scene;
    const ArgandFrame *frame;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_command(scene, view_of("[{\"op\":\"box\",\"kind\":\"column\",\"id\":\"root\"},"
        "{\"op\":\"label\",\"id\":\"l\",\"parent\":\"root\",\"text\":\"docs\",\"foreground\":\"#ffffff\",\"link\":\"" ONE "\"},"
        "{\"op\":\"table\",\"id\":\"t\",\"parent\":\"root\",\"columns\":[{\"title\":\"Name\"}],"
        "\"rows\":[{\"cells\":[\"ant\"],\"links\":[\"" TWO "\"]},{\"cells\":[\"bee\"]}]}]")));
    OK(argand_scene_render(scene, size, &frame));
    ArgandLinkRun run = {0};
    CHECK(argand_frame_next_link(frame, &run) && run.at.y == 0 && leads(frame, run.at.x, 0, "d", ONE));
    CHECK(argand_frame_next_link(frame, &run) && run.at.y == 2 && leads(frame, run.at.x, 2, "a", TWO));
    const int32_t ant = run.at.x;
    CHECK(!argand_frame_next_link(frame, &run) && !inked(frame, ant, 2, (ArgandRgba){0x5a, 0xa0, 0xff, 255}));
    OK(argand_scene_command(scene, view_of("{\"op\":\"table\",\"id\":\"t\",\"linkForeground\":\"#5aa0ff\"}")));
    OK(argand_scene_render(scene, size, &frame));
    CHECK(inked(frame, ant, 2, (ArgandRgba){0x5a, 0xa0, 0xff, 255}) && !inked(frame, ant, 3, (ArgandRgba){0x5a, 0xa0, 0xff, 255}));
    /* An update without the field leaves it, an empty address ends it, a bad one is refused with a reason. */
    OK(argand_scene_command(scene, view_of("{\"op\":\"label\",\"id\":\"l\",\"text\":\"more\"}")));
    OK(argand_scene_render(scene, size, &frame));
    run = (ArgandLinkRun){0};
    CHECK(argand_frame_next_link(frame, &run) && leads(frame, run.at.x, 0, "m", ONE));
    static const char *const refused[] = {
        "{\"op\":\"label\",\"id\":\"l\",\"link\":\"two words\"}",
        "{\"op\":\"label\",\"id\":\"l\",\"link\":\"https://b\u00fccher.example\"}",
        "{\"op\":\"label\",\"id\":\"l\",\"link\":\"https://a\\u001b\"}",
        "{\"op\":\"table\",\"id\":\"t\",\"rows\":[{\"cells\":[\"ant\"],\"links\":[\"a b\"]}]}",
        "{\"op\":\"text-effect\",\"id\":\"e\",\"parent\":\"root\",\"text\":\"docs\",\"foreground\":\"#ffffff\",\"link\":\"a b\"}",
        "{\"op\":\"text-effect\",\"id\":\"e\",\"parent\":\"root\",\"text\":\"docs\",\"foreground\":\"#ffffff\","
            "\"spans\":[{\"begin\":0,\"end\":2,\"foreground\":\"#ffffff\",\"link\":\"a b\"}]}",
    };
    for (size_t i = 0; i < sizeof refused / sizeof *refused; ++i) {
        CHECK(argand_scene_command(scene, view_of(refused[i])) != ARGAND_RESULT_OK);
        CHECK(strstr(argand_scene_error(scene), "printable ASCII without spaces"));
    }
    CHECK(argand_scene_command(scene, view_of("{\"op\":\"table\",\"id\":\"t\",\"rows\":[{\"cells\":[\"ant\"],\"links\":[\"\",\"\"]}]}")) != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "one address per column"));
    OK(argand_scene_command(scene, view_of("{\"op\":\"label\",\"id\":\"l\",\"link\":\"\"}")));
    OK(argand_scene_render(scene, size, &frame));
    run = (ArgandLinkRun){0};
    CHECK(argand_frame_next_link(frame, &run) && run.at.y == 2);

    /* A table that is read row by row. */
    const ArgandSceneCallback names = {.name = "names", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))read_name, .user = where, .signature = "table-row"};
    const ArgandSceneCallback addresses_of = {.name = "addresses", .kind = ARGAND_SCENE_CALLBACK_FUNCTION, .function = (void (*)(void))read_address, .signature = "table-row"};
    OK(argand_scene_register_callback(scene, &names));
    OK(argand_scene_register_callback(scene, &addresses_of));
    CHECK(argand_scene_command(scene, view_of("{\"op\":\"table\",\"id\":\"t\",\"readLinks\":\"addresses\"}")) != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), "name that too"));
    OK(argand_scene_command(scene, view_of("{\"op\":\"table\",\"id\":\"t\",\"rows\":[],\"rowCount\":9,\"readRow\":\"names\",\"readLinks\":\"addresses\"}")));
    OK(argand_scene_render(scene, size, &frame));
    run = (ArgandLinkRun){0};
    /* Nine rows leave no room for the label above them: the second is on line 2. */
    CHECK(argand_frame_next_link(frame, &run) && run.at.y == 2 && leads(frame, run.at.x, 2, "b", ONE) && !argand_frame_next_link(frame, &run));
    argand_scene_destroy(scene);
    puts("documents: links on labels and in tables, by field and by callback, and what is refused");
}

int main(void)
{
    addresses();
    runs();
    documents();
    composition();
    components();
    table();
    terminals();
    first();
    long_run();
    return EXIT_SUCCESS;
}
