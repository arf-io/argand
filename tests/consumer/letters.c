/* Letters: bold, italic, underlined and struck marks belong to a glyph, stay with it in other colours, go with it
 * from frame to frame, and reach the terminal as SGR 1, 3, 4 and 9 only for the marks its capabilities name. */
#include <argand/component.h>
#include <argand/markdown.h>
#include <argand/paint.h>
#include <argand/paint_view.h>
#include <argand/panel_mesh.h>
#include <argand/panel_transform.h>
#include <argand/present.h>
#include <argand/scene.h>
#include <argand/shade.h>
#include <argand/surface.h>
#include <argand/table.h>
#include <argand/text_layout.h>
#include <argand/text_paint.h>
#include <argand/widgets.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "letters consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define TEXT(s) ((ArgandByteView){(s), sizeof(s) - 1})

enum { B = ARGAND_LETTERS_BOLD, I = ARGAND_LETTERS_ITALIC, U = ARGAND_LETTERS_UNDERLINE, S = ARGAND_LETTERS_STRIKE };
static const ArgandRgba INK = {230, 230, 230, 255}, PAPER = {10, 12, 20, 255};
static const ArgandCellSize SIZE = {12, 3};
static const ArgandWidthPolicy WIDTH = {ARGAND_WIDTH_ONE, ARGAND_WIDTH_TWO};

/* Whether the cell shows this glyph (NULL: any) with exactly these marks. */
static bool looks(const ArgandFrame *frame, int32_t x, int32_t y, const char *glyph, uint32_t letters)
{
    ArgandCellView cell;
    OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
    const bool is = (!glyph || (cell.glyph.count == strlen(glyph) && !memcmp(cell.glyph.data, glyph, cell.glyph.count))) && cell.letters == letters;
    if (!is) fprintf(stderr, "%d,%d shows '%.*s' with marks %u, not %u\n", (int)x, (int)y, (int)cell.glyph.count, cell.glyph.data, (unsigned)cell.letters, (unsigned)letters);
    return is;
}

static ArgandResult turned(void *user, const ArgandFrameColor *color, ArgandRgba *out)
{
    (void)user;
    *out = (ArgandRgba){color->color.blue, color->color.red, color->color.green, color->color.alpha};
    return ARGAND_RESULT_OK;
}

/* ---- A frame -------------------------------------------------------------- */

static void marks(void)
{
    const ArgandCellStyle style = {.foreground = INK, .background = PAPER};
    ArgandFrame *frame, *copy;
    OK(argand_frame_create(NULL, SIZE, &frame));
    /* What is written after the call has the marks, until the next call. */
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){0, 0}, TEXT("p"), 1, style, 0));
    OK(argand_frame_letters(frame, B));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){1, 0}, TEXT("b"), 1, style, 0));
    OK(argand_frame_letters(frame, B | I | U | S));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){2, 0}, TEXT("a"), 1, style, 0));
    OK(argand_frame_letters(frame, I));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){3, 0}, TEXT("i"), 1, style, 0));
    OK(argand_frame_letters(frame, 0));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){4, 0}, TEXT("q"), 1, style, 0));
    CHECK(looks(frame, 0, 0, "p", 0) && looks(frame, 1, 0, "b", B) && looks(frame, 2, 0, "a", B | I | U | S) && looks(frame, 3, 0, "i", I) && looks(frame, 4, 0, "q", 0));
    CHECK(ARGAND_LETTERS_ALL == (B | I | U | S));

    /* A mark that does not exist is refused, and so is no frame. What is refused changes nothing. */
    OK(argand_frame_letters(frame, U));
    CHECK(argand_frame_letters(frame, 16) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_frame_letters(frame, B | 0x100) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_frame_letters(frame, UINT32_MAX) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_frame_letters(NULL, B) == ARGAND_RESULT_INVALID_ARGUMENT);
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){5, 0}, TEXT("u"), 1, style, 0));
    CHECK(looks(frame, 5, 0, "u", U));

    /* Both halves of a wide glyph. An empty cell and a cell that is only a background have none. */
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){2, 1}, TEXT("\xe6\xb0\xb4"), 2, style, 0));
    CHECK(looks(frame, 2, 1, "\xe6\xb0\xb4", U) && looks(frame, 3, 1, NULL, U));
    CHECK(looks(frame, 8, 2, "", 0));
    OK(argand_frame_letters(frame, 0));

    /* Another glyph in the place of one takes the marks of its own writing; a cleared cell has none. */
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){1, 0}, TEXT("z"), 1, style, 0));
    CHECK(looks(frame, 1, 0, "z", 0));
    OK(argand_frame_clear_glyph(frame, (ArgandCellPoint){3, 0}));
    CHECK(looks(frame, 3, 0, "", 0));

    /* They stay through another size, other colours and a copy, together with where the glyph leads. */
    OK(argand_frame_link(frame, TEXT("https://example.org/a")));
    OK(argand_frame_letters(frame, B | S));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){6, 2}, TEXT("k"), 1, style, 0));
    OK(argand_frame_link(frame, (ArgandByteView){0}));
    OK(argand_frame_set_glyph(frame, (ArgandCellPoint){7, 2}, TEXT("l"), 1, style, 0));      /* The link ended, the marks did not. */
    OK(argand_frame_letters(frame, 0));
    OK(argand_frame_resize(frame, (ArgandCellSize){20, 5}));
    OK(argand_frame_map_colors(frame, turned, NULL));
    OK(argand_frame_copy(NULL, frame, &copy));
    for (int which = 0; which < 2; ++which) {
        const ArgandFrame *f = which ? copy : frame;
        ArgandCellView cell;
        CHECK(looks(f, 2, 0, "a", B | I | U | S) && looks(f, 3, 1, NULL, U) && looks(f, 6, 2, "k", B | S) && looks(f, 7, 2, "l", B | S) && looks(f, 0, 0, "p", 0));
        OK(argand_frame_cell(f, (ArgandCellPoint){6, 2}, &cell));
        CHECK(cell.link.count == 21 && !memcmp(cell.link.data, "https://example.org/a", 21) && cell.style.foreground.red == INK.blue);
        OK(argand_frame_cell(f, (ArgandCellPoint){7, 2}, &cell));
        CHECK(!cell.link.count);
    }
    /* A copy is written plain: the marks of the writing are not a part of what was copied. */
    OK(argand_frame_set_glyph(copy, (ArgandCellPoint){0, 4}, TEXT("n"), 1, style, 0));
    CHECK(looks(copy, 0, 4, "n", 0));
    argand_frame_destroy(copy);
    argand_frame_destroy(frame);
    puts("marks: set for what is written, read back, kept through sizes, colours and copies, refused when unknown");
}

/* ---- A tree, and from frame to frame -------------------------------------- */

typedef struct Word { const char *text; uint32_t letters; ArgandCellPoint at; bool leave_on; } Word;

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
    const Word *w = *(Word *const *)state;
    const ArgandCellStyle style = {.foreground = INK, .background = PAPER};
    (void)size;
    ArgandResult result = argand_paint_letters(paint, w->letters);
    for (size_t i = 0; w->text[i] && result == ARGAND_RESULT_OK; ++i)
        result = argand_paint_glyph(paint, (ArgandCellPoint){w->at.x + (int32_t)i, w->at.y}, (ArgandByteView){&w->text[i], 1}, 1, style);
    /* One that never says "plain again": the end of its paint says it. */
    if (result == ARGAND_RESULT_OK && !w->leave_on) result = argand_paint_letters(paint, 0);
    return result;
}
static const ArgandComponentOps word_ops = {.measure = word_measure, .layout = word_layout, .update = NULL, .paint = word_paint, .event = NULL, .dispose = NULL};

static ArgandTree *words(Word *const *state, size_t count, ArgandNodeId *nodes)
{
    ArgandTree *tree;
    OK(argand_tree_create(NULL, &tree));
    for (size_t i = 0; i < count; ++i)
        OK(argand_tree_mount(tree, i ? nodes[0] : (ArgandNodeId){0}, &word_ops, (void *)(uintptr_t)&state[i], (ArgandMountOptions){.enabled = true}, &nodes[i]));
    return tree;
}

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
    (void)sample; (void)keep;
    if (context && out->glyph.count) { *out = (ArgandShadeCell){.glyph = TEXT("#"), .columns = 1, .style = out->style}; return ARGAND_RESULT_OK; }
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

static void composition(void)
{
    /* In a tree the marks end with the paint of the component that set them: the next one writes plain. */
    ArgandNodeId nodes[3];
    Word first = {"ab", B | U, {0, 0}, true}, second = {"cd", 0, {3, 0}, false}, third = {"ef", I, {6, 0}, false};
    Word *const all[] = {&first, &second, &third};
    ArgandTree *tree = words(all, 3, nodes);
    OK(argand_tree_publish(tree, SIZE));
    const ArgandFrame *made = argand_tree_frame(tree);
    CHECK(looks(made, 0, 0, "a", B | U) && looks(made, 1, 0, "b", B | U) && looks(made, 3, 1, "c", 0) && looks(made, 6, 2, "e", I) && looks(made, 7, 2, "f", I));
    /* Painted again with other marks, the same glyphs in the same colours have them. */
    first.letters = S;
    OK(argand_tree_invalidate(tree, nodes[0], ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
    made = argand_tree_frame(tree);
    CHECK(looks(made, 0, 0, "a", S) && looks(made, 3, 1, "c", 0) && looks(made, 6, 2, "e", I));
    CHECK(argand_paint_letters(NULL, B) == ARGAND_RESULT_INVALID_ARGUMENT && argand_surface_letters(NULL, B) == ARGAND_RESULT_INVALID_ARGUMENT);

    for (int way = 0; way < 4; ++way) {
        ArgandFrame *target;
        ArgandSurfaceView root;
        OK(argand_frame_create(NULL, SIZE, &target));
        OK(argand_surface_root(target, &root));
        OK(argand_surface_letters(&root, U));
        OK(argand_surface_glyph(&root, (ArgandCellPoint){9, 2}, TEXT("z"), 1, (ArgandCellStyle){.foreground = INK}, 0));
        OK(argand_surface_letters(&root, 0));
        CHECK(argand_surface_letters(&root, 32) == ARGAND_RESULT_INVALID_ARGUMENT);
        /* What comes from another frame brings its marks; what was here keeps its own. */
        bring(&root, made, way);
        CHECK(looks(target, 0, 0, "a", S) && looks(target, 3, 1, "c", 0) && looks(target, 6, 2, "e", I) && looks(target, 9, 2, "z", U));
        /* Brought into writing that has marks, it has those as well as its own. */
        OK(argand_surface_letters(&root, B));
        bring(&root, made, way);
        CHECK(looks(target, 0, 0, "a", S | B) && looks(target, 3, 1, "c", B) && looks(target, 6, 2, "e", I | B) && looks(target, 9, 2, "z", U));
        OK(argand_surface_letters(&root, 0));

        /* The same glyph in other colours looks as it did; another glyph in its place does not. */
        OK(argand_surface_fill(&root, (ArgandCellRect){{9, 2}, {1, 1}}, (ArgandRgba){200, 0, 0, 90}, 5));
        CHECK(looks(target, 9, 2, "z", U));
        OK(argand_surface_shade(&root, (ArgandCellRect){{0, 0}, SIZE}, 0, ARGAND_MOTION_FULL, reddened, NULL, 7));
        CHECK(looks(target, 9, 2, "z", U) && looks(target, 0, 0, "a", S | B) && looks(target, 6, 2, "e", I | B));
        OK(argand_surface_shade(&root, (ArgandCellRect){{9, 2}, {1, 1}}, 0, ARGAND_MOTION_FULL, reddened, &root, 7));
        CHECK(looks(target, 9, 2, "#", 0));
        OK(argand_surface_glyph(&root, (ArgandCellPoint){0, 0}, TEXT("a"), 1, (ArgandCellStyle){.foreground = INK}, 0));
        CHECK(looks(target, 0, 0, "a", 0));
        /* An opaque fill hides the glyph and its marks with it. */
        OK(argand_surface_fill(&root, (ArgandCellRect){{6, 2}, {1, 1}}, (ArgandRgba){200, 0, 0, 255}, 5));
        CHECK(looks(target, 6, 2, "", 0));
        argand_frame_destroy(target);
    }
    argand_tree_destroy(tree);
    puts("composition: marks end with a paint, and layers, panels, meshes and splats bring them; other colours keep them");
}

/* ---- Text, labels, titles and tables --------------------------------------- */

static void texts(void)
{
    /* A text with a base and spans: each span says its own, and the last one that matches wins. */
    ArgandText *text;
    ArgandTextLayout *layout;
    ArgandFrame *frame;
    ArgandSurfaceView root;
    OK(argand_text_create(NULL, TEXT("one two tri"), &text));
    const ArgandTextLayoutOptions lay = {.width = WIDTH, .bounds = {.columns = {.min = 0, .max = 12, .bounded = true}}, .tab_stop = 4};
    OK(argand_text_layout_create(NULL, text, &lay, &layout));
    OK(argand_frame_create(NULL, SIZE, &frame));
    OK(argand_surface_root(frame, &root));
    const ArgandCellStyle ink = {.foreground = INK};
    ArgandTextPaintSpan spans[] = {{.source = {4, 7}, .style = {.color = ink, .letters = I | U}}, {.source = {8, 11}, .style = {.color = ink}}};
    ArgandTextPaintOptions options = {.base = {.color = ink, .letters = B}, .spans = spans, .count = 2};
    OK(argand_text_paint(&root, (ArgandCellPoint){0, 0}, layout, &options));
    CHECK(looks(frame, 0, 0, "o", B) && looks(frame, 3, 0, " ", B) && looks(frame, 4, 0, "t", I | U) && looks(frame, 6, 0, "o", I | U) &&
          looks(frame, 7, 0, " ", B) && looks(frame, 8, 0, "t", 0) && looks(frame, 10, 0, "i", 0));
    /* A text in writing that has marks has those too, and leaves the writing as it found it. */
    OK(argand_surface_letters(&root, S));
    OK(argand_text_paint(&root, (ArgandCellPoint){0, 1}, layout, &options));
    OK(argand_surface_glyph(&root, (ArgandCellPoint){0, 2}, TEXT("w"), 1, ink, 0));
    CHECK(looks(frame, 0, 1, "o", B | S) && looks(frame, 4, 1, "t", I | U | S) && looks(frame, 8, 1, "t", S) && looks(frame, 0, 2, "w", S));
    OK(argand_surface_letters(&root, 0));
    /* An unknown mark in the base or in a span is refused, and nothing is drawn. */
    options.base.letters = 16;
    CHECK(argand_text_paint(&root, (ArgandCellPoint){0, 2}, layout, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.base.letters = 0;
    spans[1].style.letters = 0x80;
    CHECK(argand_text_paint(&root, (ArgandCellPoint){0, 2}, layout, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(looks(frame, 0, 2, "w", S) && looks(frame, 1, 2, "", 0));
    argand_frame_destroy(frame);
    argand_text_layout_destroy(layout);
    argand_text_destroy(text);

    /* A label, set and set again; a panel's title; and a table's titles, not its rows. */
    ArgandTree *tree;
    ArgandNodeId label, panel, table;
    ArgandLabelOptions words = {.text = TEXT("Pump house"), .style = {.width = WIDTH, .tab_stop = 4, .color = ink}, .letters = B};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_label_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &words, &label));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(looks(argand_tree_frame(tree), 0, 0, "P", B) && looks(argand_tree_frame(tree), 9, 0, "e", B));
    words.letters = I | U;
    OK(argand_label_set(tree, label, &words));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(looks(argand_tree_frame(tree), 0, 0, "P", I | U));
    words.letters = 0;
    OK(argand_label_set(tree, label, &words));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(looks(argand_tree_frame(tree), 0, 0, "P", 0));
    words.letters = 16;
    CHECK(argand_label_set(tree, label, &words) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_label_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &words, &panel) != ARGAND_RESULT_OK);
    OK(argand_tree_publish(tree, SIZE));
    CHECK(looks(argand_tree_frame(tree), 0, 0, "P", 0));
    argand_tree_destroy(tree);

    OK(argand_tree_create(NULL, &tree));
    const ArgandPanelOptions framed = {.framed = true, .border = ink,
                                       .title = {.text = TEXT("Log"), .style = {.width = WIDTH, .tab_stop = 4, .color = ink}, .letters = B | I}};
    OK(argand_panel_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &framed, &panel));
    OK(argand_tree_publish(tree, SIZE));
    /* The title has them, the frame around it has not. */
    CHECK(looks(argand_tree_frame(tree), 1, 0, "L", B | I) && looks(argand_tree_frame(tree), 3, 0, "g", B | I) && looks(argand_tree_frame(tree), 0, 0, NULL, 0) &&
          looks(argand_tree_frame(tree), 0, 1, NULL, 0));
    argand_tree_destroy(tree);

    OK(argand_tree_create(NULL, &tree));
    const ArgandTableColumn columns[] = {{.title = TEXT("Pump"), .columns = 6}, {.title = TEXT("Flow"), .columns = 5}};
    const ArgandByteView cells[] = {TEXT("A"), TEXT("12"), TEXT("B"), TEXT("7")};
    ArgandTableOptions rows = {.columns = columns, .column_count = 2, .row_count = 2, .cells = cells, .cell_count = 4, .header_letters = B | U};
    OK(argand_table_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &rows, &table));
    OK(argand_tree_publish(tree, SIZE));
    CHECK(looks(argand_tree_frame(tree), 1, 0, "P", B | U) && looks(argand_tree_frame(tree), 1, 1, "A", 0) && looks(argand_tree_frame(tree), 1, 2, "B", 0));
    rows.header_letters = 16;
    ArgandNodeId refused;
    CHECK(argand_table_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &rows, &refused) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_tree_destroy(tree);
    puts("texts: spans, labels, titles and a table's headings carry their marks; unknown ones are refused");
}

/* ---- Scene documents ------------------------------------------------------- */

static ArgandScene *scene_of(const char *document)
{
    ArgandScene *scene;
    OK(argand_scene_create(NULL, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    const ArgandResult result = argand_scene_command(scene, (ArgandByteView){document, strlen(document)});
    if (result != ARGAND_RESULT_OK) fprintf(stderr, "%s\n", argand_scene_error(scene));
    OK(result);
    return scene;
}

static void documents(void)
{
    const ArgandFrame *frame;
    ArgandScene *scene = scene_of(
        "[{\"op\":\"box\",\"id\":\"page\",\"kind\":\"column\"},"
        " {\"op\":\"label\",\"id\":\"title\",\"parent\":\"page\",\"text\":\"Pump house\",\"foreground\":\"#ffffff\",\"bold\":true,\"underline\":true},"
        " {\"op\":\"label\",\"id\":\"plain\",\"parent\":\"page\",\"text\":\"plain\",\"foreground\":\"#ffffff\",\"bold\":false},"
        " {\"op\":\"label\",\"id\":\"all\",\"parent\":\"page\",\"text\":\"all\",\"foreground\":\"#ffffff\",\"bold\":true,\"italic\":true,\"underline\":true,\"strike\":true}]");
    OK(argand_scene_render(scene, (ArgandCellSize){20, 4}, &frame));
    CHECK(looks(frame, 0, 0, "P", B | U) && looks(frame, 0, 1, "p", 0) && looks(frame, 0, 2, "a", B | I | U | S));
    /* A later command for the same label adds to what it said, as with every field, and false takes a mark away. */
    const char *again = "{\"op\":\"label\",\"id\":\"title\",\"italic\":true}";
    OK(argand_scene_command(scene, (ArgandByteView){again, strlen(again)}));
    OK(argand_scene_render(scene, (ArgandCellSize){20, 4}, &frame));
    CHECK(looks(frame, 0, 0, "P", B | I | U));
    const char *less = "{\"op\":\"label\",\"id\":\"title\",\"bold\":false,\"underline\":false}";
    OK(argand_scene_command(scene, (ArgandByteView){less, strlen(less)}));
    OK(argand_scene_render(scene, (ArgandCellSize){20, 4}, &frame));
    CHECK(looks(frame, 0, 0, "P", I));
    /* A number is not a truth, and a mark that does not exist is not a field: both are refused with their place. */
    const char *number = "{\"op\":\"label\",\"id\":\"title\",\"text\":\"x\",\"bold\":1}";
    CHECK(argand_scene_command(scene, (ArgandByteView){number, strlen(number)}) != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), ".bold"));
    const char *unknown = "{\"op\":\"label\",\"id\":\"title\",\"text\":\"x\",\"blink\":true}";
    CHECK(argand_scene_command(scene, (ArgandByteView){unknown, strlen(unknown)}) != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), ".blink"));
    OK(argand_scene_render(scene, (ArgandCellSize){20, 4}, &frame));
    CHECK(looks(frame, 0, 0, "P", I));
    argand_scene_destroy(scene);

    /* A panel's title, a text with spans, and a table's headings. */
    scene = scene_of(
        "[{\"op\":\"box\",\"id\":\"page\",\"kind\":\"column\"},"
        " {\"op\":\"panel\",\"id\":\"log\",\"parent\":\"page\",\"framed\":true,\"border\":{\"foreground\":\"#ffffff\"},"
        "  \"title\":{\"text\":\"Log\",\"style\":{\"foreground\":\"#ffffff\"},\"bold\":true}},"
        " {\"op\":\"label\",\"id\":\"inside\",\"parent\":\"log\",\"text\":\"quiet\",\"foreground\":\"#ffffff\"},"
        " {\"op\":\"text-effect\",\"id\":\"words\",\"parent\":\"page\",\"text\":\"one two\",\"foreground\":\"#ffffff\",\"italic\":true,"
        "  \"spans\":[{\"begin\":4,\"end\":7,\"foreground\":\"#ffffff\",\"strike\":true}]}]");
    ArgandScene *rows = scene_of(
        "[{\"op\":\"table\",\"id\":\"pumps\",\"header\":{\"bold\":true},"
        "  \"columns\":[{\"title\":\"Pump\",\"width\":6}],\"rows\":[{\"cells\":[\"A\"]}]}]");
    bool title = false, span = false, base = false, heading = false, row = false;
    for (int which = 0; which < 2; ++which) {
    OK(argand_scene_render(which ? rows : scene, (ArgandCellSize){20, 16}, &frame));
    for (int32_t y = 0; y < 16; ++y)
        for (int32_t x = 0; x < 20; ++x) {
            ArgandCellView cell;
            OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
            if (cell.glyph.count != 1) continue;
            title |= cell.glyph.data[0] == 'L' && cell.letters == B;
            base |= cell.glyph.data[0] == 'n' && cell.letters == I;
            span |= cell.glyph.data[0] == 'w' && cell.letters == S;
            heading |= cell.glyph.data[0] == 'P' && cell.letters == B;
            row |= cell.glyph.data[0] == 'A' && cell.letters == 0;
        }
    }
    argand_scene_destroy(rows);
    CHECK(title && base && span && heading && row);
    const char *bad_span = "{\"op\":\"text-effect\",\"id\":\"words\",\"text\":\"one two\",\"spans\":[{\"begin\":0,\"end\":3,\"underline\":\"yes\"}]}";
    CHECK(argand_scene_command(scene, (ArgandByteView){bad_span, strlen(bad_span)}) != ARGAND_RESULT_OK);
    CHECK(strstr(argand_scene_error(scene), ".underline"));
    argand_scene_destroy(scene);
    puts("documents: bold, italic, underline and strike on labels, titles, texts, spans and headings; anything else refused");
}

/* ---- Markdown -------------------------------------------------------------- */

/* The marks of the first cell that shows this letter, or 99 when none does. */
static uint32_t marks_of(const ArgandFrame *frame, char letter)
{
    const ArgandCellSize size = argand_frame_size(frame);
    for (int32_t y = 0; y < (int32_t)size.rows; ++y)
        for (int32_t x = 0; x < (int32_t)size.columns; ++x) {
            ArgandCellView cell;
            OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
            if (cell.glyph.count == 1 && cell.glyph.data[0] == letter) return cell.letters;
        }
    return 99;
}

static void markdown(void)
{
    /* Each letter stands in one kind of text only. */
    const char *text = "# H\n\na **b** *c* ***d*** ~~e~~ [f](https://example.org/) `g` **[j](https://example.org/)**\n\n## *K*\n";
    ArgandTree *tree;
    ArgandNodeId node;
    ArgandMarkdownOptions options = {.text = {text, strlen(text)}};
    OK(argand_tree_create(NULL, &tree));
    OK(argand_markdown_mount(tree, (ArgandNodeId){0}, (ArgandMountOptions){.enabled = true}, &options, &node));
    OK(argand_tree_publish(tree, (ArgandCellSize){40, 8}));
    const ArgandFrame *frame = argand_tree_frame(tree);
    /* Strong is bold, emphasis slanted, both are both, struck is struck, a link has a line under it, code is as it was,
     * and a heading is bold whatever is in it. */
    CHECK(marks_of(frame, 'H') == B && marks_of(frame, 'a') == 0 && marks_of(frame, 'b') == B && marks_of(frame, 'c') == I && marks_of(frame, 'd') == (B | I) &&
          marks_of(frame, 'e') == S && marks_of(frame, 'f') == U && marks_of(frame, 'g') == 0 && marks_of(frame, 'j') == (B | U) && marks_of(frame, 'K') == (B | I));
    /* The colours are the ones it had: a host that shows no marks shows what it showed. */
    ArgandCellView strong = {0}, plain_text = {0};
    for (int32_t y = 0; y < 8; ++y)
        for (int32_t x = 0; x < 40; ++x) {
            ArgandCellView cell;
            OK(argand_frame_cell(frame, (ArgandCellPoint){x, y}, &cell));
            if (cell.glyph.count == 1 && cell.glyph.data[0] == 'b') strong = cell;
            if (cell.glyph.count == 1 && cell.glyph.data[0] == 'a') plain_text = cell;
        }
    CHECK(strong.style.foreground.red == 255 && strong.style.foreground.green == 255 && plain_text.style.foreground.red == 196);

    /* Plain: colours alone, as before there were marks. Set, and set back. */
    options.plain = true;
    OK(argand_markdown_configure(tree, node, &options));
    OK(argand_tree_publish(tree, (ArgandCellSize){40, 8}));
    frame = argand_tree_frame(tree);
    const char all[] = "Habcdefgj";
    for (size_t i = 0; all[i]; ++i) CHECK(marks_of(frame, all[i]) == 0);
    options.plain = false;
    OK(argand_markdown_configure(tree, node, &options));
    OK(argand_tree_publish(tree, (ArgandCellSize){40, 8}));
    CHECK(marks_of(argand_tree_frame(tree), 'd') == (B | I));
    /* Text that is still arriving: what is begun is shown as if it were finished, marks and all. */
    OK(argand_markdown_set(tree, node, TEXT("x **y"), true));
    OK(argand_tree_publish(tree, (ArgandCellSize){40, 8}));
    CHECK(marks_of(argand_tree_frame(tree), 'x') == 0 && marks_of(argand_tree_frame(tree), 'y') == B);
    argand_tree_destroy(tree);

    /* In a document, and plain there too. */
    const ArgandFrame *made;
    ArgandScene *scene = scene_of("[{\"op\":\"markdown\",\"id\":\"m\",\"text\":\"a **b**\"}]");
    OK(argand_scene_render(scene, (ArgandCellSize){20, 3}, &made));
    CHECK(marks_of(made, 'b') == B);
    const char *plainly = "{\"op\":\"markdown\",\"id\":\"m\",\"text\":\"a **b**\",\"plain\":true}";
    OK(argand_scene_command(scene, (ArgandByteView){plainly, strlen(plainly)}));
    OK(argand_scene_render(scene, (ArgandCellSize){20, 3}, &made));
    CHECK(marks_of(made, 'b') == 0);
    argand_scene_destroy(scene);
    puts("markdown: strong is bold, emphasis slanted, struck struck, links underlined, headings bold; plain when asked");
}

/* ---- Terminals ------------------------------------------------------------- */

typedef struct Out { char bytes[1 << 16]; size_t count; } Out;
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
/* How often a number is sent as a parameter of a sequence that sets letters: one that ends in m and is not a colour's. */
static size_t sent(const char *number)
{
    size_t n = 0;
    for (const char *at = out.bytes; (at = strstr(at, "\x1b[")); ) {
        const char *end = at += 2;
        while (*end && (*end == ';' || (*end >= '0' && *end <= '9'))) ++end;
        if (*end != 'm' || !strncmp(at, "38;", 3) || !strncmp(at, "48;", 3)) continue;
        for (const char *word = at; word < end; ) {
            const char *stop = memchr(word, ';', (size_t)(end - word));
            if (!stop) stop = end;
            n += (size_t)(stop - word) == strlen(number) && !strncmp(word, number, strlen(number));
            word = stop + 1;
        }
    }
    return n;
}
/* Whether a goes out before b, and both do. */
static bool before(const char *a, const char *b)
{
    const char *first = strstr(out.bytes, a), *second = first ? strstr(first, b) : NULL;
    return first && second;
}

static void terminals(void)
{
    ArgandNodeId nodes[3];
    Word one = {"go on", B, {0, 0}, false}, two = {"cd", 0, {0, 0}, false}, three = {"ef", I | U | S, {4, 0}, false};
    Word *const state[] = {&one, &two, &three};
    ArgandTree *tree = words(state, 3, nodes);
    ArgandAnsiDiff *diff;
    OK(argand_ansi_diff_create(NULL, &diff));
    ArgandAnsiPresenter presenter = {.capabilities = {.color = ARGAND_COLOR_TRUECOLOR, .width = WIDTH, .interactive = true, .utf8 = true},
                                     .write = write_out, .write_context = &out};
    OK(argand_tree_publish(tree, SIZE));
    const ArgandFrame *frame = argand_tree_frame(tree);

    /* A terminal whose capabilities name no mark gets none, from either presenter: the bytes are those of a frame
     * that has no marks at all. */
    static char plain[2][1 << 16];
    size_t plain_count[2];
    Word bare_one = one, bare_two = two, bare_three = three;
    bare_one.letters = bare_three.letters = 0;
    Word *const bare_state[] = {&bare_one, &bare_two, &bare_three};
    ArgandNodeId bare_nodes[3];
    ArgandTree *bare = words(bare_state, 3, bare_nodes);
    OK(argand_tree_publish(bare, SIZE));
    for (int which = 0; which < 2; ++which) {
        ArgandAnsiDiff *other;
        OK(argand_ansi_diff_create(NULL, &other));
        out.count = 0;
        if (which) OK(argand_ansi_present(&presenter, argand_tree_frame(bare), NULL, 0));
        else OK(argand_ansi_diff_present(other, &presenter, argand_tree_frame(bare), NULL, false));
        memcpy(plain[which], out.bytes, out.count + 1);
        plain_count[which] = out.count;
        argand_ansi_diff_destroy(other);
        OK(argand_ansi_diff_create(NULL, &other));
        out.count = 0;
        if (which) OK(argand_ansi_present(&presenter, frame, NULL, 0));
        else OK(argand_ansi_diff_present(other, &presenter, frame, NULL, false));
        CHECK(out.count == plain_count[which] && !memcmp(out.bytes, plain[which], out.count));
        argand_ansi_diff_destroy(other);
    }
    argand_tree_destroy(bare);

    /* Named, each mark begins before its glyphs and ends after them, with or without colours, and every frame ends plain. */
    presenter.capabilities.letters = ARGAND_LETTERS_ALL;
    for (int mode = 0; mode < 4; ++mode) {
        out.count = 0;
        presenter.capabilities.color = mode >= 2 ? ARGAND_COLOR_MONO : ARGAND_COLOR_TRUECOLOR;
        argand_ansi_diff_invalidate(diff);
        if (mode & 1) OK(argand_ansi_present(&presenter, frame, NULL, 0));
        else OK(argand_ansi_diff_present(diff, &presenter, frame, NULL, false));
        CHECK(times("\x1b[1m") == 1 && before("\x1b[1m", "go on") && before("go on", "\x1b[22m"));
        CHECK(times("\x1b[3;4;9m") == 1 && before("\x1b[3;4;9m", "ef"));
        /* The differ ends them itself; the whole-frame presenter ends everything with its last bytes. */
        if (mode & 1) CHECK(out.count > 4 && !strcmp(out.bytes + out.count - 4, "\x1b[0m"));
        else CHECK(before("ef", "\x1b[23;24;29m"));
        CHECK(before("\x1b[22m", "cd") || before("cd", "\x1b[1m"));      /* "cd" is plain wherever its row goes out */
        if (mode >= 2) CHECK(!times("38;2;") && !times("48;2;"));
    }
    presenter.capabilities.color = ARGAND_COLOR_TRUECOLOR;
    argand_ansi_diff_invalidate(diff);
    OK(argand_ansi_diff_present(diff, &presenter, frame, NULL, false));
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, frame, NULL, false));
    CHECK(!out.count);                           /* Nothing changed. */

    /* The same glyphs in the same colours with other marks: those cells are sent again, and no others. */
    one.letters = B | U;
    OK(argand_tree_invalidate(tree, nodes[0], ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
    ArgandDamageView damage;
    OK(argand_tree_damage(tree, &damage));
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), &damage, false));
    CHECK(times("\x1b[1;4m") == 1 && before("\x1b[1;4m", "go on") && before("go on", "\x1b[22;24m") && !strstr(out.bytes, "cd") && !strstr(out.bytes, "ef"));
    CHECK(argand_ansi_diff_stats(diff).last_cells_changed == 5);
    /* And plain again. */
    one.letters = 0;
    OK(argand_tree_invalidate(tree, nodes[0], ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    CHECK(strstr(out.bytes, "go on") && !times("\x1b[1m") && !times("\x1b[1;4m") && !times("\x1b[4m") && !times("\x1b[22") &&
          argand_ansi_diff_stats(diff).last_cells_changed == 5);

    /* A terminal that shows only some gets only those: here bold and the line under, not the slant or the stroke. */
    one.letters = B | I;
    three.letters = I | U | S;
    OK(argand_tree_invalidate(tree, nodes[0], ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
    presenter.capabilities.letters = B | U;
    for (int which = 0; which < 2; ++which) {
        out.count = 0;
        if (which) OK(argand_ansi_present(&presenter, argand_tree_frame(tree), NULL, 0));
        else OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
        CHECK(times("\x1b[1m") == 1 && times("\x1b[4m") == 1 && !sent("3") && !sent("9") && !sent("23") && !sent("29"));
    }
    /* A change of what the terminal shows is a change of everything that was resolved for it. */
    presenter.capabilities.letters = ARGAND_LETTERS_ALL;
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    CHECK(times("\x1b[1;3m") == 1 && times("\x1b[3;4;9m") == 1);
    /* A capability that names a mark that does not exist is refused by both. */
    presenter.capabilities.letters = 16;
    CHECK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_ansi_present(&presenter, argand_tree_frame(tree), NULL, 0) == ARGAND_RESULT_INVALID_ARGUMENT);
    presenter.capabilities.letters = ARGAND_LETTERS_ALL;

    /* A line under a space is drawn in the ink, so the space between two words goes out in it. */
    one.text = "a b";
    one.letters = U;
    OK(argand_tree_invalidate(tree, nodes[0], ARGAND_INVALIDATE_PAINT));
    OK(argand_tree_publish(tree, SIZE));
    argand_ansi_diff_invalidate(diff);
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    CHECK(before("\x1b[4m", "a b") && before("a b", "\x1b[24m") && before("38;2;230;230;230", "a b") && !strstr(out.bytes, "a\x1b"));

    /* Also a space by itself, after a glyph in another ink: the line is not drawn in that one. */
    {
        ArgandFrame *lone;
        ArgandAnsiDiff *fresh;
        OK(argand_frame_create(NULL, (ArgandCellSize){4, 1}, &lone));
        OK(argand_ansi_diff_create(NULL, &fresh));
        OK(argand_frame_set_glyph(lone, (ArgandCellPoint){0, 0}, TEXT("r"), 1, (ArgandCellStyle){.foreground = {255, 0, 0, 255}, .background = PAPER}, 0));
        OK(argand_frame_letters(lone, U));
        OK(argand_frame_set_glyph(lone, (ArgandCellPoint){1, 0}, TEXT(" "), 1, (ArgandCellStyle){.foreground = INK, .background = PAPER}, 0));
        OK(argand_frame_letters(lone, 0));
        OK(argand_frame_set_glyph(lone, (ArgandCellPoint){2, 0}, TEXT(" "), 1, (ArgandCellStyle){.foreground = {0, 255, 0, 255}, .background = PAPER}, 0));
        out.count = 0;
        OK(argand_ansi_diff_present(fresh, &presenter, lone, NULL, false));
        /* The ink of the space with the line is sent; the ink of the plain space after it is not, as before. */
        CHECK(before("38;2;255;0;0", "r") && before("r\x1b[4m\x1b[38;2;230;230;230m ", "\x1b[24m") && !strstr(out.bytes, "0;255;0"));
        argand_ansi_diff_destroy(fresh);
        argand_frame_destroy(lone);
    }

    /* A write that breaks off can leave a mark on. The next one begins by ending everything. */
    presenter.write = fail_out;
    argand_ansi_diff_invalidate(diff);
    CHECK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false) == ARGAND_RESULT_TRANSPORT_FAILED);
    presenter.write = write_out;
    out.count = 0;
    OK(argand_ansi_diff_present(diff, &presenter, argand_tree_frame(tree), NULL, false));
    CHECK(before("\x1b[0m", "\x1b[4m"));
    /* Plain rows, for a file or a pipe, hold no mark. */
    presenter.capabilities.interactive = false;
    out.count = 0;
    OK(argand_ansi_present(&presenter, argand_tree_frame(tree), NULL, 0));
    CHECK(!times("\x1b["));
    argand_ansi_diff_destroy(diff);
    argand_tree_destroy(tree);
    puts("terminals: sent for the marks that are named, ended with each frame, sent again for a change, as before when none is named");
}

int main(void)
{
    marks();
    composition();
    texts();
    documents();
    markdown();
    terminals();
    return 0;
}
