#include <argand/viewport.h>

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Viewport consumer line %d: %s\n", __LINE__, #condition); \
    exit(EXIT_FAILURE); \
} } while (0)

typedef struct Heap { bool fail_next; size_t live; } Heap;
typedef struct Content {
    ArgandCellSize preferred;
    bool decline_paint;
    size_t pointer_moves;
    ArgandCellPoint pointer_local;
} Content;

static const ArgandNodeId none = {0};
static const ArgandMountOptions container = {.enabled=true,.focusable=false,.hit_testable=false}, interactive = {.enabled=true,.focusable=false,.hit_testable=true};

static void *allocate(void *value, size_t bytes, size_t alignment)
{
    (void)alignment;
    Heap *heap = value;
    if (heap->fail_next) {
        heap->fail_next = false;
        return NULL;
    }
    void *block = malloc(bytes);
    if (block) ++heap->live;
    return block;
}

static void release(void *value, void *block, size_t bytes, size_t alignment)
{
    (void)bytes;
    (void)alignment;
    Heap *heap = value;
    CHECK(heap->live > 0);
    --heap->live;
    free(block);
}

static uint32_t fit(uint32_t desired, ArgandExtentRange range)
{
    if (desired < range.min) return range.min;
    return range.bounded && desired > range.max ? range.max : desired;
}

static ArgandResult measure(const void *value, ArgandMeasureContext *context,
                            ArgandConstraints constraints, ArgandCellSize *out)
{
    const Content *content = value;
    CHECK(argand_measure_child_count(context) == 0);
    *out = (ArgandCellSize){fit(content->preferred.columns, constraints.columns),
                            fit(content->preferred.rows, constraints.rows)};
    return ARGAND_RESULT_OK;
}

static ArgandResult arrange(const void *value, ArgandLayoutContext *context, ArgandCellSize size)
{
    (void)value;
    (void)size;
    CHECK(argand_layout_child_count(context) == 0);
    return ARGAND_RESULT_OK;
}

static ArgandResult paint(const void *value, ArgandPaintContext *context, ArgandCellSize size)
{
    (void)size;
    const Content *content = value;
    const ArgandCellStyle style = {.foreground={235,245,255,255},.background={0,0,0,0}};
    const ArgandByteView marker = {content->decline_paint ? "!" : ".",1};
    ArgandResult result = argand_paint_glyph(context, (ArgandCellPoint){0,3}, marker, 1, style);
    if (result != ARGAND_RESULT_OK) return result;
    result = argand_paint_glyph(context, (ArgandCellPoint){4,3}, (ArgandByteView){"界",3}, 2, style);
    if (result != ARGAND_RESULT_OK) return result;
    return content->decline_paint ? ARGAND_RESULT_UNSUPPORTED_CAPABILITY : ARGAND_RESULT_OK;
}

static ArgandResult event(void *value, ArgandEventContext *context, const ArgandEvent *input, ArgandEventReply *reply)
{
    (void)reply;
    Content *content = value;
    if (input->kind == ARGAND_EVENT_POINTER_MOVE && argand_event_phase(context) == ARGAND_EVENT_TARGET) {
        CHECK(argand_event_local_position(context,&content->pointer_local));
        ++content->pointer_moves;
    }
    return ARGAND_RESULT_OK;
}

static const ArgandComponentOps content_ops = {.measure = measure, .layout = arrange, .update = NULL, .paint = paint, .event = event, .dispose = NULL};

static bool same(ArgandNodeId a, ArgandNodeId b)
{
    return a.tree == b.tree && a.slot == b.slot && a.generation == b.generation;
}

static void hit(const ArgandTree *tree, ArgandCellPoint point, ArgandNodeId expected)
{
    ArgandNodeId actual;
    CHECK(argand_tree_hit(tree, point, &actual) == ARGAND_RESULT_OK && same(actual, expected));
}

static void move_pointer(ArgandTree *tree, ArgandCellPoint point, ArgandNodeId expected)
{
    const ArgandEvent move = {.kind=ARGAND_EVENT_POINTER_MOVE,.data.pointer={.position=point,.has_position=true}};
    ArgandDispatchResult delivery;
    CHECK(argand_tree_dispatch(tree,&move,(ArgandByteView){0},NULL,&delivery) == ARGAND_RESULT_OK);
    CHECK(same(delivery.target,expected));
}

static ArgandViewportView viewport_view(const ArgandTree *tree, ArgandNodeId node)
{
    ArgandViewportView view;
    CHECK(argand_viewport_view(tree, node, &view) == ARGAND_RESULT_OK);
    return view;
}

static void viewport_resize_commits_geometry_and_scroll_together(void)
{
    Heap heap = {0};
    const ArgandAllocator allocator = {.context=&heap,.allocate=allocate,.release=release};
    ArgandTree *tree;
    CHECK(argand_tree_create(&allocator, &tree) == ARGAND_RESULT_OK);
    const ArgandViewportOptions scroll = {.scroll_rows=true,.requested={0,4}};
    ArgandNodeId viewport, child;
    Content content = {.preferred={6,8}};
    heap.fail_next = true;
    CHECK(argand_viewport_mount(tree, none, container, scroll, &viewport) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(heap.live == 1);
    CHECK(argand_viewport_mount(tree, none, container, scroll, &viewport) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, viewport, &content_ops, &content, interactive, &child) == ARGAND_RESULT_OK);
    CHECK(!viewport_view(tree, viewport).placed);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){6,4}) == ARGAND_RESULT_OK);
    ArgandViewportView view = viewport_view(tree, viewport);
    CHECK(view.placed && same(view.child,child) && view.effective.rows == 4 && view.content.rows == 8);
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree, child, &geometry) == ARGAND_RESULT_OK);
    CHECK(geometry.bounds.origin.y == -4 && geometry.clip.size.rows == 4);

    CHECK(argand_tree_publish(tree, (ArgandCellSize){6,6}) == ARGAND_RESULT_OK);
    view = viewport_view(tree, viewport);
    CHECK(view.viewport.rows == 6 && view.effective.rows == 2 && same(view.child,child));
    const ArgandFrame *frame = argand_tree_frame(tree);
    const ArgandCellPoint lead = {4,1}, continuation = {5,1};
    ArgandCellView cell;
    CHECK(argand_frame_cell(frame, continuation, &cell) == ARGAND_RESULT_OK);
    CHECK(cell.lead.x == 4 && cell.lead.y == 1 && cell.owner == argand_node_owner(child) &&
          cell.glyph_columns == 2 && cell.glyph.count == 3);
    hit(tree, continuation, child);
    move_pointer(tree, continuation, child);
    CHECK(argand_viewport_set(tree, viewport, scroll) == ARGAND_RESULT_OK);
    const size_t live = heap.live;
    heap.fail_next = true;
    CHECK(argand_tree_publish(tree, (ArgandCellSize){5,6}) == ARGAND_RESULT_ALLOCATION_FAILED);
    CHECK(heap.live == live && argand_tree_frame(tree) == frame && viewport_view(tree, viewport).effective.rows == 2);
    hit(tree, continuation, child);
    move_pointer(tree, continuation, child);

    content.decline_paint = true;
    CHECK(argand_tree_publish(tree, (ArgandCellSize){5,6}) == ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    CHECK(heap.live == live && argand_tree_frame(tree) == frame && argand_tree_pending(tree) == ARGAND_INVALIDATE_LAYOUT);
    CHECK(viewport_view(tree, viewport).viewport.columns == 6 && viewport_view(tree, viewport).effective.rows == 2);
    CHECK(argand_tree_geometry(tree, child, &geometry) == ARGAND_RESULT_OK && geometry.clip.size.columns == 6);
    hit(tree, continuation, child);
    move_pointer(tree, continuation, child);
    CHECK(content.pointer_moves == 3 && content.pointer_local.x == 5 && content.pointer_local.y == 3);
    CHECK(cell.glyph.data[0] == "界"[0]);
    ArgandCellView retained;
    CHECK(argand_frame_cell(frame, (ArgandCellPoint){0,1}, &retained) == ARGAND_RESULT_OK);
    CHECK(retained.glyph.count == 1 && retained.glyph.data[0] == '.');

    content.decline_paint = false;
    CHECK(argand_tree_publish(tree, (ArgandCellSize){5,6}) == ARGAND_RESULT_OK);
    view = viewport_view(tree, viewport);
    CHECK(same(view.child,child) && view.effective.rows == 2 && view.viewport.columns == 5);
    hit(tree, continuation, none);
    move_pointer(tree, continuation, none);
    CHECK(content.pointer_moves == 3);
    CHECK(argand_frame_cell(argand_tree_frame(tree), lead, &cell) == ARGAND_RESULT_OK && !cell.glyph_columns);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){0,6}) == ARGAND_RESULT_OK);
    view = viewport_view(tree, viewport);
    CHECK(view.placed && same(view.child,none) && view.viewport.rows == 6 && !view.effective.rows);
    CHECK(argand_frame_size(argand_tree_frame(tree)).columns == 0);
    hit(tree, lead, none);
    argand_tree_destroy(tree);
    CHECK(!heap.live);
}

static void nested_viewports_and_requested_scroll(void)
{
    ArgandTree *tree;
    CHECK(argand_tree_create(NULL, &tree) == ARGAND_RESULT_OK);
    ArgandNodeId outer, inner, child, extra;
    const ArgandViewportOptions vertical = {.scroll_rows=true,.requested={0,2}};
    const ArgandViewportOptions horizontal = {.scroll_columns=true,.requested={3,99}};
    Content state = {.preferred={12,8}};
    CHECK(argand_viewport_mount(tree, none, container, vertical, &outer) == ARGAND_RESULT_OK);
    CHECK(argand_viewport_mount(tree, outer, container, horizontal, &inner) == ARGAND_RESULT_OK);
    CHECK(argand_tree_mount(tree, inner, &content_ops, &state, interactive, &child) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){6,6}) == ARGAND_RESULT_OK);
    ArgandViewportView view = viewport_view(tree, inner);
    CHECK(same(view.child,child) && view.viewport.rows == 8 && view.content.columns == 12);
    CHECK(view.effective.columns == 3 && view.effective.rows == 0);
    ArgandNodeGeometry geometry;
    CHECK(argand_tree_geometry(tree, child, &geometry) == ARGAND_RESULT_OK);
    CHECK(geometry.bounds.origin.x == -3 && geometry.bounds.origin.y == -2);
    CHECK(geometry.clip.size.columns == 6 && geometry.clip.size.rows == 6);
    hit(tree, (ArgandCellPoint){0,0}, child);
    hit(tree, (ArgandCellPoint){6,0}, none);

    CHECK(argand_viewport_set(tree, inner, (ArgandViewportOptions){0}) == ARGAND_RESULT_OK);
    CHECK(viewport_view(tree, inner).effective.columns == 3);
    CHECK(argand_tree_mount(tree, inner, &content_ops, &state, interactive, &extra) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){6,6}) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(viewport_view(tree, inner).effective.columns == 3);
    CHECK(argand_tree_remove(tree, extra) == ARGAND_RESULT_OK);
    CHECK(argand_tree_publish(tree, (ArgandCellSize){6,6}) == ARGAND_RESULT_OK);
    CHECK(!viewport_view(tree, inner).effective.columns);
    CHECK(argand_tree_remove(tree, child) == ARGAND_RESULT_OK);
    CHECK(same(viewport_view(tree, inner).child,none));
    CHECK(argand_viewport_view(tree, child, &view) == ARGAND_RESULT_STALE_REFERENCE);
    argand_tree_destroy(tree);
}

static void scroll_and_anchor_limits(void)
{
    const ArgandViewportOptions scroll = {.scroll_columns=true,.scroll_rows=true,.requested={UINT32_MAX,UINT32_MAX}};
    const ArgandCellSize resolved = argand_scroll_resolve(scroll, (ArgandCellSize){20,0}, (ArgandCellSize){12,UINT32_MAX});
    CHECK(resolved.columns == 0 && resolved.rows == UINT32_MAX);
    ArgandCellRect rect;
    CHECK(argand_anchor_rect((ArgandCellSize){3,4}, (ArgandCellSize){6,1}, ARGAND_ALIGN_CENTER,
                             ARGAND_ALIGN_END, (ArgandCellPoint){1,-2}, &rect) == ARGAND_RESULT_OK);
    CHECK(rect.origin.x == -1 && rect.origin.y == 1 && rect.size.columns == 6);
    CHECK(argand_anchor_rect((ArgandCellSize){UINT32_MAX,0}, (ArgandCellSize){0}, ARGAND_ALIGN_END,
                             ARGAND_ALIGN_START, (ArgandCellPoint){0}, &rect) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(rect.origin.x == -1 && rect.origin.y == 1 && rect.size.columns == 6);
}

int main(void)
{
    viewport_resize_commits_geometry_and_scroll_together();
    nested_viewports_and_requested_scroll();
    scroll_and_anchor_limits();
    puts("Clipped viewport, scroll publication, anchor and resize passed.");
    return EXIT_SUCCESS;
}
