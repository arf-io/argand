/* Publishing paints only what changed and allocates nothing at a steady size.
 *
 * A tree keeps the snapshot before the committed one and reuses it: once two frames have been published at a size,
 * publishing again allocates no frame and no placements, the committed frame alternates between the two, a failed
 * publish leaves the committed frame and the allocations as they were, and a new size allocates again. A scene whose
 * tree has nothing invalidated returns its last frame without painting it again, and paints again after a change. */
#include <argand/component.h>
#include <argand/frame.h>
#include <argand/paint.h>
#include <argand/prompt.h>
#include <argand/scene.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); exit(EXIT_FAILURE); \
} } while (0)
#define OK(expr) CHECK((expr) == ARGAND_RESULT_OK)
#define SIZE(w,h) ((ArgandCellSize){(w),(h)})
#define POINT(x,y) ((ArgandCellPoint){(x),(y)})
#define RECT(x,y,w,h) ((ArgandCellRect){{(x),(y)},{(w),(h)}})

typedef struct Heap { size_t calls, live, bytes; } Heap;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    Heap *heap = context;
    void *memory = malloc(bytes);
    CHECK(memory && (uintptr_t)memory % alignment == 0);
    ++heap->calls;
    ++heap->live;
    heap->bytes += bytes;
    return memory;
}

static void release(void *context, void *address, size_t bytes, size_t alignment)
{
    Heap *heap = context;
    (void)alignment;
    CHECK(address && heap->live && heap->bytes >= bytes);
    --heap->live;
    heap->bytes -= bytes;
    free(address);
}

/* A box: fills its area, writes its letter at its origin and places its children where it is told. */
typedef struct Box {
    ArgandNodeId id, children[3];
    ArgandCellRect at[3];
    size_t count;
    const char *letter;
    ArgandRgba fill;
    unsigned paints;
    ArgandResult fail;
} Box;

static ArgandResult measure(const void *state, ArgandMeasureContext *context, ArgandConstraints limits, ArgandCellSize *out)
{
    const Box *box = state;
    for (size_t i = 0; i < box->count; ++i) {
        ArgandCellSize child;
        const ArgandResult result = argand_measure_child(context, box->children[i], limits, &child);
        if (result != ARGAND_RESULT_OK) return result;
    }
    *out = SIZE(limits.columns.max, limits.rows.max);
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    const Box *box = state;
    (void)assigned;
    for (size_t i = 0; i < box->count; ++i) {
        const ArgandResult result = argand_layout_place(context, box->children[i], box->at[i], 0, NULL);
        if (result != ARGAND_RESULT_OK) return result;
    }
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    Box *box = (Box *)state;
    ++box->paints;
    if (box->fail != ARGAND_RESULT_OK) return box->fail;
    ArgandResult result = argand_paint_fill(context, RECT(0, 0, assigned.columns, assigned.rows), box->fill);
    const ArgandCellStyle style = {.foreground = {240, 230, 200, 255}, .background = box->fill};
    if (result == ARGAND_RESULT_OK)
        result = argand_paint_glyph(context, POINT(0, 0), (ArgandByteView){box->letter, strlen(box->letter)}, 1, style);
    return result;
}

static const ArgandComponentOps ops = {.measure = measure, .layout = layout, .paint = paint};
static const ArgandMountOptions shown = {.enabled = true};

static char letter_at(const ArgandFrame *frame, int32_t x, int32_t y)
{
    ArgandCellView cell;
    OK(argand_frame_cell(frame, POINT(x, y), &cell));
    return cell.glyph.count ? cell.glyph.data[0] : 0;
}

static void steady_publishing_allocates_nothing(void)
{
    Heap heap = {0};
    const ArgandAllocator allocator = {.context = &heap, .allocate = allocate, .release = release};
    ArgandTree *tree;
    OK(argand_tree_create(&allocator, &tree));
    Box root = {.letter = "R", .fill = {10, 20, 30, 255}, .count = 3};
    Box kids[3] = {{.letter = "A", .fill = {90, 0, 0, 255}}, {.letter = "B", .fill = {0, 90, 0, 255}},
                   {.letter = "C", .fill = {0, 0, 90, 255}}};
    OK(argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &root, shown, &root.id));
    for (size_t i = 0; i < 3; ++i) {
        OK(argand_tree_mount(tree, root.id, &ops, &kids[i], shown, &kids[i].id));
        root.children[i] = kids[i].id;
        root.at[i] = RECT((int32_t)(2 + 6 * i), 2, 5, 3);
    }
    const ArgandCellSize size = SIZE(24, 8);
    OK(argand_tree_publish(tree, size));
    const ArgandFrame *first = argand_tree_frame(tree);
    OK(argand_tree_publish(tree, size));
    const ArgandFrame *second = argand_tree_frame(tree);
    CHECK(first != second);

    /* Warm: every publish at this size reuses the frame before, and allocates nothing. */
    for (int round = 0; round < 6; ++round) {
        const size_t calls = heap.calls, live = heap.live, bytes = heap.bytes;
        OK(argand_tree_publish(tree, size));
        CHECK(heap.calls == calls && heap.live == live && heap.bytes == bytes);
        CHECK(argand_tree_frame(tree) == (round % 2 ? second : first));
        const ArgandFrame *frame = argand_tree_frame(tree);
        CHECK(letter_at(frame, 0, 0) == 'R' && letter_at(frame, 2, 2) == 'A' && letter_at(frame, 8, 2) == 'B' &&
              letter_at(frame, 14, 2) == 'C' && letter_at(frame, 1, 1) == 0);
    }

    /* A reused frame holds only this publish's paint: a box that moved leaves nothing where it was. */
    root.at[1] = RECT(8, 5, 5, 3);
    OK(argand_tree_invalidate(tree, root.id, ARGAND_INVALIDATE_LAYOUT));
    for (int round = 0; round < 2; ++round) {
        const size_t calls = heap.calls;
        OK(argand_tree_publish(tree, size));
        CHECK(heap.calls == calls);
        const ArgandFrame *frame = argand_tree_frame(tree);
        CHECK(letter_at(frame, 8, 5) == 'B' && letter_at(frame, 8, 2) == 0);
        ArgandCellBackground background;
        OK(argand_frame_background(frame, POINT(9, 3), &background));
        CHECK(background.color.red == 10 && background.color.green == 20);
    }

    /* A failed publish keeps the committed frame and changes no allocation; the next one reuses as before. */
    const ArgandFrame *committed = argand_tree_frame(tree);
    const size_t live = heap.live, bytes = heap.bytes;
    kids[2].fail = ARGAND_RESULT_CALLBACK_FAILED;
    CHECK(argand_tree_publish(tree, size) == ARGAND_RESULT_CALLBACK_FAILED);
    CHECK(argand_tree_frame(tree) == committed && letter_at(committed, 14, 2) == 'C');
    CHECK(heap.live == live && heap.bytes == bytes);
    kids[2].fail = ARGAND_RESULT_OK;
    const size_t calls = heap.calls;
    OK(argand_tree_publish(tree, size));
    CHECK(heap.calls == calls && argand_tree_frame(tree) != committed && letter_at(argand_tree_frame(tree), 14, 2) == 'C');

    /* A new size allocates a frame of that size, then is steady again. */
    const size_t before = heap.calls;
    OK(argand_tree_publish(tree, SIZE(30, 9)));
    CHECK(heap.calls > before && argand_frame_size(argand_tree_frame(tree)).columns == 30);
    OK(argand_tree_publish(tree, SIZE(30, 9)));
    const size_t warm = heap.calls;
    OK(argand_tree_publish(tree, SIZE(30, 9)));
    CHECK(heap.calls == warm && letter_at(argand_tree_frame(tree), 14, 2) == 'C');

    argand_tree_destroy(tree);
    CHECK(heap.live == 0 && heap.bytes == 0);
    puts("a steady publish reuses the frame before it and allocates nothing; failure and resize keep their rules");
}

static ArgandResult command(ArgandScene *scene, const char *json)
{
    return argand_scene_command(scene, (ArgandByteView){json, strlen(json)});
}

/* A caret style of the application's own: it draws from a count the scene cannot see. */
static int own_calls;

static ArgandResult own_caret(void *user, ArgandCaretState *state)
{
    (void)user;
    ++own_calls;
    state->tint_alpha = own_calls % 2 ? 0.2 : 0.6;
    return ARGAND_RESULT_OK;
}

static void unchanged_scene_is_not_painted_again(void)
{
    Heap heap = {0};
    const ArgandAllocator allocator = {.context = &heap, .allocate = allocate, .release = release};
    ArgandScene *scene;
    OK(argand_scene_create(&allocator, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(command(scene, "[{\"op\":\"panel\",\"id\":\"screen\",\"fill\":\"#123456\"},"
                      "{\"op\":\"label\",\"id\":\"text\",\"parent\":\"screen\",\"text\":\"first\",\"foreground\":\"#e2d9c9\"}]"));
    const ArgandCellSize size = SIZE(30, 4);
    const ArgandFrame *frame, *again;
    OK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, size, &frame));
    CHECK(letter_at(frame, 0, 0) == 'f');

    /* Nothing changed, and nothing in it reads the time: the same frame as time moves, nothing allocated or painted. */
    for (int round = 1; round <= 4; ++round) {
        OK(argand_scene_advance(scene, round * 16000, ARGAND_MOTION_FULL));
        const size_t calls = heap.calls;
        OK(argand_scene_render(scene, size, &again));
        CHECK(again == frame);
        CHECK(heap.calls == calls);
    }

    /* A change is painted, and so is a new size or motion policy. */
    OK(command(scene, "{\"op\":\"label\",\"id\":\"text\",\"text\":\"second\"}"));
    OK(argand_scene_advance(scene, 80000, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, size, &again));
    CHECK(letter_at(again, 0, 0) == 's');
    OK(argand_scene_render(scene, SIZE(31, 4), &again));
    CHECK(argand_frame_size(again).columns == 31 && letter_at(again, 0, 0) == 's');
    frame = again;
    OK(argand_scene_advance(scene, 96000, ARGAND_MOTION_REDUCED));
    OK(argand_scene_render(scene, SIZE(31, 4), &again));
    CHECK(again != frame && letter_at(again, 0, 0) == 's');

    argand_scene_destroy(scene);
    CHECK(heap.live == 0);

    /* A scene that began anew, or from a snapshot, stands in another tree, and rests in it as in its first one. A node
     * that the application puts there is painted every time there too. */
    static const char *const label = "{\"op\":\"label\",\"id\":\"text\",\"text\":\"first\"}";
    static const char *const begun[] = {"{\"op\":\"reset\"}", NULL, "{\"op\":\"nothing\"}"};
    OK(argand_scene_create(&allocator, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(command(scene, label));
    OK(argand_scene_render(scene, size, &frame));
    for (unsigned i = 0; i < 3; ++i) {
        ArgandJsonWriter *writer;
        if (i == 0) OK(command(scene, begun[i]));
        else if (i == 2) CHECK(command(scene, begun[i]) != ARGAND_RESULT_OK);
        else {
            OK(argand_json_writer_create(&allocator, 0, &writer));
            OK(argand_scene_snapshot(scene, writer));
            OK(argand_scene_restore(scene, argand_json_writer_view(writer)));
            argand_json_writer_destroy(writer);
            CHECK(argand_scene_restore(scene, (ArgandByteView){"{\"format\":0}", 12}) != ARGAND_RESULT_OK);
        }
        if (i == 0) {
            OK(argand_scene_render(scene, size, &frame));
            OK(argand_scene_render(scene, size, &again));
            CHECK(again == frame);
            OK(command(scene, label));
        }
        OK(argand_scene_render(scene, size, &frame));
        CHECK(letter_at(frame, 0, 0) == 'f');
        OK(argand_scene_render(scene, size, &again));
        CHECK(again == frame);
    }
    OK(command(scene, "{\"op\":\"reset\"}"));
    Box late = {.letter = "l", .fill = {9, 9, 9, 255}};
    OK(argand_tree_mount(argand_scene_tree(scene), (ArgandNodeId){0}, &ops, &late, (ArgandMountOptions){.enabled = true}, &late.id));
    OK(argand_scene_render(scene, size, &frame));
    OK(argand_scene_render(scene, size, &again));
    CHECK(again != frame);
    argand_scene_destroy(scene);
    CHECK(heap.live == 0);

    /* A paint that reads the time (a breathing caret) paints again at a later time, and keeps its frame while the
     * time stands. */
    OK(argand_scene_create(&allocator, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(command(scene, "{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"breathe\",\"fill\":{\"color\":\"#203040\",\"alpha\":1},"
                      "\"caret\":{\"shape\":\"tint\",\"color\":\"#aaa0a2\",\"style\":\"caret-breathe\"}}"));
    OK(argand_scene_advance(scene, 300000, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, size, &frame));
    OK(argand_scene_render(scene, size, &again));
    CHECK(again == frame);
    OK(argand_scene_advance(scene, 1200000, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, size, &again));
    CHECK(again != frame);
    argand_scene_destroy(scene);
    CHECK(heap.live == 0);

    /* A callback of the application's own, only registered: the scene still keeps its unchanged frame. In use, the
     * scene is painted at every render, as it always was, since what the callback draws may change unseen. */
    const ArgandSceneCallback own = {.name = "own-caret", .kind = ARGAND_SCENE_CALLBACK_FUNCTION,
                                     .function = (void (*)(void))own_caret, .signature = "caret-style"};
    OK(argand_scene_create(&allocator, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    OK(argand_scene_register_callback(scene, &own));
    OK(command(scene, "{\"op\":\"prompt\",\"id\":\"p\",\"text\":\"mine\",\"fill\":{\"color\":\"#203040\",\"alpha\":1}}"));
    OK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, size, &frame));
    OK(argand_scene_render(scene, size, &again));
    CHECK(again == frame && own_calls == 0);
    OK(command(scene, "{\"op\":\"prompt\",\"id\":\"p\","
                      "\"caret\":{\"shape\":\"tint\",\"color\":\"#aaa0a2\",\"style\":\"own-caret\"}}"));
    OK(argand_scene_render(scene, size, &frame));
    const int drawn = own_calls;
    CHECK(drawn > 0);
    OK(argand_scene_render(scene, size, &again));
    CHECK(again != frame && own_calls > drawn);
    argand_scene_destroy(scene);
    CHECK(heap.live == 0);

    /* A node the application mounts on the scene's tree itself: the scene is painted at every render. */
    OK(argand_scene_create(&allocator, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    Box direct = {.letter = "d", .fill = {9, 9, 9, 255}};
    OK(argand_tree_mount(argand_scene_tree(scene), (ArgandNodeId){0}, &ops, &direct, (ArgandMountOptions){.enabled = true}, &direct.id));
    OK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, size, &frame));
    const unsigned painted = direct.paints;
    CHECK(painted > 0);
    OK(argand_scene_render(scene, size, &again));
    CHECK(again != frame && direct.paints > painted);
    argand_scene_destroy(scene);
    CHECK(heap.live == 0);

    /* The same when the application names one of its nodes: a tree would paint that node alone, but the scene still
     * paints the other one, which changed and was not named. The two lie side by side, each with its own opaque fill,
     * so nothing but the scene's rule asks for the second. */
    OK(argand_scene_create(&allocator, NULL, &scene));
    OK(argand_scene_register_stock(scene));
    ArgandTree *tree = argand_scene_tree(scene);
    Box base = {.letter = "b", .fill = {10, 20, 30, 255}, .count = 2, .at = {RECT(2, 1, 5, 2), RECT(9, 1, 5, 2)}};
    Box named = {.letter = "n", .fill = {90, 0, 0, 255}}, other = {.letter = "o", .fill = {0, 90, 0, 255}};
    OK(argand_tree_mount(tree, (ArgandNodeId){0}, &ops, &base, shown, &base.id));
    OK(argand_tree_mount(tree, base.id, &ops, &named, shown, &named.id));
    OK(argand_tree_mount(tree, base.id, &ops, &other, shown, &other.id));
    base.children[0] = named.id;
    base.children[1] = other.id;
    OK(argand_scene_advance(scene, 0, ARGAND_MOTION_FULL));
    OK(argand_scene_render(scene, size, &frame));
    OK(argand_scene_render(scene, size, &frame));
    CHECK(letter_at(frame, 2, 1) == 'n' && letter_at(frame, 9, 1) == 'o');
    const unsigned others = other.paints;
    named.letter = "N";
    other.letter = "O";
    OK(argand_tree_invalidate(tree, named.id, ARGAND_INVALIDATE_PAINT));
    OK(argand_scene_render(scene, size, &again));
    CHECK(other.paints == others + 1);
    CHECK(letter_at(again, 2, 1) == 'N' && letter_at(again, 9, 1) == 'O');
    CHECK(again != frame);
    argand_scene_destroy(scene);
    CHECK(heap.live == 0);
    puts("an unchanged scene returns its frame without painting, as time moves when its paint does not read the time; "
         "a change, a size, a motion policy, a later time for a paint that reads it, or a callback or a node of the "
         "application's own in use paints again");
}

int main(void)
{
    steady_publishing_allocates_nothing();
    unchanged_scene_is_not_painted_again();
    return EXIT_SUCCESS;
}
