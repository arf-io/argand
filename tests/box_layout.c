#include <argand/layout.h>

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Box layout line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static uint32_t fit(uint32_t desired, ArgandExtentRange range)
{
    if (desired < range.min) return range.min;
    return range.bounded && desired > range.max ? range.max : desired;
}

static ArgandResult measure(const void *state, ArgandMeasureContext *context,
                            ArgandConstraints constraints, ArgandCellSize *out)
{
    CHECK(argand_measure_child_count(context) == 0);
    const ArgandCellSize *size = state;
    *out = (ArgandCellSize){fit(size->columns, constraints.columns), fit(size->rows, constraints.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult layout(const void *state, ArgandLayoutContext *context, ArgandCellSize assigned)
{
    (void)state;
    (void)assigned;
    CHECK(argand_layout_child_count(context) == 0);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *state, ArgandPaintContext *context, ArgandCellSize assigned)
{
    (void)state;
    return argand_paint_fill(context, (ArgandCellRect){{0,0},assigned}, (ArgandRgba){10,20,30,255});
}

static const ArgandComponentOps leaf_ops = {.measure=measure,.layout=layout,.update=NULL,.paint=paint,.event=NULL,.dispose=NULL};
static const ArgandMountOptions container = {.enabled=true,.focusable=false,.hit_testable=false};
static const ArgandMountOptions leaf = {.enabled=true,.focusable=false,.hit_testable=true};
static const ArgandNodeId zero = {0};

static void bounds(const ArgandTree *tree, ArgandNodeId id, int32_t x, int32_t y, uint32_t w, uint32_t h)
{
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree, id, &geometry) == ARGAND_RESULT_OK);
    CHECK(geometry.placed && geometry.bounds.origin.x == x && geometry.bounds.origin.y == y);
    CHECK(geometry.bounds.size.columns == w && geometry.bounds.size.rows == h);
}

static void absent(const ArgandTree *tree, ArgandNodeId id)
{
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree, id, &geometry) == ARGAND_RESULT_OK && !geometry.placed);
}

static void hit(const ArgandTree *tree, int32_t x, int32_t y, ArgandNodeId expected)
{
    ArgandNodeId node;
    CHECK(argand_tree_hit(tree, (ArgandCellPoint){x,y}, &node) == ARGAND_RESULT_OK);
    CHECK(node.tree == expected.tree && node.slot == expected.slot &&
          node.generation == expected.generation);
}

static void row_reflows_with_owned_options(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    ArgandNodeId row, a, b, c;
    ArgandBoxItem items[] = {
        {.columns={.min=2,.max=2,.bounded=true}},
        {.columns={.min=2,.max=5,.bounded=true},.grow_columns=true},
        {.columns={.min=1,.max=4,.bounded=true},.grow_columns=true}
    };
    const ArgandBoxLayout options = {.padding={.left=1,.top=1,.right=1,.bottom=1},.gap=1,.horizontal=ARGAND_ALIGN_CENTER,
        .vertical=ARGAND_ALIGN_END,.items=items,.item_count=3};
    CHECK(argand_box_layout_mount(tree, zero, container, &options, &row) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){6,4}) == ARGAND_RESULT_OK);
    items[0].columns = (ArgandExtentRange){.min=12,.max=12,.bounded=true};
    ArgandCellSize first = {9,1}, second = {3,2}, third = {2,1};
    CHECK(argand_tree_mount(tree, row, &leaf_ops, &first, leaf, &a) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, row, &leaf_ops, &second, leaf, &b) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, row, &leaf_ops, &third, leaf, &c) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){15,5}) == ARGAND_RESULT_OK);
    bounds(tree, a, 1,3,2,1);
    bounds(tree, b, 4,2,5,2);
    bounds(tree, c, 10,3,4,1);
    hit(tree, 8,3,b);
    hit(tree, 9,3,zero);

    CHECK(argand_tree_publish(tree, (ArgandCellSize){9,4}) == ARGAND_RESULT_OK);
    bounds(tree, a, 1,2,2,1);
    bounds(tree, b, 4,1,2,2);
    bounds(tree, c, 7,2,1,1);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){6,4}) == ARGAND_RESULT_OK);
    bounds(tree, b, 4,1,2,2);
    absent(tree, c);
    hit(tree, 4,1,b);
    hit(tree, 5,1,zero);
    ArgandCellBackground background;
    CHECK(argand_frame_background(argand_tree_frame(tree), (ArgandCellPoint){5,1}, &background) == ARGAND_RESULT_OK);
    CHECK(background.color.alpha == 0);

    const ArgandFrame *frame = argand_tree_frame(tree);
    items[1].columns.min = 6;
    CHECK(argand_box_layout_set(tree, row, &options) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_tree_frame(tree) == frame && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){2,4}) == ARGAND_RESULT_OK);
    absent(tree, a);
    absent(tree, b);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){15,5}) == ARGAND_RESULT_OK);
    bounds(tree, a, 1,3,2,1);
    bounds(tree, b, 4,2,5,2);
    argand_tree_destroy(tree);
}

static void change_kind_preserves_children_and_order(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    ArgandNodeId root, a, b;
    const ArgandBoxLayout column = {.kind=ARGAND_BOX_LAYOUT_COLUMN,.padding={.left=1,.top=1,.right=1,.bottom=1},.gap=1,
        .horizontal=ARGAND_ALIGN_CENTER,.vertical=ARGAND_ALIGN_CENTER};
    CHECK(argand_box_layout_mount(tree, zero, container, &column, &root) == ARGAND_RESULT_OK);
    ArgandCellSize first = {3,1}, second = {1,2};
    CHECK(argand_tree_mount(tree, root, &leaf_ops, &first, leaf, &a) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, root, &leaf_ops, &second, leaf, &b) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){7,9}) == ARGAND_RESULT_OK);
    bounds(tree, a, 2,2,3,1);
    bounds(tree, b, 3,4,1,2);
    CHECK(argand_box_layout_set(tree, a, &column) == ARGAND_RESULT_INVALID_ARGUMENT);

    ArgandBoxLayout stack = column;
    stack.kind = ARGAND_BOX_LAYOUT_STACK;
    stack.fallback = (ArgandBoxItem){.columns={.min=2,.max=4,.bounded=true},.grow_columns=true};
    CHECK(argand_box_layout_set(tree, root, &stack) == ARGAND_RESULT_OK);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    bounds(tree, b, 3,4,1,2);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){7,9}) == ARGAND_RESULT_OK);
    bounds(tree, a, 1,4,4,1);
    bounds(tree, b, 1,3,4,2);
    hit(tree, 3,4,b);
    CHECK(argand_tree_remove(tree, b) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_set(tree, b, &stack) == ARGAND_RESULT_STALE_REFERENCE);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){7,9}) == ARGAND_RESULT_OK);
    hit(tree, 3,4,a);
    argand_tree_destroy(tree);
}

static void trailing_edge_omits_zero_extent_children(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    ArgandNodeId root, a, b, c;
    const ArgandBoxItem items[] = {
        {.columns={.min=5,.max=5,.bounded=true}},
        {.columns={.min=0,.max=0,.bounded=true}},
        {.rows={.min=0,.max=0,.bounded=true}}
    };
    ArgandBoxLayout config = {.kind=ARGAND_BOX_LAYOUT_STACK,.padding={.left=1,.top=1,.right=1,.bottom=1},
        .horizontal=ARGAND_ALIGN_END,.vertical=ARGAND_ALIGN_END,.items=items,.item_count=3};
    ArgandCellSize preferred = {2,1};
    CHECK(argand_box_layout_mount(tree, zero, container, &config, &root) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, root, &leaf_ops, &preferred, leaf, &a) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, root, &leaf_ops, &preferred, leaf, &b) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, root, &leaf_ops, &preferred, leaf, &c) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){5,4}) == ARGAND_RESULT_OK);
    bounds(tree, a, 1,2,5,1);
    absent(tree, b);
    absent(tree, c);

    config.kind = ARGAND_BOX_LAYOUT_ROW;
    config.items = &items[2];
    config.item_count = 1;
    CHECK(argand_box_layout_set(tree, root, &config) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){5,4}) == ARGAND_RESULT_OK);
    absent(tree, a);
    argand_tree_destroy(tree);
}

typedef struct Heap { size_t calls, fail_at, live; } Heap;

static void *allocate(void *context, size_t bytes, size_t alignment)
{
    (void)alignment;
    Heap *heap = context;
    if (++heap->calls == heap->fail_at) return NULL;
    void *pointer = malloc(bytes);
    if (pointer) ++heap->live;
    return pointer;
}

static void release(void *context, void *pointer, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    Heap *heap = context;
    CHECK(heap->live > 0);
    --heap->live;
    free(pointer);
}

static void nested_clip_and_allocation_failure(void)
{
    Heap heap = {0};
    const ArgandAllocator allocator = {.context=&heap,.allocate=allocate,.release=release};
    ArgandTree *tree;
    CHECK(argand_tree_create(&allocator, &tree) == ARGAND_RESULT_OK);
    ArgandNodeId row, stack, child;
    const ArgandBoxLayout outer = {.padding={.left=1,.top=0,.right=1,.bottom=0},.fallback={.columns={.min=6,.max=6,.bounded=true}}};
    const ArgandBoxLayout inner = {.kind=ARGAND_BOX_LAYOUT_STACK,.padding={.left=0,.top=1,.right=0,.bottom=0},
        .fallback={.columns={.min=6,.max=6,.bounded=true}}};
    ArgandCellSize preferred = {6,2};
    CHECK(argand_box_layout_mount(tree, zero, container, &outer, &row) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(tree, row, container, &inner, &stack) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, stack, &leaf_ops, &preferred, leaf, &child) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){6,4}) == ARGAND_RESULT_OK);
    bounds(tree, child, 1,1,6,2);
    hit(tree, 4,2,child);
    hit(tree, 5,2,zero);

    const ArgandFrame *frame = argand_tree_frame(tree);
    const size_t live = heap.live;
    ArgandBoxLayout update = outer;
    update.padding.left = 2;
    heap.fail_at = heap.calls + 1;
    CHECK(argand_box_layout_set(tree, row, &update) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(argand_tree_frame(tree) == frame && heap.live == live);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    CHECK(argand_box_layout_set(tree, row, &update) == ARGAND_RESULT_OK);
    CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    unsigned failures = 0;
    for (size_t skip = 1; skip <= 32; ++skip) {
        heap.fail_at = heap.calls + skip;
        ArgandResult result = argand_tree_publish(tree, (ArgandCellSize){7,4});
        if (result == ARGAND_RESULT_OK) break;
        CHECK(result == ARGAND_RESULT_ALLOCATION_FAILED);
        CHECK(argand_tree_frame(tree) == frame && heap.live == live);
        CHECK(argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
        bounds(tree, child, 1,1,6,2);
        ++failures;
    }
    CHECK(failures >= 5 && failures < 32 && argand_tree_pending(tree) == ARGAND_INVALIDATE_NONE);
    bounds(tree, child, 2,1,6,2);
    hit(tree, 5,2,child);
    hit(tree, 6,2,zero);
    argand_tree_destroy(tree);
    CHECK(heap.live == 0);
}

/* Forty cells of words, as many to a row as there are columns. */
typedef struct Words { uint32_t cells, asked, least, most; } Words;
static ArgandResult measure_words(const void *state, ArgandMeasureContext *context, ArgandConstraints constraints, ArgandCellSize *out)
{
    Words *words = *(Words *const *)state;
    (void)context;
    ++words->asked;
    words->least = constraints.columns.min;
    words->most = constraints.columns.max;
    const uint32_t columns = fit(words->cells, constraints.columns);
    *out = (ArgandCellSize){columns, fit((words->cells + columns - 1) / columns, constraints.rows)};
    return ARGAND_RESULT_OK;
}
static const ArgandComponentOps words_ops = {.measure=measure_words,.layout=layout,.paint=paint};

/* What wraps beside something in a row has the rows that it needs in the columns it gets. */
static void a_narrower_child_is_measured_again(void)
{
    ArgandTree *tree;
    ArgandNodeId column, row, fixed, text, below;
    Words words = {.cells = 40}, *state = &words;
    ArgandCellSize ten = {10,1}, one = {5,1};
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    CHECK(argand_box_layout_mount(tree, zero, container, &(ArgandBoxLayout){.kind=ARGAND_BOX_LAYOUT_COLUMN}, &column) == ARGAND_RESULT_OK);
    const ArgandBoxItem items[] = {{.columns={.min=10,.max=10,.bounded=true}}, {.grow_columns=true}};
    CHECK(argand_box_layout_mount(tree, column, container, &(ArgandBoxLayout){.kind=ARGAND_BOX_LAYOUT_ROW,.gap=1,.items=items,.item_count=2}, &row) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, row, &leaf_ops, &ten, leaf, &fixed) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, row, &words_ops, &state, leaf, &text) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, column, &leaf_ops, &one, leaf, &below) == ARGAND_RESULT_OK);
    /* 21 columns leave ten for the words: four rows, and what is below them stands below all four. */
    CHECK(argand_tree_publish(tree, (ArgandCellSize){21,8}) == ARGAND_RESULT_OK);
    bounds(tree, fixed, 0,0,10,1);
    bounds(tree, text, 11,0,10,4);
    bounds(tree, below, 0,4,5,1);
    CHECK(words.asked == 2 && words.least == 10 && words.most == 10);
    /* Where it fits it is asked once. */
    words.asked = 0;
    CHECK(argand_tree_publish(tree, (ArgandCellSize){60,8}) == ARGAND_RESULT_OK);
    bounds(tree, text, 11,0,40,1);
    CHECK(words.asked == 1);
    argand_tree_destroy(tree);

    /* Rows within rows, each narrower than it asked for, are not asked twice as often at every depth. */
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    ArgandNodeId parent = zero;
    static ArgandCellSize side = {1,1};
    for (int depth = 0; depth < 60; ++depth) {
        const ArgandBoxItem pair[] = {{.columns={.min=1,.max=1,.bounded=true}}, {.grow_columns=true}};
        CHECK(argand_box_layout_mount(tree, parent, container, &(ArgandBoxLayout){.kind=ARGAND_BOX_LAYOUT_ROW,.items=pair,.item_count=2}, &row) == ARGAND_RESULT_OK);
        CHECK(argand_tree_mount(tree, row, &leaf_ops, &side, leaf, &fixed) == ARGAND_RESULT_OK);
        parent = row;
    }
    words = (Words){.cells = 4000};
    CHECK(argand_tree_mount(tree, parent, &words_ops, &state, leaf, &text) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){100,100}) == ARGAND_RESULT_OK);
    CHECK(words.asked < 5000);
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree, text, &geometry) == ARGAND_RESULT_OK && geometry.bounds.size.columns == 40);
    argand_tree_destroy(tree);
}

int main(void)
{
    a_narrower_child_is_measured_again();
    row_reflows_with_owned_options();
    change_kind_preserves_children_and_order();
    trailing_edge_omits_zero_extent_children();
    nested_clip_and_allocation_failure();
    puts("Row, column, stack, sizing, alignment and padded clipping passed.");
    return EXIT_SUCCESS;
}
